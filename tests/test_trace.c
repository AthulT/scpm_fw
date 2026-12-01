
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "trace.h"
#include "sim_hw.h"
#include "dvfs_mgr.h"
#include "safety_mgr.h"
#include "thermal_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"

static void setup(void)
{
    sim_hw_reset();
    dvfs_init();
    safety_init();
    thermal_init();

    assert(safety_start());
}

static size_t find_event(
    trace_event_id_t event,
    uint64_t value)
{
    trace_entry_t entry;

    size_t i;

    for (i = 0U;
         i < trace_get_count();
         i++)
    {
        assert(trace_get_entry(i, &entry));

        if ((entry.event == event) &&
            (entry.value == value))
        {
            return i;
        }
    }

    return SIZE_MAX;
}

static void test_trace_recording(void)
{
    trace_entry_t entry;

    trace_reset();

    assert(trace_record(
        TRACE_PLL_ENABLE, 1U));

    assert(trace_record(
        TRACE_PLL_LOCK, 1U));

    assert(trace_get_count() == 2U);

    assert(trace_get_entry(0U, &entry));

    assert(entry.sequence == 0U);

    assert(entry.event == TRACE_PLL_ENABLE);

    assert(entry.value == 1U);

    assert(trace_get_entry(1U, &entry));

    assert(entry.sequence == 1U);

    assert(entry.event == TRACE_PLL_LOCK);

    assert(!trace_has_overflow());

    printf("[PASS] Trace event recording\n");
}

static void test_invalid_parameters(void)
{
    trace_entry_t entry;

    trace_reset();

    assert(!trace_record(
        TRACE_EVENT_COUNT, 0U));

    assert(!trace_get_entry(0U, &entry));

    assert(!trace_get_entry(0U, NULL));

    assert(trace_get_count() == 0U);

    assert(strcmp(
        trace_event_name(TRACE_EVENT_COUNT),
        "UNKNOWN") == 0);

    printf("[PASS] Trace parameter validation\n");
}

static void test_trace_overflow(void)
{
    size_t i;

    trace_entry_t entry;

    trace_reset();

    for (i = 0U; i < TRACE_CAPACITY; i++)
    {
        assert(trace_record(
            TRACE_TEMPERATURE,
            (uint64_t)i));
    }

    assert(!trace_has_overflow());

    assert(!trace_record(
        TRACE_TEMPERATURE, 999U));

    assert(trace_has_overflow());

    assert(trace_get_count() ==
           TRACE_CAPACITY);

    assert(trace_get_entry(0U, &entry));

    assert(entry.value == 0U);

    assert(trace_get_entry(
        TRACE_CAPACITY - 1U, &entry));

    assert(entry.value ==
           TRACE_CAPACITY - 1U);

    trace_reset();

    assert(!trace_has_overflow());

    assert(trace_get_count() == 0U);

    printf("[PASS] Trace overflow containment\n");
}

static void test_upward_transition_order(void)
{
    size_t voltage_index;
    size_t frequency_index;

    setup();

    assert(dvfs_set_opp(DVFS_OPP_LOW)
           == DVFS_SUCCESS);

    trace_reset();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    voltage_index = find_event(
        TRACE_VOLTAGE_ACTUAL, 1000U);

    frequency_index = find_event(
        TRACE_FREQUENCY, 1200000000ULL);

    assert(voltage_index != SIZE_MAX);

    assert(frequency_index != SIZE_MAX);

    assert(voltage_index < frequency_index);

    assert(!trace_has_overflow());

    assert(sim_hw_get_safety_violations()
           == 0U);

    printf("[PASS] Voltage before frequency\n");
}

static void test_downward_transition_order(void)
{
    size_t voltage_index;
    size_t frequency_index;

    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    trace_reset();

    assert(dvfs_set_opp(DVFS_OPP_LOW)
           == DVFS_SUCCESS);

    frequency_index = find_event(
        TRACE_FREQUENCY, 400000000ULL);

    voltage_index = find_event(
        TRACE_VOLTAGE_ACTUAL, 800U);

    assert(frequency_index != SIZE_MAX);

    assert(voltage_index != SIZE_MAX);

    assert(frequency_index < voltage_index);

    assert(!trace_has_overflow());

    assert(sim_hw_get_safety_violations()
           == 0U);

    printf("[PASS] Frequency before voltage\n");
}

static void test_pll_lock_before_selection(void)
{
    size_t lock_index;
    size_t source_index;

    setup();

    trace_reset();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    lock_index = find_event(
        TRACE_PLL_LOCK, 1U);

    source_index = find_event(
        TRACE_CLOCK_SOURCE, 1U);

    assert(lock_index != SIZE_MAX);

    assert(source_index != SIZE_MAX);

    assert(lock_index < source_index);

    assert(!trace_has_overflow());

    printf("[PASS] PLL lock before clock selection\n");
}

static void test_failed_voltage_transition(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_LOW)
           == DVFS_SUCCESS);

    trace_reset();

    sim_hw_inject_pmic_timeout(true);

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_PMIC_ERROR);

    assert(find_event(
        TRACE_FREQUENCY,
        1200000000ULL) == SIZE_MAX);

    assert(find_event(
        TRACE_VOLTAGE_ACTUAL,
        1000U) == SIZE_MAX);

    assert(!trace_has_overflow());

    printf("[PASS] Failed voltage prevents boost\n");
}

static void test_runtime_fault_trace(void)
{
    size_t error_index;
    size_t oscillator_index;
    size_t disable_index;

    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    trace_reset();

    sim_hw_inject_pll_fault(true);

    safety_poll();

    error_index = find_event(
        TRACE_PLL_ERROR, 1U);

    oscillator_index = find_event(
        TRACE_CLOCK_SOURCE, 0U);

    disable_index = find_event(
        TRACE_PLL_ENABLE, 0U);

    assert(error_index != SIZE_MAX);

    assert(oscillator_index != SIZE_MAX);

    assert(disable_index != SIZE_MAX);

    assert(error_index < oscillator_index);

    assert(oscillator_index < disable_index);

    assert(!trace_has_overflow());

    assert(!safety_performance_allowed());

    printf("[PASS] Fault containment ordering\n");
}

int main(void)
{
    printf("=== Event Trace Verification ===\n\n");

    test_trace_recording();
    test_invalid_parameters();
    test_trace_overflow();

    test_upward_transition_order();
    test_downward_transition_order();

    test_pll_lock_before_selection();

    test_failed_voltage_transition();

    test_runtime_fault_trace();

    printf("\nAll 8 trace test groups passed.\n");

    return 0;
}
