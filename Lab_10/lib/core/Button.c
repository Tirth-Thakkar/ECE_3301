#include "Button.h"
#include <xc.h>

#define DEBOUNCE_MS 20u
#define HOLD_MS 1000u

static struct {
    uint8_t candidate;
    uint8_t stable;
    uint8_t hold_sent;
    uint32_t changed_ms;
    uint32_t pressed_ms;
} buttons[BUTTON_COUNT];

void Button_Init(void) {
    ANSELB &= 0xf0u;
    TRISB |= 0x0fu;
    WPUB |= 0x0fu;
    INTCON2bits.RBPU = 0u;
    for (uint8_t id = 0u; id < BUTTON_COUNT; ++id) {
        uint8_t raw = (uint8_t)((PORTB >> id) & 1u);
        buttons[id].candidate = raw;
        buttons[id].stable = raw;
        // A button held at boot must first be released before producing an
        // event.
        buttons[id].hold_sent = !raw;
        buttons[id].changed_ms = 0u;
        buttons[id].pressed_ms = 0u;
    }
}

uint8_t Button_Update(ButtonId id, uint32_t now_ms) {
    uint8_t raw;
    uint8_t event = 0u;
    if ((uint8_t)id >= BUTTON_COUNT) {
        return 0u;
    }
    raw = (uint8_t)((PORTB >> id) & 1u);

    if (raw != buttons[id].candidate) {
        buttons[id].candidate = raw;
        buttons[id].changed_ms = now_ms;
    }
    if (buttons[id].candidate != buttons[id].stable &&
        (uint32_t)(now_ms - buttons[id].changed_ms) >= DEBOUNCE_MS) {
        buttons[id].stable = buttons[id].candidate;
        if (buttons[id].stable == 0u) {
            buttons[id].pressed_ms = now_ms;
            buttons[id].hold_sent = 0u;
            event = BUTTON_PRESSED;
        } else if (!buttons[id].hold_sent) {
            event = BUTTON_SHORT_PRESS;
        }
    }
    if (buttons[id].stable == 0u && !buttons[id].hold_sent &&
        (uint32_t)(now_ms - buttons[id].pressed_ms) >= HOLD_MS) {
        buttons[id].hold_sent = 1u;
        event = BUTTON_LONG_PRESS;
    }
    return event;
}

uint8_t Button_IsPressed(ButtonId id) {
    return (uint8_t)id < BUTTON_COUNT && buttons[id].stable == 0u;
}
