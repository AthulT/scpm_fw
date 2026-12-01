
#include "thermal_mgr.h"
#include "temp_sensor.h"
#include "safety_mgr.h"

static thermal_state_t g_thermal_state;

void thermal_init(void)
{
    g_thermal_state = THERMAL_STATE_NORMAL;
}

thermal_state_t thermal_get_state(void)
{
    return g_thermal_state;
}

dvfs_opp_id_t thermal_get_max_opp(void)
{
    switch (g_thermal_state)
    {
        case THERMAL_STATE_NORMAL:

            return DVFS_OPP_HIGH;

        case THERMAL_STATE_THROTTLED:

            return DVFS_OPP_NOMINAL;

        case THERMAL_STATE_SEVERE:
        case THERMAL_STATE_CRITICAL:
        default:

            return DVFS_OPP_LOW;
    }
}

bool thermal_opp_allowed(dvfs_opp_id_t opp)
{
    if ((uint32_t)opp >=
        (uint32_t)DVFS_OPP_COUNT)
    {
        return false;
    }

    if (g_thermal_state ==
        THERMAL_STATE_CRITICAL)
    {
        return false;
    }

    return ((uint32_t)opp <=
            (uint32_t)thermal_get_max_opp());
}


static thermal_state_t thermal_next_state(
    uint32_t temperature_mc)
{
    /* Critical state remains latched */
    if (g_thermal_state ==
        THERMAL_STATE_CRITICAL)
    {
        return THERMAL_STATE_CRITICAL;
    }

    /* Higher severity takes priority */
    if (temperature_mc >= THERMAL_CRITICAL_MC)
    {
        return THERMAL_STATE_CRITICAL;
    }

    if (temperature_mc >= THERMAL_SEVERE_MC)
    {
        return THERMAL_STATE_SEVERE;
    }

    if ((g_thermal_state ==
         THERMAL_STATE_SEVERE) &&
        (temperature_mc >
         THERMAL_SEVERE_EXIT_MC))
    {
        return THERMAL_STATE_SEVERE;
    }

    if (temperature_mc >= THERMAL_THROTTLE_MC)
    {
        return THERMAL_STATE_THROTTLED;
    }

    if (((g_thermal_state ==
          THERMAL_STATE_THROTTLED) ||
         (g_thermal_state ==
          THERMAL_STATE_SEVERE)) &&
        (temperature_mc >
         THERMAL_THROTTLE_EXIT_MC))
    {
        return THERMAL_STATE_THROTTLED;
    }

    return THERMAL_STATE_NORMAL;
}


void thermal_poll(void)
{
    uint32_t temperature_mc;

    temp_status_t temp_result;

    dvfs_opp_id_t current_opp;
    dvfs_opp_id_t max_opp;

    dvfs_status_t dvfs_result;

    if (g_thermal_state ==
        THERMAL_STATE_CRITICAL)
    {
        return;
    }

    temp_result = temp_read_mc(&temperature_mc);

    if (temp_result != TEMP_SUCCESS)
    {
        g_thermal_state =
            THERMAL_STATE_CRITICAL;

        safety_report_fault(FAULT_INTERNAL);

        return;
    }

    g_thermal_state =
        thermal_next_state(temperature_mc);

    if (g_thermal_state ==
        THERMAL_STATE_CRITICAL)
    {
        safety_report_fault(
            FAULT_CRITICAL_TEMP);

        return;
    }

    if (!safety_performance_allowed())
    {
        return;
    }

    max_opp = thermal_get_max_opp();

    if (!dvfs_get_current_opp(&current_opp))
    {
        /* No active OPP, e.g. safe boot clock */
        return;
    }

    if ((uint32_t)current_opp <=
        (uint32_t)max_opp)
    {
        return;
    }

    /* Automatically reduce performance */
    dvfs_result = dvfs_set_opp(max_opp);

    if (dvfs_result != DVFS_SUCCESS)
    {
        switch (dvfs_result)
        {
            case DVFS_PMIC_ERROR:

                safety_report_fault(FAULT_PMIC);

                break;

            case DVFS_CLOCK_ERROR:

                safety_report_fault(
                    FAULT_CLOCK_CONFIG);

                break;

            default:

                safety_report_fault(
                    FAULT_INTERNAL);

                break;
        }
    }
}
