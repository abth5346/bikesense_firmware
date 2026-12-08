#ifndef BMI323_H
#define BMI323_H

#include <stdint.h>
#include <stdbool.h>

#define BMI323_BATCH_SAMPLES 25U

#define BMI323_REG_CHIP_ID    0x00
#define BMI323_REG_ACC_X      0x03
#define BMI323_REG_ACC_Y      0x04
#define BMI323_REG_ACC_Z      0x05
#define BMI323_REG_ACC_CONF   0x20

#define BMI323_CHIP_ID        0x43
#define BMI323_LSB_PER_G      16384

bool bmi323_init(void);
bool bmi323_read_reg(uint8_t reg, uint8_t *data);
bool bmi323_read_chip_id(uint8_t *chip_id);

bool bmi323_write_reg16(uint8_t reg, uint16_t value);
bool bmi323_read_reg16(uint8_t reg, uint16_t *value);

bool bmi323_accel_init(void);

bool bmi323_read_accel(int16_t *x,
                     int16_t *y,
                     int16_t *z);

bool bmi323_read_accel_batch(
    int16_t samples[BMI323_BATCH_SAMPLES][3],
    uint8_t *sample_count
);

#endif
