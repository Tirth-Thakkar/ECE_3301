#include "Dashboard.h"
#include "LCD.h"
#include <stdio.h>

static LCDPage previous_page = PAGE_COUNT;
static uint8_t row;

static void status_line(char *line, uint8_t which, const DashboardData *data) {
    const char *state = data->state == 'F' ? "FAULT" :
                        data->state == 'A' ? "ARMED" : "DISARM";
    if (!which) {
        if (data->adc->valid) {
            snprintf(line, 17u, "%s %s %3u%c", state,
                     data->rpm_mode ? "RPM" : "DUTY",
                     (unsigned int)data->adc->battery,
                     data->low_battery ? 'L' : 'N');
        } else {
            snprintf(line, 17u, "%s BATT ----", state);
        }
    } else if (data->adc->valid) {
        snprintf(line, 17u, "F%02X T%3u%% HB%c", (unsigned int)data->faults,
                 (unsigned int)data->adc->throttle, data->host_ok ? '+' : '-');
    } else {
        snprintf(line, 17u, "F%02X T--- HB%c", (unsigned int)data->faults,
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

static void imu_line(char *line, uint8_t which, uint32_t tick) {
    const MotionData *motion = MotionSensor_Data();
    if (!MotionSensor_IsFresh(tick)) {
        snprintf(line, 17u, which ? "Z ---- mg" : "X ---- Y ----");
    } else if (!which) {
        snprintf(line, 17u, "X%+5d Y%+5d", (int)motion->ax, (int)motion->ay);
    } else {
        snprintf(line, 17u, "Z%+5d mg", (int)motion->az);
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
            snprintf(line, sizeof line, "CMD %3u.%u%% %s",
                     (unsigned int)(data->motor_request_x10 / 10u),
                     (unsigned int)(data->motor_request_x10 % 10u),
                     data->rpm_mode ? "RPM" : "DUTY");
        } else {
            snprintf(line, sizeof line, "SERVO NOT READY");
        }
        break;
    case PAGE_BARO:
        baro_line(line, row, tick);
        break;
    case PAGE_IMU:
        imu_line(line, row, tick);
        break;
    default:
        return;
    }
    LCD_PrintLine(row, line); // Pads/truncates to 16 characters without clearing.
    row ^= 1u;
}
