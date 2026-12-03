#include "System.h"
#include "Indicators.h"
#include <xc.h>

static volatile uint32_t ticks;
static volatile uint32_t tick_copy[2];
static volatile uint8_t tick_slot;
static volatile uint8_t estop_latched;
static uint8_t reset_flags, stack_flags;

void System_Init(void) {
    reset_flags = RCON;
    stack_flags = STKPTR;
    INTCONbits.GIEH = 0u;
    INTCONbits.GIEL = 0u;
    RCONbits.IPEN = 1u;
    OSCCONbits.IRCF = 7u;
    OSCCONbits.SCS = 2u;
    OSCTUNEbits.PLLEN = 0u;
    WDTCONbits.SWDTEN = 0u; // Blocking startup completes before enabling WDT
    RCON |= 0x13u; // Acknowledge POR/BOR/RESET-instruction flags for the next reset

    // Preload safe levels before enabling outputs. PORTD belongs to I2C/LCD.
    CCP1CON = 0u;
    LATCbits.LATC2 = 0u;
    LATCbits.LATC0 = 0u;
    LATBbits.LATB5 = 1u;
    LATEbits.LATE0 = !BUZZER_ACTIVE_HIGH;
    LATEbits.LATE1 = 0u;
    LATEbits.LATE2 = 0u;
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
    WPUB |= 0x0fu; // Bias buttons before the first E-STOP sample.
    INTCON2bits.RBPU = 0u;
    TRISBbits.TRISB5 = 0u;
    TRISCbits.TRISC0 = 0u;
    TRISCbits.TRISC1 = 1u;
    TRISCbits.TRISC2 = 0u;
    TRISEbits.TRISE0 = 0u;
    TRISEbits.TRISE1 = 0u;
    TRISEbits.TRISE2 = 0u;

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

    // Motor/Servo/Encoder take ownership after the safe system initialization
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
    __delay_us(10);
    estop_latched = !PORTBbits.RB1;
    ticks = 0u;
    tick_copy[0] = tick_copy[1] = 0u;
    tick_slot = 0u;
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
    uint8_t next = (uint8_t)(tick_slot ^ 1u);
    tick_copy[next] = ticks;
    tick_slot = next;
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
    now = tick_copy[tick_slot];
    INTCONbits.GIEL = enabled;
    return now;
}

uint16_t System_TimeUs(void) {
    uint8_t low = TMR1L; // Reading low latches high when T1RD16 is set.
    return (uint16_t)(((uint16_t)TMR1H << 8) | low);
}

const char *System_ResetCause(void) {
    if (!(reset_flags & 0x02u)) {
        return "POR";
    }
    if (!(reset_flags & 0x01u)) {
        return "BOR";
    }
    if (!(reset_flags & 0x10u)) {
        return "RESET";
    }
    if (!(reset_flags & 0x08u)) {
        return "WDT";
    }
    if (stack_flags & 0xc0u) {
        return "STACK";
    }
    return "MCLR";
}

void System_EnableWatchdog(void) {
    CLRWDT();
    WDTCONbits.SWDTEN = 1u;
}

void System_ClearWatchdog(void) { CLRWDT(); }
