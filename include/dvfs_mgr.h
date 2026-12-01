
#ifndef DVFS_MGR_H
#define DVFS_MGR_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    DVFS_OPP_LOW = 0,
    DVFS_OPP_NOMINAL,
    DVFS_OPP_HIGH,
    DVFS_OPP_COUNT

} dvfs_opp_id_t;

typedef enum
{
    DVFS_SUCCESS = 0,
    DVFS_INVALID_PARAM,
    DVFS_PMIC_ERROR,
    DVFS_CLOCK_ERROR,
    DVFS_FAULT_LATCHED,
    DVFS_FALLBACK_FAILED

} dvfs_status_t;

typedef enum
{
    DVFS_STATE_BOOT = 0,
    DVFS_STATE_IDLE,
    DVFS_STATE_TRANSITION,
    DVFS_STATE_FAULT

} dvfs_state_t;

void dvfs_init(void);

dvfs_status_t dvfs_set_opp(dvfs_opp_id_t opp);

dvfs_state_t dvfs_get_state(void);

bool dvfs_get_current_opp(dvfs_opp_id_t *opp);

void dvfs_latch_fault(void);

#endif
