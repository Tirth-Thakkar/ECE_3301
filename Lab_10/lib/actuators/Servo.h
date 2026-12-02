#ifndef SERVO_H
#define SERVO_H

#include <stdint.h>

#define SERVO_MIN_US 1000u
#define SERVO_NEUTRAL_US 1500u
#define SERVO_MAX_US 2000u
#define SERVO_FRAME_US 20000u

void Servo_Init(void);
void Servo_Start(void);
void Servo_SetPulse(uint16_t pulse_us);
void Servo_Interrupt(void);
uint16_t Servo_CommandedPulse(void);

#endif
