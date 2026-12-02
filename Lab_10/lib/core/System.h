#ifndef SYSTEM_H
#define SYSTEM_H

#include <stdint.h>

void System_Init(void);
void System_StartTimer(void);
void System_TimerInterrupt(void);
void System_EStopInterrupt(void);
uint8_t System_EStopLatched(void);
uint8_t System_ClearEStop(void);
uint32_t System_ReadTicks(void);
uint16_t System_TimeUs(void);
const char *System_ResetCause(void);
void System_EnableWatchdog(void);
void System_ClearWatchdog(void);

#endif
