
#include <assert.h>
#include <stdio.h>

#include "pmic.h"
#include "hal.h"
#include "soc_regs.h"
#include "sim_hw.h"

static void test_boot_voltage(void)
{
    sim_hw_reset();

    assert(pmic_get_voltage_mv() == 800U);

    printf("[PASS] Safe boot voltage\n");
}

static void test_voltage_increase(void)
{
    sim_hw_reset();

    assert(pmic_set_voltage_mv(1000U, 10U)
           == PMIC_SUCCESS);

    assert(pmic_get_voltage_mv() == 1000U);

    printf("[PASS] Voltage increase\n");
}

static void test_voltage_decrease(void)
{
    sim_hw_reset();

    assert(pmic_set_voltage_mv(1000U, 10U)
           == PMIC_SUCCESS);

    assert(pmic_set_voltage_mv(800U, 10U)
           == PMIC_SUCCESS);

    assert(pmic_get_voltage_mv() == 800U);

    printf("[PASS] Voltage decrease\n");
}

static void test_invalid_parameters(void)
{
    sim_hw_reset();

    assert(pmic_set_voltage_mv(699U, 10U)
           == PMIC_INVALID_PARAM);

    assert(pmic_set_voltage_mv(1101U, 10U)
           == PMIC_INVALID_PARAM);

    assert(pmic_set_voltage_mv(900U, 0U)
           == PMIC_INVALID_PARAM);

    assert(pmic_get_voltage_mv() == 800U);

    assert((hal_read32(PMIC_TARGET_REG) &
            PMIC_VOLT_MASK) == 800U);

    printf("[PASS] Invalid voltage requests\n");
}

static void test_voltage_timeout(void)
{
    sim_hw_reset();

    sim_hw_inject_pmic_timeout(true);

    assert(pmic_set_voltage_mv(1000U, 10U)
           == PMIC_TIMEOUT);

    assert(pmic_get_voltage_mv() == 800U);

    printf("[PASS] Voltage stabilization timeout\n");
}

static void test_hardware_fault(void)
{
    sim_hw_reset();

    sim_hw_inject_pmic_fault(true);

    assert(pmic_set_voltage_mv(1000U, 10U)
           == PMIC_HW_ERROR);

    assert(pmic_get_voltage_mv() == 800U);

    assert((hal_read32(PMIC_ERROR_REG) &
            PMIC_ERROR_FAULT) != 0U);

    printf("[PASS] PMIC hardware fault\n");
}

static void test_timeout_boundary(void)
{
    sim_hw_reset();

    assert(pmic_set_voltage_mv(900U, 2U)
           == PMIC_TIMEOUT);

    sim_hw_reset();

    assert(pmic_set_voltage_mv(900U, 3U)
           == PMIC_SUCCESS);

    assert(pmic_get_voltage_mv() == 900U);

    printf("[PASS] PMIC timeout boundary\n");
}

static void test_latched_fault(void)
{
    sim_hw_reset();

    sim_hw_inject_pmic_fault(true);

    assert(pmic_set_voltage_mv(1000U, 10U)
           == PMIC_HW_ERROR);

    sim_hw_inject_pmic_fault(false);

    assert(pmic_set_voltage_mv(900U, 10U)
           == PMIC_HW_ERROR);

    assert(pmic_get_voltage_mv() == 800U);

    printf("[PASS] Latched fault protection\n");
}

int main(void)
{
    printf("=== PMIC Verification Suite ===\n\n");

    test_boot_voltage();
    test_voltage_increase();
    test_voltage_decrease();
    test_invalid_parameters();
    test_voltage_timeout();
    test_hardware_fault();
    test_timeout_boundary();
    test_latched_fault();

    printf("\nAll 8 PMIC test groups passed.\n");

    return 0;
}
