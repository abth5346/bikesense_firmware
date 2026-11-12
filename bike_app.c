#include "bike_app.h"
//#include "bmi323.h"
#include "ble_service.h"

typedef enum {
    BIKE_STATE_READ_IMU,
    BIKE_STATE_PROCESS_DATA,
    BIKE_STATE_SEND_NOTIFICATION
} bike_state_t;

static bike_state_t bike_state = BIKE_STATE_READ_IMU;

void bike_app_process(void)
{
    switch (bike_state)
    {
        case BIKE_STATE_READ_IMU:

            //bmi323_read_accel();

            bike_state = BIKE_STATE_PROCESS_DATA;
            break;

        case BIKE_STATE_PROCESS_DATA:

            // Calculate orientation and process speed

            bike_state = BIKE_STATE_SEND_NOTIFICATION;
            break;

        case BIKE_STATE_SEND_NOTIFICATION:



            ble_service_send_telemetry(
            120,  // X acceleration
            -45,  // Y acceleration
            980,  // Z acceleration
            250,  // Speed (2.50 km/h scaled by 100)
            85,   // Battery: 85%
            2     // Terrain: Gravel
            );

            bike_state = BIKE_STATE_READ_IMU;
            break;

        default:
            bike_state = BIKE_STATE_READ_IMU;
            break;
    }
}