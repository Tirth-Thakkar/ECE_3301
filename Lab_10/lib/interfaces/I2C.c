#include "I2C.h"
#include "System.h"
#include <xc.h>

#define I2C_TIMEOUT_US 4000u
#define I2C_PIN_MASK 0x03u
#define I2C_BUSY_MASK 0x1fu
#define I2C_READ_WRITE_MASK 0x04u
#define I2C_STANDARD_SPEED 0x80u
#define I2C_MASTER_MODE 0x28u
#define I2C_100KHZ_BAUD 39u
#define I2C_ADDRESS_MAX 0x7fu
#define I2C_READ_BIT 0x01
#define I2C_ADDRESS_SHIFT 1
#define I2C_START 0
#define I2C_REPEATED_START 1
#define I2C_START_SEEN_MASK 0x08u
#define I2C_SEN_MASK 0x01u
#define I2C_RSEN_MASK 0x02u
#define I2C_PEN_MASK 0x04u
#define I2C_ACKEN_MASK 0x10u

static uint16_t transaction_started;
static const char *last_error = "IDLE";
static const char *last_step = "IDLE";
static I2CDiagnostic diagnostic;

static int fail(const char *error) {
    last_error = error;
    if (!diagnostic.valid) {
        diagnostic.pins = PORTD & I2C_PIN_MASK;
        diagnostic.con1 = SSP2CON1;
        diagnostic.con2 = SSP2CON2;
        diagnostic.stat = SSP2STAT;
        diagnostic.flags =
            (PIR3bits.SSP2IF ? 0x80u : 0u) | (PIR3bits.BCL2IF ? 0x40u : 0u);
        diagnostic.tris = TRISD & I2C_PIN_MASK;
        diagnostic.analog = ANSELD & I2C_PIN_MASK;
        diagnostic.pmd = PMD1 & 0x80u;
        diagnostic.valid = 1u;
    }
    return 0;
}

static uint8_t expired(void) {
    return (uint16_t)(System_TimeUs() - transaction_started) >= I2C_TIMEOUT_US;
}

static int wait_idle(void) {
    while ((SSP2CON2 & I2C_BUSY_MASK) || (SSP2STAT & I2C_READ_WRITE_MASK)) {
        if (expired() &&
            ((SSP2CON2 & I2C_BUSY_MASK) || (SSP2STAT & I2C_READ_WRITE_MASK))) {
            return fail("TIMEOUT");
        }
    }
    return 1;
}

static int wait_done(void) {
    while (!PIR3bits.SSP2IF) {
        if (PIR3bits.BCL2IF) {
            return fail("COLLISION");
        }
        if (expired() && !PIR3bits.SSP2IF) {
            return fail("TIMEOUT");
        }
    }
    PIR3bits.SSP2IF = 0u;
    if (PIR3bits.BCL2IF) {
        return fail("COLLISION");
    }
    return 1;
}

static int wait_control(uint8_t mask) {
    while (SSP2CON2 & mask) {
        if (PIR3bits.BCL2IF) {
            return fail("COLLISION");
        }
        if (expired() && (SSP2CON2 & mask)) {
            return fail("TIMEOUT");
        }
    }
    if (PIR3bits.BCL2IF) {
        return fail("COLLISION");
    }
    PIR3bits.SSP2IF = 0u;
    return 1;
}

static int start(int repeated) {
    last_step = repeated ? "RESTART_IDLE" : "START_IDLE";
    if (!wait_idle()) {
        return 0;
    }
    last_step = repeated ? "RESTART" : "START";
    PIR3bits.SSP2IF = 0u;
    if (repeated) {
        SSP2CON2bits.RSEN = 1u;
    } else {
        SSP2CON2bits.SEN = 1u;
    }
    if (!wait_control(repeated ? I2C_RSEN_MASK : I2C_SEN_MASK)) {
        return 0;
    }
    if (!(SSP2STAT & I2C_START_SEEN_MASK)) {
        return fail("START_NOT_SEEN");
    }
    return 1;
}

static int stop(void) {
    last_step = "STOP_IDLE";
    if (!wait_idle()) {
        return 0;
    }
    last_step = "STOP";
    PIR3bits.SSP2IF = 0u;
    SSP2CON2bits.PEN = 1u;
    return wait_control(I2C_PEN_MASK);
}

static int write_byte(uint8_t value, const char *step) {
    last_step = step;
    if (!wait_idle()) {
        return 0;
    }
    SSP2CON1bits.WCOL = 0u;
    PIR3bits.SSP2IF = 0u;
    SSP2BUF = value;
    if (SSP2CON1bits.WCOL) {
        return fail("WRITE_COLLISION");
    }
    if (!wait_done()) {
        return 0;
    }
    if (SSP2CON2bits.ACKSTAT) {
        return fail("NACK");
    }
    return 1;
}

static int read_byte(uint8_t *value, int last) {
    last_step = "READ";
    if (!wait_idle()) {
        return 0;
    }
    PIR3bits.SSP2IF = 0u;
    SSP2CON2bits.RCEN = 1u;
    if (!wait_done()) {
        return 0;
    }
    *value = SSP2BUF;
    if (!wait_idle()) {
        return 0;
    }
    PIR3bits.SSP2IF = 0u;
    last_step = "READ_ACK";
    SSP2CON2bits.ACKDT = (last != 0);
    SSP2CON2bits.ACKEN = 1u;
    return wait_control(I2C_ACKEN_MASK);
}

void I2C_Init(void) {
    SSP2CON1bits.SSPEN = 0u;
    ANSELD &= (uint8_t)~I2C_PIN_MASK;
    TRISD |= I2C_PIN_MASK;
    SSP2STAT = I2C_STANDARD_SPEED;
    SSP2ADD = I2C_100KHZ_BAUD;
    SSP2CON2 = 0u;
    SSP2CON1 = I2C_MASTER_MODE;
    PIR3bits.SSP2IF = 0u;
    PIR3bits.BCL2IF = 0u;
}

static int finish_transaction(int ok) {
    const char *failed_error = last_error;
    const char *failed_step = last_step;
    int stopped = stop();
    if (!ok) {
        last_error = failed_error;
        last_step = failed_step;
    }
    if (!ok || !stopped) {
        I2C_Init();
        return 0;
    }
    last_step = "IDLE";
    return 1;
}

int I2C_ReadRegisters(uint8_t address, uint8_t reg, uint8_t *data,
                      uint8_t count) {
    diagnostic.valid = 0u;
    if (address > I2C_ADDRESS_MAX || !data || !count) {
        last_step = "ARGUMENT";
        return fail("ARGUMENT");
    }
    last_error = "OK";
    transaction_started = System_TimeUs();

    int ok =
        start(I2C_START) &&
        write_byte((uint8_t)(address << I2C_ADDRESS_SHIFT), "ADDR_W") &&
        write_byte(reg, "REGISTER") && start(I2C_REPEATED_START) &&
        write_byte((uint8_t)((address << I2C_ADDRESS_SHIFT) | I2C_READ_BIT), "ADDR_R");
    for (uint8_t i = 0u; ok && i < count; ++i) {
        ok = read_byte(&data[i], i == count - 1u);
    }
    return finish_transaction(ok);
}

int I2C_WriteRegister(uint8_t address, uint8_t reg, uint8_t value) {
    diagnostic.valid = 0u;
    if (address > I2C_ADDRESS_MAX) {
        last_step = "ARGUMENT";
        return fail("ARGUMENT");
    }
    last_error = "OK";
    transaction_started = System_TimeUs();
    int ok = start(I2C_START) &&
             write_byte((uint8_t)(address << I2C_ADDRESS_SHIFT), "ADDR_W") &&
             write_byte(reg, "REGISTER") && write_byte(value, "DATA");
    return finish_transaction(ok);
}

const char *I2C_LastError(void) { return last_error; }
const char *I2C_LastStep(void) { return last_step; }
const I2CDiagnostic *I2C_Diagnostic(void) { return &diagnostic; }
