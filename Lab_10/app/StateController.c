#include "StateController.h"
#include "Altimeter.h"
#include "BMP280.h"
#include "Button.h"
#include "Dashboard.h"
#include "Encoder.h"
#include "I2C.h"
#include "ICM20948.h"
#include "Indicators.h"
#include "LCD.h"
#include "MotionSensor.h"
#include "Motor.h"
#include "Servo.h"
#include "System.h"
#include "UART.h"
#include <stdio.h>
#include <xc.h>

#define SAFETY_PERIOD_MS 5u
#define ADC_PERIOD_MS 10u
#define IMU_PERIOD_MS 20u
#define BARO_PERIOD_MS 100u
#define DISPLAY_PERIOD_MS 125u
#define SPEED_PERIOD_MS 200u
#define TELEMETRY_PERIOD_MS 100u
#define TIMING_PERIOD_MS 1000u

static StateController fsm_t;
static uint32_t safety_ms, adc_ms, imu_ms, baro_ms, display_ms, speed_ms;
static uint32_t telemetry_ms, timing_ms;
static uint8_t status_requested, safety_seen;
static uint16_t previous_safety_us;
static uint32_t previous_safety_ms, max_gap_us;

typedef enum {
    TASK_SAFETY,
    TASK_ADC,
    TASK_IMU,
    TASK_BARO,
    TASK_SPEED,
    TASK_UART,
    TASK_LCD,
    TASK_COUNT
} Task;
static uint16_t worst_us[TASK_COUNT];

static struct {
    char line[192];
    uint8_t stage, length;
    uint8_t adc_valid, pressure_valid, altitude_valid, imu_valid, rpm_valid;
    char state, battery_level;
    uint8_t faults, rpm_mode, throttle, battery;
    uint32_t tick, pressure_pa, rpm;
    int32_t altitude_cm, raw_altitude_cm;
    int16_t ax, ay, az;
    uint16_t servo_us, duty_x10, rpm_target, drops;
} telemetry;

typedef enum {
    REPORT_NONE,
    REPORT_STATUS,
    REPORT_IMU,
    REPORT_BARO,
    REPORT_TIMING
} ReportKind;
static struct {
    char line[176];
    ReportKind kind;
    uint8_t step, length, ready;
    union {
        struct {
            char state;
            uint8_t faults, rpm_mode;
            uint16_t edges;
            int8_t direction;
        } status;
        ICM20948Diagnostic imu;
        struct {
            BMP280Diagnostic sensor;
            I2CDiagnostic failure;
            const char *error, *step;
            uint8_t pins;
        } baro;
        uint16_t timing[TASK_COUNT];
    } values;
} report;

typedef struct {
    uint16_t rpm, duty_x10;
} SpeedPoint;
static const SpeedPoint speed_table[] = {{0u, 0u},     {30u, 300u},
                                         {60u, 475u},  {90u, 650u},
                                         {120u, 825u}, {150u, 1000u}};

static uint8_t due(uint32_t now, uint32_t *last, uint16_t period) {
    uint32_t elapsed = (uint32_t)(now - *last);
    if (elapsed < period) {
        return 0u;
    }
    *last = now - elapsed % period; // Preserve the schedule, skip missed releases.
    return 1u;
}

void fsm_estop_interrupt(void) {
    System_EStopInterrupt();
    if (System_EStopLatched()) {
        fsm_t.faults |= FAULT_ESTOP;
        Servo_SetPulse(SERVO_NEUTRAL_US);
    }
}

static void latch_faults(uint8_t causes) {
    uint8_t enabled = INTCONbits.GIEH;
    INTCONbits.GIEH = 0u;
    fsm_t.faults |= causes;
    if (fsm_t.faults) {
        Motor_Stop();
        Servo_SetPulse(SERVO_NEUTRAL_US);
    }
    INTCONbits.GIEH = enabled;
}

static uint32_t elapsed_us(uint32_t start_ms, uint16_t start_us) {
    uint32_t ms = (uint32_t)(System_ReadTicks() - start_ms);
    uint16_t us = System_TimeUs();
    // Timer1 wraps every 65.536 ms
    if (ms >= 65u) {
        return ms > 4294967UL ? 0xffffffffUL : ms * 1000UL;
    }
    return (uint16_t)(us - start_us);
}

static void record_task(Task task, uint32_t started_ms, uint16_t started_us) {
    uint32_t duration = elapsed_us(started_ms, started_us);
    uint16_t limited = duration > 65535UL ? 65535u : (uint16_t)duration;
    if (limited > worst_us[task]) {
        worst_us[task] = limited;
    }
}

static uint8_t host_ok(uint32_t now) {
    return fsm_t.host_seen && (uint32_t)(now - fsm_t.heartbeat_ms) <= 1000u;
}

static uint8_t battery_at_most(uint8_t percent) {
    // Compare raw ADC counts -> 20% means 0.66 V threshold at 3.3 V
    return (uint32_t)fsm_t.adc.battery_raw * 100UL <=
           (uint32_t)percent * 1023UL;
}

static char battery_level(void) {
    return (fsm_t.faults & FAULT_BATTERY) ? 'C' : fsm_t.low_battery ? 'L' : 'N';
}

static char state_code(void) {
    return fsm_t.current_state == STATE_ARMED   ? 'A'
           : fsm_t.current_state == STATE_FAULT ? 'F'
                                                : 'D';
}

static void process_buttons(uint32_t tick, uint8_t *arm, uint8_t *ack) {
    *arm = *ack = 0u;
    for (uint8_t id = 0u; id < BUTTON_COUNT; ++id) {
        uint8_t event = Button_Update((ButtonId)id, tick);
        if (id == BUTTON_ARM && (event & BUTTON_PRESSED)) {
            *arm = 1u;
        }
        if (id == BUTTON_ACK && (event & BUTTON_PRESSED)) {
            *ack = 1u;
        }
        if (id == BUTTON_MODE) {
            if (event & BUTTON_SHORT_PRESS) {
                fsm_t.page = (uint8_t)((fsm_t.page + 1u) % PAGE_COUNT);
            }
            if ((event & BUTTON_LONG_PRESS) &&
                fsm_t.current_state == STATE_DISARMED) {
                fsm_t.rpm_mode ^= 1u;
            }
        }
    }
    if (!Button_IsPressed(BUTTON_ARM) && PORTBbits.RB0) {
        fsm_t.arm_released = 1u;
    }
}

static uint8_t process_commands(uint32_t tick) {
    uint8_t byte;
    uint8_t remote_stop = 0u;
    for (uint8_t count = 0u; count < 8u && UART_Read(&byte); ++count) {
        switch (byte) {
        case 'H':
            fsm_t.host_seen = 1u;
            fsm_t.heartbeat_ms = tick;
            break;
        case 'X':
            latch_faults(FAULT_REMOTE);
            remote_stop = 1u;
            break;
        case 'Z':
            (void)Altimeter_Rezero(fsm_t.current_state == STATE_DISARMED);
            break;
        case '?':
            status_requested = 1u;
            break;
        case '!':
            // watchdog: interrupts allowed, loop stops
            // Only fsm_run's completed safety passes clear WDT
            while (1) {
            }
        default:
            break;
        }
    }
    return remote_stop;
}

static uint16_t feedforward(uint16_t target) {
    uint8_t count = (uint8_t)(sizeof speed_table / sizeof speed_table[0]);
    uint32_t duty = speed_table[count - 1u].duty_x10;
    for (uint8_t i = 1u; i < count; ++i) {
        if (target <= speed_table[i].rpm) {
            const SpeedPoint *lo = &speed_table[i - 1u], *hi = &speed_table[i];
            duty = lo->duty_x10 + (uint32_t)(target - lo->rpm) *
                                      (hi->duty_x10 - lo->duty_x10) /
                                      (hi->rpm - lo->rpm);
            break;
        }
    }
    return duty > MOTOR_DUTY_CAP_X10 ? MOTOR_DUTY_CAP_X10 : (uint16_t)duty;
}

static void update_speed(uint32_t tick) {
    Encoder_Update(tick); // Also measure speed in DUTY mode for calibration
    fsm_t.rpm_target = 0u;
    if (fsm_t.adc.valid && fsm_t.adc.throttle >= 5u) {
        fsm_t.rpm_target =
            (uint16_t)((uint32_t)fsm_t.adc.throttle * SPEED_MAX_RPM / 100u);
    }
    fsm_t.rpm_duty_x10 = 0u;
    if (fsm_t.current_state != STATE_ARMED || !fsm_t.rpm_mode ||
        !fsm_t.adc.valid || fsm_t.adc.throttle < 5u || !Encoder_Configured()) {
        return;
    }
    int32_t error = (int32_t)fsm_t.rpm_target - (int32_t)Encoder_Data()->rpm;
    // Kp is %-duty/RPM *1000; duty_x10 needs an extra factor of 10
    int32_t duty =
        (int32_t)feedforward(fsm_t.rpm_target) + error * SPEED_KP_X1000 / 100L;
    if (duty < 0) {
        duty = 0;
    }
    if (duty > (int32_t)MOTOR_DUTY_CAP_X10) {
        duty = MOTOR_DUTY_CAP_X10;
    }
    fsm_t.rpm_duty_x10 = (uint16_t)duty;
}

static int16_t tilt_degrees(int16_t ax, int16_t az) {
    // Approximate atan2(ax, az) for the LCD tilt indication
    uint32_t x = (uint32_t)(ax < 0 ? -(int32_t)ax : ax);
    uint32_t z = (uint32_t)(az < 0 ? -(int32_t)az : az);
    if (!x && !z) {
        return 0;
    }
    uint32_t ratio = x <= z ? x * 1000UL / z : z * 1000UL / x;
    int16_t tenths =
        (int16_t)((450UL * ratio + 156UL * ratio * (1000UL - ratio) / 1000UL) /
                  1000UL);
    if (x > z) {
        tenths = (int16_t)(900 - tenths);
    }
    if (az < 0) {
        tenths = (int16_t)(1800 - tenths);
    }
    int16_t degrees = (int16_t)((tenths + 5) / 10);
    return ax < 0 ? (int16_t)-degrees : degrees;
}

static uint8_t baro_healthy(uint32_t tick) {
    const FlightData *baro = Altimeter_Data();
    return baro->status != SENSOR_FAULT && baro->pressure_pa >= 30000.0f &&
           baro->pressure_pa <= 110000.0f &&
           (uint32_t)(tick - baro->last_good_ms) <= 500u;
}

static uint8_t active_faults(uint32_t tick) {
    uint8_t causes = 0u;
    const MotionData *imu = MotionSensor_Data();
    const FlightData *baro = Altimeter_Data();

    if (!PORTBbits.RB1) {
        causes |= FAULT_ESTOP;
    }

    if (fsm_t.critical_samples >= 3u ||
        ((fsm_t.faults & FAULT_BATTERY) && fsm_t.adc.valid &&
         battery_at_most(25u))) {
        causes |= FAULT_BATTERY;
    }

    if ((fsm_t.current_state == STATE_ARMED || (fsm_t.faults & FAULT_HOST)) &&
        !host_ok(tick)) {
        causes |= FAULT_HOST;
    }

    if (imu->fault || (imu->ready && !MotionSensor_IsFresh(tick)) ||
        ((fsm_t.current_state == STATE_ARMED || (fsm_t.faults & FAULT_IMU)) &&
         !MotionSensor_IsFresh(tick))) {
        causes |= FAULT_IMU;
    }

    if (baro->status == SENSOR_FAULT ||
        (uint32_t)(tick - baro->last_good_ms) > 500u ||
        ((fsm_t.current_state == STATE_ARMED || (fsm_t.faults & FAULT_BARO)) &&
         !baro_healthy(tick))) {
        causes |= FAULT_BARO;
    }

    if (Encoder_Lost(tick, Motor_AppliedDuty(),
                     fsm_t.current_state == STATE_ARMED)) {
        causes |= FAULT_ENCODER;
    }
    return causes;
}

static const char *arm_refusal(uint32_t tick) {
    if (!fsm_t.arm_released) {
        return "#ARM_REFUSED,ARM_RELEASE\n";
    }
    if (!fsm_t.adc.valid) {
        return "#ARM_REFUSED,ADC\n";
    }
    if (fsm_t.adc.throttle >= 5u) {
        return "#ARM_REFUSED,THROTTLE\n";
    }
    if ((fsm_t.faults & FAULT_BATTERY) || battery_at_most(20u)) {
        return "#ARM_REFUSED,BATTERY\n";
    }
    if (!PORTBbits.RB1 || System_EStopLatched() || INTCON3bits.INT1IF) {
        return "#ARM_REFUSED,ESTOP\n";
    }
    if (!host_ok(tick)) {
        return "#ARM_REFUSED,HEARTBEAT\n";
    }
    if (!MotionSensor_IsFresh(tick)) {
        return "#ARM_REFUSED,IMU\n";
    }
    if (!Altimeter_IsFresh(tick)) {
        return "#ARM_REFUSED,BARO\n";
    }
    if (fsm_t.faults) {
        return "#ARM_REFUSED,FAULT\n";
    }
    if (fsm_t.rpm_mode && !Encoder_Configured()) {
        return "#ARM_REFUSED,ENCODER_CPR\n";
    }
    return 0;
}

static void try_arm(uint32_t tick) {
    const char *refusal = arm_refusal(tick);
    if (fsm_t.current_state == STATE_FAULT && !refusal) {
        refusal = "#ARM_REFUSED,FAULT\n";
    }

    fsm_t.arm_released = 0u;

    if (refusal) {
        UART_String(refusal);
        Indicators_Chirp(2u, tick);
    } else {
        fsm_t.current_state = STATE_ARMED;
    }
}

static void handle_fault(uint32_t tick, uint8_t ack, uint8_t previous_faults) {
    if (ack && fsm_t.adc.valid && fsm_t.adc.throttle < 5u &&
        !Button_IsPressed(BUTTON_ARM) && PORTBbits.RB0 &&
        !Button_IsPressed(BUTTON_ESTOP) && !active_faults(tick)) {
        uint8_t enabled = INTCONbits.GIEH;
        INTCONbits.GIEH = 0u;
        if (fsm_t.faults == previous_faults && System_ClearEStop()) {
            fsm_t.faults = 0u;
            fsm_t.current_state = STATE_DISARMED;
            fsm_t.arm_released = 0u;
            fsm_t.rpm_duty_x10 = 0u;
        }
        INTCONbits.GIEH = enabled;
    }
}

static void commit_outputs(void) {
    uint16_t duty = 0u, pulse = SERVO_NEUTRAL_US;
    if (fsm_t.current_state == STATE_ARMED && fsm_t.adc.valid) {
        pulse = (uint16_t)(1000u + (uint16_t)fsm_t.adc.throttle * 10u);
        if (fsm_t.adc.throttle >= 5u) {
            duty = fsm_t.rpm_mode ? fsm_t.rpm_duty_x10
                                  : (uint16_t)((uint32_t)fsm_t.adc.throttle *
                                               MOTOR_DUTY_CAP_X10 / 100u);
        }
    }
    Motor_SetDuty(duty); // Complete all arithmetic before the short INT1 guard.
    uint8_t enabled = INTCONbits.GIEH;
    INTCONbits.GIEH = 0u;
    if (fsm_t.current_state == STATE_ARMED && !fsm_t.faults &&
        fsm_t.adc.valid && !System_EStopLatched() && PORTBbits.RB1 &&
        !INTCON3bits.INT1IF) {
        Motor_Commit();
    } else {
        Motor_Stop();
        pulse = SERVO_NEUTRAL_US;
    }
    Servo_SetPulse(pulse); // Atomic store; no division while INT1 is masked.
    INTCONbits.GIEH = enabled;
}

static void run_safety_task(uint32_t tick) {
    uint8_t arm, ack;
    uint8_t already_faulted = fsm_t.current_state == STATE_FAULT;
    uint8_t previous_faults = fsm_t.faults;
    LATAbits.LATA4 = 1u;
    uint8_t remote_stop = process_commands(tick);
    process_buttons(tick, &arm, &ack);

    if (System_EStopLatched()) {
        latch_faults(FAULT_ESTOP);
    }

    latch_faults(active_faults(tick));

    if (fsm_t.faults) {
        fsm_t.current_state = STATE_FAULT;
    }

    switch (fsm_t.current_state) {
    case STATE_DISARMED:
        if (arm) {
            try_arm(tick);
        }
        break;
    case STATE_ARMED:
        if (arm) {
            Motor_Stop();
            Servo_SetPulse(SERVO_NEUTRAL_US);
            fsm_t.current_state = STATE_DISARMED;
            fsm_t.arm_released = 0u;
            fsm_t.rpm_duty_x10 = 0u;
        }
        break;
    case STATE_FAULT:
        if (arm) {
            try_arm(tick);
        }
        // ACK on same pass as a new fault cannot consume fault
        if (already_faulted && !remote_stop) {
            handle_fault(tick, ack, previous_faults);
        }
        break;
    }

    commit_outputs();

    if (fsm_t.current_state != STATE_ARMED || fsm_t.adc.throttle < 5u) {
        fsm_t.rpm_duty_x10 = 0u;
    }

    if (fsm_t.adc.valid) {
        if (battery_at_most(35u)) {
            if (!fsm_t.low_battery) {
                Indicators_Chirp(1u, tick);
            }
            fsm_t.low_battery = 1u;
        } else if (!battery_at_most(40u)) {
            fsm_t.low_battery = 0u;
        }
    }
    Indicators_Show(fsm_t.current_state == STATE_ARMED,
                    fsm_t.current_state == STATE_FAULT, fsm_t.low_battery,
                    fsm_t.rpm_mode, host_ok(tick));
    Indicators_Heartbeat(tick);
    Indicators_Update(tick);
    LATAbits.LATA4 = 0u;
}

static void update_display(uint32_t tick) {
    const EncoderData *encoder = Encoder_Data();
    DashboardData data;
    data.state = state_code();
    data.rpm_mode = fsm_t.rpm_mode;
    data.faults = fsm_t.faults;
    data.host_ok = host_ok(tick);
    data.battery_level = battery_level();
    data.duty_x10 = Motor_AppliedDuty();
    data.servo_us = Servo_CommandedPulse();
    data.rpm_target = fsm_t.rpm_target;
    data.rpm = encoder->rpm;
    data.rpm_valid = encoder->rpm_valid;
    data.tilt_deg = fsm_t.tilt_deg;
    data.adc = &fsm_t.adc;
    Dashboard_Update((LCDPage)fsm_t.page, &data, tick);
}

static uint8_t queue_formatted(const char *text, int length, uint8_t capacity) {
    if (length <= 0 || length >= capacity) {
        UART_RecordDrop();
        return 0u;
    }
    return UART_Queue(text, (uint8_t)length);
}

static void flush_report(void) {
    if (UART_TxFree() < report.length) {
        return;
    }
    if (queue_formatted(report.line, report.length, sizeof report.line)) {
        if (report.kind == REPORT_STATUS) {
            status_requested = 2u;
        } else if (report.kind == REPORT_IMU) {
            status_requested = 3u;
        } else if (report.kind == REPORT_BARO) {
            status_requested = 0u;
        }
        report.kind = REPORT_NONE;
        report.ready = 0u;
    }
}

static void continue_report(void) {
    if (report.ready) {
        flush_report();
        return;
    }
    char *destination = report.line + report.length;
    uint8_t capacity = (uint8_t)(sizeof report.line - report.length);
    int length;
    uint8_t complete = 0u;

    switch (report.kind) {
    case REPORT_STATUS:
        if (report.step == 0u) {
            length = snprintf(destination, capacity,
                              "#STATUS,%c,%02X,%s,FW=" FIRMWARE_VERSION ",",
                              report.values.status.state,
                              (unsigned int)report.values.status.faults,
                              report.values.status.rpm_mode ? "RPM" : "DUTY");
        } else if (report.step == 1u) {
            length = snprintf(destination, capacity, "CPR=%lu,EDGES=%u,",
                              (unsigned long)ENCODER_CPR,
                              (unsigned int)report.values.status.edges);
        } else {
            length = snprintf(
                destination, capacity, "DIR=%d,KP_X1000=%ld,FF=ESTIMATED\n",
                (int)report.values.status.direction, (long)SPEED_KP_X1000);
            complete = 1u;
        }
        break;
    case REPORT_IMU:
        if (report.step == 0u) {
            length = snprintf(destination, capacity, "#IMU,ID=%02X,ERR=%s,",
                              (unsigned int)report.values.imu.id,
                              report.values.imu.error);
        } else {
            length =
                snprintf(destination, capacity, "REG=%02X,WANT=%02X,GOT=%02X\n",
                         (unsigned int)report.values.imu.reg,
                         (unsigned int)report.values.imu.expected,
                         (unsigned int)report.values.imu.actual);
            complete = 1u;
        }
        break;
    case REPORT_BARO:
        if (report.step == 0u) {
            length = snprintf(destination, capacity, "#BARO,ADDR=%02X,ID=%02X,",
                              (unsigned int)BMP280_ADDRESS,
                              (unsigned int)report.values.baro.sensor.id);
        } else if (report.step == 1u) {
            length =
                snprintf(destination, capacity, "ERR=%s,I2C=%s,STEP=%s,",
                         report.values.baro.sensor.error,
                         report.values.baro.error, report.values.baro.step);
        } else if (report.step == 2u) {
            length =
                snprintf(destination, capacity, "SCL=%u,SDA=%u,",
                         (unsigned int)(report.values.baro.pins & 1u),
                         (unsigned int)((report.values.baro.pins >> 1) & 1u));
        } else if (report.step == 3u) {
            length = snprintf(destination, capacity, "FAIL=%u,FP=%02X,C1=%02X,",
                              (unsigned int)report.values.baro.failure.valid,
                              (unsigned int)report.values.baro.failure.pins,
                              (unsigned int)report.values.baro.failure.con1);
        } else if (report.step == 4u) {
            length = snprintf(destination, capacity, "C2=%02X,ST=%02X,IF=%02X,",
                              (unsigned int)report.values.baro.failure.con2,
                              (unsigned int)report.values.baro.failure.stat,
                              (unsigned int)report.values.baro.failure.flags);
        } else {
            length =
                snprintf(destination, capacity, "TR=%02X,AN=%02X,PM=%02X\n",
                         (unsigned int)report.values.baro.failure.tris,
                         (unsigned int)report.values.baro.failure.analog,
                         (unsigned int)report.values.baro.failure.pmd);
            complete = 1u;
        }
        break;
    case REPORT_TIMING:
        if (report.step == 0u) {
            length = snprintf(destination, capacity,
                              "#TIMING,WCET_US,SAFETY=%u,ADC=%u,",
                              (unsigned int)report.values.timing[TASK_SAFETY],
                              (unsigned int)report.values.timing[TASK_ADC]);
        } else if (report.step == 1u) {
            length = snprintf(destination, capacity, "IMU=%u,BARO=%u,",
                              (unsigned int)report.values.timing[TASK_IMU],
                              (unsigned int)report.values.timing[TASK_BARO]);
        } else if (report.step == 2u) {
            length = snprintf(destination, capacity, "SPEED=%u,UART=%u,",
                              (unsigned int)report.values.timing[TASK_SPEED],
                              (unsigned int)report.values.timing[TASK_UART]);
        } else {
            length = snprintf(destination, capacity, "LCD=%u\n",
                              (unsigned int)report.values.timing[TASK_LCD]);
            complete = 1u;
        }
        break;
    default:
        return;
    }
    if (length <= 0 || length >= capacity) {
        UART_RecordDrop();
        report.kind = REPORT_NONE;
        report.ready = 0u;
        status_requested = 0u;
        return;
    }
    report.length += (uint8_t)length;
    ++report.step;
    if (complete) {
        report.ready = 1u;
        flush_report();
    }
}

static void send_status(void) {
    if (report.kind != REPORT_NONE) {
        return;
    }
    report.step = report.length = report.ready = 0u;
    if (status_requested <= 1u) {
        const EncoderData *encoder = Encoder_Data();
        report.kind = REPORT_STATUS;
        report.values.status.state = state_code();
        report.values.status.faults = fsm_t.faults;
        report.values.status.rpm_mode = fsm_t.rpm_mode;
        report.values.status.edges = encoder->edges;
        report.values.status.direction = encoder->direction;
    } else if (status_requested == 2u) {
        report.kind = REPORT_IMU;
        report.values.imu = *ICM20948_Diagnostic();
    } else {
        report.kind = REPORT_BARO;
        report.values.baro.sensor = *BMP280_Diagnostic();
        report.values.baro.failure = *I2C_Diagnostic();
        report.values.baro.error = I2C_LastError();
        report.values.baro.step = I2C_LastStep();
        report.values.baro.pins = PORTD & 0x03u;
    }
    continue_report();
}

static void send_telemetry(uint32_t tick) {
    const FlightData *baro = Altimeter_Data();
    const MotionData *imu = MotionSensor_Data();
    const EncoderData *encoder = Encoder_Data();

    if (telemetry.stage) {
        UART_RecordDrop();
        return;
    }

    // Snapshot once; format a few fields per pass so safety can run between
    // them.
    telemetry.tick = tick;
    telemetry.state = state_code();
    telemetry.faults = fsm_t.faults;
    telemetry.rpm_mode = fsm_t.rpm_mode;
    telemetry.adc_valid = fsm_t.adc.valid;
    telemetry.throttle = fsm_t.adc.throttle;
    telemetry.battery = fsm_t.adc.battery;
    telemetry.battery_level = battery_level();
    telemetry.pressure_valid = baro_healthy(tick);
    telemetry.altitude_valid = Altimeter_IsFresh(tick);
    telemetry.imu_valid = MotionSensor_IsFresh(tick);
    telemetry.rpm_valid = encoder->rpm_valid;
    telemetry.pressure_pa =
        telemetry.pressure_valid ? (uint32_t)baro->pressure_pa : 0u;
    if (telemetry.altitude_valid) {
        telemetry.altitude_cm = (int32_t)(baro->altitude_m * 100.0f);
        telemetry.raw_altitude_cm = (int32_t)(baro->raw_altitude_m * 100.0f);
    }
    telemetry.ax = imu->ax;
    telemetry.ay = imu->ay;
    telemetry.az = imu->az;
    telemetry.servo_us = Servo_CommandedPulse();
    telemetry.duty_x10 = Motor_AppliedDuty();
    telemetry.rpm_target = fsm_t.rpm_target;
    telemetry.rpm = encoder->rpm;
    telemetry.drops = UART_Drops();
    telemetry.length = 0u;
    telemetry.stage = 1u;
}

static void continue_telemetry(void) {
    char *destination = telemetry.line + telemetry.length;
    uint8_t capacity = (uint8_t)(sizeof telemetry.line - telemetry.length);
    int length;

    switch (telemetry.stage) {
    case 1u:
        length = snprintf(destination, capacity, "%lu,%c,%s,%02X,",
                          (unsigned long)telemetry.tick, telemetry.state,
                          telemetry.rpm_mode ? "RPM" : "DUTY",
                          (unsigned int)telemetry.faults);
        break;
    case 2u:
        if (telemetry.adc_valid) {
            length = snprintf(destination, capacity, "%u,%u,%c,",
                              (unsigned int)telemetry.throttle,
                              (unsigned int)telemetry.battery,
                              telemetry.battery_level);
        } else {
            length = snprintf(destination, capacity, "---,---,%c,",
                              telemetry.battery_level);
        }
        break;
    case 3u:
        length = telemetry.pressure_valid
                     ? snprintf(destination, capacity, "%lu,",
                                (unsigned long)telemetry.pressure_pa)
                     : snprintf(destination, capacity, "---,");
        break;
    case 4u:
        length = telemetry.altitude_valid
                     ? snprintf(destination, capacity, "%ld,",
                                (long)telemetry.altitude_cm)
                     : snprintf(destination, capacity, "---,");
        break;
    case 5u:
        length = telemetry.imu_valid
                     ? snprintf(destination, capacity, "%d,%d,%d,",
                                (int)telemetry.ax, (int)telemetry.ay,
                                (int)telemetry.az)
                     : snprintf(destination, capacity, "---,---,---,");
        break;
    case 6u:
        length = snprintf(destination, capacity, "%u,%u,%u,",
                          (unsigned int)telemetry.servo_us,
                          (unsigned int)telemetry.duty_x10,
                          (unsigned int)telemetry.rpm_target);
        break;
    case 7u:
        length = telemetry.rpm_valid ? snprintf(destination, capacity, "%lu,",
                                                (unsigned long)telemetry.rpm)
                                     : snprintf(destination, capacity, "---,");
        break;
    case 8u:
        length =
            snprintf(destination, capacity, "%u,%lu\n",
                     (unsigned int)telemetry.drops, (unsigned long)max_gap_us);
        break;
    case 9u:
        length = snprintf(destination, capacity, "#ALT_RAW,%lu,%ld,%ld\n",
                          (unsigned long)telemetry.tick,
                          (long)telemetry.raw_altitude_cm,
                          (long)telemetry.altitude_cm);
        break;
    default:
        return;
    }
    if (length <= 0 || length >= capacity) {
        UART_RecordDrop();
        telemetry.stage = 0u;
        return;
    }
    telemetry.length += (uint8_t)length;
    if (telemetry.stage >= 8u) {
        uint8_t queued = queue_formatted(telemetry.line, telemetry.length,
                                         sizeof telemetry.line);
        if (queued && telemetry.stage == 8u) {
            max_gap_us = 0u;
        }
        telemetry.stage =
            queued && telemetry.stage == 8u && telemetry.altitude_valid ? 9u
                                                                        : 0u;
        telemetry.length = 0u;
    } else {
        ++telemetry.stage;
    }
}

static void send_timing(void) {
    if (report.kind != REPORT_NONE) {
        return;
    }
    report.kind = REPORT_TIMING;
    report.step = report.length = report.ready = 0u;
    for (uint8_t task = 0u; task < TASK_COUNT; ++task) {
        report.values.timing[task] = worst_us[task];
    }
    continue_report();
}

void fsm_init(void) {
    fsm_t = (StateController){0};
    fsm_t.current_state = STATE_DISARMED;
    safety_ms = adc_ms = imu_ms = baro_ms = display_ms = speed_ms = 0u;
    telemetry_ms = 0u;
    timing_ms = 0u;
    status_requested = safety_seen = 0u;
    telemetry.stage = telemetry.length = 0u;
    report.kind = REPORT_NONE;
    report.step = report.length = report.ready = 0u;
    max_gap_us = 0u;

    for (uint8_t task = 0u; task < TASK_COUNT; ++task) {
        worst_us[task] = 0u;
    }

    Motor_Init();
    Servo_Init();
    Encoder_Init(0u);
    Button_Init();
    Indicators_Init();
    LCD_Init(); // Blocking startup finishes before Timer0 and WDT start.
    ADC_Init();
    UART_Init();
    UART_String("#RESET,");
    UART_String(System_ResetCause());
    UART_String("\n");
    UART_String("t_ms,state,mode,faults,thr,batt,blvl,p_pa,alt_cm,ax,ay,az,"
                "servo_us,duty_x10,rpm_tgt,rpm,drops,gap_us\n");
    Altimeter_Init(0u);
    MotionSensor_Init(0u);
    update_display(0u);
}

void fsm_run(uint32_t tick) {
    uint8_t safety_ran = 0u;
    if (due(tick, &safety_ms, SAFETY_PERIOD_MS)) {
        uint32_t started_ms = System_ReadTicks();
        uint16_t started_us = System_TimeUs();

        if (safety_seen) {
            uint32_t gap = elapsed_us(previous_safety_ms, previous_safety_us);
            if (gap > max_gap_us) {
                max_gap_us = gap;
            }
        }

        previous_safety_ms = started_ms;
        previous_safety_us = started_us;
        safety_seen = 1u;
        run_safety_task(tick);
        record_task(TASK_SAFETY, started_ms, started_us);
        safety_ran = 1u;
    }

    // Bounded background task, recheck safety on next pass
    uint32_t started_ms = System_ReadTicks();
    uint16_t started_us = System_TimeUs();

    if (due(tick, &adc_ms, ADC_PERIOD_MS)) {
        if (ADC_Sample(&fsm_t.adc) && battery_at_most(20u)) {
            if (fsm_t.critical_samples < 3u) {
                ++fsm_t.critical_samples;
            }
        } else {
            fsm_t.critical_samples = 0u;
        }
        record_task(TASK_ADC, started_ms, started_us);

    } else if (due(tick, &imu_ms, IMU_PERIOD_MS)) {
        MotionSensor_Sample(tick);
        const MotionData *imu = MotionSensor_Data();
        fsm_t.tilt_deg = tilt_degrees(imu->ax, imu->az);
        record_task(TASK_IMU, started_ms, started_us);

    } else if (due(tick, &baro_ms, BARO_PERIOD_MS)) {
        Altimeter_Sample(tick, fsm_t.current_state == STATE_DISARMED);
        Altimeter_UpdateMotion();
        record_task(TASK_BARO, started_ms, started_us);

    } else if (due(tick, &speed_ms, SPEED_PERIOD_MS)) {
        update_speed(tick);
        record_task(TASK_SPEED, started_ms, started_us);

    } else if (due(tick, &telemetry_ms, TELEMETRY_PERIOD_MS)) {
        send_telemetry(tick);
        record_task(TASK_UART, started_ms, started_us);

    } else if (due(tick, &display_ms, DISPLAY_PERIOD_MS)) {
        update_display(tick);
        record_task(TASK_LCD, started_ms, started_us);

    } else if (telemetry.stage) {
        continue_telemetry();
        record_task(TASK_UART, started_ms, started_us);

    } else if (report.kind != REPORT_NONE) {
        continue_report();
        record_task(TASK_UART, started_ms, started_us);

    } else if (status_requested && UART_TxFree() >= 176u) {
        send_status();
        record_task(TASK_UART, started_ms, started_us);

    } else if ((uint32_t)(tick - timing_ms) >= TIMING_PERIOD_MS &&
               (uint32_t)(tick - telemetry_ms) >= 40u &&
               UART_TxFree() >= 176u) {
        timing_ms = tick;
        send_timing();
        record_task(TASK_UART, started_ms, started_us);
    }

    if (safety_ran) {
        System_ClearWatchdog();
    }
}
