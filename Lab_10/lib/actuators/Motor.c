#include "Motor.h"
#include <xc.h>

static uint16_t requested_duty_x10;
static uint8_t duty_high, duty_low;
static uint16_t prepared_duty_x10, applied_duty_x10;

void Motor_Init(void) {
    Motor_Stop();
    LATCbits.LATC2 = 0u;
    TRISCbits.TRISC2 = 0u;
    CCPTMRS0bits.C1TSEL = 0u;
    T2CON = 0u;
    TMR2 = 0u;
    PR2 = 199u; // 16 MHz / (4 * 1 * 200) = 20 kHz.
    CCPR1L = 0u;
    PSTR1CON = 0x01u; // Route PWM to P1A/RC2
    duty_high = duty_low = 0u;
    prepared_duty_x10 = 0u;
    PIE1bits.TMR2IE = 0u;
    T2CONbits.TMR2ON = 1u;
}

void Motor_SetDuty(uint16_t duty_x10) {
    requested_duty_x10 = duty_x10 > MOTOR_DUTY_CAP_X10
                            ? MOTOR_DUTY_CAP_X10 : duty_x10;
    uint16_t counts = (uint16_t)(((uint32_t)requested_duty_x10 *
                                  MOTOR_PWM_COUNTS + 500u) / 1000u);
    duty_high = (uint8_t)(counts >> 2);
    duty_low = (uint8_t)((counts & 3u) << 4);
    prepared_duty_x10 = (uint16_t)(((uint32_t)counts * 1000u + 400u) /
                                  MOTOR_PWM_COUNTS);
}

void Motor_Commit(void) {
    if (!requested_duty_x10) {
        Motor_Stop();
        return;
    }
    CCPR1L = duty_high;
    CCP1CON = (uint8_t)(0x0cu | duty_low); // Single-output PWM on RC2.
    applied_duty_x10 = prepared_duty_x10;
}

void Motor_Stop(void) {
    CCP1CON = 0u;
    LATCbits.LATC2 = 0u;
    requested_duty_x10 = 0u;
    applied_duty_x10 = 0u;
}

uint16_t Motor_RequestedDuty(void) { return requested_duty_x10; }

uint16_t Motor_AppliedDuty(void) {
    return (CCP1CON & 0x0fu) == 0x0cu ? applied_duty_x10 : 0u;
}
