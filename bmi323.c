#include "bmi323.h"
#include "sl_i2cspm.h"
#include "sl_i2cspm_instances.h"
#include "sl_sleeptimer.h"

#define BMI323_I2C_ADDR  0x68

static bool bmi323_read_bytes(uint8_t reg,
                              uint8_t *data,
                              uint16_t length)
{
    I2C_TransferSeq_TypeDef seq = {0};

    seq.addr = BMI323_I2C_ADDR << 1;
    seq.flags = I2C_FLAG_WRITE_READ;

    seq.buf[0].data = &reg;
    seq.buf[0].len = 1;

    seq.buf[1].data = data;
    seq.buf[1].len = length;

    return (I2CSPM_Transfer(sl_i2cspm_sensor, &seq)
            == i2cTransferDone);
}

// Read register 
bool bmi323_read_reg16(uint8_t reg, uint16_t *value)
{
    uint8_t rx[4] = {0};

    if (!bmi323_read_bytes(reg, rx, sizeof(rx))) {
        return false;
    }

    // Skip the first two dummy bytes
    *value = (uint16_t)rx[2]
           | ((uint16_t)rx[3] << 8);

    return true;
}

// Read lower byte of register
bool bmi323_read_reg(uint8_t reg, uint8_t *data)
{
    uint16_t value;

    if (!bmi323_read_reg16(reg, &value)) {
        return false;
    }

    *data = (uint8_t)value;

    return true;
}

bool bmi323_write_reg16(uint8_t reg, uint16_t value)
{
    I2C_TransferSeq_TypeDef seq = {0};

    uint8_t tx[3] = {
        reg,
        (uint8_t)(value & 0xFF),
        (uint8_t)(value >> 8)
    };

    seq.addr = BMI323_I2C_ADDR << 1;
    seq.flags = I2C_FLAG_WRITE;

    seq.buf[0].data = tx;
    seq.buf[0].len = sizeof(tx);

    return (I2CSPM_Transfer(sl_i2cspm_sensor, &seq)
            == i2cTransferDone);
}

// Read BMI323 chip ID
bool bmi323_read_chip_id(uint8_t *chip_id)
{
    return bmi323_read_reg(BMI323_REG_CHIP_ID,
                           chip_id);
}

bool bmi323_init(void)
{
    uint8_t chip_id = 0;

    if (!bmi323_read_chip_id(&chip_id)) {
        return false;
    }

    return (chip_id == BMI323_CHIP_ID);
}

// Configure accelerometer 
bool bmi323_accel_init(void)
{
    uint16_t config = 0x4008;
    uint16_t readback = 0;

    /*
     * 0x4000 = Normal mode
     * 0x0000 = +/-2g range
     * 0x0000 = No averaging
     * 0x0008 = 100 Hz ODR
     */

    if (!bmi323_write_reg16(BMI323_REG_ACC_CONF,
                            config)) {
        return false;
    }

    // Allow accelerometer to start
    sl_sleeptimer_delay_millisecond(100);

    if (!bmi323_read_reg16(BMI323_REG_ACC_CONF,
                           &readback)) {
        return false;
    }

    return (readback == config);
}

// Read all three acceleration axes 
bool bmi323_read_accel(int16_t *x,
                     int16_t *y,
                     int16_t *z)
{
    // Two dummy bytes + six acceleration data bytes
    uint8_t rx[8] = {0};

    if (!bmi323_read_bytes(BMI323_REG_ACC_X,
                           rx, sizeof(rx))) {
        return false;
    }

    *x = (int16_t)((uint16_t)rx[2]
        | ((uint16_t)rx[3] << 8));

    *y = (int16_t)((uint16_t)rx[4]
        | ((uint16_t)rx[5] << 8));

    *z = (int16_t)((uint16_t)rx[6]
        | ((uint16_t)rx[7] << 8));

    return true;
}