#include "ADC.h"
#include "System.h"
#include <xc.h>

#define ADC_TIMEOUT_US 100u

void ADC_Init(void) {
    PIE1bits.ADIE = 0u;
    ADCON0 = 0u;
    ANSELA |= 0x03u;
    TRISA |= 0x03u;
    ADCON1 = 0u; // PVCFG = 00 (VDD), NVCFG = 00 (VSS).
    ADCON2 = (uint8_t)(0x80u | ADC_ACQT_4 | ADC_CLOCK_NORMAL);
    PIR1bits.ADIF = 0u;
    ADCON0bits.ADON = 1u;
}

static uint8_t read_channel(uint8_t channel, uint16_t *result) {
    uint16_t started = System_TimeUs();
    ADCON0bits.CHS = channel;
    // ACQT=4 TAD supplies acquisition time after each channel change.
    ADCON0bits.GO_nDONE = 1u;
    while (ADCON0bits.GO_nDONE) {
        if ((uint16_t)(System_TimeUs() - started) >= ADC_TIMEOUT_US) {
            ADCON0bits.GO_nDONE = 0u;
            return 0u;
        }
    }
    *result = (uint16_t)(((uint16_t)ADRESH << 8) | ADRESL);
    PIR1bits.ADIF = 0u;
    return 1u;
}

static uint8_t percent(uint16_t raw) {
    // Scale each unfiltered sample independently using 32-bit arithmetic.
    return (uint8_t)(((uint32_t)raw * 100u) / ADC_MAX_COUNT);
}

uint8_t ADC_Sample(ADCData *data) {
    uint16_t throttle, battery;
    if (!data) {
        return 0u;
    }
    data->valid = 0u;
    if (!read_channel(0u, &throttle) || !read_channel(1u, &battery)) {
        return 0u;
    }
    data->throttle_raw = throttle;
    data->battery_raw = battery;
    data->throttle = percent(throttle);
    data->battery = percent(battery);
    data->valid = 1u;
    return 1u;
}
