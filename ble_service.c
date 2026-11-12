#include "ble_service.h"
#include "sl_bt_api.h"
#include "app_log.h"
#include <string.h>
#include "gatt_db.h""

static uint8_t connection_handle;
static bool connected = false;
static bool notifications_enabled = false;
static uint16_t sequence_number = 0;

void ble_service_init(void)
{
    connected = false;
    notifications_enabled = false;
}

void ble_service_set_connection(uint8_t connection)
{
    connection_handle = connection;
    connected = true;
}

void ble_service_disconnect(void)
{
    connected = false;
    notifications_enabled = false;
}

void ble_service_set_notifications(bool enabled)
{
    notifications_enabled = enabled;
}

bool ble_service_is_connected(void)
{
    return connected;
}

bool ble_service_notifications_enabled(void)
{
    return notifications_enabled;
}

void ble_service_send_telemetry(
    int16_t x,
    int16_t y,
    int16_t z,
    uint16_t speed,
    uint8_t battery,
    uint8_t terrain
)
{
    if (!connected || !notifications_enabled)
        return;

    uint8_t payload[12];

    // Sequence number (2 bytes)
    uint16_t seq = sequence_number++;

    payload[0] = (uint8_t)(seq & 0xFF);
    payload[1] = (uint8_t)((seq >> 8) & 0xFF);

    // Accelerometer X (2 bytes)
    payload[2] = (uint8_t)(x & 0xFF);
    payload[3] = (uint8_t)((x >> 8) & 0xFF);

    // Accelerometer Y (2 bytes)
    payload[4] = (uint8_t)(y & 0xFF);
    payload[5] = (uint8_t)((y >> 8) & 0xFF);

    // Accelerometer Z (2 bytes)
    payload[6] = (uint8_t)(z & 0xFF);
    payload[7] = (uint8_t)((z >> 8) & 0xFF);

    // Speed (2 bytes)
    payload[8] = (uint8_t)(speed & 0xFF);
    payload[9] = (uint8_t)((speed >> 8) & 0xFF);

    payload[10] = battery;
    payload[11] = terrain;

    sl_status_t sc = sl_bt_gatt_server_send_notification(
        connection_handle,
        gattdb_bike_telemetry,
        sizeof(payload),
        payload
    );

    if (sc != SL_STATUS_OK)
    {
        app_log_warning("BLE notification failed: 0x%lx\r\n", sc);
    }
    else{
        app_log_info(
        "Telemetry sent: X=%d, Y=%d, Z=%d, Speed=%u, Battery=%u%%, Terrain=%u\r\n",
        x, y, z, speed, battery, terrain);
    }
}