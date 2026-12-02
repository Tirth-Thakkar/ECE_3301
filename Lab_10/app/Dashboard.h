#ifndef DASHBOARD_H
#define DASHBOARD_H

#include "ADC.h"
#include "Altimeter.h"
#include "MotionSensor.h"

typedef enum { PAGE_STATUS, PAGE_MOTOR, PAGE_BARO, PAGE_IMU, PAGE_COUNT } LCDPage;

typedef struct {
    char state;
    uint8_t rpm_mode;
    uint8_t faults;
    uint8_t host_ok;
    char battery_level;
    uint16_t duty_x10;
    uint16_t servo_us;
    uint16_t rpm_target;
    uint32_t rpm;
    uint8_t rpm_valid;
    int16_t tilt_deg;
    const ADCData *adc;
} DashboardData;

// One call writes one row. The course library's row indices are 0 and 1.
void Dashboard_Update(LCDPage page, const DashboardData *data, uint32_t tick);

#endif // DASHBOARD_H
