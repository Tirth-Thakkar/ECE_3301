#ifndef INDICATORS_H
#define INDICATORS_H

#include <stdint.h>

void Indicators_Init(void);
void Indicators_Show(uint8_t armed, uint8_t fault, uint8_t low_battery,
                     uint8_t rpm_mode, uint8_t host_ok);
void Indicators_Heartbeat(uint32_t now_ms);

// 0 for an active-low buzzer 
#define BUZZER_ACTIVE_HIGH 1u
void Indicators_Chirp(uint8_t pulses, uint32_t now_ms);
void Indicators_Update(uint32_t now_ms);

#endif
