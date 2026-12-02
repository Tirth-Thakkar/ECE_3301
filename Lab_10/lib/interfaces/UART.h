#ifndef UART_H
#define UART_H

#include <stdint.h>

void UART_Init(void);
void UART_Interrupt(void);
uint8_t UART_Queue(const char *text, uint8_t length);
uint8_t UART_Read(uint8_t *byte);
uint16_t UART_Drops(void);
uint8_t UART_TxFree(void);
void UART_RecordDrop(void);
void UART_Send(char c);
void UART_String(const char *text);
void UART_Number(uint16_t value);
void UART_Hex8(uint8_t value);
void UART_G(int16_t millig);

#endif
