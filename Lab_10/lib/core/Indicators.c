#include "Indicators.h"
#include <xc.h>

static uint32_t heartbeat_ms;

void Indicators_Init(void) {
    // RA4 is timing marker
    ANSELA &= 0x13u;
    LATA &= 0x13u;
    TRISA &= 0x13u;
    ANSELEbits.ANSE1 = 0u;
    LATEbits.LATE1 = 0u;
    TRISEbits.TRISE1 = 0u;
    heartbeat_ms = 0u;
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
