#include <assert.h>
#include <stdio.h>

#include "pll.h"
#include "hal.h"
#include "soc_regs.h"
#include "sim_hw.h"

static void test_pll_success(void)
{
    sim_hw_reset();

    assert(pll_init(40U, 10U) == PLL_SUCCESS);

    assert((hal_read32(PLL_CTRL_REG) &
            PLL_CTRL_ENABLE) != 0U);

    assert((hal_read32(PLL_STATUS_REG) &
            PLL_STATUS_LOCK) != 0U);

    assert((hal_read32(PLL_CONFIG_REG) &
            PLL_CONFIG_MULT) == 40U);

    printf("[PASS] Normal PLL initialization\n");
}

static void test_pll_invalid_params(void)
{
    sim_hw_reset();

    assert(pll_init(0U, 10U) ==
           PLL_INVALID_PARAM);

    assert(pll_init(256U, 10U) ==
           PLL_INVALID_PARAM);

    assert(pll_init(40U, 0U) ==
           PLL_INVALID_PARAM);

    assert(hal_read32(PLL_CTRL_REG) == 0U);
    assert(hal_read32(PLL_CONFIG_REG) == 0U);

    printf("[PASS] Invalid parameter handling\n");
}

static void test_pll_timeout(void)
{
    sim_hw_reset();

    sim_hw_inject_lock_timeout(true);

    assert(pll_init(40U, 10U) ==
           PLL_TIMEOUT);

    assert((hal_read32(PLL_CTRL_REG) &
            PLL_CTRL_ENABLE) == 0U);

    assert((hal_read32(PLL_STATUS_REG) &
            PLL_STATUS_LOCK) == 0U);

    printf("[PASS] PLL timeout and cleanup\n");
}
static void test_pll_hw_fault(void)
{
    sim_hw_reset();

    sim_hw_inject_pll_fault(true);

    assert(pll_init(40U, 10U) ==
           PLL_HW_ERROR);

    assert((hal_read32(PLL_CTRL_REG) &
            PLL_CTRL_ENABLE) == 0U);

    assert((hal_read32(PLL_ERROR_REG) &
            PLL_ERROR_FAULT) != 0U);

    printf("[PASS] Hardware fault handling\n");
}
static void test_pll_bit_preservation(void)
{
    sim_hw_reset();

    hal_write32(PLL_CONFIG_REG, 0xABCD1200U);
    hal_write32(PLL_CTRL_REG, 0x00000080U);

    assert(pll_init(40U, 10U) ==
           PLL_SUCCESS);

    assert(hal_read32(PLL_CONFIG_REG) ==
           0xABCD1228U);

    assert(hal_read32(PLL_CTRL_REG) ==
           0x00000081U);

    printf("[PASS] Register bit preservation\n");
}
static void test_pll_timeout_boundary(void)
{
    sim_hw_reset();

    assert(pll_init(40U, 3U) == PLL_TIMEOUT);

    sim_hw_reset();

    assert(pll_init(40U, 4U) == PLL_SUCCESS);

    printf("[PASS] Timeout boundary handling\n");
}
int main(void)
{
    printf("=== PLL Verification Suite ===\n\n");

    test_pll_success();
    test_pll_invalid_params();
    test_pll_timeout();
    test_pll_hw_fault();
    test_pll_bit_preservation();
    test_pll_timeout_boundary();

    printf("\nAll 6 test groups passed.\n");

    return 0;
}

