
#include "trace.h"

static trace_entry_t g_trace[TRACE_CAPACITY];

static size_t g_count;

static bool g_overflow;

void trace_reset(void)
{
    g_count = 0U;

    g_overflow = false;
}

bool trace_record(
    trace_event_id_t event,
    uint64_t value)
{
    if ((uint32_t)event >=
        (uint32_t)TRACE_EVENT_COUNT)
    {
        return false;
    }

    if (g_count >= TRACE_CAPACITY)
    {
        g_overflow = true;

        return false;
    }

    g_trace[g_count].sequence =
        (uint32_t)g_count;

    g_trace[g_count].event = event;

    g_trace[g_count].value = value;

    g_count++;

    return true;
}

size_t trace_get_count(void)
{
    return g_count;
}

bool trace_get_entry(
    size_t index,
    trace_entry_t *entry)
{
    if ((entry == NULL) ||
        (index >= g_count))
    {
        return false;
    }

    *entry = g_trace[index];

    return true;
}

bool trace_has_overflow(void)
{
    return g_overflow;
}

const char *trace_event_name(
    trace_event_id_t event)
{
    static const char * const names[] =
    {
        "PLL_ENABLE",
        "PLL_LOCK",
        "PLL_CONFIG",
        "PLL_ERROR",
        "CLOCK_SOURCE",
        "CLOCK_DIVIDER",
        "CLOCK_GATE",
        "VOLTAGE_TARGET",
        "VOLTAGE_ACTUAL",
        "TEMPERATURE",
        "FREQUENCY"
    };

    _Static_assert(
        (sizeof(names) / sizeof(names[0]))
        == TRACE_EVENT_COUNT,
        "Trace event table mismatch");

    if ((uint32_t)event >=
        (uint32_t)TRACE_EVENT_COUNT)
    {
        return "UNKNOWN";
    }

    return names[event];
}
