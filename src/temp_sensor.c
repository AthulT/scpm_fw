
#include <stddef.h>

#include "temp_sensor.h"
#include "soc_regs.h"
#include "hal.h"

temp_status_t temp_read_mc(
    uint32_t *temperature_mc)
{
    uint32_t status;
    uint32_t value;

    if (temperature_mc == NULL)
    {
        return TEMP_INVALID_PARAM;
    }

    status = hal_read32(TEMP_STATUS_REG);

    if ((status & TEMP_STATUS_FAULT) != 0U)
    {
        return TEMP_HW_ERROR;
    }

    if ((status & TEMP_STATUS_VALID) == 0U)
    {
        return TEMP_NOT_READY;
    }

    value = hal_read32(TEMP_VALUE_REG);

    if (value > TEMP_MAX_MC)
    {
        return TEMP_OUT_OF_RANGE;
    }

    *temperature_mc = value;

    return TEMP_SUCCESS;
}
