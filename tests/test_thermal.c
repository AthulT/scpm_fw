
#include <assert.h>
#include <stdio.h>

#include "thermal_mgr.h"
#include "temp_sensor.h"
#include "sim_hw.h"
#include "safety_mgr.h"
#include "dvfs_mgr.h"
#include "clock_mgr.h"
#include "ipc.h"

static void setup(void)
{
    sim_hw_reset();
    dvfs_init();
    safety_init();
    thermal_init();

    assert(safety_start());
}

static void set_temperature(uint32_t value)
{
    sim_hw_set_temperature_mc(value);

    thermal_poll();
}

static void test_sensor(void)
{
    uint32_t temperature = 0U;

    setup();

    assert(temp_read_mc(&temperature)
           == TEMP_SUCCESS);

    assert(temperature == 25000U);

    assert(temp_read_mc(NULL)
           == TEMP_INVALID_PARAM);

    sim_hw_set_temperature_mc(200000U);

    assert(temp_read_mc(&temperature)
           == TEMP_OUT_OF_RANGE);

    assert(temperature == 25000U);

    printf("[PASS] Temperature sensor validation\n");
}

static void test_normal_temperature(void)
{
    setup();

    set_temperature(84999U);

    assert(thermal_get_state()
           == THERMAL_STATE_NORMAL);

    assert(thermal_opp_allowed(DVFS_OPP_HIGH));

    printf("[PASS] Normal thermal operation\n");
}

static void test_throttling(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    set_temperature(85000U);

    assert(thermal_get_state()
           == THERMAL_STATE_THROTTLED);

    assert(clock_get_frequency_hz()
           == 800000000ULL);

    assert(!thermal_opp_allowed(DVFS_OPP_HIGH));

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] Automatic thermal throttling\n");
}

static void test_severe_temperature(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    set_temperature(95000U);

    assert(thermal_get_state()
           == THERMAL_STATE_SEVERE);

    assert(clock_get_frequency_hz()
           == 400000000ULL);

    assert(!thermal_opp_allowed(
        DVFS_OPP_NOMINAL));

    printf("[PASS] Severe thermal throttling\n");
}

static void test_hysteresis(void)
{
    setup();

    set_temperature(95000U);
    set_temperature(92000U);

    assert(thermal_get_state()
           == THERMAL_STATE_SEVERE);

    set_temperature(90000U);

    assert(thermal_get_state()
           == THERMAL_STATE_THROTTLED);

    set_temperature(82000U);

    assert(thermal_get_state()
           == THERMAL_STATE_THROTTLED);

    set_temperature(80000U);

    assert(thermal_get_state()
           == THERMAL_STATE_NORMAL);

    printf("[PASS] Thermal hysteresis\n");
}

static void test_no_automatic_boost(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    set_temperature(95000U);

    assert(clock_get_frequency_hz()
           == 400000000ULL);

    set_temperature(75000U);

    assert(thermal_get_state()
           == THERMAL_STATE_NORMAL);

    assert(clock_get_frequency_hz()
           == 400000000ULL);

    printf("[PASS] No unintended performance boost\n");
}

static void test_critical_temperature(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    set_temperature(105000U);

    assert(thermal_get_state()
           == THERMAL_STATE_CRITICAL);

    assert(!safety_performance_allowed());

    assert(!thermal_opp_allowed(DVFS_OPP_LOW));

    set_temperature(25000U);

    assert(thermal_get_state()
           == THERMAL_STATE_CRITICAL);

    assert(!safety_performance_allowed());

    printf("[PASS] Critical thermal containment\n");
}

static void test_sensor_fault(void)
{
    setup();

    sim_hw_inject_temp_fault(true);

    thermal_poll();

    assert(thermal_get_state()
           == THERMAL_STATE_CRITICAL);

    assert(!safety_performance_allowed());

    printf("[PASS] Temperature sensor fault handling\n");
}

static void test_ipc_restriction(void)
{
    const ipc_request_t request =
    {
        IPC_PROTOCOL_VERSION,
        1U,
        MRQ_SET_OPP,
        DVFS_OPP_HIGH
    };

    ipc_response_t response;

    setup();

    /* No explicit thermal_poll() here */
    sim_hw_set_temperature_mc(85000U);

    assert(ipc_dispatch(&request, &response)
           == IPC_THERMAL_RESTRICTED);

    assert(clock_get_frequency_hz()
           == 20000000ULL);

    printf("[PASS] IPC thermal policy enforcement\n");
}

static void test_ipc_temperature(void)
{
    const ipc_request_t request =
    {
        IPC_PROTOCOL_VERSION,
        2U,
        MRQ_GET_TEMPERATURE,
        0U
    };

    ipc_response_t response;

    setup();

    sim_hw_set_temperature_mc(72000U);

    assert(ipc_dispatch(&request, &response)
           == IPC_SUCCESS);

    assert(response.data == 72000ULL);

    sim_hw_inject_temp_fault(true);

    assert(ipc_dispatch(&request, &response)
           == IPC_DATA_UNAVAILABLE);

    printf("[PASS] IPC temperature query\n");
}

static void test_throttling_failure(void)
{
    setup();

    assert(dvfs_set_opp(DVFS_OPP_HIGH)
           == DVFS_SUCCESS);

    sim_hw_inject_lock_timeout(true);

    set_temperature(95000U);

    assert(!safety_performance_allowed());

    printf("[PASS] Thermal throttling failure containment\n");
}

int main(void)
{
    printf("=== Thermal Verification Suite ===\n\n");

    test_sensor();
    test_normal_temperature();
    test_throttling();
    test_severe_temperature();
    test_hysteresis();
    test_no_automatic_boost();
    test_critical_temperature();
    test_sensor_fault();
    test_ipc_restriction();
    test_ipc_temperature();
    test_throttling_failure();

    printf("\nAll 11 thermal test groups passed.\n");

    return 0;
}
