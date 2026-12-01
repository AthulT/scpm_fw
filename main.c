#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <inttypes.h>

#include "sim_hw.h"
#include "dvfs_mgr.h"
#include "safety_mgr.h"
#include "thermal_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "ipc.h"
#include "trace.h"

static uint32_t g_request_id = 1U;

static const char *system_state_name(
    system_state_t state)
{
    switch (state)
    {
        case SYS_STATE_BOOT:
            return "BOOT";

        case SYS_STATE_NORMAL:
            return "NORMAL";

        case SYS_STATE_DEGRADED:
            return "DEGRADED";

        case SYS_STATE_SAFE:
            return "SAFE";

        case SYS_STATE_ESCALATION:
            return "ESCALATION";

        default:
            return "UNKNOWN";
    }
}

static const char *thermal_state_name(
    thermal_state_t state)
{
    switch (state)
    {
        case THERMAL_STATE_NORMAL:
            return "NORMAL";

        case THERMAL_STATE_THROTTLED:
            return "THROTTLED";

        case THERMAL_STATE_SEVERE:
            return "SEVERE";

        case THERMAL_STATE_CRITICAL:
            return "CRITICAL";

        default:
            return "UNKNOWN";
    }
}

static void print_state(void)
{
    printf("System state  : %s\n",
           system_state_name(
               safety_get_state()));

    printf("Thermal state : %s\n",
           thermal_state_name(
               thermal_get_state()));

    printf("Frequency     : %" PRIu64 " MHz\n",
           clock_get_frequency_hz() /
           UINT64_C(1000000));
    printf("Voltage       : %" PRIu32 " mV\n",
           pmic_get_voltage_mv());

    printf("Performance   : %s\n",
           safety_performance_allowed()
           ? "ALLOWED" : "BLOCKED");
}

static bool verify(
    bool condition,
    const char *description)
{
    printf("[%s] %s\n",
           condition ? "PASS" : "FAIL",
           description);

    return condition;
}

static ipc_status_t send_request(
    uint32_t command,
    uint32_t argument,
    uint64_t *data)
{
    const ipc_request_t request =
    {
        IPC_PROTOCOL_VERSION,
        g_request_id,
        command,
        argument
    };

    ipc_response_t response = {0};

    ipc_status_t status;

    g_request_id++;

    printf("[IPC TX] ID=%" PRIu32
           " CMD=%" PRIu32
           " ARG=%" PRIu32 "\n",
           request.request_id,
           command,
           argument);

    status = ipc_dispatch(
        &request, &response);

    printf("[IPC RX] STATUS=%d"
           " DATA=%" PRIu64 "\n",
           (int)status,
           response.data);

    if (data != NULL)
    {
        *data = response.data;
    }

    return status;
}

static void set_temperature(
    uint32_t temperature_mc)
{
    printf("[ENVIRONMENT] Temperature = "
           "%" PRIu32 " mC\n",
           temperature_mc);

    sim_hw_set_temperature_mc(
        temperature_mc);

    thermal_poll();

    safety_poll();
}

static void print_trace(void)
{
    trace_entry_t entry;
    size_t i;

    printf("\n=== Hardware Event Trace ===\n");

    printf("%-6s %-22s %s\n",
           "SEQ", "EVENT", "VALUE");

    for (i = 0U; i < trace_get_count(); i++)
    {
        if (trace_get_entry(i, &entry))
        {
            printf("%-6" PRIu32
                   " %-22s %" PRIu64 "\n",
                   entry.sequence,
                   trace_event_name(entry.event),
                   entry.value);
        }
    }

    printf("Trace entries : %zu\n",
           trace_get_count());

    printf("Overflow      : %s\n",
           trace_has_overflow()
           ? "YES" : "NO");
}

int main(void)
{
    uint64_t data = 0U;
    safety_fault_record_t fault_record;

    printf("====================================\n");
    printf(" SCPM Firmware - System Demonstration\n");
    printf("====================================\n");

    sim_hw_reset();
    dvfs_init();
    safety_init();
    thermal_init();

    printf("\n[1] System boot\n");

    if (!verify(safety_start(),
                "Startup validation"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[2] Request HIGH OPP\n");

    if (!verify(
        send_request(
            MRQ_SET_OPP,
            DVFS_OPP_HIGH,
            NULL) == IPC_SUCCESS,
        "HIGH OPP accepted"))
    {
        return EXIT_FAILURE;
    }

    if (!verify(
        clock_get_frequency_hz() ==
        1200000000ULL,
        "1200 MHz achieved"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[3] Thermal throttling\n");

    set_temperature(85000U);

    if (!verify(
        clock_get_frequency_hz() ==
        800000000ULL,
        "Automatically throttled to 800 MHz"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[4] Reject excessive performance\n");

    if (!verify(
        send_request(
            MRQ_SET_OPP,
            DVFS_OPP_HIGH,
            NULL) == IPC_THERMAL_RESTRICTED,
        "Thermal policy rejects HIGH OPP"))
    {
        return EXIT_FAILURE;
    }

    printf("\n[5] Severe thermal condition\n");

    set_temperature(95000U);

    if (!verify(
        clock_get_frequency_hz() ==
        400000000ULL,
        "Automatically throttled to 400 MHz"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[6] Cooling and hysteresis\n");

    set_temperature(92000U);

    if (!verify(
        thermal_get_state() ==
        THERMAL_STATE_SEVERE,
        "Hysteresis preserves severe state"))
    {
        return EXIT_FAILURE;
    }

    set_temperature(75000U);

    if (!verify(
        thermal_get_state() ==
        THERMAL_STATE_NORMAL,
        "Thermal restriction removed"))
    {
        return EXIT_FAILURE;
    }

    if (!verify(
        clock_get_frequency_hz() ==
        400000000ULL,
        "No automatic performance boost"))
    {
        return EXIT_FAILURE;
    }

    printf("\n[7] Restore performance through IPC\n");

    if (!verify(
        send_request(
            MRQ_SET_OPP,
            DVFS_OPP_HIGH,
            NULL) == IPC_SUCCESS,
        "HIGH OPP restored"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[8] Pre-fault safety verification\n");

    if (!verify(
        sim_hw_get_safety_violations() == 0U,
        "No unsafe voltage-frequency states"))
    {
        return EXIT_FAILURE;
    }

    printf("\n[9] Inject runtime PLL failure\n");

    sim_hw_inject_pll_fault(true);

    safety_poll();

    if (!verify(
        safety_get_state() == SYS_STATE_SAFE,
        "System enters SAFE state"))
    {
        return EXIT_FAILURE;
    }

    if (!verify(
        clock_get_frequency_hz() ==
        20000000ULL,
        "Oscillator fallback achieved"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[10] Verify fault latching\n");

    if (!verify(
        send_request(
            MRQ_SET_OPP,
            DVFS_OPP_HIGH,
            NULL) == IPC_ACCESS_DENIED,
        "Performance request blocked"))
    {
        return EXIT_FAILURE;
    }

    printf("\n[11] Retrieve diagnostics\n");

    if (!verify(
        safety_get_fault_record(&fault_record),
        "Fault diagnostic record available"))
    {
        return EXIT_FAILURE;
    }

    if (!verify(
        fault_record.first_fault == FAULT_PLL_HW,
        "Correct PLL fault classification"))
    {
        return EXIT_FAILURE;
    }

    printf("First fault : %d\n",
           (int)fault_record.first_fault);

    printf("Fault count : %" PRIu32 "\n",
           fault_record.fault_count);

    printf("PLL error   : 0x%08" PRIX32 "\n",
           fault_record.pll_error);

    printf("Voltage     : %" PRIu32 " mV\n",
           fault_record.voltage_mv);

    if (!verify(
        send_request(
            MRQ_GET_TEMPERATURE,
            0U,
            &data) == IPC_SUCCESS,
        "IPC temperature query available"))
    {
        return EXIT_FAILURE;
    }

    printf("Temperature : %" PRIu64 " mC\n",
           data);

    print_trace();

    if (!verify(
        !trace_has_overflow(),
        "Complete hardware event trace"))
    {
        return EXIT_FAILURE;
    }

    printf("\n====================================\n");
    printf(" SYSTEM DEMONSTRATION PASSED\n");
    printf("====================================\n");

    return EXIT_SUCCESS;
}
