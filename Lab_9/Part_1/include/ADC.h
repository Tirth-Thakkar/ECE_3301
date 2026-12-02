#ifndef ADC_H
#define ADC_H

#include <stdint.h>

uint16_t ADC_BatteryCentivolts(uint16_t counts);
void ADC_Init(void);
uint16_t ADC_Read(void);

#endif
