
#ifndef SOC_REGS_H
#define SOC_REGS_H

#include <stdint.h>

/* Fictional PLL peripheral */

#define PLL_BASE_ADDR       ((uintptr_t)0x40000000U)

#define PLL_CTRL_REG        (PLL_BASE_ADDR + 0x00U)
#define PLL_STATUS_REG      (PLL_BASE_ADDR + 0x04U)
#define PLL_CONFIG_REG      (PLL_BASE_ADDR + 0x08U)
#define PLL_ERROR_REG       (PLL_BASE_ADDR + 0x0CU)

/* Register fields */

#define PLL_CTRL_ENABLE     (1U << 0U)
#define PLL_STATUS_LOCK     (1U << 0U)
#define PLL_CONFIG_MULT     (0xFFU)
#define PLL_ERROR_FAULT     (1U << 0U)

/* Hardware limits */

#define PLL_MULT_MIN        (1U)
#define PLL_MULT_MAX        (255U)
#define PLL_REF_FREQ_HZ     (20000000U)

/* Clock controller registers */

#define CLK_BASE_ADDR       ((uintptr_t)0x40001000U)

#define CLK_MUX_REG         (CLK_BASE_ADDR + 0x00U)
#define CLK_DIV_REG         (CLK_BASE_ADDR + 0x04U)
#define CLK_GATE_REG        (CLK_BASE_ADDR + 0x08U)

/* Clock MUX fields */

#define CLK_MUX_MASK        (0x01U)
#define CLK_MUX_OSC         (0x00U)
#define CLK_MUX_PLL         (0x01U)

/* Clock divider fields */

#define CLK_DIV_MASK        (0xFFU)
#define CLK_DIV_MIN         (1U)
#define CLK_DIV_MAX         (255U)

/* Clock gate fields */

#define CLK_GATE_ENABLE     (1U << 0U)
/* PMIC controller registers */

#define PMIC_BASE_ADDR      ((uintptr_t)0x40002000U)

#define PMIC_TARGET_REG     (PMIC_BASE_ADDR + 0x00U)
#define PMIC_ACTUAL_REG     (PMIC_BASE_ADDR + 0x04U)
#define PMIC_STATUS_REG     (PMIC_BASE_ADDR + 0x08U)
#define PMIC_ERROR_REG      (PMIC_BASE_ADDR + 0x0CU)

/* PMIC register fields */

#define PMIC_VOLT_MASK      (0xFFFFU)

#define PMIC_STATUS_READY   (1U << 0U)
#define PMIC_ERROR_FAULT    (1U << 0U)

/* Voltage limits in millivolts */

#define PMIC_VOLT_MIN_MV    (700U)
#define PMIC_VOLT_MAX_MV    (1100U)
#define PMIC_BOOT_VOLT_MV   (800U)
#define PMIC_SAFE_VOLT_MV   (800U)

/* Temperature sensor registers */

#define TEMP_BASE_ADDR ((uintptr_t)0x40003000U)

#define TEMP_VALUE_REG  (TEMP_BASE_ADDR + 0x00U)
#define TEMP_STATUS_REG (TEMP_BASE_ADDR + 0x04U)

#define TEMP_STATUS_VALID (1U << 0U)
#define TEMP_STATUS_FAULT (1U << 1U)

#define TEMP_BOOT_MC     (25000U)
#define TEMP_MAX_MC      (150000U)

#endif
