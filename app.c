
#include <stdbool.h>
#include <stdint.h>

#include "sl_status.h"
#include "sl_simple_button_instances.h"
#include "sl_sleeptimer.h"
#include "em_core.h"

#include "app_log.h"
#include "app_assert.h"
#include "sl_bt_api.h"
#include "sl_component_catalog.h"

#ifdef SL_CATALOG_CLI_PRESENT
#include "sl_cli.h"
#endif

#include "app.h"
#include "gatt_db.h"
#include "bike_app.h"
#include "ble_service.h"

// =========================================================
// Bluetooth state
// =========================================================

static uint8_t advertising_set_handle = 0xff;

// =========================================================
// PB0 simulated DRV5012 pulse
// =========================================================

static volatile bool app_btn0_pulse_pending = false;
static volatile uint32_t app_btn0_pulse_ticks = 0;

// =========================================================
// Application initialization
// =========================================================

void app_init(void)
{
    app_log_info("Initializing BikeSense application\r\n");

    if (!bike_app_init()) {
        app_log_error("BikeSense initialization failed\r\n");
    } else {
        app_log_info("BikeSense initialization successful\r\n");
    }
}

// =========================================================
// Application process action
// =========================================================

void app_process_action(void)
{
    // Process pending PB0 event outside the button callback.
    bool pulse_pending = false;
    uint32_t pulse_timestamp = 0;

    CORE_DECLARE_IRQ_STATE;
    CORE_ENTER_CRITICAL();

    if (app_btn0_pulse_pending) {
        pulse_timestamp = app_btn0_pulse_ticks;
        app_btn0_pulse_pending = false;
        pulse_pending = true;
    }

    CORE_EXIT_CRITICAL();

    if (pulse_pending) {
        bike_app_register_wheel_pulse(pulse_timestamp);
    }

    if (app_is_process_required()) {
        // Additional non-blocking application processing can go here.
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

    switch (SL_BT_MSG_ID(evt->header)) {

        // -------------------------------------------------
        // Bluetooth stack boot
        // -------------------------------------------------

        case sl_bt_evt_system_boot_id:

            app_log_info("Bluetooth stack booted: v%d.%d.%d+%08lx\r\n",
                         evt->data.evt_system_boot.major,
                         evt->data.evt_system_boot.minor,
                         evt->data.evt_system_boot.patch,
                         evt->data.evt_system_boot.hash);

            sc = sl_bt_gap_get_identity_address(
                &address,
                &address_type
            );
            app_assert_status(sc);

            app_log_info(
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
            app_assert_status(sc);

            // Generate advertising data.
            sc = sl_bt_legacy_advertiser_generate_data(
                advertising_set_handle,
                sl_bt_advertiser_general_discoverable
            );
            app_assert_status(sc);

            // Advertising interval: 250 ms.
            sc = sl_bt_advertiser_set_timing(
                advertising_set_handle,
                400,
                400,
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

            app_log_info("Started advertising\r\n");

            // Repeating 500 ms application timer.
            sc = sl_bt_system_set_lazy_soft_timer(
                16384,
                0,
                0,
                0
            );
            app_assert_status(sc);

            break;

        // -------------------------------------------------
        // BLE connection opened
        // -------------------------------------------------

        case sl_bt_evt_connection_opened_id:

            app_log_info("BLE connection opened\r\n");

            ble_service_set_connection(
                evt->data.evt_connection_opened.connection
            );

            break;

        // -------------------------------------------------
        // BLE connection closed
        // -------------------------------------------------

        case sl_bt_evt_connection_closed_id:

            app_log_info("BLE connection closed\r\n");

            ble_service_disconnect();

            // Restart advertising.
            sc = sl_bt_legacy_advertiser_start(
                advertising_set_handle,
                sl_bt_legacy_advertiser_connectable
            );
            app_assert_status(sc);

            app_log_info("Restarted advertising\r\n");

            break;

        // -------------------------------------------------
        // BLE notification subscription status
        // -------------------------------------------------

        case sl_bt_evt_gatt_server_characteristic_status_id:

            if (evt->data.evt_gatt_server_characteristic_status.characteristic
                == gattdb_bike_telemetry) {

                bool enabled =
                    (evt->data.evt_gatt_server_characteristic_status.client_config_flags
                     & sl_bt_gatt_server_notification) != 0;

                ble_service_set_notifications(enabled);

                app_log_info(
                    "Telemetry notifications: %s\r\n",
                    enabled ? "enabled" : "disabled"
                );
            }

            break;

        // -------------------------------------------------
        // 500 ms application timer
        // -------------------------------------------------

        case sl_bt_evt_system_soft_timer_id:

            if (evt->data.evt_system_soft_timer.handle == 0) {
                bike_app_process();
            }

            break;

        default:
            break;
    }
}

// =========================================================
// PB0 simple button callback
// Simulates one DRV5012 wheel pulse per press.
// =========================================================

void sl_button_on_change(const sl_button_t *handle)
{
    if (handle == &sl_button_btn0) {

        if (sl_button_get_state(handle) == SL_SIMPLE_BUTTON_PRESSED) {

            // Capture pulse timestamp.
            uint32_t timestamp = sl_sleeptimer_get_tick_count();

            // Publish timestamp before setting pending flag.
            app_btn0_pulse_ticks = timestamp;
            app_btn0_pulse_pending = true;

            app_log_info("PB0: Simulated DRV5012 pulse\r\n");
        }
    }
}

#ifdef SL_CATALOG_CLI_PRESENT

void hello(sl_cli_command_arg_t *arguments)
{
    (void)arguments;

    bd_addr address;
    uint8_t address_type;

    sl_status_t sc = sl_bt_gap_get_identity_address(
        &address,
        &address_type
    );
    app_assert_status(sc);

    app_log_info(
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
