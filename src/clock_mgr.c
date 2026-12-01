
#include "clock_mgr.h"
#include "hal.h"
#include "pll.h"
#include "soc_regs.h"

clk_status_t clock_set_source(clk_source_t source)
{
    uint32_t requested_mux;

    switch (source)
    {
        case CLK_SOURCE_OSC:

            requested_mux = CLK_MUX_OSC;

            break;

        case CLK_SOURCE_PLL:

            if ((hal_read32(PLL_CTRL_REG) &
                 PLL_CTRL_ENABLE) == 0U)
            {
                return CLK_SOURCE_NOT_READY;
            }

            if ((hal_read32(PLL_ERROR_REG) &
                 PLL_ERROR_FAULT) != 0U)
            {
                return CLK_HW_ERROR;
            }

            if ((hal_read32(PLL_STATUS_REG) &
                 PLL_STATUS_LOCK) == 0U)
            {
                return CLK_SOURCE_NOT_READY;
            }

            requested_mux = CLK_MUX_PLL;

            break;

        default:

            return CLK_INVALID_PARAM;
    }

    hal_update_bits(CLK_MUX_REG,
                    CLK_MUX_MASK,
                    requested_mux);

    /* Verify hardware accepted the request */
    if ((hal_read32(CLK_MUX_REG) &
         CLK_MUX_MASK) != requested_mux)
    {
        return CLK_HW_ERROR;
    }

    return CLK_SUCCESS;
}


clk_status_t clock_set_divider(uint32_t divider)
{
    if ((divider < CLK_DIV_MIN) ||
        (divider > CLK_DIV_MAX))
    {
        return CLK_INVALID_PARAM;
    }

    hal_update_bits(CLK_DIV_REG,
                    CLK_DIV_MASK,
                    divider);

    return CLK_SUCCESS;
}
void clock_set_gate(bool enable)
{
    if (enable)
    {
        hal_set_bits(CLK_GATE_REG,
                     CLK_GATE_ENABLE);
    }
    else
    {
        hal_clear_bits(CLK_GATE_REG,
                       CLK_GATE_ENABLE);
    }
}
uint64_t clock_get_frequency_hz(void)
{
    uint64_t frequency = 0U;
    uint32_t divider;
    uint32_t multiplier;
    uint32_t source;

    /* Clock delivery disabled */
    if ((hal_read32(CLK_GATE_REG) &
         CLK_GATE_ENABLE) == 0U)
    {
        return 0U;
    }

    divider = hal_read32(CLK_DIV_REG) &
              CLK_DIV_MASK;

    if (divider == 0U)
    {
        return 0U;
    }

    source = hal_read32(CLK_MUX_REG) &
             CLK_MUX_MASK;

    if (source == CLK_MUX_OSC)
    {
        frequency = PLL_REF_FREQ_HZ;
    }
    else
    {
        if ((hal_read32(PLL_CTRL_REG) &
             PLL_CTRL_ENABLE) == 0U)
        {
            return 0U;
        }

        if ((hal_read32(PLL_ERROR_REG) &
             PLL_ERROR_FAULT) != 0U)
        {
            return 0U;
        }

        if ((hal_read32(PLL_STATUS_REG) &
             PLL_STATUS_LOCK) == 0U)
        {
            return 0U;
        }

        multiplier = hal_read32(PLL_CONFIG_REG) &
                     PLL_CONFIG_MULT;

        frequency = (uint64_t)PLL_REF_FREQ_HZ *
                    multiplier;
    }

    return frequency / divider;
}

clk_status_t clock_configure_pll(uint32_t multiplier,
                                 uint32_t divider,
                                 uint32_t timeout)
{
    pll_status_t pll_result;
    clk_status_t clk_result;

    /* Validate before modifying hardware */
    if ((multiplier < PLL_MULT_MIN) ||
        (multiplier > PLL_MULT_MAX) ||
        (divider < CLK_DIV_MIN) ||
        (divider > CLK_DIV_MAX) ||
        (timeout == 0U))
    {
        return CLK_INVALID_PARAM;
    }

    /* Switch consumer to safe clock */
    clk_result = clock_set_source(CLK_SOURCE_OSC);

    if (clk_result != CLK_SUCCESS)
    {
        return clk_result;
    }

    /* Disable exclusively owned PLL */
    hal_clear_bits(PLL_CTRL_REG,
                   PLL_CTRL_ENABLE);

    /* Reconfigure and initialize PLL */
    pll_result = pll_init(multiplier, timeout);

    switch (pll_result)
    {
        case PLL_SUCCESS:
            break;

        case PLL_TIMEOUT:
            return CLK_PLL_TIMEOUT;

        case PLL_HW_ERROR:
            return CLK_HW_ERROR;

        case PLL_INVALID_PARAM:
            return CLK_INVALID_PARAM;

        default:
            return CLK_HW_ERROR;
    }

    /* Configure divider before selecting PLL */
    clk_result = clock_set_divider(divider);

    if (clk_result != CLK_SUCCESS)
    {
        hal_clear_bits(PLL_CTRL_REG,
                       PLL_CTRL_ENABLE);

        return clk_result;
    }

    /* Switch consumer back to PLL */
    clk_result = clock_set_source(CLK_SOURCE_PLL);

    if (clk_result != CLK_SUCCESS)
    {
        if (clock_set_source(CLK_SOURCE_OSC)
            == CLK_SUCCESS)
        {
            hal_clear_bits(PLL_CTRL_REG,
                           PLL_CTRL_ENABLE);
        }
        else
        {
            clock_set_gate(false);
        }
    }

    return clk_result;
}
