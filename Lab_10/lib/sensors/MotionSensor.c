#include "MotionSensor.h"
#include "ICM20948.h"
#include "SPI.h"

#define SENSOR_RETRY_MS 1000u
#define POWERUP_WAIT_MS 100u
#define RESET_WAIT_MS 100u
#define WAKE_WAIT_MS 20u
#define ACCEL_STARTUP_MS 50u

typedef enum {
    IMU_POWERUP,
    IMU_RESETTING,
    IMU_WAKING,
    IMU_STARTING,
    IMU_RUNNING,
    IMU_FAULT
} MotionState;

static MotionData motion;
static MotionState state;
static uint32_t state_started_ms;

static void enter_state(MotionState next, uint32_t tick) {
    state = next;
    state_started_ms = tick;
    motion.ready = 0u;
    motion.fault = next == IMU_FAULT;
}

static void reset_sensor(uint32_t tick) {
    if (ICM20948_Reset()) {
        enter_state(IMU_RESETTING, tick);
    } else {
        enter_state(IMU_FAULT, tick);
    }
}

static void read_acceleration(uint32_t tick) {
    if (ICM20948_ReadAccel(&motion.ax, &motion.ay, &motion.az)) {
        motion.ready = 1u;
        motion.fault = 0u;
        motion.last_good_ms = tick;
        state = IMU_RUNNING;
    } else {
        enter_state(IMU_FAULT, tick);
    }
}

void MotionSensor_Init(uint32_t tick) {
    SPI_Init();
    motion.ax = 0;
    motion.ay = 0;
    motion.az = 0;
    motion.last_good_ms = tick;
    enter_state(IMU_POWERUP, tick);
}

void MotionSensor_Sample(uint32_t tick) {
    uint32_t elapsed = (uint32_t)(tick - state_started_ms);

    switch (state) {
    case IMU_POWERUP:
        if (elapsed >= POWERUP_WAIT_MS) {
            reset_sensor(tick);
        }
        break;
    case IMU_RESETTING:
        if (elapsed >= RESET_WAIT_MS) {
            if (ICM20948_Wake()) {
                enter_state(IMU_WAKING, tick);
            } else {
                enter_state(IMU_FAULT, tick);
            }
        }
        break;
    case IMU_WAKING:
        if (elapsed >= WAKE_WAIT_MS) {
            if (ICM20948_Configure()) {
                enter_state(IMU_STARTING, tick);
            } else {
                enter_state(IMU_FAULT, tick);
            }
        }
        break;
    case IMU_STARTING:
        if (elapsed >= ACCEL_STARTUP_MS) {
            read_acceleration(tick);
        }
        break;
    case IMU_RUNNING:
        read_acceleration(tick);
        break;
    case IMU_FAULT:
        if (elapsed >= SENSOR_RETRY_MS) {
            reset_sensor(tick);
        }
        break;
    }
}

const MotionData *MotionSensor_Data(void) { return &motion; }

uint8_t MotionSensor_IsFresh(uint32_t now_ms) {
    return motion.ready && (uint32_t)(now_ms - motion.last_good_ms) <= 100u;
}
