
#ifndef TEMP_SENSOR_H
#define TEMP_SENSOR_H

#include <stdint.h>

typedef enum
{
    TEMP_SUCCESS = 0,
    TEMP_INVALID_PARAM,
    TEMP_NOT_READY,
    TEMP_HW_ERROR,
    TEMP_OUT_OF_RANGE

} temp_status_t;

temp_status_t temp_read_mc(
    uint32_t *temperature_mc);

#endif
