
#ifndef TRACE_H
#define TRACE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define TRACE_CAPACITY (256U)

typedef enum
{
    TRACE_PLL_ENABLE = 0,
    TRACE_PLL_LOCK,
    TRACE_PLL_CONFIG,
    TRACE_PLL_ERROR,
    TRACE_CLOCK_SOURCE,
    TRACE_CLOCK_DIVIDER,
    TRACE_CLOCK_GATE,
    TRACE_VOLTAGE_TARGET,
    TRACE_VOLTAGE_ACTUAL,
    TRACE_TEMPERATURE,
    TRACE_FREQUENCY,
    TRACE_EVENT_COUNT

} trace_event_id_t;

typedef struct
{
    uint32_t sequence;
    trace_event_id_t event;
    uint64_t value;

} trace_entry_t;

void trace_reset(void);

bool trace_record(
    trace_event_id_t event,
    uint64_t value);

size_t trace_get_count(void);

bool trace_get_entry(
    size_t index,
    trace_entry_t *entry);

bool trace_has_overflow(void);

const char *trace_event_name(
    trace_event_id_t event);

#endif
