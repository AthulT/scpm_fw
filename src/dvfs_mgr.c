#include <stddef.h>
#include "dvfs_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "hal.h"
#include "soc_regs.h"

#define DVFS_PLL_TIMEOUT  (10U)
#define DVFS_PMIC_TIMEOUT (10U)

typedef struct
{
    uint64_t frequency_hz;
    uint32_t voltage_mv;
    uint32_t multiplier;
    uint32_t divider;

} dvfs_opp_t;

static const dvfs_opp_t g_opp_table[DVFS_OPP_COUNT] =
{
    [DVFS_OPP_LOW] =
        {400000000ULL, 800U, 40U, 2U},

    [DVFS_OPP_NOMINAL] =
        {800000000ULL, 900U, 40U, 1U},

    [DVFS_OPP_HIGH] =
        {1200000000ULL, 1000U, 60U, 1U}
};

static dvfs_state_t g_state = DVFS_STATE_BOOT;

static dvfs_opp_id_t g_current_opp = DVFS_OPP_COUNT;

void dvfs_init(void)
{
    g_state = DVFS_STATE_BOOT;

    g_current_opp = DVFS_OPP_COUNT;
}

dvfs_state_t dvfs_get_state(void)
{
    return g_state;
}

bool dvfs_get_current_opp(dvfs_opp_id_t *opp)
{
    if (opp == NULL)
    {
        return false;
    }

    if (g_state != DVFS_STATE_IDLE)
    {
        return false;
    }

    *opp = g_current_opp;

    return true;
}

static dvfs_status_t dvfs_handle_failure(
    dvfs_status_t reason)
{
    g_state = DVFS_STATE_FAULT;

    g_current_opp = DVFS_OPP_COUNT;

    /* Switch away from the PLL */
    if (clock_set_source(CLK_SOURCE_OSC)
        != CLK_SUCCESS)
    {
        clock_set_gate(false);

        return DVFS_FALLBACK_FAILED;
    }

    /* Verify oscillator selection */
    if ((hal_read32(CLK_MUX_REG) &
         CLK_MUX_MASK) != CLK_MUX_OSC)
    {
        clock_set_gate(false);

        return DVFS_FALLBACK_FAILED;
    }

    /* PLL is no longer selected */
    hal_clear_bits(PLL_CTRL_REG,
                   PLL_CTRL_ENABLE);

    /* Establish deterministic fallback clock */
    if (clock_set_divider(1U) != CLK_SUCCESS)
    {
        clock_set_gate(false);

        return DVFS_FALLBACK_FAILED;
    }

    /* Verify fallback configuration */
    if (((hal_read32(CLK_DIV_REG) &
          CLK_DIV_MASK) != 1U) ||
        ((hal_read32(PLL_CTRL_REG) &
          PLL_CTRL_ENABLE) != 0U))
    {
        clock_set_gate(false);

        return DVFS_FALLBACK_FAILED;
    }

    return reason;
}

dvfs_status_t dvfs_set_opp(dvfs_opp_id_t opp)
{
    const dvfs_opp_t *target;

    uint32_t current_voltage;

    pmic_status_t pmic_result;

    clk_status_t clock_result;

    /* Reject invalid OPP identifiers */
    if ((uint32_t)opp >= (uint32_t)DVFS_OPP_COUNT)
    {
        return DVFS_INVALID_PARAM;
    }

    /* Reject requests after a latched fault */
    if (g_state == DVFS_STATE_FAULT)
    {
        return DVFS_FAULT_LATCHED;
    }

    target = &g_opp_table[opp];

    g_state = DVFS_STATE_TRANSITION;

    /* Read actual hardware voltage */
    current_voltage = pmic_get_voltage_mv();

    /* Verify the current supply state */
    if ((current_voltage < PMIC_VOLT_MIN_MV) ||
        (current_voltage > PMIC_VOLT_MAX_MV) ||
        ((hal_read32(PMIC_ERROR_REG) &
          PMIC_ERROR_FAULT) != 0U) ||
        ((hal_read32(PMIC_STATUS_REG) &
          PMIC_STATUS_READY) == 0U))
    {
        return dvfs_handle_failure(
            DVFS_PMIC_ERROR);
    }

    /* Re-read after checking stabilization */
    current_voltage = pmic_get_voltage_mv();

    /*
     * PHASE 1:
     * Raise voltage before increasing frequency.
     */
    if (target->voltage_mv > current_voltage)
    {
        pmic_result = pmic_set_voltage_mv(
            target->voltage_mv,
            DVFS_PMIC_TIMEOUT);

        if (pmic_result != PMIC_SUCCESS)
        {
            return dvfs_handle_failure(
                DVFS_PMIC_ERROR);
        }
    }

    /*
     * PHASE 2:
     * Configure the target clock frequency.
     */
    clock_result = clock_configure_pll(
        target->multiplier,
        target->divider,
        DVFS_PLL_TIMEOUT);

    if (clock_result != CLK_SUCCESS)
    {
        return dvfs_handle_failure(
            DVFS_CLOCK_ERROR);
    }

    /* Verify the resulting clock frequency */
    if (clock_get_frequency_hz() !=
        target->frequency_hz)
    {
        return dvfs_handle_failure(
            DVFS_CLOCK_ERROR);
    }

    /*
     * PHASE 3:
     * Lower voltage only after frequency
     * has been successfully configured.
     */
    if (target->voltage_mv <
        pmic_get_voltage_mv())
    {
        pmic_result = pmic_set_voltage_mv(
            target->voltage_mv,
            DVFS_PMIC_TIMEOUT);

        if (pmic_result != PMIC_SUCCESS)
        {
            return dvfs_handle_failure(
                DVFS_PMIC_ERROR);
        }
    }

    /* Final voltage verification */
    if (pmic_get_voltage_mv() !=
        target->voltage_mv)
    {
        return dvfs_handle_failure(
            DVFS_PMIC_ERROR);
    }

    /* Commit the new operating point */
    g_current_opp = opp;

    g_state = DVFS_STATE_IDLE;

    return DVFS_SUCCESS;
}
void dvfs_latch_fault(void)
{
    g_state = DVFS_STATE_FAULT;

    g_current_opp = DVFS_OPP_COUNT;
}
