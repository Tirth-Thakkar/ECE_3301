#include "../include/ADC.h"
#include <xc.h>

void ADC_Init(void) {
    PIE1bits.ADIE = 0u;
    ADCON0 = 0u;
    ANSELAbits.ANSA0 = 1u;
    TRISAbits.TRISA0 = 1u;
    ADCON1 = 0u;    // VDD and VSS references.
    ADCON2 = 0x92u; // Right aligned, 4 TAD acquisition, FOSC/32.
    PIR1bits.ADIF = 0u;
    ADCON0bits.ADON = 1u;
}

uint16_t ADC_Read(void) {
    uint16_t value;

    ADCON0bits.GO_nDONE = 1u;
    while (ADCON0bits.GO_nDONE) {
    }
    value = (uint16_t)(((uint16_t)ADRESH << 8) | ADRESL);
    __delay_us(4); // 2 TAD recovery between conversions
    PIR1bits.ADIF = 0u;

    // Retain full result; ADFM=0 experiment shows error
    return value;
}

/* Build once with -DLAB9_FLOAT_SCALE=1 and once with 0; compare
 * XC8 program flash bytes in the map output. Keep integer build. */
#ifndef LAB9_FLOAT_SCALE
#define LAB9_FLOAT_SCALE 0
#endif
uint16_t ADC_BatteryCentivolts(uint16_t counts) {
#if LAB9_FLOAT_SCALE
    float cv = ((float)counts * 1260.0f) / 1023.0f;
    return (uint16_t)(cv + 0.5f);
#else
    return (uint16_t)((((uint32_t)counts * 1260UL) + 511UL) / 1023UL);
#endif
}
