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
    uint8_t low_battery;
    uint16_t motor_request_x10;
    const ADCData *adc;
} DashboardData;

// One call writes one row. The course library's row indices are 0 and 1.
void Dashboard_Update(LCDPage page, const DashboardData *data, uint32_t tick);

#endif // DASHBOARD_H
