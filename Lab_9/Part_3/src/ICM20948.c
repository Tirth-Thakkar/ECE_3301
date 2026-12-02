#include "../include/ICM20948.h"
#include "../include/IMUSPI.h"

/* Based on the ICM-20948 banked-register interface; unlike the
 * original repository's I2C driver, this talks to MSSP1 in SPI mode. */
static uint8_t select_bank(uint8_t bank) {
    return IMUSPI_Write(ICM20948_REG_BANK_SEL, bank);
}
static uint8_t reg_write(uint8_t bank, uint8_t reg, uint8_t value) {
    return select_bank(bank) && IMUSPI_Write(reg, value);
}
uint8_t ICM20948_SPI_Reset(void) {
    uint8_t id = 0u;
    return select_bank(ICM20948_BANK_0) &&
           IMUSPI_Read(ICM20948_WHO_AM_I, &id) &&
           id == ICM20948_ID &&
           reg_write(ICM20948_BANK_0, ICM20948_PWR_MGMT_1, 0x80u);
}
uint8_t ICM20948_SPI_Configure(void) {
    uint8_t pwr = 0u;
    /* Wake with auto-clock, enable accelerometer only. */
    if (!reg_write(ICM20948_BANK_0, ICM20948_USER_CTRL, 0x10u) ||
        !reg_write(ICM20948_BANK_0, ICM20948_PWR_MGMT_1, 0x01u) ||
        !reg_write(ICM20948_BANK_0, ICM20948_PWR_MGMT_2, 0x07u) ||
        !reg_write(ICM20948_BANK_2, ICM20948_ACCEL_SMPLRT_DIV_1, 0x00u) ||
        !reg_write(ICM20948_BANK_2, ICM20948_ACCEL_SMPLRT_DIV_2, 0x0au) ||
        !reg_write(ICM20948_BANK_2, ICM20948_ACCEL_CONFIG, 0x19u) ||
        !select_bank(ICM20948_BANK_0) ||
        !IMUSPI_Read(ICM20948_PWR_MGMT_1, &pwr)) return 0u;
    return (uint8_t)((pwr & 0x41u) == 0x01u);
}
static int16_t mg(uint8_t msb, uint8_t lsb) {
    uint16_t u = (uint16_t)(((uint16_t)msb << 8) | lsb);
    int32_t signed_counts = (u & 0x8000u) ? (int32_t)u - 65536L : (int32_t)u;
    return (int16_t)((signed_counts * 1000L) / 16384L);
}
uint8_t ICM20948_SPI_ReadAccel(int16_t *x, int16_t *y, int16_t *z) {
    uint8_t bytes[6];
    if (!select_bank(ICM20948_BANK_0) ||
        !IMUSPI_ReadMany(ICM20948_ACCEL_XOUT_H, bytes, 6u)) return 0u;
    *x = mg(bytes[0], bytes[1]);
    *y = mg(bytes[2], bytes[3]);
    *z = mg(bytes[4], bytes[5]);
    return 1u;
}
