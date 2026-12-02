#include "UART.h"
#include <xc.h>

#define RX_SIZE 32u

// Eight-bit indices wrap over the 256-byte TX buffer.
static volatile char tx_buffer[256];
static volatile uint8_t tx_head, tx_tail;
static volatile uint8_t rx_buffer[RX_SIZE];
static volatile uint8_t rx_head, rx_tail;
static uint16_t dropped_rows;

void UART_Init(void) {
    PIE1bits.TX1IE = 0u;
    PIE1bits.RC1IE = 0u;
    ANSELC &= 0x3fu;
    TRISCbits.TRISC6 = 1;
    TRISCbits.TRISC7 = 1;

    TXSTA1bits.SYNC = 0;
    TXSTA1bits.BRGH = 1;
    TXSTA1bits.TX9 = 0;
    BAUDCON1bits.BRG16 = 1;
    SPBRGH1 = 0;
    SPBRG1 = 34;
    RCSTA1bits.SPEN = 1;
    RCSTA1bits.CREN = 0;
    TXSTA1bits.TXEN = 1;
    tx_head = tx_tail = 0u;
    rx_head = rx_tail = 0u;
    dropped_rows = 0u;
    IPR1bits.TX1IP = 0u;
    IPR1bits.RC1IP = 0u;
    RCSTA1bits.CREN = 1u;
    PIE1bits.RC1IE = 1u;
}

void UART_Interrupt(void) {
    if (PIE1bits.RC1IE) {
        if (RCSTA1bits.OERR) {
            RCSTA1bits.CREN = 0u;
            RCSTA1bits.CREN = 1u;
        }
        // The hardware FIFO is two bytes deep
        for (uint8_t i = 0u; i < 2u && PIR1bits.RC1IF; ++i) {
            uint8_t framing_error = RCSTA1bits.FERR;
            uint8_t byte = RCREG1;
            uint8_t next = (uint8_t)((rx_head + 1u) & (RX_SIZE - 1u));
            if (!framing_error && next != rx_tail) {
                rx_buffer[rx_head] = byte;
                rx_head = next;
            }
        }
    }
    if (PIE1bits.TX1IE && PIR1bits.TX1IF) {
        if (tx_tail == tx_head) {
            PIE1bits.TX1IE = 0u;
        } else {
            TXREG1 = tx_buffer[tx_tail];
            ++tx_tail;
        }
    }
}

uint8_t UART_Queue(const char *text, uint8_t length) {
    uint8_t head = tx_head;
    uint8_t free_bytes = (uint8_t)(tx_tail - head - 1u);
    if (!text || length > free_bytes) {
        ++dropped_rows;
        return 0u;
    }
    for (uint8_t i = 0u; i < length; ++i) {
        tx_buffer[head++] = text[i];
    }
    tx_head = head;
    PIE1bits.TX1IE = 1u;
    return 1u;
}

uint8_t UART_Read(uint8_t *byte) {
    if (!byte || rx_tail == rx_head) {
        return 0u;
    }
    *byte = rx_buffer[rx_tail];
    rx_tail = (uint8_t)((rx_tail + 1u) & (RX_SIZE - 1u));
    return 1u;
}

uint16_t UART_Drops(void) { return dropped_rows; }

uint8_t UART_TxFree(void) { return (uint8_t)(tx_tail - tx_head - 1u); }

void UART_RecordDrop(void) { ++dropped_rows; }

void UART_Send(char c) { (void)UART_Queue(&c, 1u); }

void UART_String(const char *text) {
    uint16_t length = 0u;
    if (!text) {
        return;
    }
    while (length < 256u && text[length]) {
        ++length;
    }
    if (length > 255u) {
        ++dropped_rows;
        return;
    }
    (void)UART_Queue(text, (uint8_t)length);
}

void UART_Number(uint16_t value) {
    char digits[5];
    uint8_t count = 0;

    do {
        digits[count++] = (char)('0' + (value % 10));
        value /= 10;
    } while (value != 0);

    while (count != 0) {
        UART_Send(digits[--count]);
    }
}

void UART_Hex8(uint8_t value) {
    uint8_t digit;
    uint8_t i;

    for (i = 0; i < 2; i++) {
        digit = (value >> 4) & 0x0F;
        UART_Send((char)(digit < 10 ? '0' + digit : 'A' + digit - 10));
        value <<= 4;
    }
}

void UART_G(int16_t millig) {
    uint16_t value;

    if (millig < 0) {
        UART_Send('-');
        value = (uint16_t)(-(int32_t)millig);
    } else {
        value = (uint16_t)millig;
    }

    UART_Number(value / 1000);
    UART_Send('.');
    UART_Send((char)('0' + (value % 1000) / 100));
    UART_Send((char)('0' + (value % 100) / 10));
    UART_Send((char)('0' + value % 10));
}
