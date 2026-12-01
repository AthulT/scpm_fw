
#ifndef SIM_HW_H
#define SIM_HW_H

#include <stdint.h>
#include <stdbool.h>

void sim_hw_reset(void);

uint32_t sim_hw_read32(uintptr_t address);

void sim_hw_write32(uintptr_t address, uint32_t value);

void sim_hw_tick(void);

void sim_hw_inject_pll_fault(bool enable);

void sim_hw_inject_lock_timeout(bool enable);

void sim_hw_inject_pmic_fault(bool enable);

void sim_hw_inject_pmic_timeout(bool enable);

uint32_t sim_hw_get_safety_violations(void);

void sim_hw_inject_mux_failure(bool enable);

void sim_hw_set_temperature_mc(
    uint32_t temperature_mc);

void sim_hw_inject_temp_fault(bool enable);

#endif
