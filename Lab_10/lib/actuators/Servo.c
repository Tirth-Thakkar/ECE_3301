#include "Servo.h"
#include <xc.h>

static volatile uint16_t requested_us;
static uint16_t frame_pulse_us;
static uint8_t high_phase;

static void load_interval(uint16_t interval, uint8_t compensate) {
    uint16_t elapsed = 0u;
    if (compensate) {
        uint8_t low = TMR3L;
        elapsed = (uint16_t)(((uint16_t)TMR3H << 8) | low);
    }
    uint16_t remaining =
        elapsed < interval ? (uint16_t)(interval - elapsed) : 1u;
    uint16_t reload = (uint16_t)(65536UL - remaining);
    TMR3H = (uint8_t)(reload >> 8);
    TMR3L = (uint8_t)reload;
}

void Servo_Init(void) {
    LATCbits.LATC0 = 0u;
    TRISCbits.TRISC0 = 0u;
    T3CON = 0x22u; // Fosc/4, prescaler 1:4, buffered 16-bit access, stopped.
    requested_us = frame_pulse_us = SERVO_NEUTRAL_US;
    high_phase = 0u;
    PIR2bits.TMR3IF = 0u;
    IPR2bits.TMR3IP = 1u;
    PIE2bits.TMR3IE = 1u;
}

void Servo_Start(void) {
    uint8_t enabled = INTCONbits.GIEH;
    INTCONbits.GIEH = 0u;
    frame_pulse_us = requested_us;
    high_phase = 1u;
    load_interval(frame_pulse_us, 0u);
    PIR2bits.TMR3IF = 0u;
    LATCbits.LATC0 = 1u;
    T3CONbits.TMR3ON = 1u;
    INTCONbits.GIEH = enabled;
}

void Servo_SetPulse(uint16_t pulse_us) {
    if (pulse_us < SERVO_MIN_US) {
        pulse_us = SERVO_MIN_US;
    }
    if (pulse_us > SERVO_MAX_US) {
        pulse_us = SERVO_MAX_US;
    }
    uint8_t enabled = INTCONbits.GIEH;
    INTCONbits.GIEH = 0u;
    requested_us = pulse_us;
    INTCONbits.GIEH = enabled;
}

void Servo_Interrupt(void) {
    if (!PIE2bits.TMR3IE || !PIR2bits.TMR3IF) {
        return;
    }
    PIR2bits.TMR3IF = 0u;
    if (high_phase) {
        LATCbits.LATC0 = 0u;
        high_phase = 0u;
        load_interval((uint16_t)(SERVO_FRAME_US - frame_pulse_us), 1u);
    } else {
        // New command only at the start of a complete frame
        frame_pulse_us = requested_us;
        LATCbits.LATC0 = 1u;
        high_phase = 1u;
        load_interval(frame_pulse_us, 1u);
    }
}

uint16_t Servo_CommandedPulse(void) {
    uint8_t enabled = INTCONbits.GIEH;
    uint16_t pulse;
    INTCONbits.GIEH = 0u;
    pulse = requested_us;
    INTCONbits.GIEH = enabled;
    return pulse;
}
