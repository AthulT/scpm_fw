
#ifndef PLL_H
#define PLL_H

#include <stdint.h>

typedef enum
{
    PLL_SUCCESS = 0,
    PLL_INVALID_PARAM,
    PLL_TIMEOUT,
    PLL_HW_ERROR
} pll_status_t;

pll_status_t pll_init(uint32_t multiplier,
                      uint32_t timeout);

#endif
