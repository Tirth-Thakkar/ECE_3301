#ifndef STATECONTROLLER_H
#define STATECONTROLLER_H

#include "ADC.h"

#define FIRMWARE_VERSION "lab10-0.6"
#define SPEED_MAX_RPM 150u
#define SPEED_KP_X1000 100L

typedef enum { STATE_DISARMED, STATE_ARMED, STATE_FAULT } State;

enum {
    FAULT_ESTOP = 0x01u,
    FAULT_REMOTE = 0x02u,
    FAULT_BATTERY = 0x04u,
    FAULT_HOST = 0x08u,
    FAULT_IMU = 0x10u,
    FAULT_BARO = 0x20u,
    FAULT_ENCODER = 0x40u
};

typedef struct {
    State current_state;
    uint8_t page;
    uint8_t rpm_mode;
    uint8_t low_battery;
    volatile uint8_t faults;
    uint8_t host_seen;
    uint8_t arm_released;
    uint8_t critical_samples;
    uint16_t rpm_duty_x10;
    uint16_t rpm_target;
    int16_t tilt_deg;
    uint32_t heartbeat_ms;
    ADCData adc;
} StateController;

void fsm_init(void);
void fsm_run(uint32_t tick);
void fsm_estop_interrupt(void);

#endif
