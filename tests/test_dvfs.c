
#include <assert.h>
#include <stdio.h>
#include <stddef.h>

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
}

static void test_boot_state(void)
{
    dvfs_opp_id_t opp;

    setup();

    assert(dvfs_get_state() == DVFS_STATE_BOOT);

    assert(!dvfs_get_current_opp(&opp));

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    assert(pmic_get_voltage_mv() == 800U);

    printf("[PASS] DVFS boot state\n");
}

static void test_upward_transition(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_LOW)
           == DVFS_SUCCESS);

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    assert(clock_get_frequency_hz() ==
           1200000000ULL);

    assert(pmic_get_voltage_mv() == 1000U);

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] Safe upward transition\n");
}

static void test_downward_transition(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    assert(dvfs_set_opp(DVFS_OPP_LOW)
           == DVFS_SUCCESS);

    assert(clock_get_frequency_hz() ==
           400000000ULL);

    assert(pmic_get_voltage_mv() == 800U);

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] Safe downward transition\n");
}

static void test_all_opp_transitions(void)
{
    uint32_t from;
    uint32_t to;

    for (from = 0U;
         from < (uint32_t)DVFS_OPP_COUNT;
         from++)
    {
        for (to = 0U;
             to < (uint32_t)DVFS_OPP_COUNT;
             to++)
        {
            setup();

            assert(dvfs_set_opp(
                (dvfs_opp_id_t)from)
                == DVFS_SUCCESS);

            assert(dvfs_set_opp(
                (dvfs_opp_id_t)to)
                == DVFS_SUCCESS);

            assert(sim_hw_get_safety_violations()
                   == 0U);
        }
    }

    printf("[PASS] All 9 OPP combinations\n");
}

static void test_invalid_request(void)
{
    dvfs_opp_id_t opp;

    setup();

    assert(dvfs_set_opp(DVFS_OPP_NOMINAL)
           == DVFS_SUCCESS);

    assert(dvfs_set_opp(DVFS_OPP_COUNT)
           == DVFS_INVALID_PARAM);

    assert(dvfs_get_current_opp(&opp));

    assert(opp == DVFS_OPP_NOMINAL);

    assert(!dvfs_get_current_opp(NULL));

    assert(clock_get_frequency_hz() ==
           800000000ULL);

    printf("[PASS] Invalid request handling\n");
}

static void test_pmic_failure(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_LOW)
           == DVFS_SUCCESS);

    sim_hw_inject_pmic_timeout(true);

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_PMIC_ERROR);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    assert(pmic_get_voltage_mv() == 800U);

    assert(dvfs_get_state() == DVFS_STATE_FAULT);

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] PMIC failure containment\n");
}

static void test_pll_failure(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_LOW)
           == DVFS_SUCCESS);

    sim_hw_inject_lock_timeout(true);

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_CLOCK_ERROR);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    assert(pmic_get_voltage_mv() == 1000U);

    assert(dvfs_get_state() == DVFS_STATE_FAULT);

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] PLL failure containment\n");
}

static void test_downward_pmic_failure(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    sim_hw_inject_pmic_timeout(true);

    assert(dvfs_set_opp(DVFS_OPP_LOW)
           == DVFS_PMIC_ERROR);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    assert(pmic_get_voltage_mv() == 1000U);

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] Downward PMIC failure\n");
}

static void test_fault_latching(void)
{
    setup();

    sim_hw_inject_lock_timeout(true);

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_CLOCK_ERROR);

    sim_hw_inject_lock_timeout(false);

    assert(dvfs_set_opp(DVFS_OPP_LOW)
           == DVFS_FAULT_LATCHED);

    assert(dvfs_get_state() == DVFS_STATE_FAULT);

    printf("[PASS] Fault latching\n");
}

static void test_safety_monitor(void)
{
    setup();

    /*
     * Intentionally bypass DVFS and request
     * 1200 MHz at the boot voltage of 800 mV.
     */
    assert(clock_configure_pll(60U, 1U, 10U)
           == CLK_SUCCESS);

    assert(sim_hw_get_safety_violations() > 0U);

    printf("[PASS] Unsafe sequencing detected\n");
}

int main(void)
{
    printf("=== DVFS Verification Suite ===\n\n");

    test_boot_state();
    test_upward_transition();
    test_downward_transition();
    test_all_opp_transitions();
    test_invalid_request();
    test_pmic_failure();
    test_pll_failure();
    test_downward_pmic_failure();
    test_fault_latching();
    test_safety_monitor();

    printf("\nAll 10 DVFS test groups passed.\n");

    return 0;
}
