#include "Configuration.h"
#include "StateController.h"
#include "System.h"
#include "UART.h"
#include "Servo.h"
#include "Encoder.h"
#include <xc.h>

void main(void) {
    System_Init();
    fsm_init();
    System_StartTimer();
    Servo_Start();
    System_EnableWatchdog();

    while (1) {
        fsm_run(System_ReadTicks());
    }
}

void __interrupt(high_priority) high_isr(void) {
    System_EStopInterrupt();
    if (System_EStopLatched()) {
        Servo_SetPulse(SERVO_NEUTRAL_US);
    }
    Servo_Interrupt();
    Encoder_Interrupt();
}

void __interrupt(low_priority) low_isr(void) {
    System_TimerInterrupt();
    UART_Interrupt();
}
