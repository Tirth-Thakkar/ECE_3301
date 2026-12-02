#ifndef MOTIONSENSOR_H
#define MOTIONSENSOR_H

#include <stdint.h>

typedef struct {
    uint8_t ready;
    uint8_t fault;
    int16_t ax;
    int16_t ay;
    int16_t az;
    uint32_t last_good_ms;
} MotionData;

void MotionSensor_Init(uint32_t tick);
void MotionSensor_Sample(uint32_t tick);
const MotionData *MotionSensor_Data(void);
uint8_t MotionSensor_IsFresh(uint32_t now_ms);

#endif
