
#ifndef HAL_H
#define HAL_H

#include <stdint.h>

uint32_t hal_read32(uintptr_t address);

void hal_write32(uintptr_t address, uint32_t value);

void hal_set_bits(uintptr_t address, uint32_t mask);

void hal_clear_bits(uintptr_t address, uint32_t mask);

void hal_update_bits(uintptr_t address,
                     uint32_t mask,
                     uint32_t value);

#endif
