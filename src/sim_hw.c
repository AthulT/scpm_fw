#include "sim_hw.h"
#include "soc_regs.h"

#define SIM_PLL_LOCK_TICKS (4U)
#define SIM_PMIC_SETTLE_TICKS (3U)

typedef struct
{
    uint32_t target_mv;
    uint32_t actual_mv;
    uint32_t status;
    uint32_t error;

    uint32_t settle_ticks;

    bool inject_fault;
    bool inject_timeout;

} sim_pmic_t;

typedef struct
{
    uint32_t ctrl;
    uint32_t status;
    uint32_t config;
    uint32_t error;

    uint32_t lock_ticks;

    bool inject_fault;
    bool inject_timeout;
    uint8_t padding[2U];

} sim_pll_t;

typedef struct
{
    uint32_t mux;
    uint32_t divider;
    uint32_t gate;

} sim_clk_t;
typedef struct
{
    uint32_t temperature_mc;
    uint32_t status;

} sim_temp_t;

static sim_temp_t g_temp;
static sim_clk_t g_clk;
static sim_pll_t g_pll;
static sim_pmic_t g_pmic;

static uint32_t g_safety_violations;
static bool g_inject_mux_failure;

static void sim_check_safety(void)
{
    uint64_t frequency;
    uint32_t divider;
    uint32_t required_voltage;

    /* No delivered clock */
    if ((g_clk.gate & CLK_GATE_ENABLE) == 0U)
    {
        return;
    }

    divider = g_clk.divider & CLK_DIV_MASK;

    if (divider == 0U)
    {
        g_safety_violations++;
        return;
    }

    if ((g_clk.mux & CLK_MUX_MASK)
        == CLK_MUX_PLL)
    {
        /* PLL must be enabled and locked */
        if (((g_pll.ctrl & PLL_CTRL_ENABLE)
             == 0U) ||
            ((g_pll.status & PLL_STATUS_LOCK)
             == 0U) ||
            ((g_pll.error & PLL_ERROR_FAULT)
             != 0U))
        {
            g_safety_violations++;
            return;
        }

        frequency = (uint64_t)PLL_REF_FREQ_HZ *
                    (g_pll.config & PLL_CONFIG_MULT);
    }
    else
    {
        frequency = PLL_REF_FREQ_HZ;
    }

    frequency /= divider;

    /* Independently defined safety envelope */
    if (frequency <= 400000000ULL)
    {
        required_voltage = 800U;
    }
    else if (frequency <= 800000000ULL)
    {
        required_voltage = 900U;
    }
    else if (frequency <= 1200000000ULL)
    {
        required_voltage = 1000U;
    }
    else
    {
        /* Unsupported CPU frequency */
        g_safety_violations++;
        return;
    }

    if ((g_pmic.actual_mv < required_voltage) ||
        (g_pmic.actual_mv > PMIC_VOLT_MAX_MV))
    {
        g_safety_violations++;
    }
}

uint32_t sim_hw_get_safety_violations(void)
{
    return g_safety_violations;
}

void sim_hw_reset(void)
{
    g_pll = (sim_pll_t){0};
    g_clk = (sim_clk_t){0};

    /* Safe reset clock configuration */
    g_clk.mux = CLK_MUX_OSC;
    g_clk.divider = 1U;
    g_clk.gate = CLK_GATE_ENABLE;
    g_pmic = (sim_pmic_t){0};

    g_pmic.target_mv = PMIC_BOOT_VOLT_MV;
    g_pmic.actual_mv = PMIC_BOOT_VOLT_MV;
    g_pmic.status = PMIC_STATUS_READY;
    g_safety_violations = 0U;
    g_inject_mux_failure = false;
    g_temp = (sim_temp_t){0};

    g_temp.temperature_mc = TEMP_BOOT_MC;

    g_temp.status = TEMP_STATUS_VALID;

}

void sim_hw_tick(void)
{
    /* PLL disabled */
    if ((g_pll.ctrl & PLL_CTRL_ENABLE) == 0U)
    {
        g_pll.status &= ~PLL_STATUS_LOCK;
        g_pll.lock_ticks = 0U;
        return;
    }

    /* Hardware fault */
    if (g_pll.inject_fault)
    {
        g_pll.error |= PLL_ERROR_FAULT;
        g_pll.status &= ~PLL_STATUS_LOCK;
        return;
    }

    /* Simulate PLL failing to lock */
    if (g_pll.inject_timeout)
    {
        g_pll.status &= ~PLL_STATUS_LOCK;
        return;
    }

    /* PLL lock acquisition */
    if (g_pll.lock_ticks < SIM_PLL_LOCK_TICKS)
    {
        g_pll.lock_ticks++;
    }

    if (g_pll.lock_ticks >= SIM_PLL_LOCK_TICKS)
    {
        g_pll.status |= PLL_STATUS_LOCK;
    }
}

static void sim_pmic_tick(void)
{
    if (g_pmic.inject_fault)
    {
        g_pmic.error |= PMIC_ERROR_FAULT;
        g_pmic.status &= ~PMIC_STATUS_READY;
        return;
    }

    if (g_pmic.inject_timeout)
    {
        g_pmic.status &= ~PMIC_STATUS_READY;
        return;
    }

    if ((g_pmic.status & PMIC_STATUS_READY) != 0U)
    {
        return;
    }

    if (g_pmic.settle_ticks < SIM_PMIC_SETTLE_TICKS)
    {
        g_pmic.settle_ticks++;
    }

    if (g_pmic.settle_ticks >= SIM_PMIC_SETTLE_TICKS)
    {
        g_pmic.actual_mv = g_pmic.target_mv;

        g_pmic.status |= PMIC_STATUS_READY;
    }
}

uint32_t sim_hw_read32(uintptr_t address)
{
    uint32_t value = 0U;

    switch (address)
    {
        case PLL_CTRL_REG:
            value = g_pll.ctrl;
            break;

        case PLL_STATUS_REG:
            sim_hw_tick();
            value = g_pll.status;
            break;

        case PLL_CONFIG_REG:
            value = g_pll.config;
            break;

        case PLL_ERROR_REG:
            value = g_pll.error;
            break;

	case CLK_MUX_REG:
             value = g_clk.mux;
	    break;
	case CLK_DIV_REG:
	    value = g_clk.divider;
	    break;

	case CLK_GATE_REG:
	    value = g_clk.gate;
	    break;
	case PMIC_TARGET_REG:
	    value = g_pmic.target_mv;
	    break;

	case PMIC_ACTUAL_REG:
	    value = g_pmic.actual_mv;
	    break;

	case PMIC_STATUS_REG:
	    sim_pmic_tick();
	    value = g_pmic.status;
	    break;

	case PMIC_ERROR_REG:
	    value = g_pmic.error;
	    break;
        case TEMP_VALUE_REG:
            value = g_temp.temperature_mc;
            break;

        case TEMP_STATUS_REG:
            value = g_temp.status;
            break;

        default:
            /* Unsupported register address */
            break;
    }
    sim_check_safety();
    return value;
}

void sim_hw_write32(uintptr_t address, uint32_t value)
{
    switch (address)
    {
        case PLL_CTRL_REG:

            g_pll.ctrl = value;

            if ((value & PLL_CTRL_ENABLE) == 0U)
            {
                g_pll.status &= ~PLL_STATUS_LOCK;
                g_pll.lock_ticks = 0U;
            }
            else if (g_pll.inject_fault)
            {
                g_pll.error |= PLL_ERROR_FAULT;
                g_pll.status &= ~PLL_STATUS_LOCK;
            }
            else
            {
                /* PLL enabled */
            }

            break;

        case PLL_CONFIG_REG:
            g_pll.config = value;
            break;

        case PLL_STATUS_REG:
	    break;
        case PLL_ERROR_REG:
            /* Read-only registers */
            break;

	case CLK_MUX_REG:

	    if (!g_inject_mux_failure)
	    {
	        g_clk.mux = value;
	    }

	    break;
	case CLK_DIV_REG:
	    g_clk.divider = value;
	    break;

	case CLK_GATE_REG:
	    g_clk.gate = value;
	    break;
        case PMIC_TARGET_REG:

	    g_pmic.target_mv = value & PMIC_VOLT_MASK;

	    g_pmic.settle_ticks = 0U;

	    g_pmic.status &= ~PMIC_STATUS_READY;

	    if (g_pmic.inject_fault)
	    {
	        g_pmic.error |= PMIC_ERROR_FAULT;
	    }

	    break;

	case PMIC_ACTUAL_REG:
	    break;
	case PMIC_STATUS_REG:
	    break;
	case PMIC_ERROR_REG:
	    /* Read-only registers */
	    break;
	case TEMP_VALUE_REG:
	    break;
	case TEMP_STATUS_REG:
	    /* Read-only sensor registers */
	    break;
	default:
            /* Unsupported register address */
            break;
    }
    sim_check_safety();
}

void sim_hw_inject_pll_fault(bool enable)
{
    g_pll.inject_fault = enable;
}

void sim_hw_inject_lock_timeout(bool enable)
{
    g_pll.inject_timeout = enable;
}

void sim_hw_inject_pmic_fault(bool enable)
{
    g_pmic.inject_fault = enable;
}

void sim_hw_inject_pmic_timeout(bool enable)
{
    g_pmic.inject_timeout = enable;
}

void sim_hw_inject_mux_failure(bool enable)
{
    g_inject_mux_failure = enable;
}
void sim_hw_set_temperature_mc(
    uint32_t temperature_mc)
{
    g_temp.temperature_mc = temperature_mc;
}

void sim_hw_inject_temp_fault(bool enable)
{
    if (enable)
    {
        g_temp.status = TEMP_STATUS_FAULT;
    }
    else
    {
        g_temp.status = TEMP_STATUS_VALID;
    }
}
