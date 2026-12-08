#include "bike_debug.h"

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "bmi323.h"
#include "sl_i2cspm.h"
#include "sl_i2cspm_instances.h"
#include "sl_sleeptimer.h"

#define BMI323_I2C_ADDR                 0x68U

// =========================================================
// FIFO registers
// =========================================================

#define BMI323_FIFO_FILL_LEVEL_ADDR     0x15U
#define BMI323_FIFO_DATA_ADDR           0x16U
#define BMI323_FIFO_CONF_ADDR           0x36U
#define BMI323_FIFO_CTRL_ADDR           0x37U

#define BMI323_FIFO_ACC_ENABLE          0x0200U

// =========================================================
// Accelerometer configuration
// =========================================================

// Low-power mode, +/-2g, 50 Hz, one-sample averaging.
#define BMI323_ACC_CONFIG_50HZ_LOW_POWER 0x3007U

// =========================================================
// FIFO configuration
// =========================================================

#define BMI323_WORDS_PER_SAMPLE         3U
#define BMI323_MAX_BATCH_SAMPLES        25U

#define BMI323_MAX_BATCH_WORDS \
    (BMI323_MAX_BATCH_SAMPLES * BMI323_WORDS_PER_SAMPLE)

#define BMI323_MAX_BATCH_BYTES \
    (BMI323_MAX_BATCH_WORDS * 2U + 2U)

// =========================================================
// Generic I2C read
// =========================================================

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

// =========================================================
// Generic 16-bit register read
// =========================================================

bool bmi323_read_reg16(uint8_t reg, uint16_t *value)
{
    uint8_t rx[4] = {0};

    if (!bmi323_read_bytes(reg, rx, sizeof(rx))) {
        return false;
    }

    // Preserve existing two-byte dummy convention.
    *value = (uint16_t)rx[2]
           | ((uint16_t)rx[3] << 8);

    return true;
}

bool bmi323_read_reg(uint8_t reg, uint8_t *data)
{
    uint16_t value;

    if (!bmi323_read_reg16(reg, &value)) {
        return false;
    }

    *data = (uint8_t)value;

    return true;
}

// =========================================================
// Generic 16-bit register write
// =========================================================

bool bmi323_write_reg16(uint8_t reg, uint16_t value)
{
    I2C_TransferSeq_TypeDef seq = {0};

    uint8_t tx[3] = {
        reg,
        (uint8_t)(value & 0xFFU),
        (uint8_t)(value >> 8)
    };

    seq.addr = BMI323_I2C_ADDR << 1;
    seq.flags = I2C_FLAG_WRITE;

    seq.buf[0].data = tx;
    seq.buf[0].len = sizeof(tx);

    return (I2CSPM_Transfer(sl_i2cspm_sensor, &seq)
            == i2cTransferDone);
}

// =========================================================
// Chip ID
// =========================================================

bool bmi323_read_chip_id(uint8_t *chip_id)
{
    return bmi323_read_reg(BMI323_REG_CHIP_ID, chip_id);
}

bool bmi323_init(void)
{
    uint8_t chip_id = 0;

    if (!bmi323_read_chip_id(&chip_id)) {
        return false;
    }

    return (chip_id == BMI323_CHIP_ID);
}

// =========================================================
// Accelerometer + FIFO initialization
// 50 Hz low-power mode
// =========================================================

bool bmi323_accel_init(void)
{
    uint16_t readback = 0;

    // 1. Disable accelerometer before configuration.
    if (!bmi323_write_reg16(BMI323_REG_ACC_CONF, 0x0000U)) {
        return false;
    }

    // 2. Enable accelerometer-only FIFO.
    if (!bmi323_write_reg16(BMI323_FIFO_CONF_ADDR,
                            BMI323_FIFO_ACC_ENABLE)) {
        return false;
    }

    // 3. Flush old FIFO contents.
    if (!bmi323_write_reg16(BMI323_FIFO_CTRL_ADDR, 0x0001U)) {
        return false;
    }

    // 4. Configure 50 Hz low-power accelerometer.
    if (!bmi323_write_reg16(
            BMI323_REG_ACC_CONF,
            BMI323_ACC_CONFIG_50HZ_LOW_POWER)) {
        return false;
    }

    // 5. Allow sensor configuration to settle.
    sl_sleeptimer_delay_millisecond(100);

    // 6. Flush startup samples.
    if (!bmi323_write_reg16(BMI323_FIFO_CTRL_ADDR, 0x0001U)) {
        return false;
    }

    // 7. Verify accelerometer configuration.
    if (!bmi323_read_reg16(BMI323_REG_ACC_CONF, &readback)) {
        return false;
    }

    // 7. Verify accelerometer low power mode.
    if (!bmi323_read_reg16(BMI323_REG_ACC_CONF, &readback)) {
        return false;
    }

    BIKE_LOG("BMI323 ACC_CONF: 0x%04X\r\n", readback);

    if (readback != BMI323_ACC_CONFIG_50HZ_LOW_POWER) {
        BIKE_LOG("BMI323 ACC_CONF mismatch: 0x%04X\r\n",
                      readback);
        return false;
    }

    // 8. Verify FIFO configuration.
    if (!bmi323_read_reg16(BMI323_FIFO_CONF_ADDR, &readback)) {
        return false;
    }

    if (readback != BMI323_FIFO_ACC_ENABLE) {
        BIKE_LOG("BMI323 FIFO_CONF mismatch: 0x%04X\r\n",
                      readback);
        return false;
    }

    BIKE_LOG("BMI323 low-power mode enabled\r\n");
    BIKE_LOG("BMI323 ODR: 50 Hz\r\n");
    BIKE_LOG("BMI323 FIFO batch: up to 25 samples\r\n");

    return true;
}

// =========================================================
// Discard oldest FIFO samples
// =========================================================

static bool bmi323_discard_fifo_samples(uint16_t sample_count)
{
    uint8_t discard_buffer[BMI323_MAX_BATCH_BYTES];

    while (sample_count > 0U) {

        uint16_t chunk_samples = sample_count;

        if (chunk_samples > BMI323_MAX_BATCH_SAMPLES) {
            chunk_samples = BMI323_MAX_BATCH_SAMPLES;
        }

        uint16_t words_to_read =
            chunk_samples * BMI323_WORDS_PER_SAMPLE;

        uint16_t bytes_to_read =
            words_to_read * 2U + 2U;

        if (!bmi323_read_bytes(
                BMI323_FIFO_DATA_ADDR,
                discard_buffer,
                bytes_to_read)) {
            return false;
        }

        sample_count -= chunk_samples;
    }

    return true;
}

// =========================================================
// Read newest accelerometer data using one burst read
//
// PUBLIC FUNCTION SIGNATURE UNCHANGED.
//
// Reads up to 25 newest XYZ samples.
// Discards older samples when FIFO contains >25.
// Returns only the newest valid XYZ sample.
//
// Existing app.c and bike_app.c calls remain unchanged.
// =========================================================

bool bmi323_read_accel(int16_t *x,
                       int16_t *y,
                       int16_t *z)
{
    uint16_t fifo_words = 0;

    // 1. Read FIFO fill level.
    if (!bmi323_read_reg16(BMI323_FIFO_FILL_LEVEL_ADDR,
                           &fifo_words)) {
        return false;
    }

    // FIFO fill level is an 11-bit word count.
    fifo_words &= 0x07FFU;

    // Keep only complete XYZ samples.
    fifo_words -= fifo_words % BMI323_WORDS_PER_SAMPLE;

    uint16_t available_samples =
        fifo_words / BMI323_WORDS_PER_SAMPLE;

    BIKE_LOG("BMI323 FIFO: %u words, %u samples\r\n",
                 fifo_words,
                 available_samples);

    // No complete sample available.
    if (available_samples == 0U) {
        return false;
    }

    // 2. Keep at most the 25 newest samples.
    uint16_t samples_to_read = available_samples;

    if (samples_to_read > BMI323_MAX_BATCH_SAMPLES) {

        uint16_t samples_to_discard =
            samples_to_read - BMI323_MAX_BATCH_SAMPLES;

        if (!bmi323_discard_fifo_samples(samples_to_discard)) {
            return false;
        }

        samples_to_read = BMI323_MAX_BATCH_SAMPLES;
    }

    // 3. Burst-read all remaining samples.
    //
    // Each sample:
    // X = 2 bytes
    // Y = 2 bytes
    // Z = 2 bytes
    //
    // Plus existing 2-byte dummy prefix.

    uint16_t words_to_read =
        samples_to_read * BMI323_WORDS_PER_SAMPLE;

    uint16_t bytes_to_read =
        words_to_read * 2U + 2U;

    uint8_t rx[BMI323_MAX_BATCH_BYTES] = {0};

    if (!bmi323_read_bytes(
            BMI323_FIFO_DATA_ADDR,
            rx,
            bytes_to_read)) {
        return false;
    }

    // 4. Search backward for newest valid XYZ sample.
    // This preserves your existing dummy-frame handling.

    for (int32_t frame = (int32_t)samples_to_read - 1;
         frame >= 0;
         frame--) {

        uint16_t offset = (uint16_t)(2U + frame * 6U);

        int16_t sample_x = (int16_t)(
            (uint16_t)rx[offset]
            | ((uint16_t)rx[offset + 1U] << 8)
        );

        int16_t sample_y = (int16_t)(
            (uint16_t)rx[offset + 2U]
            | ((uint16_t)rx[offset + 3U] << 8)
        );

        int16_t sample_z = (int16_t)(
            (uint16_t)rx[offset + 4U]
            | ((uint16_t)rx[offset + 5U] << 8)
        );

        // Skip documented dummy frame.
        if ((sample_x == (int16_t)0x7F01)
            && (sample_y == (int16_t)0x8000)
            && (sample_z == (int16_t)0x8000)) {
            continue;
        }

        // Skip all-0x8000 invalid frame.
        if ((sample_x == (int16_t)0x8000)
            && (sample_y == (int16_t)0x8000)
            && (sample_z == (int16_t)0x8000)) {
            continue;
        }

        // Return only the newest valid sample.
        *x = sample_x;
        *y = sample_y;
        *z = sample_z;

        BIKE_LOG(
            "BMI323 burst: %u samples | newest X:%d Y:%d Z:%d\r\n",
            samples_to_read,
            (int)sample_x,
            (int)sample_y,
            (int)sample_z
        );

        return true;
    }

    return false;
}

bool bmi323_read_accel_batch(
    int16_t samples[BMI323_BATCH_SAMPLES][3],
    uint8_t *sample_count)
{
    uint16_t fifo_words = 0;
    uint8_t valid_count = 0;

    if (samples == NULL || sample_count == NULL) {
        return false;
    }

    *sample_count = 0;

    // 1. Read FIFO fill level.
    if (!bmi323_read_reg16(
            BMI323_FIFO_FILL_LEVEL_ADDR,
            &fifo_words)) {
        return false;
    }

    fifo_words &= 0x07FFU;

    // Only complete XYZ samples.
    fifo_words -= fifo_words % 3U;

    uint16_t available_samples = fifo_words / 3U;

    if (available_samples == 0U) {
        return false;
    }

    // 2. Keep newest 25 samples.
    uint16_t samples_to_read = available_samples;

    if (samples_to_read > BMI323_BATCH_SAMPLES) {

        uint16_t discard_count =
            samples_to_read - BMI323_BATCH_SAMPLES;

        if (!bmi323_discard_fifo_samples(discard_count)) {
            return false;
        }

        samples_to_read = BMI323_BATCH_SAMPLES;
    }

    // 3. Read entire batch in one I2C transaction.
    uint16_t bytes_to_read =
        (samples_to_read * 6U) + 2U;

    uint8_t rx[BMI323_BATCH_SAMPLES * 6U + 2U] = {0};

    if (!bmi323_read_bytes(
            BMI323_FIFO_DATA_ADDR,
            rx,
            bytes_to_read)) {
        return false;
    }

    // 4. Decode each XYZ sample.
    // Preserve FIFO ordering: oldest to newest.

    for (uint16_t i = 0; i < samples_to_read; i++) {

        uint16_t offset = 2U + (i * 6U);

        int16_t x = (int16_t)(
            (uint16_t)rx[offset] |
            ((uint16_t)rx[offset + 1U] << 8)
        );

        int16_t y = (int16_t)(
            (uint16_t)rx[offset + 2U] |
            ((uint16_t)rx[offset + 3U] << 8)
        );

        int16_t z = (int16_t)(
            (uint16_t)rx[offset + 4U] |
            ((uint16_t)rx[offset + 5U] << 8)
        );

        // Skip dummy frames.
        if ((x == (int16_t)0x7F01 &&
             y == (int16_t)0x8000 &&
             z == (int16_t)0x8000) ||
            (x == (int16_t)0x8000 &&
             y == (int16_t)0x8000 &&
             z == (int16_t)0x8000)) {
            continue;
        }

        samples[valid_count][0] = x;
        samples[valid_count][1] = y;
        samples[valid_count][2] = z;

        valid_count++;
    }

    *sample_count = valid_count;

    BIKE_LOG(
        "BMI323 batch: %u valid samples\r\n",
        valid_count
    );

    return valid_count > 0U;
}

// =========================================================
// Suspend BMI323
// =========================================================

bool bmi323_suspend(void)
{
    // Disable accelerometer.
    if (!bmi323_write_reg16(BMI323_REG_ACC_CONF, 0x0000U)) {
        BIKE_LOG("BMI323 suspend failed\r\n");
        return false;
    }

    // Disable FIFO collection.
    if (!bmi323_write_reg16(BMI323_FIFO_CONF_ADDR, 0x0000U)) {
        BIKE_LOG("BMI323 FIFO disable failed\r\n");
        return false;
    }

    BIKE_LOG("BMI323 suspended\r\n");

    return true;
}
