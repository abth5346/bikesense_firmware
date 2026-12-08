#include "ble_service.h"
#include "sl_bt_api.h"
#include <string.h>
#include "gatt_db.h"
#include "bike_debug.h"
#include <stddef.h>

#define BLE_BURST_HEADER_SIZE  3U
#define BLE_BURST_SAMPLE_SIZE  6U
#define BLE_BURST_TRAILER_SIZE 4U

#define BLE_BURST_MAX_PAYLOAD \
    (BLE_BURST_HEADER_SIZE + \
     (BLE_BURST_MAX_SAMPLES * BLE_BURST_SAMPLE_SIZE) + \
     BLE_BURST_TRAILER_SIZE)

static uint8_t connection_handle;
static bool connected = false;
static bool notifications_enabled = false;
static uint16_t sequence_number = 0;

// Separate sequence number so the original telemetry
// function remains independent.
static uint16_t burst_sequence_number = 0;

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
        BIKE_LOG("BLE notification failed: 0x%lx\r\n", sc);
    }
    else{
        BIKE_LOG(
        "Telemetry sent: X=%d, Y=%d, Z=%d, Speed=%u, Battery=%u%%, Terrain=%u\r\n",
        x, y, z, speed, battery, terrain);
    }
}

void ble_service_send_accel_burst(
    const int16_t samples[BLE_BURST_MAX_SAMPLES][3],
    uint8_t sample_count,
    uint16_t speed,
    uint8_t battery,
    uint8_t terrain)
{
    if (!connected || !notifications_enabled) {
        return;
    }

    if (samples == NULL ||
        sample_count == 0 ||
        sample_count > BLE_BURST_MAX_SAMPLES) {
        return;
    }

    uint8_t payload[BLE_BURST_MAX_PAYLOAD];
    uint16_t mtu = 23U;
    uint16_t offset = 0;

    // Check actual negotiated MTU.
    sl_status_t sc =
        sl_bt_gatt_server_get_mtu(
            connection_handle,
            &mtu
        );

    if (sc != SL_STATUS_OK) {
        BIKE_LOG("MTU query failed\r\n");
        return;
    }

    uint16_t payload_length =
        BLE_BURST_HEADER_SIZE +
        (sample_count * BLE_BURST_SAMPLE_SIZE) +
        BLE_BURST_TRAILER_SIZE;

    // Notification payload must fit ATT_MTU - 3.
    if (payload_length > (mtu - 3U)) {
        BIKE_LOG(
            "MTU too small: MTU=%u payload=%u\r\n",
            mtu,
            payload_length
        );
        return;
    }

    // 1. Sequence number.
    uint16_t seq = burst_sequence_number++;

    payload[offset++] = (uint8_t)(seq & 0xFF);
    payload[offset++] = (uint8_t)(seq >> 8);

    // 2. Number of samples.
    payload[offset++] = sample_count;

    // 3. Serialize XYZ samples.
    for (uint8_t i = 0; i < sample_count; i++) {

        for (uint8_t axis = 0; axis < 3; axis++) {

            uint16_t value =
                (uint16_t)samples[i][axis];

            payload[offset++] =
                (uint8_t)(value & 0xFF);

            payload[offset++] =
                (uint8_t)(value >> 8);
        }
    }

    // 4. Speed.
    payload[offset++] =
        (uint8_t)(speed & 0xFF);

    payload[offset++] =
        (uint8_t)(speed >> 8);

    // 5. Battery.
    payload[offset++] = battery;

    // 6. Terrain.
    payload[offset++] = terrain;

    // 7. Send ONE notification.
    sc = sl_bt_gatt_server_send_notification(
        connection_handle,
        gattdb_bike_telemetry,
        (uint8_t)payload_length,
        payload
    );

    if (sc != SL_STATUS_OK) {

        BIKE_LOG(
            "Burst notification failed: 0x%04X\r\n",
            (unsigned int)sc
        );

    } else {

        BIKE_LOG(
            "Burst sent: Seq=%u Samples=%u Bytes=%u\r\n",
            seq,
            sample_count,
            payload_length
        );
    }
}