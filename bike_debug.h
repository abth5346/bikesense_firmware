#ifndef BIKE_DEBUG_H
#define BIKE_DEBUG_H


#define BIKE_DEBUG_LOGGING 0

#if BIKE_DEBUG_LOGGING
#include "app_log.h"
#define BIKE_LOG(...) app_log_info(__VA_ARGS__)
#else
#define BIKE_LOG(...) ((void)0)
#endif

#endif