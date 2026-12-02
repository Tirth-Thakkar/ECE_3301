#ifndef MOTOR_H
#define MOTOR_H

#include <stdint.h>

#define MOTOR_DUTY_CAP_X10 1000u
#define MOTOR_PWM_COUNTS 800u

void Motor_Init(void);
void Motor_SetDuty(uint16_t duty_x10);
void Motor_Commit(void);
void Motor_Stop(void);

// Commanded duty for debugging
uint16_t Motor_RequestedDuty(void);
uint16_t Motor_AppliedDuty(void);

#endif
