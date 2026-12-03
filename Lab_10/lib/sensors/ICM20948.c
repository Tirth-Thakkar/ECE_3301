#include "ICM20948.h"
#include "SPI.h"
#include <xc.h>

#define DEVICE_RESET 0x80u
#define SLEEP_MODE 0x40u
#define CLOCK_AUTO 0x01u
#define ACCEL_ONLY 0x07u
#define ACCEL_2G_50HZ_DLPF 0x19u
#define ACCEL_RATE_DIVISOR 10u // 1125 / (1 + 10) = about 102 Hz.
#define ACCEL_COUNTS_PER_G 16384L
#define SPI_ONLY 0x10u

static uint8_t detected;
static uint8_t configured;
static ICM20948Diagnostic diagnostic = {0xffu, 0u, ICM20948_ID, 0xffu, "STARTING"};

static uint8_t read_registers(uint8_t reg, uint8_t *bytes, uint8_t count) {
    uint8_t unused;
    uint8_t ok;
    LATBbits.LATB5 = 0u;
    __delay_us(1);
    ok = SPI_Transfer((uint8_t)(reg | 0x80u), &unused);
    for (uint8_t i = 0u; ok && i < count; ++i) {
        ok = SPI_Transfer(0u, &bytes[i]);
    }
    __delay_us(1);
    LATBbits.LATB5 = 1u;
    if (!ok) {
        diagnostic.reg = reg;
        diagnostic.actual = 0xffu;
        diagnostic.error = "SPI_TIMEOUT";
    }
    return ok;
}

static uint8_t write_register(uint8_t reg, uint8_t value) {
    uint8_t unused;
    uint8_t ok;
    LATBbits.LATB5 = 0u;
    __delay_us(1);
    ok = SPI_Transfer((uint8_t)(reg & 0x7fu), &unused) &&
         SPI_Transfer(value, &unused);
    __delay_us(1);
    LATBbits.LATB5 = 1u;
    if (!ok) {
        diagnostic.reg = reg;
        diagnostic.expected = value;
        diagnostic.actual = 0xffu;
        diagnostic.error = "SPI_TIMEOUT";
    }
    return ok;
}

static uint8_t select_bank(uint8_t bank) {
    return write_register(ICM20948_REG_BANK_SEL, bank);
}

static uint8_t identify(void) {
    uint8_t id;

    if (!select_bank(ICM20948_BANK_0) || !read_registers(ICM20948_WHO_AM_I, &id, 1u)) {
        return 0u;
    }
    diagnostic.id = id;
    if (id != ICM20948_ID) {
        diagnostic.reg = ICM20948_WHO_AM_I;
        diagnostic.expected = ICM20948_ID;
        diagnostic.actual = id;
        diagnostic.error = "WHO_AM_I";
        return 0u;
    }
    return 1u;
}

uint8_t ICM20948_Reset(void) {
    detected = 0u;
    configured = 0u;
    diagnostic.error = "RESETTING";
    if (!select_bank(ICM20948_BANK_0) ||
        !write_register(ICM20948_USER_CTRL, SPI_ONLY) || !identify()) {
        return 0u;
    }
    if (!write_register(ICM20948_PWR_MGMT_1, DEVICE_RESET)) {
        return 0u;
    }
    detected = 1u;
    return 1u;
}

static uint8_t write_checked(uint8_t reg, uint8_t value) {
    uint8_t readback;

    diagnostic.reg = reg;
    diagnostic.expected = value;
    if (!write_register(reg, value) || !read_registers(reg, &readback, 1u)) {
        return 0u;
    }
    diagnostic.actual = readback;
    if (readback != value) {
        diagnostic.error = "READBACK";
        return 0u;
    }
    return 1u;
}

uint8_t ICM20948_Wake(void) {
    uint8_t power;

    configured = 0u;
    if (!detected) {
        diagnostic.error = "NOT_READY";
        return 0u;
    }
    if (!identify() ||
        !read_registers(ICM20948_PWR_MGMT_1, &power, 1u)) {
        return 0u;
    }
    if (power & DEVICE_RESET) {
        diagnostic.reg = ICM20948_PWR_MGMT_1;
        diagnostic.expected = (uint8_t)(power & (uint8_t)~DEVICE_RESET);
        diagnostic.actual = power;
        diagnostic.error = "RESET_BUSY";
        return 0u;
    }

    if (!write_checked(ICM20948_PWR_MGMT_1, CLOCK_AUTO)) {
        return 0u;
    }
    diagnostic.error = "WAKING";
    return 1u;
}

uint8_t ICM20948_Configure(void) {
    uint8_t power;

    configured = 0u;
    if (!detected) {
        diagnostic.error = "NOT_READY";
        return 0u;
    }
    if (!identify() || !read_registers(ICM20948_PWR_MGMT_1, &power, 1u)) {
        return 0u;
    }
    if (power & (DEVICE_RESET | SLEEP_MODE)) {
        diagnostic.reg = ICM20948_PWR_MGMT_1;
        diagnostic.expected = CLOCK_AUTO;
        diagnostic.actual = power;
        diagnostic.error = "NOT_AWAKE";
        return 0u;
    }
    // Configure the interface after waking and allowing the clock to settle.
    if (!write_checked(ICM20948_USER_CTRL, SPI_ONLY) ||
        !write_checked(ICM20948_PWR_MGMT_2, ACCEL_ONLY)) {
        return 0u;
    }

    // Wait >=22 us after disabling the gyro over SPI
    __delay_us(25);
    if (!select_bank(ICM20948_BANK_2) ||
        !write_checked(ICM20948_ACCEL_SMPLRT_DIV_1, 0u) ||
        !write_checked(ICM20948_ACCEL_SMPLRT_DIV_2, ACCEL_RATE_DIVISOR) ||
        !write_checked(ICM20948_ACCEL_CONFIG, ACCEL_2G_50HZ_DLPF) ||
        !select_bank(ICM20948_BANK_0)) {
        return 0u;
    }
    configured = 1u;
    diagnostic.error = "STARTING";
    return 1u;
}

static int16_t decode_milligravity(uint8_t high, uint8_t low) {
    uint16_t raw = (uint16_t)(((uint16_t)high << 8) | low);
    int32_t counts = raw;
    int32_t milligravity;

    if (raw & 0x8000u) {
        counts -= 65536L;
    }
    milligravity = counts * 1000L;
    if (milligravity >= 0L) {
        milligravity += ACCEL_COUNTS_PER_G / 2L;
    } else {
        milligravity -= ACCEL_COUNTS_PER_G / 2L;
    }
    return (int16_t)(milligravity / ACCEL_COUNTS_PER_G);
}

uint8_t ICM20948_ReadAccel(int16_t *ax, int16_t *ay, int16_t *az) {
    uint8_t bytes[6];

    // SPI has no ACK: validate identity --> unplugged IMU is a failed sample
    if (!configured || !ax || !ay || !az) {
        diagnostic.error = "NOT_READY";
        return 0u;
    }
    if (!identify() ||
        !read_registers(ICM20948_ACCEL_XOUT_H, bytes, sizeof bytes)) {
        return 0u;
    }
    *ax = decode_milligravity(bytes[0], bytes[1]);
    *ay = decode_milligravity(bytes[2], bytes[3]);
    *az = decode_milligravity(bytes[4], bytes[5]);
    diagnostic.error = "OK";
    return 1u;
}

const ICM20948Diagnostic *ICM20948_Diagnostic(void) { return &diagnostic; }
