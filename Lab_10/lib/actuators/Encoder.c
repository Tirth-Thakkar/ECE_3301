#include "Encoder.h"
#include "System.h"
#include <xc.h>

static volatile uint16_t edge_count, capture_us;
static volatile uint32_t edge_ms;
static volatile int8_t direction;
static volatile uint8_t edge_seen;
static uint16_t previous_count;
static uint32_t window_started, drive_started;
static uint8_t monitoring;
static EncoderData data;

void Encoder_Init(uint32_t tick) {
    PIE2bits.CCP2IE = 0u;
    CCP2CON = 0u;
    TRISCbits.TRISC1 = 1u;
    TRISBbits.TRISB4 = 1u;
    ANSELBbits.ANSB4 = 0u;
    CCPTMRS0bits.C2TSEL = 0u; // Timer1 capture, independent of the servo timer.
    edge_count = previous_count = capture_us = 0u;
    edge_ms = window_started = tick;
    direction = 0;
    edge_seen = monitoring = 0u;
    data = (EncoderData){0};
    IPR2bits.CCP2IP = 1u;
    PIR2bits.CCP2IF = 0u;
    CCP2CON = 0x05u; // Capture every A rising edge.
    PIE2bits.CCP2IE = 1u;
}

uint8_t Encoder_Configured(void) {
#if ENCODER_CPR != 0
    return 1u;
#else
    return 0u;
#endif
}

void Encoder_Interrupt(void) {
    if (!PIE2bits.CCP2IE || !PIR2bits.CCP2IF) {
        return;
    }
    uint8_t low = CCPR2L;
    capture_us = (uint16_t)(((uint16_t)CCPR2H << 8) | low);
    ++edge_count;
    direction = PORTBbits.RB4 ? 1 : -1; // Reverse sign if the encoder is oriented oppositely.
    edge_ms = System_ReadTicks();
    edge_seen = 1u;
    PIR2bits.CCP2IF = 0u;
}

static void snapshot(void) {
    uint8_t enabled = INTCONbits.GIEH;
    INTCONbits.GIEH = 0u;
    data.edges = edge_count;
    data.last_capture_us = capture_us;
    data.last_edge_ms = edge_ms;
    data.direction = direction;
    data.edge_seen = edge_seen;
    INTCONbits.GIEH = enabled;
}

void Encoder_Update(uint32_t tick) {
    snapshot();
    uint32_t elapsed = (uint32_t)(tick - window_started);
    if (!elapsed) {
        return;
    }
    uint16_t edges = (uint16_t)(data.edges - previous_count);
    // Keep the divisor a variable so the unconfigured CPR=0 build is well-defined.
    uint32_t cpr = ENCODER_CPR;
    data.rpm_valid = cpr != 0u;
    data.rpm = cpr ? ((uint32_t)edges * 60000UL) / (cpr * elapsed) : 0u;
    previous_count = data.edges;
    window_started = tick;
}

const EncoderData *Encoder_Data(void) { return &data; }

uint8_t Encoder_Lost(uint32_t tick, uint16_t duty_x10, uint8_t armed) {
    if (!armed || duty_x10 < ENCODER_START_DUTY_X10) {
        monitoring = 0u;
        return 0u;
    }
    if (!monitoring) {
        monitoring = 1u;
        drive_started = tick;
    }
    if ((uint32_t)(tick - drive_started) < ENCODER_STARTUP_GRACE_MS) {
        return 0u;
    }
    snapshot();
    if (!data.edge_seen) {
        return 1u;
    }
    return (uint32_t)(tick - data.last_edge_ms) > ENCODER_LOSS_WINDOW_MS;
}
