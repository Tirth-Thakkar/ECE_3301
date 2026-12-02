#include "Dashboard.h"
#include "LCD.h"
#include <stdio.h>
#include <xc.h>

static LCDPage previous_page = PAGE_COUNT;
static uint8_t row;

static const char *fault_name(uint8_t faults) {
    if (faults & 0x01u) {
        return "ESTOP";
    }
    if (faults & 0x02u) {
        return "REMOTE";
    }
    if (faults & 0x04u) {
        return "BATTERY";
    }
    if (faults & 0x08u) {
        return "HOST";
    }
    if (faults & 0x10u) {
        return "IMU";
    }
    if (faults & 0x20u) {
        return "BARO";
    }
    if (faults & 0x40u) {
        return "ENCODER";
    }
    return "UNKNOWN";
}

static void status_line(char *line, uint8_t which, const DashboardData *data) {
    const char *state = data->state == 'F' ? "FAULT" :
                        data->state == 'A' ? "ARMED" : "DISARM";
    if (!which) {
        if (data->adc->valid) {
            snprintf(line, 17u, "%s %s %3u%c", state,
                     data->rpm_mode ? "RPM" : "DUTY",
                     (unsigned int)data->adc->battery,
                     data->battery_level);
        } else {
            snprintf(line, 17u, "%s BATT ----", state);
        }
    } else if (data->state == 'F') {
        snprintf(line, 17u, "FLT %s ACK?", fault_name(data->faults));
    } else if (data->adc->valid) {
        snprintf(line, 17u, "F%02X T%3u%% HB%c", (unsigned int)data->faults,
                 (unsigned int)data->adc->throttle, data->host_ok ? '+' : '-');
    } else {
        snprintf(line, 17u, "F%02X T---- HB%c", (unsigned int)data->faults,
                 data->host_ok ? '+' : '-');
    }
}

static void baro_line(char *line, uint8_t which, uint32_t tick) {
    const FlightData *flight = Altimeter_Data();
    if (!which) {
        if (!Altimeter_IsFresh(tick)) {
            snprintf(line, 17u, "ALT ---- m");
            return;
        }
        int32_t cm = (int32_t)(flight->altitude_m * 100.0f);
        uint32_t magnitude = (uint32_t)(cm < 0 ? -cm : cm);
        snprintf(line, 17u, "ALT %c%lu.%02lu m", cm < 0 ? '-' : '+',
                 (unsigned long)(magnitude / 100u),
                 (unsigned long)(magnitude % 100u));
    } else if (flight->status == SENSOR_FAULT ||
               flight->pressure_pa < 30000.0f ||
               (uint32_t)(tick - flight->last_good_ms) > 500u) {
        snprintf(line, 17u, "P ---- Pa");
    } else {
        snprintf(line, 17u, "P %lu Pa %s", (unsigned long)flight->pressure_pa,
                 flight->baseline_valid ? "RDY" : "CAL");
    }
}

static void imu_line(char *line, uint8_t which, const DashboardData *data, uint32_t tick) {
    const MotionData *motion = MotionSensor_Data();
    if (!MotionSensor_IsFresh(tick)) {
        snprintf(line, 17u, which ? "Z ---- mg" : "X ---- Y ----");
    } else if (!which) {
        snprintf(line, 17u, "X%+5d Y%+5d", (int)motion->ax, (int)motion->ay);
    } else {
        snprintf(line, 17u, "Z%+5d T%+4d", (int)motion->az, (int)data->tilt_deg);
    }
}

void Dashboard_Update(LCDPage page, const DashboardData *data, uint32_t tick) {
    char line[17];
    if (page != previous_page) {
        previous_page = page;
        row = 0u;
    }
    switch (page) {
    case PAGE_STATUS:
        status_line(line, row, data);
        break;
    case PAGE_MOTOR:
        if (!row) {
            if (data->rpm_valid) {
                uint16_t rpm = data->rpm > 9999u ? 9999u : (uint16_t)data->rpm;
                snprintf(line, sizeof line, "T%4u R%4u RPM",
                         (unsigned int)data->rpm_target, (unsigned int)rpm);
            } else {
                snprintf(line, sizeof line, "T%4u R---- RPM", (unsigned int)data->rpm_target);
            }
        } else {
            snprintf(line, sizeof line, "D%3u.%u%% S%4u us",
                     (unsigned int)(data->duty_x10 / 10u),
                     (unsigned int)(data->duty_x10 % 10u), (unsigned int)data->servo_us);
        }
        break;
    case PAGE_BARO:
        baro_line(line, row, tick);
        break;
    case PAGE_IMU:
        imu_line(line, row, data, tick);
        break;
    default:
        return;
    }
    LATEbits.LATE2 = 1u;
    LCD_PrintLine(row, line); // Pads/truncates to 16 characters without clearing.
    LATEbits.LATE2 = 0u;
    row ^= 1u;
}
