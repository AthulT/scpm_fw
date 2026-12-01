
#include "hal.h"

#ifdef HOST_SIM
#include "sim_hw.h"
#endif

uint32_t hal_read32(uintptr_t address)
{
#ifdef HOST_SIM
    return sim_hw_read32(address);
#else
    return *(volatile uint32_t *)address;
#endif
}

void hal_write32(uintptr_t address, uint32_t value)
{
#ifdef HOST_SIM
    sim_hw_write32(address, value);
#else
    *(volatile uint32_t *)address = value;
#endif
}

void hal_set_bits(uintptr_t address, uint32_t mask)
{
    uint32_t regVal = hal_read32(address);

    regVal |= mask;

    hal_write32(address, regVal);
}

void hal_clear_bits(uintptr_t address, uint32_t mask)
{
    uint32_t regVal = hal_read32(address);

    regVal &= ~mask;

    hal_write32(address, regVal);
}

void hal_update_bits(uintptr_t address,
                     uint32_t mask,
                     uint32_t value)
{
    uint32_t regVal = hal_read32(address);

    regVal = (regVal & ~mask) | (value & mask);

    hal_write32(address, regVal);
}
