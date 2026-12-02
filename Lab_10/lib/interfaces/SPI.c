#include "SPI.h"
#include "System.h"
#include <xc.h>

#define SPI_TIMEOUT_US 100u

void SPI_Init(void) {
    SSP1CON1bits.SSPEN = 0;
    ANSELC &= 0xc7u;
    TRISCbits.TRISC3 = 0;
    TRISCbits.TRISC4 = 1;
    TRISCbits.TRISC5 = 0;

    ANSELBbits.ANSB5 = 0;
    LATBbits.LATB5 = 1;
    TRISBbits.TRISB5 = 0;

    // ICM-20948 mode 3, Fosc/64 = 250 kHz at the lab's 16 MHz clock.
    SSP1STATbits.SMP = 0;
    SSP1STATbits.CKE = 0;
    SSP1CON1bits.CKP = 1;
    SSP1CON1bits.SSPM = 0b0010;
    SSP1CON1bits.SSPOV = 0;
    SSP1CON1bits.WCOL = 0;
    SSP1CON1bits.SSPEN = 1;
}

uint8_t SPI_Transfer(uint8_t data, uint8_t *received) {
    uint16_t started = System_TimeUs();
    if (!received) {
        return 0u;
    }
    SSP1BUF = data;
    while (SSP1STATbits.BF == 0) {
        if ((uint16_t)(System_TimeUs() - started) >= SPI_TIMEOUT_US) {
            SSP1CON1bits.SSPEN = 0;
            SSP1CON1bits.SSPOV = 0;
            SSP1CON1bits.WCOL = 0;
            SSP1CON1bits.SSPEN = 1;
            return 0u;
        }
    }
    *received = SSP1BUF;
    return 1u;
}
