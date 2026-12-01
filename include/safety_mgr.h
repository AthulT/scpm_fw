
#ifndef SAFETY_MGR_H
#define SAFETY_MGR_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    SYS_STATE_BOOT = 0,
    SYS_STATE_NORMAL,
    SYS_STATE_DEGRADED,
    SYS_STATE_SAFE,
    SYS_STATE_ESCALATION

} system_state_t;

typedef enum
{
    FAULT_NONE = 0,
    FAULT_PLL_TIMEOUT,
    FAULT_PLL_HW,
    FAULT_PMIC,
    FAULT_OVERTEMP,
    FAULT_CRITICAL_TEMP,
    FAULT_CLOCK_CONFIG,
    FAULT_SAFETY_VIOLATION,
    FAULT_INTERNAL,
    FAULT_COUNT

} fault_id_t;

typedef struct
{
    fault_id_t first_fault;
    fault_id_t latest_fault;

    uint32_t fault_count;

    uint64_t frequency_hz;
    uint32_t voltage_mv;

    uint32_t pll_ctrl;
    uint32_t pll_status;
    uint32_t pll_error;

    uint32_t pmic_status;
    uint32_t pmic_error;

    uint32_t clock_mux;
    uint32_t clock_divider;
    uint32_t clock_gate;

} safety_fault_record_t;

void safety_init(void);

bool safety_start(void);

void safety_report_fault(fault_id_t fault);

void safety_poll(void);

system_state_t safety_get_state(void);

bool safety_performance_allowed(void);

bool safety_get_fault_record(
    safety_fault_record_t *record);

#endif
