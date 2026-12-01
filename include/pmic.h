
#ifndef PMIC_H
#define PMIC_H

#include <stdint.h>

typedef enum
{
    PMIC_SUCCESS = 0,
    PMIC_INVALID_PARAM,
    PMIC_TIMEOUT,
    PMIC_HW_ERROR,
    PMIC_VOLTAGE_MISMATCH

} pmic_status_t;

pmic_status_t pmic_set_voltage_mv(uint32_t voltage_mv,
                                  uint32_t timeout);

uint32_t pmic_get_voltage_mv(void);

#endif
