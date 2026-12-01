
#include <assert.h>
#include <stdio.h>

#include "safety_mgr.h"
#include "dvfs_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "sim_hw.h"
#include "hal.h"
#include "soc_regs.h"

static void setup(void)
{
    sim_hw_reset();

    dvfs_init();

    safety_init();

    assert(safety_start());
}

static void test_startup(void)
{
    setup();

    assert(safety_get_state() ==
           SYS_STATE_NORMAL);

    assert(safety_performance_allowed());

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    printf("[PASS] Safety startup verification\n");
}

static void test_no_fault(void)
{
    setup();

    safety_report_fault(FAULT_NONE);

    assert(safety_get_state() ==
           SYS_STATE_NORMAL);

    printf("[PASS] No-fault handling\n");
}

static void test_degraded_state(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    safety_report_fault(FAULT_PLL_TIMEOUT);

    assert(safety_get_state() ==
           SYS_STATE_DEGRADED);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    assert(!safety_performance_allowed());

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] Degraded state entry\n");
}

static void test_safe_state(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    safety_report_fault(FAULT_PLL_HW);

    assert(safety_get_state() ==
           SYS_STATE_SAFE);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    assert((hal_read32(PLL_CTRL_REG) &
            PLL_CTRL_ENABLE) == 0U);

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] Safe state entry\n");
}

static void test_fault_snapshot(void)
{
    safety_fault_record_t record;

    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    safety_report_fault(FAULT_PLL_HW);

    assert(safety_get_fault_record(&record));

    assert(record.first_fault == FAULT_PLL_HW);

    assert(record.frequency_hz ==
           1200000000ULL);

    assert(record.voltage_mv == 1000U);

    assert(record.fault_count == 1U);

    printf("[PASS] First-fault snapshot\n");
}

static void test_fault_latching(void)
{
    setup();

    safety_report_fault(FAULT_PLL_HW);

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_FAULT_LATCHED);

    assert(!safety_performance_allowed());

    assert(!safety_start());

    printf("[PASS] Performance request blocking\n");
}

static void test_fault_severity(void)
{
    safety_fault_record_t record;

    setup();

    safety_report_fault(FAULT_PLL_HW);

    safety_report_fault(FAULT_PLL_TIMEOUT);

    assert(safety_get_state() ==
           SYS_STATE_SAFE);

    assert(safety_get_fault_record(&record));

    assert(record.first_fault == FAULT_PLL_HW);

    assert(record.latest_fault ==
           FAULT_PLL_TIMEOUT);

    assert(record.fault_count == 2U);

    printf("[PASS] Fault severity preservation\n");
}

static void test_mux_failure_escalation(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    sim_hw_inject_mux_failure(true);

    safety_report_fault(FAULT_PLL_HW);

    assert(safety_get_state() ==
           SYS_STATE_ESCALATION);

    assert((hal_read32(CLK_GATE_REG) &
            CLK_GATE_ENABLE) == 0U);

    assert(clock_get_frequency_hz() == 0ULL);

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] Failed fallback escalation\n");
}

static void test_pmic_fault_escalation(void)
{
    setup();

    sim_hw_inject_pmic_fault(true);

    safety_poll();

    assert(safety_get_state() ==
           SYS_STATE_ESCALATION);

    assert(clock_get_frequency_hz() == 0ULL);

    printf("[PASS] PMIC fault escalation\n");
}

static void test_critical_temperature(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    safety_report_fault(FAULT_CRITICAL_TEMP);

    assert(safety_get_state() ==
           SYS_STATE_ESCALATION);

    assert(clock_get_frequency_hz() == 0ULL);

    printf("[PASS] Critical temperature response\n");
}

static void test_periodic_supervision(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    sim_hw_inject_pll_fault(true);

    safety_poll();
    safety_fault_record_t record;

    assert(safety_get_fault_record(&record));

    assert(record.first_fault == FAULT_PLL_HW);

    assert((record.pll_error & PLL_ERROR_FAULT)
           != 0U);

    assert(safety_get_state() ==
           SYS_STATE_SAFE);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    printf("[PASS] Runtime PLL fault detection\n");
}

static void test_repeated_fault(void)
{
    setup();

    safety_report_fault(FAULT_PLL_HW);

    safety_report_fault(FAULT_PLL_HW);

    assert(safety_get_state() ==
           SYS_STATE_SAFE);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] Repeated fault containment\n");
}

int main(void)
{
    printf("=== Safety Manager Verification ===\n\n");

    test_startup();
    test_no_fault();
    test_degraded_state();
    test_safe_state();
    test_fault_snapshot();
    test_fault_latching();
    test_fault_severity();
    test_mux_failure_escalation();
    test_pmic_fault_escalation();
    test_critical_temperature();
    test_periodic_supervision();
    test_repeated_fault();

    printf("\nAll 12 safety test groups passed.\n");

    return 0;
}
