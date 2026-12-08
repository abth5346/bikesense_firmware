
#include <stdbool.h>
#include <stdint.h>

#include "sl_status.h"
#include "sl_simple_button_instances.h"
#include "sl_sleeptimer.h"
#include "em_core.h"
#include "em_gpio.h"

//#include "app_log.h"
#include "app_assert.h"
#include "sl_bt_api.h"
#include "sl_component_catalog.h"
#include "sl_power_manager.h"

#ifdef SL_CATALOG_CLI_PRESENT
#include "sl_cli.h"
#endif

#include "app.h"
#include "gatt_db.h"
#include "bike_app.h"
#include "ble_service.h"
#include "bike_debug.h"


// =========================================================
// Configuration
// =========================================================

#define BIKE_IDLE_TIMEOUT_SECONDS  120U
#define BIKE_TIMER_INTERVAL_TICKS  16384U

// EFR32BG24 Wireless Pro Kit:
// BTN0 = PB01 = EM4WU3
#define BIKE_WAKE_PORT             gpioPortB
#define BIKE_WAKE_PIN              1U
#define BIKE_WAKE_EM4_INT          3U
#define BIKE_WAKE_ACTIVE_HIGH      false

// =========================================================
// Application state
// =========================================================

static bool bike_active = false;
static bool ble_stack_ready = false;
static bool ble_connected = false;
static bool advertising_started = false;
static bool em4_pending = false;
static bool bike_sensor_ready = false;

static uint8_t ble_connection_handle = 0xFF;
static uint8_t advertising_set_handle = 0xFF;

static volatile uint32_t last_button_activity_ticks = 0;
static uint32_t idle_timeout_ticks = 0;

// =========================================================
// Simulated DRV5012 pulse using BTN0
// =========================================================

static volatile bool app_btn0_pulse_pending = false;
static volatile uint32_t app_btn0_pulse_ticks = 0;

// =========================================================
// Activity tracking
// =========================================================

static void bike_update_activity(void)
{
    last_button_activity_ticks =
        sl_sleeptimer_get_tick_count();
}

static bool bike_idle_timeout_expired(void)
{
    uint32_t now = sl_sleeptimer_get_tick_count();
    uint32_t last_activity;

    CORE_DECLARE_IRQ_STATE;

    CORE_ENTER_CRITICAL();
    last_activity = last_button_activity_ticks;
    CORE_EXIT_CRITICAL();

    return (uint32_t)(now - last_activity) >= idle_timeout_ticks;
}

// =========================================================
// Configure BTN0 as EM4 wake source
// =========================================================

static void app_configure_em4_wakeup(void)
{
    CORE_DECLARE_IRQ_STATE;

    CORE_ENTER_CRITICAL();

    GPIO_PinModeSet(
        BIKE_WAKE_PORT,
        BIKE_WAKE_PIN,
        gpioModeInputPull,
        1
    );

    GPIO_EM4WUExtIntConfig(
        BIKE_WAKE_PORT,
        BIKE_WAKE_PIN,
        BIKE_WAKE_EM4_INT,
        BIKE_WAKE_ACTIVE_HIGH,
        true
    );

    CORE_EXIT_CRITICAL();
}

// =========================================================
// Enter EM4
// =========================================================

static void app_enter_em4_now(void)
{
    BIKE_LOG("Preparing EM4 shutdown\r\n");

    app_configure_em4_wakeup();

    BIKE_LOG("BTN0 PB01 configured as EM4WU3\r\n");
    BIKE_LOG("Entering EM4...\r\n");

    sl_power_manager_enter_em4();

    while (1) {
    }
}

// =========================================================
// Request EM4
// =========================================================

static void app_request_em4(void)
{
    sl_status_t sc;

    if (em4_pending) {
        return;
    }

    BIKE_LOG("Two minutes without activity\r\n");

    bike_active = false;
    em4_pending = true;

    // Close active BLE connection first.
    if (ble_connected) {

        BIKE_LOG("Closing BLE connection\r\n");

        sc = sl_bt_connection_close(
            ble_connection_handle
        );

        app_assert_status(sc);

        return;
    }

    // Stop advertising before entering EM4.
    if (advertising_started && ble_stack_ready) {

        sc = sl_bt_advertiser_stop(
            advertising_set_handle
        );

        app_assert_status(sc);

        advertising_started = false;
    }

    app_enter_em4_now();
}

// =========================================================
// Application initialization
// =========================================================

void app_init(void)
{
    BIKE_LOG("\r\n");
    BIKE_LOG("================================\r\n");
    BIKE_LOG("BikeSense APP INIT\r\n");
    BIKE_LOG("================================\r\n");

    // Two-minute inactivity timeout.
    // Split conversion avoids uint16_t overflow.
    idle_timeout_ticks =
        (uint32_t)sl_sleeptimer_ms_to_tick(60000U)
        * BIKE_IDLE_TIMEOUT_SECONDS / 60U;

    // Start active after every reset.
    // This includes initial power-on and EM4 wake-up.
    // No GPIO wake-cause decision is used here.

    bike_active = true;
    em4_pending = false;

    ble_stack_ready = false;
    ble_connected = false;
    advertising_started = false;
    bike_sensor_ready = false;

    ble_connection_handle = 0xFF;
    advertising_set_handle = 0xFF;

    bike_update_activity();

    BIKE_LOG("Application active\r\n");
    BIKE_LOG("Waiting for Bluetooth stack boot\r\n");
}

// =========================================================
// Application process action
// =========================================================

void app_process_action(void)
{
    bool pulse_pending = false;
    uint32_t pulse_timestamp = 0;

    CORE_DECLARE_IRQ_STATE;

    // Retrieve pending wheel pulse.
    CORE_ENTER_CRITICAL();

    if (app_btn0_pulse_pending) {

        pulse_timestamp = app_btn0_pulse_ticks;

        app_btn0_pulse_pending = false;

        pulse_pending = true;
    }

    CORE_EXIT_CRITICAL();

    // Register pulse outside critical section.
    if (pulse_pending) {

        bike_app_register_wheel_pulse(
            pulse_timestamp
        );
    }

    // Check two-minute inactivity timeout.
    if (bike_active && bike_idle_timeout_expired()) {

        app_request_em4();

        return;
    }
}

// =========================================================
// Bluetooth stack event handler
// =========================================================

void sl_bt_on_event(sl_bt_msg_t *evt)
{
    sl_status_t sc;

    bd_addr address;
    uint8_t address_type;

    BIKE_LOG(
        "BLE EVENT: 0x%08lX\r\n",
        (unsigned long)SL_BT_MSG_ID(evt->header)
    );

    switch (SL_BT_MSG_ID(evt->header)) {

        // =============================================
        // Bluetooth stack boot
        // =============================================

        case sl_bt_evt_system_boot_id:

            BIKE_LOG("BLUETOOTH STACK BOOTED\r\n");

            ble_stack_ready = true;

            uint16_t max_mtu = 0;

            sc = sl_bt_gatt_server_set_max_mtu(
                247,
                &max_mtu
            );

            app_assert_status(sc);

            BIKE_LOG(
                "Maximum BLE MTU: %u\r\n",
                max_mtu
            );

            // Set BLE transmit power to 0 dBm.
            {
                int16_t set_min;
                int16_t set_max;

            sc = sl_bt_system_set_tx_power(
                -50,   // -5 dBm
                -50,   // -5 dBm
                &set_min,
                &set_max
            );

                app_assert_status(sc);

                BIKE_LOG(
                    "BLE TX power: %d to %d dBm\r\n",
                    set_min,
                    set_max
                );
            }

            // Get Bluetooth identity address.
            sc = sl_bt_gap_get_identity_address(
                &address,
                &address_type
            );

            app_assert_status(sc);

            BIKE_LOG(
                "Bluetooth address: %02X:%02X:%02X:%02X:%02X:%02X\r\n",
                address.addr[5],
                address.addr[4],
                address.addr[3],
                address.addr[2],
                address.addr[1],
                address.addr[0]
            );

            // Create advertising set.
            sc = sl_bt_advertiser_create_set(
                &advertising_set_handle
            );

            //sc = sl_bt_advertiser_set_channel_map(advertising_set_handle, 1);

            // Generate advertising data.
            sc = sl_bt_legacy_advertiser_generate_data(
                advertising_set_handle,
                sl_bt_advertiser_general_discoverable
            );

            app_assert_status(sc);

            // 1 second advertising interval
            sc = sl_bt_advertiser_set_timing(
                advertising_set_handle,
                1600,
                1600,
                0,
                0
            );

            app_assert_status(sc);



            // Start connectable advertising.
            sc = sl_bt_legacy_advertiser_start(
                advertising_set_handle,
                sl_bt_legacy_advertiser_connectable
            );

            app_assert_status(sc);

            advertising_started = true;

            BIKE_LOG("ADVERTISING STARTED\r\n");

            // Start 500 ms application timer.
            sc = sl_bt_system_set_lazy_soft_timer(
                BIKE_TIMER_INTERVAL_TICKS,
                0,
                0,
                0
            );

            app_assert_status(sc);

            BIKE_LOG("500 ms timer started\r\n");

            // Initialize BMI323 after BLE has started.
            BIKE_LOG("Starting BMI323 initialization\r\n");

            if (bike_app_init()) {

                bike_sensor_ready = true;

                BIKE_LOG(
                    "BMI323 initialization successful\r\n"
                );

            } else {

                bike_sensor_ready = false;

                BIKE_LOG(
                    "BMI323 initialization failed\r\n"
                );

                BIKE_LOG(
                    "BLE advertising will continue\r\n"
                );
            }

            BIKE_LOG("BLE BOOT HANDLER COMPLETE\r\n");

            break;

        // =============================================
        // BLE connection opened
        // =============================================

    case sl_bt_evt_connection_opened_id:

        ble_connected = true;

        ble_connection_handle =
            evt->data.evt_connection_opened.connection;

           // Request 100 ms BLE connection interval
            sl_status_t param_status =
            sl_bt_connection_set_parameters(
                ble_connection_handle,
                200,      // Minimum: 250 ms
                200,      // Maximum: 250 ms
                0,        // Peripheral latency
                500,      // Supervision timeout: 5 seconds
                0,        // Minimum connection event length
                0xFFFF    // Maximum connection event length
            );

            if (param_status != SL_STATUS_OK) {
                BIKE_LOG("Connection parameter request failed: %u",
                        (unsigned int)param_status);
            }

        BIKE_LOG("BLE CONNECTION OPENED\r\n");

        // Explicitly stop any remaining advertising.
        if (advertising_started) {

            sc = sl_bt_advertiser_stop(advertising_set_handle);

            if (sc == SL_STATUS_OK) {
                BIKE_LOG("Advertising explicitly stopped\r\n");
            } else {
                BIKE_LOG(
                    "Advertising stop returned: 0x%04X\r\n",
                    (unsigned int)sc
                );
            }

            advertising_started = false;
        }

        ble_service_set_connection(ble_connection_handle);

        break;

        // =============================================
        // BLE connection closed
        // =============================================

        case sl_bt_evt_connection_closed_id:

            BIKE_LOG("BLE CONNECTION CLOSED\r\n");

            ble_connected = false;
            ble_connection_handle = 0xFF;

            ble_service_disconnect();

            if (em4_pending) {

                BIKE_LOG(
                    "Connection closed; entering EM4\r\n"
                );

                app_enter_em4_now();

                break;
            }

            // Restart advertising after disconnection.
            if (bike_active && ble_stack_ready) {

                sc = sl_bt_legacy_advertiser_start(
                    advertising_set_handle,
                    sl_bt_legacy_advertiser_connectable
                );

                app_assert_status(sc);

                advertising_started = true;

                BIKE_LOG(
                    "ADVERTISING RESTARTED\r\n"
                );
            }

            break;

        // =============================================
        // BLE notification subscription
        // =============================================

        case sl_bt_evt_gatt_server_characteristic_status_id:

            if (
                evt->data.evt_gatt_server_characteristic_status.characteristic
                == gattdb_bike_telemetry
            ) {

                bool enabled =
                    (evt->data.evt_gatt_server_characteristic_status.client_config_flags
                    & sl_bt_gatt_server_notification) != 0;

                ble_service_set_notifications(enabled);

                BIKE_LOG(
                    "Telemetry notifications: %s\r\n",
                    enabled ? "enabled" : "disabled"
                );
            }

            break;

        // =============================================
        // 500 ms application timer
        // =============================================

        case sl_bt_evt_system_soft_timer_id:

            if (
                evt->data.evt_system_soft_timer.handle == 0
                && bike_active
                && bike_sensor_ready
            ) {

                // BMI323 SPI read -> process -> BLE notification.
                //bike_app_process();
                bike_app_process_burst();
            }

            break;

        default:
            break;
    }
}

// =========================================================
// Button callback
// BTN0 simulates one DRV5012 wheel pulse.
// =========================================================

void sl_button_on_change(const sl_button_t *handle)
{
    if (handle != &sl_button_btn0) {
        return;
    }

    if (
        sl_button_get_state(handle)
        != SL_SIMPLE_BUTTON_PRESSED
    ) {
        return;
    }

    uint32_t timestamp =
        sl_sleeptimer_get_tick_count();

    CORE_DECLARE_IRQ_STATE;

    CORE_ENTER_CRITICAL();

    // Reset inactivity timeout.
    last_button_activity_ticks = timestamp;

    // Save simulated wheel pulse.
    app_btn0_pulse_ticks = timestamp;
    app_btn0_pulse_pending = true;

    CORE_EXIT_CRITICAL();

    BIKE_LOG(
        "BTN0 PRESSED: simulated DRV5012 pulse\r\n"
    );
}

#ifdef SL_CATALOG_CLI_PRESENT

void hello(sl_cli_command_arg_t *arguments)
{
    (void)arguments;

    bd_addr address;
    uint8_t address_type;

    sl_status_t sc =
        sl_bt_gap_get_identity_address(
            &address,
            &address_type
        );

    app_assert_status(sc);

    BIKE_LOG(
        "Bluetooth address: %02X:%02X:%02X:%02X:%02X:%02X\r\n",
        address.addr[5],
        address.addr[4],
        address.addr[3],
        address.addr[2],
        address.addr[1],
        address.addr[0]
    );
}

#endif
