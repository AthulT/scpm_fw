
#ifndef THERMAL_MGR_H
#define THERMAL_MGR_H

#include <stdbool.h>

#include "dvfs_mgr.h"

#define THERMAL_THROTTLE_MC       (85000U)
#define THERMAL_THROTTLE_EXIT_MC  (80000U)

#define THERMAL_SEVERE_MC         (95000U)
#define THERMAL_SEVERE_EXIT_MC    (90000U)

#define THERMAL_CRITICAL_MC       (105000U)

typedef enum
{
    THERMAL_STATE_NORMAL = 0,
    THERMAL_STATE_THROTTLED,
    THERMAL_STATE_SEVERE,
    THERMAL_STATE_CRITICAL

} thermal_state_t;

void thermal_init(void);

void thermal_poll(void);

thermal_state_t thermal_get_state(void);

dvfs_opp_id_t thermal_get_max_opp(void);

bool thermal_opp_allowed(dvfs_opp_id_t opp);

#endif
