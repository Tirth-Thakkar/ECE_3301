#ifndef ENCODER_H
#define ENCODER_H

#include <stdint.h>

#define ENCODER_CPR 484UL
#define ENCODER_STARTUP_GRACE_MS 300u
#define ENCODER_START_DUTY_X10 300u
#define ENCODER_LOSS_WINDOW_MS 100u

typedef struct {
    uint32_t rpm;
    uint32_t last_edge_ms;
    uint16_t last_capture_us;
    uint16_t edges;
    int8_t direction;
    uint8_t edge_seen;
    uint8_t rpm_valid;
} EncoderData;

void Encoder_Init(uint32_t tick);
void Encoder_Interrupt(void);
void Encoder_Update(uint32_t tick);
const EncoderData *Encoder_Data(void);
uint8_t Encoder_Configured(void);
uint8_t Encoder_Lost(uint32_t tick, uint16_t duty_x10, uint8_t armed);

#endif
