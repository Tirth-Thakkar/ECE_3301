#include "Indicators.h"
#include <xc.h>

static uint32_t heartbeat_ms;
static uint32_t buzzer_changed_ms;
static uint8_t buzzer_on, chirps_left;

static void set_buzzer(uint8_t on) {
    LATEbits.LATE0 = on ? BUZZER_ACTIVE_HIGH : !BUZZER_ACTIVE_HIGH;
    buzzer_on = on;
}

void Indicators_Init(void) {
    // RA4 is timing marker
    ANSELA &= 0x13u;
    LATA &= 0x13u;
    TRISA &= 0x13u;
    ANSELEbits.ANSE1 = 0u;
    LATEbits.LATE1 = 0u;
    TRISEbits.TRISE1 = 0u;
    heartbeat_ms = 0u;
    ANSELEbits.ANSE0 = 0u;
    set_buzzer(0u);
    TRISEbits.TRISE0 = 0u;
    chirps_left = 0u;
    buzzer_changed_ms = 0u;
}

void Indicators_Show(uint8_t armed, uint8_t fault, uint8_t low_battery,
                     uint8_t rpm_mode, uint8_t host_ok) {
    LATAbits.LATA2 = fault != 0u;
    LATAbits.LATA3 = low_battery != 0u;
    LATAbits.LATA6 = rpm_mode != 0u;
    LATAbits.LATA7 = host_ok != 0u;
    LATEbits.LATE1 = armed != 0u;
}

void Indicators_Heartbeat(uint32_t now_ms) {
    if ((uint32_t)(now_ms - heartbeat_ms) >= 500u) {
        heartbeat_ms = now_ms;
        LATAbits.LATA5 ^= 1u;
    }
}

void Indicators_Chirp(uint8_t pulses, uint32_t now_ms) {
    if (!pulses) {
        return;
    }
    if (pulses < chirps_left) {
        return; 
    }
    chirps_left = pulses;
    buzzer_changed_ms = now_ms;
    set_buzzer(1u);
}

void Indicators_Update(uint32_t now_ms) {
    uint16_t interval = buzzer_on ? 60u : 80u;
    if (!chirps_left || (uint32_t)(now_ms - buzzer_changed_ms) < interval) {
        return;
    }
    buzzer_changed_ms = now_ms;
    if (buzzer_on) {
        set_buzzer(0u);
        --chirps_left;
    } else {
        set_buzzer(1u);
    }
}
