#ifndef ADC_H
#define ADC_H

#include <stdint.h>

#define ADC_MAX_COUNT 1023u
#define ADC_CLOCK_NORMAL 0x02u
#define ADC_ACQT_4 0x10u

typedef struct {
    uint16_t throttle_raw;
    uint16_t battery_raw;
    uint8_t throttle;
    uint8_t battery;
    uint8_t valid;
} ADCData;

void ADC_Init(void);
uint8_t ADC_Sample(ADCData *data);

#endif
