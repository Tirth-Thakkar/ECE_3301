#include "../../lib/include/Configuration.h"
#include "../include/StateController.h"
#include <xc.h>

/* Part 2 must run without interrupts so the 16 conversion burst is
 * not interrupted. Only the LCD update and the following 1ms wait
 * occur outside the back-to-back ADC loop. */
void main(void) {
    uint32_t tick = 0u;
    INTCONbits.GIE = 0u;
    INTCONbits.PEIE = 0u;
    OSCCONbits.IRCF = 7u;
    OSCCONbits.SCS = 2u;
    OSCTUNEbits.PLLEN = 0u;
    fsm_init();
    while (1) {
        fsm_run(tick++);
        __delay_ms(1);
    }
}
