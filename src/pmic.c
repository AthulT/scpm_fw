
#include "pmic.h"
#include "hal.h"
#include "soc_regs.h"

uint32_t pmic_get_voltage_mv(void)
{
    return hal_read32(PMIC_ACTUAL_REG) &
           PMIC_VOLT_MASK;
}

pmic_status_t pmic_set_voltage_mv(uint32_t voltage_mv,
                                  uint32_t timeout)
{
    uint32_t i;

    /* Validate request */
    if ((voltage_mv < PMIC_VOLT_MIN_MV) ||
        (voltage_mv > PMIC_VOLT_MAX_MV) ||
        (timeout == 0U))
    {
        return PMIC_INVALID_PARAM;
    }

    /* Reject requests when a fault is latched */
    if ((hal_read32(PMIC_ERROR_REG) &
         PMIC_ERROR_FAULT) != 0U)
    {
        return PMIC_HW_ERROR;
    }

    /* Request new voltage */
    hal_update_bits(PMIC_TARGET_REG,
                    PMIC_VOLT_MASK,
                    voltage_mv);

    /* Wait for voltage stabilization */
    for (i = 0U; i < timeout; i++)
    {
        uint32_t status;

        status = hal_read32(PMIC_STATUS_REG);

        /* Hardware fault takes priority */
        if ((hal_read32(PMIC_ERROR_REG) &
             PMIC_ERROR_FAULT) != 0U)
        {
            return PMIC_HW_ERROR;
        }

        if ((status & PMIC_STATUS_READY) != 0U)
        {
            /* Verify actual voltage */
            if (pmic_get_voltage_mv() != voltage_mv)
            {
                return PMIC_VOLTAGE_MISMATCH;
            }

            return PMIC_SUCCESS;
        }
    }

    return PMIC_TIMEOUT;
}
