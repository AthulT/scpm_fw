
#include "ipc.h"
#include "dvfs_mgr.h"
#include "safety_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "thermal_mgr.h"
#include "temp_sensor.h"

static ipc_status_t ipc_handle_set_opp(
    uint32_t argument)
{
    dvfs_status_t result;

    if (argument >= (uint32_t)DVFS_OPP_COUNT)
    {
        return IPC_INVALID_ARGUMENT;
    }
    /* Refresh thermal policy before processing */
    thermal_poll();
    if (!safety_performance_allowed())
    {
        return IPC_ACCESS_DENIED;
    }
    if (!thermal_opp_allowed(
            (dvfs_opp_id_t)argument))
    {
        return IPC_THERMAL_RESTRICTED;
    }
    result = dvfs_set_opp(
        (dvfs_opp_id_t)argument);

    switch (result)
    {
        case DVFS_SUCCESS:

            return IPC_SUCCESS;

        case DVFS_INVALID_PARAM:

            return IPC_INVALID_ARGUMENT;

        case DVFS_FAULT_LATCHED:

            return IPC_ACCESS_DENIED;

        case DVFS_PMIC_ERROR:

            safety_report_fault(FAULT_PMIC);
            break;

        case DVFS_CLOCK_ERROR:

            safety_report_fault(
                FAULT_CLOCK_CONFIG);
            break;

        case DVFS_FALLBACK_FAILED:

            safety_report_fault(FAULT_INTERNAL);
            break;

        default:

            safety_report_fault(FAULT_INTERNAL);
            break;
    }

    return IPC_HW_ERROR;
}


ipc_status_t ipc_dispatch(
    const ipc_request_t *request,
    ipc_response_t *response)
{
    ipc_status_t status = IPC_SUCCESS;

    dvfs_opp_id_t opp;

    safety_fault_record_t fault_record;

    if ((request == NULL) ||
        (response == NULL))
    {
        return IPC_INVALID_MESSAGE;
    }

    *response = (ipc_response_t){0};

    response->version = IPC_PROTOCOL_VERSION;

    response->request_id = request->request_id;

    if (request->version != IPC_PROTOCOL_VERSION)
    {
        response->status =
            (uint32_t)IPC_INVALID_VERSION;

        return IPC_INVALID_VERSION;
    }

    /*
     * Read-only commands do not accept arguments.
     */
    if ((request->command !=
         (uint32_t)MRQ_SET_OPP) &&
        (request->argument != 0U))
    {
        response->status =
            (uint32_t)IPC_INVALID_ARGUMENT;

        return IPC_INVALID_ARGUMENT;
    }

    switch (request->command)
    {
        case MRQ_SET_OPP:

            status = ipc_handle_set_opp(
                request->argument);

            if (status == IPC_SUCCESS)
            {
                response->data =
                    clock_get_frequency_hz();
            }

            break;

        case MRQ_GET_OPP:

            if (dvfs_get_current_opp(&opp))
            {
                response->data = (uint64_t)opp;
            }
            else
            {
                status = IPC_DATA_UNAVAILABLE;
            }

            break;

        case MRQ_GET_CLOCK:

            response->data =
                clock_get_frequency_hz();

            break;

        case MRQ_GET_VOLTAGE:

            response->data =
                (uint64_t)pmic_get_voltage_mv();

            break;

        case MRQ_GET_SYS_STATE:

            response->data =
                (uint64_t)safety_get_state();

            break;

        case MRQ_GET_FAULT:

            if (safety_get_fault_record(
                    &fault_record))
            {
                response->data =
                    (uint64_t)fault_record.first_fault;
            }
            else
            {
                status = IPC_DATA_UNAVAILABLE;
            }

            break;

    	case MRQ_GET_TEMPERATURE:
	{
            uint32_t temperature_mc;

            if (temp_read_mc(&temperature_mc)
                == TEMP_SUCCESS)
            {
                response->data =
                    (uint64_t)temperature_mc;
            }
            else
            {
                status = IPC_DATA_UNAVAILABLE;
            }

            break;
        }
        default:

            status = IPC_UNKNOWN_COMMAND;

            break;
    }

    response->status = (uint32_t)status;

    return status;
}


static uint32_t ipc_read_le32(
    const uint8_t *buffer)
{
    return ((uint32_t)buffer[0])       |
           ((uint32_t)buffer[1] << 8U) |
           ((uint32_t)buffer[2] << 16U) |
           ((uint32_t)buffer[3] << 24U);
}



static void ipc_write_le32(
    uint8_t *buffer,
    uint32_t value)
{
    buffer[0] = (uint8_t)(value & 0xFFU);

    buffer[1] = (uint8_t)(
        (value >> 8U) & 0xFFU);

    buffer[2] = (uint8_t)(
        (value >> 16U) & 0xFFU);

    buffer[3] = (uint8_t)(
        (value >> 24U) & 0xFFU);
}

static void ipc_write_le64(
    uint8_t *buffer,
    uint64_t value)
{
    ipc_write_le32(
        buffer,
        (uint32_t)(value & 0xFFFFFFFFULL));

    ipc_write_le32(
        &buffer[4],
        (uint32_t)(value >> 32U));
}


ipc_status_t ipc_process_message(
    const uint8_t *request_buffer,
    size_t request_length,
    uint8_t *response_buffer,
    size_t response_capacity)
{
    ipc_request_t request;

    ipc_response_t response;

    ipc_status_t status;

    if ((request_buffer == NULL) ||
        (response_buffer == NULL))
    {
        return IPC_INVALID_MESSAGE;
    }

    if ((request_length != IPC_REQUEST_SIZE) ||
        (response_capacity < IPC_RESPONSE_SIZE))
    {
        return IPC_INVALID_MESSAGE;
    }

    /* Deserialize request into local storage */
    request.version =
        ipc_read_le32(&request_buffer[0]);

    request.request_id =
        ipc_read_le32(&request_buffer[4]);

    request.command =
        ipc_read_le32(&request_buffer[8]);

    request.argument =
        ipc_read_le32(&request_buffer[12]);

    /* Process the validated message */
    status = ipc_dispatch(&request, &response);

    /* Serialize response */
    ipc_write_le32(
        &response_buffer[0],
        response.version);

    ipc_write_le32(
        &response_buffer[4],
        response.request_id);

    ipc_write_le32(
        &response_buffer[8],
        response.status);

    ipc_write_le32(
        &response_buffer[12],
        response.reserved);

    ipc_write_le64(
        &response_buffer[16],
        response.data);

    return status;
}

