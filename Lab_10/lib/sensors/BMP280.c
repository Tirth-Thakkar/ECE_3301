#include "BMP280.h"
#include "I2C.h"
#include "System.h"
#include <xc.h>

static struct {
    uint16_t t1, p1;
    int16_t t2, t3, p2, p3, p4, p5, p6, p7, p8, p9;
} calibration;
static int initialized;
static BMP280Diagnostic diagnostic = {0xffu, "STARTING"};

static uint16_t read_u16(const uint8_t *bytes) {
    return (uint16_t)((uint16_t)bytes[0] |
                      ((uint16_t)bytes[1] << BMP280_BYTE_BITS));
}

static int32_t read_u20(const uint8_t *bytes) {
    uint32_t msb = (uint32_t)bytes[0] << BMP280_RAW_MSB_SHIFT;
    uint32_t lsb = (uint32_t)bytes[1] << BMP280_RAW_LSB_SHIFT;
    uint32_t xlsb = bytes[2] >> BMP280_RAW_XLSB_SHIFT;
    return (int32_t)(msb | lsb | xlsb);
}

int BMP280_Init(void) {
    uint8_t id, status, bytes[BMP280_CALIBRATION_BYTES];
    initialized = 0;
    diagnostic.id = 0xffu;
    diagnostic.error = "ID_READ";
    if (!I2C_ReadRegisters(BMP280_ADDRESS, BMP280_ID_REG, &id, 1u)) {
        return 0;
    }
    diagnostic.id = id;
    diagnostic.error = "CHIP_ID";
    if (id != BMP280_CHIP_ID && id != BME280_CHIP_ID) {
        return 0;
    }
    diagnostic.error = "RESET_WRITE";
    if (!I2C_WriteRegister(BMP280_ADDRESS, BMP280_RESET_REG, BMP280_RESET_COMMAND)) {
        return 0;
    }
    __delay_ms(BMP280_RESET_DELAY_MS);

    uint16_t nvm_started = System_TimeUs();
    while (1) {
        diagnostic.error = "STATUS_READ";
        if (!I2C_ReadRegisters(BMP280_ADDRESS, BMP280_STATUS_REG, &status,
                               1u)) {
            return 0;
        }
        if (!(status & BMP280_NVM_BUSY_MASK)) {
            break;
        }
        if ((uint16_t)(System_TimeUs() - nvm_started) >= 2000u) {
            diagnostic.error = "NVM_BUSY";
            return 0;
        }
        __delay_us(BMP280_NVM_POLL_US);
    }
    diagnostic.error = "CAL_READ";
    if (!I2C_ReadRegisters(BMP280_ADDRESS, BMP280_CALIBRATION_REG, bytes,
                           sizeof bytes)) {
        return 0;
    }

    calibration.t1 = read_u16(bytes + BMP280_CAL_T1_OFFSET);
    calibration.t2 = (int16_t)read_u16(bytes + BMP280_CAL_T2_OFFSET);
    calibration.t3 = (int16_t)read_u16(bytes + BMP280_CAL_T3_OFFSET);
    calibration.p1 = read_u16(bytes + BMP280_CAL_P1_OFFSET);
    calibration.p2 = (int16_t)read_u16(bytes + BMP280_CAL_P2_OFFSET);
    calibration.p3 = (int16_t)read_u16(bytes + BMP280_CAL_P3_OFFSET);
    calibration.p4 = (int16_t)read_u16(bytes + BMP280_CAL_P4_OFFSET);
    calibration.p5 = (int16_t)read_u16(bytes + BMP280_CAL_P5_OFFSET);
    calibration.p6 = (int16_t)read_u16(bytes + BMP280_CAL_P6_OFFSET);
    calibration.p7 = (int16_t)read_u16(bytes + BMP280_CAL_P7_OFFSET);
    calibration.p8 = (int16_t)read_u16(bytes + BMP280_CAL_P8_OFFSET);
    calibration.p9 = (int16_t)read_u16(bytes + BMP280_CAL_P9_OFFSET);

    if (!calibration.t1 || calibration.t1 == BMP280_INVALID_COEFFICIENT ||
        !calibration.p1 || calibration.p1 == BMP280_INVALID_COEFFICIENT) {
        diagnostic.error = "CAL_DATA";
        return 0;
    }

    // Set config while asleep, then enable T x2 / P x16 in normal mode.
    diagnostic.error = "CONFIG_WRITE";
    initialized = I2C_WriteRegister(BMP280_ADDRESS, BMP280_CONFIG_REG,
                                    BMP280_CONFIG_VALUE) &&
                  I2C_WriteRegister(BMP280_ADDRESS, BMP280_CTRL_MEAS_REG,
                                    BMP280_CTRL_MEAS_VALUE);
    if (initialized) {
        diagnostic.error = "OK";
    }
    return initialized;
}

// Bosch DS001 section 8.2: 32-bit integer compensation at the 4 MIPS lab clock.
static int32_t compensate_temperature(int32_t raw, int32_t *fine) {
    int32_t delta = (raw >> 4) - (int32_t)calibration.t1;
    int32_t linear = (((raw >> 3) - (int32_t)calibration.t1 * 2L) *
                      (int32_t)calibration.t2) >>
                     11;
    int32_t quadratic =
        (((delta * delta) >> 12) * (int32_t)calibration.t3) >> 14;
    *fine = linear + quadratic;
    return (*fine * 5L + 128L) >> 8; // Hundredths of a degree C.
}

static uint32_t compensate_pressure(int32_t raw, int32_t fine) {
    int32_t a = (fine >> 1) - 64000L;
    int32_t square = (a >> 2) * (a >> 2);
    int32_t offset = (square >> 11) * (int32_t)calibration.p6;
    offset += a * (int32_t)calibration.p5 * 2L;
    offset = (offset >> 2) + (int32_t)calibration.p4 * 65536L;
    int32_t scale = (((int32_t)calibration.p3 * (square >> 13)) >> 3) +
                    (((int32_t)calibration.p2 * a) >> 1);
    scale = ((32768L + (scale >> 18)) * (int32_t)calibration.p1) >> 15;
    if (!scale) {
        return 0u;
    }
    uint32_t pressure =
        ((uint32_t)(1048576L - raw) - (uint32_t)(offset >> 12)) * 3125UL;
    pressure = pressure < 0x80000000UL ? (pressure * 2UL) / (uint32_t)scale
                                       : (pressure / (uint32_t)scale) * 2UL;
    int32_t curve = ((int32_t)calibration.p9 *
                     (int32_t)(((pressure >> 3) * (pressure >> 3)) >> 13)) >>
                    12;
    int32_t linear = ((int32_t)(pressure >> 2) * (int32_t)calibration.p8) >> 13;
    return (uint32_t)((int32_t)pressure +
                      ((curve + linear + (int32_t)calibration.p7) >> 4));
}

int BMP280_ReadSample(BMP280Sample *sample) {
    uint8_t bytes[BMP280_SAMPLE_BYTES];
    if (!initialized || !sample) {
        return 0;
    }
    diagnostic.error = "SAMPLE_READ";
    if (!I2C_ReadRegisters(BMP280_ADDRESS, BMP280_DATA_REG, bytes,
                           sizeof bytes)) {
        return 0;
    }
    int32_t raw_pressure = read_u20(bytes);
    int32_t raw_temperature = read_u20(bytes + BMP280_TEMPERATURE_OFFSET);
    if (raw_pressure == 0x80000L || raw_temperature == 0x80000L) {
        diagnostic.error = "RAW_DATA";
        return 0;
    }
    int32_t t_fine;
    BMP280Sample result;
    result.temperature_c =
        (float)compensate_temperature(raw_temperature, &t_fine) / 100.0f;
    if (result.temperature_c < BMP280_TEMPERATURE_MIN_C ||
        result.temperature_c > BMP280_TEMPERATURE_MAX_C) {
        diagnostic.error = "TEMP_RANGE";
        return 0;
    }
    result.pressure_pa = (float)compensate_pressure(raw_pressure, t_fine);
    if (!(result.pressure_pa >= BMP280_PRESSURE_MIN_PA &&
          result.pressure_pa <= BMP280_PRESSURE_MAX_PA &&
          result.temperature_c >= BMP280_TEMPERATURE_MIN_C &&
          result.temperature_c <= BMP280_TEMPERATURE_MAX_C)) {
        diagnostic.error = "RANGE";
        return 0;
    }
    *sample = result;
    diagnostic.error = "OK";
    return 1;
}

const BMP280Diagnostic *BMP280_Diagnostic(void) { return &diagnostic; }
