#include "System.h"
#include <xc.h>

static volatile uint32_t ticks;
static volatile uint8_t estop_latched;

void System_Init(void) {
    INTCONbits.GIEH = 0u;
    INTCONbits.GIEL = 0u;
    RCONbits.IPEN = 1u;
    OSCCONbits.IRCF = 7u;
    OSCCONbits.SCS = 2u;
    OSCTUNEbits.PLLEN = 0u;
    WDTCONbits.SWDTEN = 0u; // Enable only after the Part C supervisor is ready.

    // Preload safe levels before enabling outputs. PORTD belongs to I2C/LCD.
    CCP1CON = 0u;
    LATCbits.LATC2 = 0u;
    LATCbits.LATC0 = 0u;
    LATBbits.LATB5 = 1u;
    LATEbits.LATE0 = 0u;
    LATEbits.LATE1 = 0u;
    LATAbits.LATA4 = 0u;
    ANSELA = 0x03u;
    ANSELB = 0u;
    ANSELC = 0u;
    ANSELD = 0u;
    ANSELE = 0u;
    TRISAbits.TRISA0 = 1u;
    TRISAbits.TRISA1 = 1u;
    TRISAbits.TRISA4 = 0u;
    TRISB |= 0x1fu; // RB0-RB3 buttons, RB4 encoder B.
    TRISBbits.TRISB5 = 0u;
    TRISCbits.TRISC0 = 0u;
    TRISCbits.TRISC1 = 1u;
    TRISCbits.TRISC2 = 0u;
    TRISEbits.TRISE0 = 0u;
    TRISEbits.TRISE1 = 0u;

    // Timer0: 16 MHz / 4 / 16 = 250 kHz, 250 counts per millisecond.
    T0CON = 0x43u;
    TMR0L = 6u;
    INTCONbits.TMR0IF = 0u;
    INTCONbits.TMR0IE = 1u;
    INTCON2bits.TMR0IP = 0u;

    // Timer1 runs immediately so startup bus transactions can use deadlines.
    T1CON = 0x22u; // Fosc/4, 1:4 prescaler, buffered 16-bit reads.
    TMR1H = 0u;
    TMR1L = 0u;
    PIE1bits.TMR1IE = 0u;
    T1CONbits.TMR1ON = 1u;

    // Timer2 and Timer3 remain available to the empty actuator modules.
    T2CON = 0u;
    T3CON = 0u;
    PIE1bits.TMR2IE = 0u;
    PIE2bits.TMR3IE = 0u;
    PIE2bits.CCP2IE = 0u;
    IPR2bits.TMR3IP = 1u;
    IPR2bits.CCP2IP = 1u;
    CCPTMRS0bits.C1TSEL = 0u;
    CCPTMRS0bits.C2TSEL = 0u;

    INTCON2bits.INTEDG1 = 0u;
    INTCON3bits.INT1IP = 1u;
    INTCON3bits.INT1IF = 0u;
    INTCON3bits.INT1IE = 1u;
    estop_latched = !PORTBbits.RB1;
    ticks = 0u;
}

void System_StartTimer(void) {
    T0CONbits.TMR0ON = 1u;
    INTCONbits.GIEL = 1u;
    INTCONbits.GIEH = 1u;
}

void System_TimerInterrupt(void) {
    if (!INTCONbits.TMR0IE || !INTCONbits.TMR0IF) {
        return;
    }

    TMR0L = 6u; // Verify the real tick, including ISR latency, on the scope.
    INTCONbits.TMR0IF = 0u;
    ++ticks;
}

void System_EStopInterrupt(void) {
    if (INTCON3bits.INT1IE && INTCON3bits.INT1IF) {
        CCP1CON = 0u;
        LATCbits.LATC2 = 0u;
        estop_latched = 1u;
        INTCON3bits.INT1IF = 0u;
    }
}

uint8_t System_EStopLatched(void) { return estop_latched; }

uint8_t System_ClearEStop(void) {
    uint8_t enabled = INTCONbits.GIEH;
    uint8_t cleared = 0u;
    INTCONbits.GIEH = 0u;
    if (PORTBbits.RB1 && !INTCON3bits.INT1IF) {
        estop_latched = 0u;
        cleared = 1u;
    }
    INTCONbits.GIEH = enabled;
    return cleared;
}

uint32_t System_ReadTicks(void) {
    uint8_t enabled = INTCONbits.GIEL;
    uint32_t now;

    INTCONbits.GIEL = 0u;
    now = ticks;
    INTCONbits.GIEL = enabled;
    return now;
}

uint16_t System_TimeUs(void) {
    uint8_t low = TMR1L; // Reading low latches high when T1RD16 is set.
    return (uint16_t)(((uint16_t)TMR1H << 8) | low);
}
