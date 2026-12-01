
#include "pll.h"
#include "hal.h"
#include "soc_regs.h"

pll_status_t pll_init(uint32_t multiplier,
                      uint32_t timeout)
{
    pll_status_t status = PLL_TIMEOUT;
    uint32_t i = 0U;

    /* Validate input parameters */
    if ((multiplier < PLL_MULT_MIN) ||
        (multiplier > PLL_MULT_MAX) ||
        (timeout == 0U))
    {
        return PLL_INVALID_PARAM;
    }

    /* Configure PLL multiplier */
    hal_update_bits(PLL_CONFIG_REG,
                    PLL_CONFIG_MULT,
                    multiplier);

    /* Enable PLL */
    hal_set_bits(PLL_CTRL_REG,
                 PLL_CTRL_ENABLE);

    /* Poll for hardware fault or PLL lock */
    for (i = 0U; i < timeout; i++)
    {
        if ((hal_read32(PLL_ERROR_REG) &
             PLL_ERROR_FAULT) != 0U)
        {
            status = PLL_HW_ERROR;
            break;
        }

        if ((hal_read32(PLL_STATUS_REG) &
             PLL_STATUS_LOCK) != 0U)
        {
            status = PLL_SUCCESS;
            break;
        }
    }

    /* Failure cleanup */
    if (status != PLL_SUCCESS)
    {
        hal_clear_bits(PLL_CTRL_REG,
                       PLL_CTRL_ENABLE);
    }

    return status;
}
