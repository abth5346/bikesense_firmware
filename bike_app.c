
#include <stdint.h>
#include <stdbool.h>
#include <limits.h>

#include "bike_app.h"
#include "bmi323.h"
#include "ble_service.h"
#include "app_log.h"
#include "sl_sleeptimer.h"

// =========================================================
// BikeSense state machine
// =========================================================

typedef enum {
    BIKE_STATE_READ_IMU,
    BIKE_STATE_PROCESS_DATA,
    BIKE_STATE_SEND_NOTIFICATION
} bike_state_t;

static bike_state_t bike_state = BIKE_STATE_READ_IMU;

// =========================================================
// BMI323 status
// =========================================================

static bool accel_ok = false;

// Raw acceleration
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

// Speed is represented in hundredths of km/h.
// Example: 756 = 7.56 km/h.

static uint16_t speed = 0;
static uint8_t battery = 85;
static uint8_t terrain = 2;

// =========================================================
// Notification scheduling
// =========================================================

static uint8_t notification_counter = 0;

// =========================================================
// Simulated DRV5012 wheel pulse configuration
// =========================================================

// Provisional wheel circumference: 2100 mm.
// One pulse represents one complete wheel revolution.

#define WHEEL_CIRCUMFERENCE_MM 2100U

// Set speed to zero if no wheel pulse is received
// for this amount of time.

#define WHEEL_STOP_TIMEOUT_MS 10000U

static bool previous_pulse_valid = false;
static uint32_t previous_pulse_ticks = 0;

// =========================================================
// Initialize BikeSense
// =========================================================

bool bike_app_init(void)
{
    uint8_t chip_id = 0;

    app_log_info("\r\n");
    app_log_info("================================\r\n");
    app_log_info("BikeSense Application Starting\r\n");
    app_log_info("================================\r\n");

    if (!bmi323_read_chip_id(&chip_id)) {
        app_log_error("BMI323 communication failed\r\n");
        return false;
    }

    app_log_info("BMI323 CHIP_ID: 0x%02X\r\n", chip_id);

    if (chip_id != BMI323_CHIP_ID) {
        app_log_error("Incorrect BMI323 chip ID\r\n");
        return false;
    }

    app_log_info("BMI323 communication: OK\r\n");

    accel_ok = bmi323_accel_init();

    if (!accel_ok) {
        app_log_error("BMI323 initialization failed\r\n");
        return false;
    }

    app_log_info("BMI323 initialized successfully\r\n");
    app_log_info("Accelerometer mode initialized\r\n");

    // Reset application state.
    bike_state = BIKE_STATE_READ_IMU;
    notification_counter = 0;

    // Reset simulated wheel speed.
    speed = 0;
    previous_pulse_valid = false;
    previous_pulse_ticks = 0;

    app_log_info("PB0 simulated DRV5012 ready\r\n");

    return true;
}

// =========================================================
// Simulated DRV5012 wheel pulse
//
// Called from app_process_action(), not directly from
// the button callback.
//
// One PB0 press = one wheel revolution.
// =========================================================

void bike_app_register_wheel_pulse(uint32_t timestamp_ticks)
{
    uint32_t delta_ticks;
    uint32_t delta_ms;

    uint64_t calculated_speed;

    // First pulse establishes the starting timestamp.
    if (!previous_pulse_valid) {

        previous_pulse_ticks = timestamp_ticks;
        previous_pulse_valid = true;

        app_log_info("First wheel pulse recorded\r\n");

        return;
    }

    // Calculate elapsed ticks between consecutive pulses.
    // Unsigned subtraction also handles timer rollover.
    delta_ticks = timestamp_ticks - previous_pulse_ticks;

    previous_pulse_ticks = timestamp_ticks;

    // Convert elapsed ticks to milliseconds.
    delta_ms = sl_sleeptimer_tick_to_ms(delta_ticks);

    if (delta_ms == 0) {
        return;
    }

    // Speed in hundredths of km/h:
    //
    // speed = circumference(mm) * 360 / elapsed_ms
    //
    // Example:
    // 2100 * 360 / 1000 = 756
    // 756 = 7.56 km/h

    calculated_speed =
        ((uint64_t)WHEEL_CIRCUMFERENCE_MM * 360U) / delta_ms;

    // Protect uint16_t telemetry field from overflow.
    if (calculated_speed > UINT16_MAX) {
        calculated_speed = UINT16_MAX;
    }

    speed = (uint16_t)calculated_speed;

    app_log_info(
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

        if (speed != 0) {
            speed = 0;
            app_log_info("Wheel stopped: speed set to 0\r\n");
        }
    }
}

// =========================================================
// BikeSense application state machine
// Called every 500 ms from app.c
//
// READ_IMU + PROCESS_DATA execute every 500 ms.
// SEND_NOTIFICATION executes every second cycle.
// =========================================================

void bike_app_process(void)
{
    // Check whether simulated wheel movement has stopped.
    bike_app_check_wheel_timeout();

    while (1) {

        switch (bike_state)
        {
            // -----------------------------------------
            // STATE 1: Read IMU
            // -----------------------------------------

            case BIKE_STATE_READ_IMU:

                if (!accel_ok) {
                    return;
                }

                if (!bmi323_read_accel(
                        &accel_x,
                        &accel_y,
                        &accel_z)) {

                    app_log_warning("BMI323 read failed\r\n");
                    return;
                }

                bike_state = BIKE_STATE_PROCESS_DATA;

                break;


            // -----------------------------------------
            // STATE 2: Process sensor data
            // -----------------------------------------

            case BIKE_STATE_PROCESS_DATA:

                accel_x_mg = (int16_t)(
                    ((int32_t)accel_x * 1000) / BMI323_LSB_PER_G
                );

                accel_y_mg = (int16_t)(
                    ((int32_t)accel_y * 1000) / BMI323_LSB_PER_G
                );

                accel_z_mg = (int16_t)(
                    ((int32_t)accel_z * 1000) / BMI323_LSB_PER_G
                );

                app_log_info(
                    "X: %d mg | Y: %d mg | Z: %d mg\r\n",
                    (int)accel_x_mg,
                    (int)accel_y_mg,
                    (int)accel_z_mg
                );

                // TODO: Calculate orientation.
                // TODO: Read battery voltage.
                // TODO: Classify terrain.

                notification_counter++;

                if (notification_counter >= 2) {

                    notification_counter = 0;

                    bike_state = BIKE_STATE_SEND_NOTIFICATION;

                } else {

                    bike_state = BIKE_STATE_READ_IMU;

                    return;
                }

                break;


            // -----------------------------------------
            // STATE 3: Send BLE notification
            // -----------------------------------------

            case BIKE_STATE_SEND_NOTIFICATION:

                ble_service_send_telemetry(
                    accel_x_mg,
                    accel_y_mg,
                    accel_z_mg,
                    speed,
                    battery,
                    terrain
                );

                app_log_info(
                    "BLE telemetry sent | Speed: %u.%02u km/h\r\n",
                    (unsigned int)(speed / 100),
                    (unsigned int)(speed % 100)
                );

                bike_state = BIKE_STATE_READ_IMU;

                return;


            default:

                bike_state = BIKE_STATE_READ_IMU;

                return;
        }
    }
}
