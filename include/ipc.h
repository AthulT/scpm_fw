
#ifndef IPC_H
#define IPC_H

#include <stdint.h>
#include <stddef.h>

#define IPC_PROTOCOL_VERSION (1U)

#define IPC_REQUEST_SIZE  (16U)
#define IPC_RESPONSE_SIZE (24U)

typedef enum
{
    MRQ_SET_OPP = 1,
    MRQ_GET_OPP,
    MRQ_GET_CLOCK,
    MRQ_GET_VOLTAGE,
    MRQ_GET_SYS_STATE,
    MRQ_GET_FAULT,
    MRQ_GET_TEMPERATURE

} ipc_command_t;

typedef enum
{
    IPC_SUCCESS = 0,
    IPC_INVALID_MESSAGE,
    IPC_INVALID_VERSION,
    IPC_UNKNOWN_COMMAND,
    IPC_INVALID_ARGUMENT,
    IPC_ACCESS_DENIED,
    IPC_HW_ERROR,
    IPC_DATA_UNAVAILABLE,
    IPC_THERMAL_RESTRICTED
} ipc_status_t;

typedef struct
{
    uint32_t version;
    uint32_t request_id;
    uint32_t command;
    uint32_t argument;

} ipc_request_t;

typedef struct
{
    uint32_t version;
    uint32_t request_id;
    uint32_t status;
    uint32_t reserved;
    uint64_t data;

} ipc_response_t;

ipc_status_t ipc_dispatch(
    const ipc_request_t *request,
    ipc_response_t *response);

ipc_status_t ipc_process_message(
    const uint8_t *request_buffer,
    size_t request_length,
    uint8_t *response_buffer,
    size_t response_capacity);

#endif
