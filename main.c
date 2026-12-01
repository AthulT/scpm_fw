
#include <stdio.h>
#include <inttypes.h>
#include <stdlib.h>

#include "ipc.h"
#include "sim_hw.h"
#include "dvfs_mgr.h"
#include "safety_mgr.h"
#include "thermal_mgr.h"
#include "trace.h"

static uint32_t g_request_id = 1U;

static ipc_status_t send_request(
    uint32_t command,
    uint32_t argument)
{
    ipc_request_t request =
    {
        .version = IPC_PROTOCOL_VERSION,
        .request_id = g_request_id++,
        .command = command,
        .argument = argument
    };

    ipc_response_t response;

    ipc_status_t status;

    printf("\n[IPC TX] ID=%" PRIu32
           " CMD=%" PRIu32
           " ARG=%" PRIu32 "\n",
           request.request_id,
           request.command,
           request.argument);

    status = ipc_dispatch(&request, &response);

    printf("[IPC RX] ID=%" PRIu32
           " STATUS=%" PRIu32
           " DATA=%" PRIu64 "\n",
           response.request_id,
           response.status,
           response.data);

    return status;
}

static void print_trace(void)
{
    trace_entry_t entry;

    size_t i;

    printf("\n=== Hardware Event Trace ===\n");

    printf("%-6s %-22s %s\n",
           "SEQ", "EVENT", "VALUE");

    for (i = 0U;
         i < trace_get_count();
         i++)
    {
        if (trace_get_entry(i, &entry))
        {
            printf(
                "%-6" PRIu32
                " %-22s %" PRIu64 "\n",
                entry.sequence,
                trace_event_name(entry.event),
                entry.value);
        }
    }

    printf("\nTrace entries : %zu\n",
           trace_get_count());

    printf("Overflow      : %s\n",
           trace_has_overflow()
           ? "YES" : "NO");
}

int main(void)
{
    sim_hw_reset();
    dvfs_init();
    safety_init();
    thermal_init();

    printf("=== SCPM IPC Demonstration ===\n");

    if (!safety_start())
    {
        return EXIT_FAILURE;
    }

    if (send_request(
        MRQ_SET_OPP, DVFS_OPP_HIGH)
        != IPC_SUCCESS)
    {
        return EXIT_FAILURE;
    }

    if (send_request(MRQ_GET_CLOCK, 0U)
        != IPC_SUCCESS)
    {
        return EXIT_FAILURE;
    }

    if (send_request(MRQ_GET_VOLTAGE, 0U)
        != IPC_SUCCESS)
    {
        return EXIT_FAILURE;
    }

    printf("\n[FAULT] Runtime PLL failure\n");

    sim_hw_inject_pll_fault(true);

    safety_poll();

    if (send_request(
        MRQ_SET_OPP, DVFS_OPP_HIGH)
        != IPC_ACCESS_DENIED)
    {
        return EXIT_FAILURE;
    }

    if (send_request(MRQ_GET_SYS_STATE, 0U)
        != IPC_SUCCESS)
    {
        return EXIT_FAILURE;
    }

    if (send_request(MRQ_GET_FAULT, 0U)
        != IPC_SUCCESS)
    {
        return EXIT_FAILURE;
    }

    if (send_request(MRQ_GET_CLOCK, 0U)
        != IPC_SUCCESS)
    {
        return EXIT_FAILURE;
    }

    print_trace();
    return (safety_get_state() == SYS_STATE_SAFE)
           ? EXIT_SUCCESS : EXIT_FAILURE;
}
