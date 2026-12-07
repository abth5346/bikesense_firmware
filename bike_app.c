
#include <stdint.h>
#include <stdbool.h>
#include <limits.h>

#include "bike_app.h"
#include "bmi323.h"
#include "ble_service.h"
#include "bike_debug.h"
#include "sl_sleeptimer.h"

// =========================================================
// BMI323 status
// =========================================================

static bool accel_ok = false;

// Raw acceleration: newest FIFO sample
static int16_t accel_x = 0;
static int16_t accel_y = 0;
static int16_t accel_z = 0;

// Acceleration in milli-g
static int16_t accel_x_mg = 0;
static int16_t accel_y_mg = 0;
static int16_t accel_z_mg = 0;

// =========================================================
// Telemetry values
// =========================================================

// Speed represented in hundredths of km/h.
static uint16_t speed = 0;

static uint8_t battery = 85;
static uint8_t terrain = 2;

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
    BIKE_LOG("FIFO burst target: 100 samples\r\n");

    // Reset telemetry
    speed = 0;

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
//
// Called from app_process_action(), not directly from
// the button callback.
//
// One button press = one wheel revolution.
// =========================================================

void bike_app_register_wheel_pulse(uint32_t timestamp_ticks)
{
    uint32_t delta_ticks;
    uint32_t delta_ms;

    uint64_t calculated_speed;

    // First pulse establishes starting timestamp.
    if (!previous_pulse_valid) {

        previous_pulse_ticks = timestamp_ticks;
        previous_pulse_valid = true;

        BIKE_LOG("First wheel pulse recorded\r\n");

        return;
    }

    // Calculate elapsed time between wheel pulses.
    delta_ticks = timestamp_ticks - previous_pulse_ticks;

    previous_pulse_ticks = timestamp_ticks;

    // Convert ticks to milliseconds.
    delta_ms = sl_sleeptimer_tick_to_ms(delta_ticks);

    if (delta_ms == 0U) {
        return;
    }

    // Speed in hundredths of km/h.
    calculated_speed =
        ((uint64_t)WHEEL_CIRCUMFERENCE_MM * 360U) / delta_ms;

    // Protect uint16_t from overflow.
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

            BIKE_LOG(
                "Wheel stopped: speed set to 0\r\n"
            );
        }
    }
}

// =========================================================
// BikeSense application processing
//
// Called every 500 ms from app.c.
//
// Sequence:
// 1. Read BMI323 FIFO
// 2. Process newest XYZ sample
// 3. Send BLE notification
//
// No intentional delay between these operations.
// =========================================================

void bike_app_process(void)
{
    // Check wheel movement timeout.
    bike_app_check_wheel_timeout();

    if (!accel_ok) {
        return;
    }

    // -----------------------------------------------------
    // STEP 1: BURST READ BMI323 FIFO
    // -----------------------------------------------------

    if (!bmi323_read_accel(
            &accel_x,
            &accel_y,
            &accel_z)) {

        BIKE_LOG(
            "BMI323 FIFO read failed\r\n"
        );

        return;
    }

    // -----------------------------------------------------
    // STEP 2: PROCESS NEWEST ACCELERATION SAMPLE
    // -----------------------------------------------------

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

    // -----------------------------------------------------
    // STEP 3: SEND BLE NOTIFICATION IMMEDIATELY
    // -----------------------------------------------------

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
