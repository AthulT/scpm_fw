
#ifndef CLOCK_MGR_H
#define CLOCK_MGR_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    CLK_SUCCESS = 0,
    CLK_INVALID_PARAM,
    CLK_SOURCE_NOT_READY,
    CLK_PLL_TIMEOUT,
    CLK_HW_ERROR

} clk_status_t;

typedef enum
{
    CLK_SOURCE_OSC = 0,
    CLK_SOURCE_PLL

} clk_source_t;

clk_status_t clock_set_source(clk_source_t source);

clk_status_t clock_set_divider(uint32_t divider);

void clock_set_gate(bool enable);

uint64_t clock_get_frequency_hz(void);

clk_status_t clock_configure_pll(uint32_t multiplier,
                                 uint32_t divider,
                                 uint32_t timeout);

#endif
