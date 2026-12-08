#ifndef BLE_SERVICE_H
#define BLE_SERVICE_H

#include <stdint.h>
#include <stdbool.h>

void ble_service_init(void);

void ble_service_set_connection(uint8_t connection);
void ble_service_disconnect(void);

void ble_service_set_notifications(bool enabled);

bool ble_service_is_connected(void);
bool ble_service_notifications_enabled(void);
#define BLE_BURST_MAX_SAMPLES 25U

void ble_service_send_accel_burst(
    const int16_t samples[BLE_BURST_MAX_SAMPLES][3],
    uint8_t sample_count,
    uint16_t speed,
    uint8_t battery,
    uint8_t terrain
);

void ble_service_send_telemetry(
    int16_t x,
    int16_t y,
    int16_t z,
    uint16_t speed,
    uint8_t battery,
    uint8_t terrain
);

#endif