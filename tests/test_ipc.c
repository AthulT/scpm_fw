
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ipc.h"
#include "dvfs_mgr.h"
#include "safety_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "sim_hw.h"

static void setup(void)
{
    sim_hw_reset();
    dvfs_init();
    safety_init();

    assert(safety_start());
}

static ipc_status_t send_request(
    uint32_t command,
    uint32_t argument,
    ipc_response_t *response)
{
    const ipc_request_t request =
    {
        .version = IPC_PROTOCOL_VERSION,
        .request_id = 42U,
        .command = command,
        .argument = argument
    };

    return ipc_dispatch(&request, response);
}

static void test_set_opp(void)
{
    ipc_response_t response;

    setup();

    assert(send_request(
        MRQ_SET_OPP,
        DVFS_OPP_HIGH,
        &response) == IPC_SUCCESS);

    assert(response.data == 1200000000ULL);

    assert(response.request_id == 42U);

    assert(response.status == IPC_SUCCESS);

    assert(pmic_get_voltage_mv() == 1000U);

    assert(sim_hw_get_safety_violations() == 0U);

    printf("[PASS] IPC performance request\n");
}

static void test_read_commands(void)
{
    ipc_response_t response;

    setup();

    assert(send_request(
        MRQ_SET_OPP,
        DVFS_OPP_NOMINAL,
        &response) == IPC_SUCCESS);

    assert(send_request(
        MRQ_GET_OPP, 0U, &response)
        == IPC_SUCCESS);

    assert(response.data == DVFS_OPP_NOMINAL);

    assert(send_request(
        MRQ_GET_CLOCK, 0U, &response)
        == IPC_SUCCESS);

    assert(response.data == 800000000ULL);

    assert(send_request(
        MRQ_GET_VOLTAGE, 0U, &response)
        == IPC_SUCCESS);

    assert(response.data == 900U);

    assert(send_request(
        MRQ_GET_SYS_STATE, 0U, &response)
        == IPC_SUCCESS);

    assert(response.data == SYS_STATE_NORMAL);

    printf("[PASS] IPC read commands\n");
}

static void test_invalid_version(void)
{
    ipc_request_t request =
    {
        99U, 123U, MRQ_SET_OPP, DVFS_OPP_HIGH
    };

    ipc_response_t response;

    setup();

    assert(ipc_dispatch(&request, &response)
           == IPC_INVALID_VERSION);

    assert(response.request_id == 123U);

    assert(response.status == IPC_INVALID_VERSION);

    assert(clock_get_frequency_hz()
           == 20000000ULL);

    printf("[PASS] Protocol version validation\n");
}

static void test_unknown_command(void)
{
    ipc_response_t response;

    setup();

    assert(send_request(
        999U, 0U, &response)
        == IPC_UNKNOWN_COMMAND);

    assert(safety_get_state()
           == SYS_STATE_NORMAL);

    printf("[PASS] Unknown command rejection\n");
}

static void test_invalid_argument(void)
{
    ipc_response_t response;

    setup();

    assert(send_request(
        MRQ_SET_OPP, UINT32_MAX, &response)
        == IPC_INVALID_ARGUMENT);

    assert(send_request(
        MRQ_GET_CLOCK, 1U, &response)
        == IPC_INVALID_ARGUMENT);

    assert(clock_get_frequency_hz()
           == 20000000ULL);

    printf("[PASS] Argument validation\n");
}

static void test_safety_rejection(void)
{
    ipc_response_t response;

    setup();

    safety_report_fault(FAULT_PLL_HW);

    assert(send_request(
        MRQ_SET_OPP, DVFS_OPP_HIGH, &response)
        == IPC_ACCESS_DENIED);

    assert(send_request(
        MRQ_GET_SYS_STATE, 0U, &response)
        == IPC_SUCCESS);

    assert(response.data == SYS_STATE_SAFE);

    assert(send_request(
        MRQ_GET_FAULT, 0U, &response)
        == IPC_SUCCESS);

    assert(response.data == FAULT_PLL_HW);

    assert(clock_get_frequency_hz()
           == 20000000ULL);

    printf("[PASS] Safety policy enforcement\n");
}

static void test_hardware_failure(void)
{
    ipc_response_t response;

    setup();

    sim_hw_inject_lock_timeout(true);

    assert(send_request(
        MRQ_SET_OPP, DVFS_OPP_HIGH, &response)
        == IPC_HW_ERROR);

    assert(safety_get_state() == SYS_STATE_SAFE);

    assert(clock_get_frequency_hz()
           == 20000000ULL);

    assert(send_request(
        MRQ_SET_OPP, DVFS_OPP_LOW, &response)
        == IPC_ACCESS_DENIED);

    printf("[PASS] IPC hardware fault propagation\n");
}

static void test_unavailable_data(void)
{
    ipc_response_t response;

    setup();

    assert(send_request(
        MRQ_GET_OPP, 0U, &response)
        == IPC_DATA_UNAVAILABLE);

    assert(send_request(
        MRQ_GET_FAULT, 0U, &response)
        == IPC_DATA_UNAVAILABLE);

    printf("[PASS] Unavailable data handling\n");
}

static void test_null_pointers(void)
{
    ipc_request_t request = {0};

    ipc_response_t response;

    setup();

    assert(ipc_dispatch(NULL, &response)
           == IPC_INVALID_MESSAGE);

    assert(ipc_dispatch(&request, NULL)
           == IPC_INVALID_MESSAGE);

    printf("[PASS] Null pointer validation\n");
}

static void test_serialization(void)
{
    const uint8_t request[IPC_REQUEST_SIZE] =
    {
        0x01U, 0x00U, 0x00U, 0x00U,
        0x78U, 0x56U, 0x34U, 0x12U,
        0x01U, 0x00U, 0x00U, 0x00U,
        0x02U, 0x00U, 0x00U, 0x00U
    };

    const uint8_t expected[IPC_RESPONSE_SIZE] =
    {
        0x01U, 0x00U, 0x00U, 0x00U,
        0x78U, 0x56U, 0x34U, 0x12U,
        0x00U, 0x00U, 0x00U, 0x00U,
        0x00U, 0x00U, 0x00U, 0x00U,
        0x00U, 0x8CU, 0x86U, 0x47U,
        0x00U, 0x00U, 0x00U, 0x00U
    };

    uint8_t response[IPC_RESPONSE_SIZE];

    setup();

    assert(ipc_process_message(
        request, sizeof(request),
        response, sizeof(response))
        == IPC_SUCCESS);

    assert(memcmp(
        response, expected,
        sizeof(expected)) == 0);

    printf("[PASS] Byte-level serialization\n");
}

static void test_invalid_message_length(void)
{
    const uint8_t request[IPC_REQUEST_SIZE] =
    {
        1U, 0U, 0U, 0U,
        42U, 0U, 0U, 0U,
        1U, 0U, 0U, 0U,
        2U, 0U, 0U, 0U
    };

    uint8_t response[IPC_RESPONSE_SIZE];

    setup();

    assert(ipc_process_message(
        request, sizeof(request) - 1U,
        response, sizeof(response))
        == IPC_INVALID_MESSAGE);

    assert(ipc_process_message(
        request, sizeof(request),
        response, sizeof(response) - 1U)
        == IPC_INVALID_MESSAGE);

    assert(ipc_process_message(
        NULL, sizeof(request),
        response, sizeof(response))
        == IPC_INVALID_MESSAGE);

    assert(ipc_process_message(
        request, sizeof(request),
        NULL, sizeof(response))
        == IPC_INVALID_MESSAGE);

    assert(clock_get_frequency_hz()
           == 20000000ULL);

    printf("[PASS] Message boundary validation\n");
}

static void test_unaligned_buffers(void)
{
    _Alignas(uint64_t)
    uint8_t request[IPC_REQUEST_SIZE + 1U] = {0};

    _Alignas(uint64_t)
    uint8_t response[IPC_RESPONSE_SIZE + 1U] = {0};

    setup();

    request[1] = 1U;   /* Version */
    request[5] = 42U;  /* Request ID */
    request[9] = 1U;   /* SET_OPP */
    request[13] = 2U;  /* HIGH */

    assert(ipc_process_message(
        &request[1], IPC_REQUEST_SIZE,
        &response[1], IPC_RESPONSE_SIZE)
        == IPC_SUCCESS);

    assert(response[5] == 42U);

    assert(clock_get_frequency_hz()
           == 1200000000ULL);

    printf("[PASS] Unaligned message buffers\n");
}

int main(void)
{
    printf("=== IPC Verification Suite ===\n\n");

    test_set_opp();
    test_read_commands();
    test_invalid_version();
    test_unknown_command();
    test_invalid_argument();
    test_safety_rejection();
    test_hardware_failure();
    test_unavailable_data();
    test_null_pointers();
    test_serialization();
    test_invalid_message_length();
    test_unaligned_buffers();

    printf("\nAll 12 IPC test groups passed.\n");

    return 0;
}
