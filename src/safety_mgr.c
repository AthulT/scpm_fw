
#include "safety_mgr.h"
#include "dvfs_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "hal.h"
#include "soc_regs.h"

#include <stddef.h>

static system_state_t g_system_state =
    SYS_STATE_BOOT;

static safety_fault_record_t g_fault_record;

void safety_init(void)
{
    g_system_state = SYS_STATE_BOOT;

    g_fault_record =
        (safety_fault_record_t){0};
}

system_state_t safety_get_state(void)
{
    return g_system_state;
}

bool safety_performance_allowed(void)
{
    return g_system_state == SYS_STATE_NORMAL;
}

bool safety_get_fault_record(
    safety_fault_record_t *record)
{
    if ((record == NULL) ||
        (g_fault_record.first_fault == FAULT_NONE))
    {
        return false;
    }

    *record = g_fault_record;

    return true;
}


static void safety_capture_fault(fault_id_t fault)
{
    if (g_fault_record.first_fault == FAULT_NONE)
    {
        g_fault_record.first_fault = fault;

        g_fault_record.pll_ctrl =
            hal_read32(PLL_CTRL_REG);

        g_fault_record.pll_status =
            hal_read32(PLL_STATUS_REG);

        g_fault_record.pll_error =
            hal_read32(PLL_ERROR_REG);

        g_fault_record.pmic_status =
            hal_read32(PMIC_STATUS_REG);

        g_fault_record.pmic_error =
            hal_read32(PMIC_ERROR_REG);

        g_fault_record.clock_mux =
            hal_read32(CLK_MUX_REG);

        g_fault_record.clock_divider =
            hal_read32(CLK_DIV_REG);

        g_fault_record.clock_gate =
            hal_read32(CLK_GATE_REG);

        g_fault_record.frequency_hz =
            clock_get_frequency_hz();

        g_fault_record.voltage_mv =
            pmic_get_voltage_mv();
    }

    g_fault_record.latest_fault = fault;

    /* Saturating counter */
    if (g_fault_record.fault_count < UINT32_MAX)
    {
        g_fault_record.fault_count++;
    }
}


static bool safety_force_fallback_clock(void)
{
    /* Switch to the independent oscillator */
    if (clock_set_source(CLK_SOURCE_OSC)
        != CLK_SUCCESS)
    {
        return false;
    }

    /* Confirm source selection */
    if ((hal_read32(CLK_MUX_REG) &
         CLK_MUX_MASK) != CLK_MUX_OSC)
    {
        return false;
    }

    /* Disable PLL only after switching away */
    hal_clear_bits(PLL_CTRL_REG,
                   PLL_CTRL_ENABLE);

    if (clock_set_divider(1U) != CLK_SUCCESS)
    {
        return false;
    }

    /* Verify final register configuration */
    if (((hal_read32(PLL_CTRL_REG) &
          PLL_CTRL_ENABLE) != 0U) ||
        ((hal_read32(CLK_DIV_REG) &
          CLK_DIV_MASK) != 1U))
    {
        return false;
    }

    /* Do not re-enable an already gated domain */
    if ((hal_read32(CLK_GATE_REG) &
         CLK_GATE_ENABLE) == 0U)
    {
        return false;
    }

    if (clock_get_frequency_hz() !=
        (uint64_t)PLL_REF_FREQ_HZ)
    {
        return false;
    }

    return true;
}

static bool safety_voltage_is_valid(void)
{
    uint32_t status;
    uint32_t voltage;

    status = hal_read32(PMIC_STATUS_REG);

    voltage = pmic_get_voltage_mv();

    if ((hal_read32(PMIC_ERROR_REG) &
         PMIC_ERROR_FAULT) != 0U)
    {
        return false;
    }

    if ((status & PMIC_STATUS_READY) == 0U)
    {
        return false;
    }

    if ((voltage < PMIC_SAFE_VOLT_MV) ||
        (voltage > PMIC_VOLT_MAX_MV))
    {
        return false;
    }

    return true;
}
static void safety_escalate(void)
{
    dvfs_latch_fault();

    /* Request managed domain clock shutdown */
    clock_set_gate(false);

    g_system_state = SYS_STATE_ESCALATION;
}

void safety_report_fault(fault_id_t fault)
{
    system_state_t requested_state;

    if (fault == FAULT_NONE)
    {
        return;
    }

    /* Unknown fault IDs are internal errors */
    if ((uint32_t)fault >=
        (uint32_t)FAULT_COUNT)
    {
        fault = FAULT_INTERNAL;
    }

    safety_capture_fault(fault);

    /* Prevent any further DVFS transitions */
    dvfs_latch_fault();

    /* Never downgrade an escalated state */
    if (g_system_state == SYS_STATE_ESCALATION)
    {
        clock_set_gate(false);

        return;
    }

    /* Critical thermal fault requires shutdown */
    if (fault == FAULT_CRITICAL_TEMP)
    {
        safety_escalate();

        return;
    }

    switch (fault)
    {
        case FAULT_PLL_TIMEOUT:
        case FAULT_OVERTEMP:

            requested_state = SYS_STATE_DEGRADED;
            break;

        default:

            requested_state = SYS_STATE_SAFE;
            break;
    }

    /* Never downgrade SAFE to DEGRADED */
    if (g_system_state == SYS_STATE_SAFE)
    {
        requested_state = SYS_STATE_SAFE;
    }

    if (!safety_force_fallback_clock())
    {
        safety_escalate();

        return;
    }

    if (!safety_voltage_is_valid())
    {
        safety_escalate();

        return;
    }

    g_system_state = requested_state;
}

void safety_poll(void)
{
    uint32_t pmic_status;
    uint32_t voltage;
    uint64_t frequency;
    uint32_t required_voltage;

    if (g_system_state == SYS_STATE_ESCALATION)
    {
        clock_set_gate(false);

        return;
    }

    if (g_system_state == SYS_STATE_BOOT)
    {
        return;
    }

    pmic_status = hal_read32(PMIC_STATUS_REG);

    if (((hal_read32(PMIC_ERROR_REG) &
          PMIC_ERROR_FAULT) != 0U) ||
        ((pmic_status & PMIC_STATUS_READY) == 0U))
    {
        safety_report_fault(FAULT_PMIC);

        return;
    }

    voltage = pmic_get_voltage_mv();

    if ((voltage < PMIC_SAFE_VOLT_MV) ||
        (voltage > PMIC_VOLT_MAX_MV))
    {
        safety_report_fault(FAULT_PMIC);

        return;
    }

    if ((hal_read32(CLK_MUX_REG) &
         CLK_MUX_MASK) == CLK_MUX_PLL)
    {
        uint32_t pll_status;
        uint32_t pll_error;
        uint32_t pll_ctrl;

        pll_ctrl = hal_read32(PLL_CTRL_REG);

        pll_status = hal_read32(PLL_STATUS_REG);

        pll_error = hal_read32(PLL_ERROR_REG);

        /* Hardware fault takes priority */
        if ((pll_error & PLL_ERROR_FAULT) != 0U)
        {
            safety_report_fault(FAULT_PLL_HW);

            return;
        }

        if (((pll_ctrl & PLL_CTRL_ENABLE) == 0U) ||
            ((pll_status & PLL_STATUS_LOCK) == 0U))
        {
            safety_report_fault(FAULT_CLOCK_CONFIG);

            return;
        }
    }
    frequency = clock_get_frequency_hz();

    if (frequency == 0ULL)
    {
        safety_report_fault(
            FAULT_CLOCK_CONFIG);

        return;
    }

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
        safety_report_fault(
            FAULT_SAFETY_VIOLATION);

        return;
    }

    if (voltage < required_voltage)
    {
        safety_report_fault(
            FAULT_SAFETY_VIOLATION);

        return;
    }

    if ((g_system_state == SYS_STATE_SAFE) ||
        (g_system_state == SYS_STATE_DEGRADED))
    {
        if ((frequency !=
             (uint64_t)PLL_REF_FREQ_HZ) ||
            ((hal_read32(PLL_CTRL_REG) &
              PLL_CTRL_ENABLE) != 0U))
        {
            safety_report_fault(
                FAULT_CLOCK_CONFIG);
        }
    }
}

bool safety_start(void)
{
    if (g_system_state != SYS_STATE_BOOT)
    {
        return false;
    }

    if (!safety_force_fallback_clock())
    {
        safety_report_fault(
            FAULT_CLOCK_CONFIG);

        return false;
    }

    if (!safety_voltage_is_valid())
    {
        safety_report_fault(FAULT_PMIC);

        return false;
    }

    g_system_state = SYS_STATE_NORMAL;

    return true;
}

