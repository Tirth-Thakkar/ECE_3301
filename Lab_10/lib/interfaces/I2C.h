#ifndef I2C_H
#define I2C_H

#include <stdint.h>

typedef struct {
    uint8_t valid, pins, con1, con2, stat, flags, tris, analog, pmd;
} I2CDiagnostic;

void I2C_Init(void);
int I2C_ReadRegisters(uint8_t address, uint8_t reg, uint8_t *data,
                      uint8_t count);
int I2C_WriteRegister(uint8_t address, uint8_t reg, uint8_t value);
const char *I2C_LastError(void);
const char *I2C_LastStep(void);
const I2CDiagnostic *I2C_Diagnostic(void);

#endif
