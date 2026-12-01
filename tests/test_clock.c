
#include <assert.h>
#include <stdio.h>

#include "clock_mgr.h"
#include "sim_hw.h"
#include "soc_regs.h"
#include "hal.h"

static void test_boot_clock(void)
{
    sim_hw_reset();

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    printf("[PASS] Safe boot clock\n");
}

static void test_frequency_transition(void)
{
    sim_hw_reset();

    assert(clock_configure_pll(40U, 1U, 10U)
           == CLK_SUCCESS);

    assert(clock_get_frequency_hz() ==
           800000000ULL);

    assert(clock_configure_pll(40U, 2U, 10U)
           == CLK_SUCCESS);

    assert(clock_get_frequency_hz() ==
           400000000ULL);

    printf("[PASS] Frequency transitions\n");
}

static void test_invalid_parameters(void)
{
    sim_hw_reset();

    assert(clock_configure_pll(40U, 1U, 10U)
           == CLK_SUCCESS);

    assert(clock_configure_pll(0U, 1U, 10U)
           == CLK_INVALID_PARAM);

    assert(clock_configure_pll(40U, 0U, 10U)
           == CLK_INVALID_PARAM);

    assert(clock_configure_pll(40U, 1U, 0U)
           == CLK_INVALID_PARAM);

    assert(clock_get_frequency_hz() ==
           800000000ULL);

    printf("[PASS] Invalid requests preserve state\n");
}

static void test_unavailable_pll(void)
{
    sim_hw_reset();

    assert(clock_set_source(CLK_SOURCE_PLL)
           == CLK_SOURCE_NOT_READY);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    printf("[PASS] Unavailable PLL rejected\n");
}

static void test_timeout_fallback(void)
{
    sim_hw_reset();

    assert(clock_configure_pll(40U, 2U, 10U)
           == CLK_SUCCESS);

    sim_hw_inject_lock_timeout(true);

    assert(clock_configure_pll(50U, 1U, 10U)
           == CLK_PLL_TIMEOUT);

    assert((hal_read32(CLK_MUX_REG) &
            CLK_MUX_MASK) == CLK_MUX_OSC);

    assert((hal_read32(PLL_CTRL_REG) &
            PLL_CTRL_ENABLE) == 0U);

    assert(clock_get_frequency_hz() ==
           10000000ULL);

    printf("[PASS] PLL timeout fallback\n");
}

static void test_hardware_fault_fallback(void)
{
    sim_hw_reset();

    assert(clock_configure_pll(40U, 1U, 10U)
           == CLK_SUCCESS);

    sim_hw_inject_pll_fault(true);

    assert(clock_configure_pll(50U, 1U, 10U)
           == CLK_HW_ERROR);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    assert((hal_read32(PLL_CTRL_REG) &
            PLL_CTRL_ENABLE) == 0U);

    printf("[PASS] Hardware fault fallback\n");
}

static void test_clock_gate(void)
{
    sim_hw_reset();

    clock_set_gate(false);

    assert(clock_get_frequency_hz() == 0ULL);

    clock_set_gate(true);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    printf("[PASS] Clock gate control\n");
}

static void test_frequency_overflow(void)
{
    sim_hw_reset();

    assert(clock_configure_pll(255U, 1U, 10U)
           == CLK_SUCCESS);

    assert(clock_get_frequency_hz() ==
           5100000000ULL);

    printf("[PASS] 64-bit frequency calculation\n");
}

static void test_mux_write_failure(void)
{
    sim_hw_reset();

    sim_hw_inject_mux_failure(true);

    assert(clock_configure_pll(40U, 1U, 10U)
           == CLK_HW_ERROR);

    assert((hal_read32(CLK_MUX_REG) &
            CLK_MUX_MASK) == CLK_MUX_OSC);

    assert((hal_read32(PLL_CTRL_REG) &
            PLL_CTRL_ENABLE) == 0U);

    assert(clock_get_frequency_hz() ==
           20000000ULL);

    printf("[PASS] Clock mux write failure detection\n");
}
int main(void)
{
    printf("=== Clock Manager Verification ===\n\n");

    test_boot_clock();
    test_frequency_transition();
    test_invalid_parameters();
    test_unavailable_pll();
    test_timeout_fallback();
    test_hardware_fault_fallback();
    test_clock_gate();
    test_frequency_overflow();
    test_mux_write_failure();

    printf("\nAll 9 clock test groups passed.\n");

    return 0;
}
