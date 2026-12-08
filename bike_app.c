
#include <stdint.h>
#include <stdbool.h>
#include <limits.h>

#include "bike_app.h"
#include "bmi323.h"
#include "ble_service.h"
#include "bike_debug.h"
#include "sl_sleeptimer.h"
#include "app_ml.h"

// =========================================================
// BMI323 status
// =========================================================

static bool accel_ok = false;

static int16_t accel_x = 0;
static int16_t accel_y = 0;
static int16_t accel_z = 0;

static int16_t accel_x_mg = 0;
static int16_t accel_y_mg = 0;
static int16_t accel_z_mg = 0;

// =========================================================
// ML status
// =========================================================

static bool ml_ok = false;

// =========================================================
// Telemetry values
// =========================================================

static uint16_t speed = 0;
static uint8_t battery = 85;
static uint8_t terrain = APP_ML_TERRAIN_GRASS;

// =========================================================
// Simulated DRV5012 wheel pulse configuration
// =========================================================

#define WHEEL_CIRCUMFERENCE_MM 2100U
#define WHEEL_STOP_TIMEOUT_MS  10000U

static bool previous_pulse_valid = false;
static uint32_t previous_pulse_ticks = 0;

// =========================================================
// Initialize BikeSense
// =========================================================

bool bike_app_init(void)
{
    uint8_t chip_id = 0;

    BIKE_LOG("\r\n");
    BIKE_LOG("================================\r\n");
    BIKE_LOG("BikeSense Application Starting\r\n");
    BIKE_LOG("================================\r\n");

    // Verify BMI323 communication
    if (!bmi323_read_chip_id(&chip_id)) {
        BIKE_LOG("BMI323 communication failed\r\n");
        return false;
    }

    BIKE_LOG("BMI323 CHIP_ID: 0x%02X\r\n", chip_id);

    if (chip_id != BMI323_CHIP_ID) {
        BIKE_LOG("Incorrect BMI323 chip ID\r\n");
        return false;
    }

    BIKE_LOG("BMI323 communication: OK\r\n");

    // Configure accelerometer and FIFO
    accel_ok = bmi323_accel_init();

    if (!accel_ok) {
        BIKE_LOG("BMI323 initialization failed\r\n");
        return false;
    }

    BIKE_LOG("BMI323 initialized successfully\r\n");
    BIKE_LOG("Accelerometer: 200 Hz\r\n");
    BIKE_LOG("FIFO: Accelerometer only\r\n");
    BIKE_LOG("FIFO burst target: 25 samples\r\n");

    // Initialize terrain classifier once.
    // Continue operating if ML initialization fails.
    ml_ok = app_ml_init();

    if (ml_ok) {
        BIKE_LOG("Terrain ML model initialized\r\n");
    } else {
        BIKE_LOG("WARNING: Terrain ML initialization failed\r\n");
        BIKE_LOG("Terrain classification disabled\r\n");
    }

    // Reset telemetry
    speed = 0;
    terrain = APP_ML_TERRAIN_GRASS;

    // Reset wheel tracking
    previous_pulse_valid = false;
    previous_pulse_ticks = 0;

    // Reset acceleration
    accel_x = 0;
    accel_y = 0;
    accel_z = 0;

    accel_x_mg = 0;
    accel_y_mg = 0;
    accel_z_mg = 0;

    BIKE_LOG("PB0 simulated DRV5012 ready\r\n");
    BIKE_LOG("BikeSense initialization complete\r\n");

    return true;
}

// =========================================================
// Simulated DRV5012 wheel pulse
// =========================================================

void bike_app_register_wheel_pulse(uint32_t timestamp_ticks)
{
    uint32_t delta_ticks;
    uint32_t delta_ms;
    uint64_t calculated_speed;

    if (!previous_pulse_valid) {
        previous_pulse_ticks = timestamp_ticks;
        previous_pulse_valid = true;

        BIKE_LOG("First wheel pulse recorded\r\n");
        return;
    }

    delta_ticks = timestamp_ticks - previous_pulse_ticks;
    previous_pulse_ticks = timestamp_ticks;

    delta_ms = sl_sleeptimer_tick_to_ms(delta_ticks);

    if (delta_ms == 0U) {
        return;
    }

    calculated_speed =
        ((uint64_t)WHEEL_CIRCUMFERENCE_MM * 360U) / delta_ms;

    if (calculated_speed > UINT16_MAX) {
        calculated_speed = UINT16_MAX;
    }

    speed = (uint16_t)calculated_speed;

    BIKE_LOG(
        "Wheel pulse interval: %lu ms | Speed: %u.%02u km/h\r\n",
        (unsigned long)delta_ms,
        (unsigned int)(speed / 100),
        (unsigned int)(speed % 100)
    );
}

// =========================================================
// Wheel stop detection
// Called every 500 ms.
// =========================================================

static void bike_app_check_wheel_timeout(void)
{
    uint32_t current_ticks;
    uint32_t elapsed_ticks;
    uint32_t elapsed_ms;

    if (!previous_pulse_valid) {
        return;
    }

    current_ticks = sl_sleeptimer_get_tick_count();
    elapsed_ticks = current_ticks - previous_pulse_ticks;
    elapsed_ms = sl_sleeptimer_tick_to_ms(elapsed_ticks);

    if (elapsed_ms >= WHEEL_STOP_TIMEOUT_MS) {
        if (speed != 0U) {
            speed = 0;
            BIKE_LOG("Wheel stopped: speed set to 0\r\n");
        }
    }
}

// =========================================================
// Single-sample processing
// =========================================================

void bike_app_process(void)
{
    bike_app_check_wheel_timeout();

    if (!accel_ok) {
        return;
    }

    // Read newest accelerometer sample
    if (!bmi323_read_accel(
            &accel_x,
            &accel_y,
            &accel_z)) {

        BIKE_LOG("BMI323 FIFO read failed\r\n");
        return;
    }

    // Convert raw acceleration to milli-g
    accel_x_mg = (int16_t)(
        ((int32_t)accel_x * 1000) / BMI323_LSB_PER_G
    );

    accel_y_mg = (int16_t)(
        ((int32_t)accel_y * 1000) / BMI323_LSB_PER_G
    );

    accel_z_mg = (int16_t)(
        ((int32_t)accel_z * 1000) / BMI323_LSB_PER_G
    );

    BIKE_LOG(
        "IMU: X=%d mg | Y=%d mg | Z=%d mg\r\n",
        (int)accel_x_mg,
        (int)accel_y_mg,
        (int)accel_z_mg
    );

    // Send BLE notification
    ble_service_send_telemetry(
        accel_x_mg,
        accel_y_mg,
        accel_z_mg,
        speed,
        battery,
        terrain
    );

    BIKE_LOG(
        "BLE telemetry queued | Speed: %u.%02u km/h\r\n",
        (unsigned int)(speed / 100),
        (unsigned int)(speed % 100)
    );
}

// =========================================================
// Burst processing + terrain inference
//
// 1. Read BMI323 FIFO batch
// 2. Convert samples to milli-g
// 3. Run inference on exactly 25 samples
// 4. Update terrain
// 5. Send BLE burst
// =========================================================

void bike_app_process_burst(void)
{
    uint8_t sample_count = 0;

    int16_t samples[BMI323_BATCH_SAMPLES][3];

    bike_app_check_wheel_timeout();

    if (!accel_ok) {
        return;
    }

    // STEP 1: Burst-read BMI323 FIFO
    if (!bmi323_read_accel_batch(
            samples,
            &sample_count)) {

        BIKE_LOG("BMI323 batch read failed\r\n");
        return;
    }

    // STEP 2: Convert raw samples to milli-g
    for (uint8_t i = 0; i < sample_count; i++) {

        samples[i][0] = (int16_t)(
            ((int32_t)samples[i][0] * 1000) /
            BMI323_LSB_PER_G
        );

        samples[i][1] = (int16_t)(
            ((int32_t)samples[i][1] * 1000) /
            BMI323_LSB_PER_G
        );

        samples[i][2] = (int16_t)(
            ((int32_t)samples[i][2] * 1000) /
            BMI323_LSB_PER_G
        );
    }

    // STEP 3: Run ML inference on a complete 25-sample window
    if (ml_ok && sample_count == APP_ML_SAMPLE_COUNT) {

        app_ml_terrain_t predicted_terrain =
            APP_ML_TERRAIN_UNKNOWN;

        float confidence = 0.0f;

        if (app_ml_infer(
                &samples[0][0],
                &predicted_terrain,
                &confidence)) {

            terrain = (uint8_t)predicted_terrain;

            BIKE_LOG(
                "Terrain prediction: %u | Confidence: %d%%\r\n",
                (unsigned int)terrain,
                (int)(confidence * 100.0f)
            );

        } else {
            BIKE_LOG("Terrain inference failed\r\n");
        }

    } else if (sample_count != APP_ML_SAMPLE_COUNT) {

        BIKE_LOG(
            "Skipping inference: expected %u samples, received %u\r\n",
            (unsigned int)APP_ML_SAMPLE_COUNT,
            (unsigned int)sample_count
        );
    }

    // STEP 4: Send BLE burst with latest terrain prediction
    ble_service_send_accel_burst(
        samples,
        sample_count,
        speed,
        battery,
        terrain
    );

    BIKE_LOG(
        "Burst processing complete: %u samples\r\n",
        sample_count
    );
}
