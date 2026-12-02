#ifndef BUTTON_H
#define BUTTON_H

#include <stdint.h>

#define BUTTON_SHORT_PRESS 0x01u
#define BUTTON_LONG_PRESS 0x02u
#define BUTTON_PRESSED 0x04u

typedef enum {
    BUTTON_ARM,
    BUTTON_ESTOP,
    BUTTON_MODE,
    BUTTON_ACK,
    BUTTON_COUNT
} ButtonId;

void Button_Init(void);
uint8_t Button_Update(ButtonId id, uint32_t now_ms);
uint8_t Button_IsPressed(ButtonId id);

#endif
