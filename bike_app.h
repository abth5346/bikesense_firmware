#ifndef BIKE_APP_H
#define BIKE_APP_H

#include <stdint.h>
#include <stdbool.h>

bool bike_app_init(void);
void bike_app_process(void);
void bike_app_process_burst(void);
void bike_app_register_wheel_pulse(uint32_t timestamp_ticks);

#endif