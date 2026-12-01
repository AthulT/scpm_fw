# SCPM technical handbook

## 1. Purpose and architecture

This independent C11 project models a management processor controlling a fictional SoC. A Tegra BPMP-style separation of application and management responsibilities motivates the design; the addresses, protocol and operating points are invented. Cortex-R5/R52 are real-time-oriented profiles; Cortex-A78AE is an application-class core. The host executable is not deployed on any of these cores. Predictable bounded response, not merely high speed, motivates a dedicated management processor.

```text
Application client (main.c)
          | IPC request / response
          v
     IPC dispatcher ----> Safety policy
          |                    |
          +----> Thermal policy|<--- Temperature sensor
          |                    |
          v                    v
       DVFS manager ------> Clock manager --> PLL driver
          |                    |                 |
          +--> PMIC driver     |                 |
                       Hardware abstraction layer
                                  |
                       Simulated register model
                         |                  |
                   Invariant monitor    Event trace
```

## 2. Hardware and operating points

| Peripheral | Fictional base | Function |
|---|---|---|
| PLL | 0x40000000 | enable, lock, multiplier, error |
| Clock | 0x40001000 | mux, divider, gate |
| PMIC | 0x40002000 | target, actual, ready, error |
| Sensor | 0x40003000 | value, valid/fault |

Reference oscillator is 20 MHz. PLL frequency = reference × multiplier; effective clock = selected source / divider, or zero if gated or invalid. Use 64-bit multiplication before division to avoid overflow (255 × 20 MHz = 5.1 GHz, not a valid CPU OPP).

| OPP | MHz | mV | Multiplier | Divider |
|---|---:|---:|---:|---:|
| LOW | 400 | 800 | 40 | 2 |
| NOMINAL | 800 | 900 | 40 | 1 |
| HIGH | 1200 | 1000 | 60 | 1 |

Boot uses oscillator / 1 at 800 mV. Driver voltage limits 700–1100 mV differ from safe operating policy (at least 800 mV).

## 3. Sequencing and state machines

```text
UP:   request voltage -> wait READY + actual match -> switch OSC
      -> disable/configure/enable PLL -> wait LOCK -> divider -> select PLL
DOWN: switch OSC -> reconfigure PLL -> select lower frequency
      -> request lower voltage -> wait READY + actual match
FAULT: detect -> latch -> select OSC -> verify mux -> disable PLL
       -> divider 1 -> verify clock and voltage -> SAFE / DEGRADED
       -> if containment cannot be verified: gate clock / ESCALATION
```

Voltage must rise first because higher frequency requires adequate voltage for timing closure. Lower frequency first on downward transitions. The oscillator prevents intentional use of an unlocked PLL during reconfiguration. This is conservative fallback, not restoration of the previous OPP.

```text
Safety: BOOT -> NORMAL -> DEGRADED -> SAFE -> ESCALATION
                    |--------> SAFE / ESCALATION
Thermal: NORMAL <-> THROTTLED <-> SEVERE -> CRITICAL (latched)
DVFS: BOOT -> TRANSITION -> IDLE -> TRANSITION ...
                     |----------> FAULT (latched)
```

Safety severity cannot be reduced by subsequent lesser faults. Reset/init is trusted startup, not a runtime recovery API. Thermal entry/exit thresholds are 85/80°C and 95/90°C; critical is 105°C. Cooling removes restrictions but never automatically boosts. Critical temperature requests escalation; sensor failure is classified as internal fault. Polling occurs synchronously, not in an independent interrupt.

## 4. Component implementation walkthrough

### 4.1 Hardware abstraction (`src/hal.c`)

Read/write functions select simulated registers under HOST_SIM, otherwise volatile MMIO. Set/clear/update use read-modify-write; masked update preserves unrelated bits. uintptr_t represents addresses. Volatile is not atomic or a memory barrier; RMW is inappropriate for W1C or concurrently owned registers.

Public interface (actual source):

```c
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
```

### 4.2 PLL driver (`src/pll.c`)

Validate multiplier and nonzero polling budget, program multiplier, enable, check error and lock, disable on failure. Assumes exclusive ownership and initially disabled PLL. Polling is bounded in iterations, not wall-clock time.

Public interface (actual source):

```c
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
```

### 4.3 Clock manager (`src/clock_mgr.c`)

Validate source and divider, require enabled and locked PLL without fault, read back mux. Reconfigure via oscillator before disabling PLL. On failed selection try oscillator or gate clock. 64-bit arithmetic avoids overflow; clock gate writes are not independently verified.

Public interface (actual source):

```c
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
```

### 4.4 Voltage driver (`src/pmic.c`)

Validate requested mV, check sticky error, write target, poll ready and error, compare actual voltage. Target and actual are separate because settling is asynchronous. Timeout does not cancel a pending physical operation.

Public interface (actual source):

```c
#ifndef PMIC_H
#define PMIC_H

#include <stdint.h>

typedef enum
{
    PMIC_SUCCESS = 0,
    PMIC_INVALID_PARAM,
    PMIC_TIMEOUT,
    PMIC_HW_ERROR,
    PMIC_VOLTAGE_MISMATCH

} pmic_status_t;

pmic_status_t pmic_set_voltage_mv(uint32_t voltage_mv,
                                  uint32_t timeout);

uint32_t pmic_get_voltage_mv(void);

#endif
```

### 4.5 DVFS manager (`src/dvfs_mgr.c`)

Static const OPP table prevents arbitrary frequency/voltage pairs. Validate enum before indexing, latch failures, raise voltage before clock and lower voltage after clock. Verify final frequency and voltage. Fallback keeps existing voltage and selects oscillator. Raw drivers bypass this policy by design for tests.

Public interface (actual source):

```c
#ifndef DVFS_MGR_H
#define DVFS_MGR_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    DVFS_OPP_LOW = 0,
    DVFS_OPP_NOMINAL,
    DVFS_OPP_HIGH,
    DVFS_OPP_COUNT

} dvfs_opp_id_t;

typedef enum
{
    DVFS_SUCCESS = 0,
    DVFS_INVALID_PARAM,
    DVFS_PMIC_ERROR,
    DVFS_CLOCK_ERROR,
    DVFS_FAULT_LATCHED,
    DVFS_FALLBACK_FAILED

} dvfs_status_t;

typedef enum
{
    DVFS_STATE_BOOT = 0,
    DVFS_STATE_IDLE,
    DVFS_STATE_TRANSITION,
    DVFS_STATE_FAULT

} dvfs_state_t;

void dvfs_init(void);

dvfs_status_t dvfs_set_opp(dvfs_opp_id_t opp);

dvfs_state_t dvfs_get_state(void);

bool dvfs_get_current_opp(dvfs_opp_id_t *opp);

void dvfs_latch_fault(void);

#endif
```

### 4.6 Safety and fault manager (`src/safety_mgr.c`)

Validate startup, capture first fault register snapshot, retain latest fault and saturating count, latch DVFS, select and verify oscillator, disable PLL and validate voltage. Critical temperature or failed containment requests clock gating. Poll checks PMIC, PLL and voltage-frequency relationship. Snapshot is sequential, not atomic; gate request is not proof of shutdown.

Public interface (actual source):

```c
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
```

### 4.7 IPC dispatcher (`src/ipc.c`)

Validate version, command arguments and OPP range; enforce safety and thermal policy before mutation. Explicit little-endian byte serialization avoids padding, alignment and native-endian dependence. Request 16 bytes: version/id/command/argument, each u32. Response 24 bytes: version/id/status/reserved u32 and data u64. No real transport, authentication, replay protection or concurrent ownership protocol.

Public interface (actual source):

```c
#ifndef IPC_H
#define IPC_H

#include <stdint.h>
#include <stddef.h>

#define IPC_PROTOCOL_VERSION (1U)

#define IPC_REQUEST_SIZE  (16U)
#define IPC_RESPONSE_SIZE (24U)

typedef enum
{
    MRQ_SET_OPP = 1,
    MRQ_GET_OPP,
    MRQ_GET_CLOCK,
    MRQ_GET_VOLTAGE,
    MRQ_GET_SYS_STATE,
    MRQ_GET_FAULT,
    MRQ_GET_TEMPERATURE

} ipc_command_t;

typedef enum
{
    IPC_SUCCESS = 0,
    IPC_INVALID_MESSAGE,
    IPC_INVALID_VERSION,
    IPC_UNKNOWN_COMMAND,
    IPC_INVALID_ARGUMENT,
    IPC_ACCESS_DENIED,
    IPC_HW_ERROR,
    IPC_DATA_UNAVAILABLE,
    IPC_THERMAL_RESTRICTED
} ipc_status_t;

typedef struct
{
    uint32_t version;
    uint32_t request_id;
    uint32_t command;
    uint32_t argument;

} ipc_request_t;

typedef struct
{
    uint32_t version;
    uint32_t request_id;
    uint32_t status;
    uint32_t reserved;
    uint64_t data;

} ipc_response_t;

ipc_status_t ipc_dispatch(
    const ipc_request_t *request,
    ipc_response_t *response);

ipc_status_t ipc_process_message(
    const uint8_t *request_buffer,
    size_t request_length,
    uint8_t *response_buffer,
    size_t response_capacity);

#endif
```

### 4.8 Temperature driver (`src/temp_sensor.c`)

Check output pointer, fault, valid bit and upper bound 150000 milli-Celsius before writing output. Unsigned model excludes negative temperatures. Integer units avoid floating point.

Public interface (actual source):

```c
#ifndef TEMP_SENSOR_H
#define TEMP_SENSOR_H

#include <stdint.h>

typedef enum
{
    TEMP_SUCCESS = 0,
    TEMP_INVALID_PARAM,
    TEMP_NOT_READY,
    TEMP_HW_ERROR,
    TEMP_OUT_OF_RANGE

} temp_status_t;

temp_status_t temp_read_mc(
    uint32_t *temperature_mc);

#endif
```

### 4.9 Thermal manager (`src/thermal_mgr.c`)

Separate reversible thermal caps from irreversible safety faults. Compare thresholds in severity order, apply hysteresis, only downclock if current OPP exceeds cap. Sensor failure latches thermal critical and reports internal fault. Critical temperature reports critical fault. IPC checks cap.

Public interface (actual source):

```c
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
```

### 4.10 Hardware simulator (`src/sim_hw.c`)

Static register structures model PLL, clock, PMIC and sensor. Status reads advance simulated settling; PLL locks after four ticks and PMIC settles after three. Fault injection models timeout, sticky errors and mux write failure. Independent invariant monitor observes register state and counts invalid frequency/voltage observations, not distinct incidents. Snapshot tracing avoids recursive HAL reads.

Public interface (actual source):

```c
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
```

### 4.11 Event trace (`src/trace.c`)

Fixed 256-entry stop-on-full buffer preserves earliest events; overflow flag marks incomplete capture. Sequence number is not a timestamp. Record only changes in simulator snapshots. Same-snapshot field ordering is not physical timing. Static storage avoids allocation; single writer only.

Public interface (actual source):

```c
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
```

## 5. Embedded C design choices

| Choice | Reason / tradeoff |
|---|---|
| Static state and fixed buffers | Bounded storage; not reentrant without synchronization |
| Explicit status enums | Distinguish invalid input, timeout, hardware failure |
| `const char * const` | Neither pointer nor pointed-to characters modifiable through declaration |
| `_Static_assert` | Compile-time event table size check |
| `uint64_t` / `PRIu64` | Portable fixed-width arithmetic and printing |
| `UINT64_C` or explicit cast | Avoid unsigned long vs unsigned long long format mismatch |
| `-Werror` | Treat warnings as build failures |
| `pipefail` with `tee` | Preserve verification failure status even when logging succeeds |

## 6. Actual verification and engineering case studies

The uploaded log and independent rerun show 76 passing groups, 100% function, 84.51% line, 78.03% branch and 86.91% region coverage. ASan and UBSan report no errors. Coverage is for driver/simulator source, not main or tests. No claim of MC/DC or ASIL compliance.

```text
Boot 20 MHz / 800 mV
 -> HIGH 1200 / 1000
 -> 85 C: 800 / 900 (HIGH rejected)
 -> 95 C: 400 / 800
 -> 92 C: remains severe
 -> 75 C: cap removed, no boost
 -> explicit HIGH: 1200 / 1000
 -> PLL fault: 20 / 1000, SAFE, HIGH rejected
```

Trace 1 (actual 1000 mV) precedes 6 (1200 MHz). Trace 16 (800 MHz) precedes 18 (900 mV). Trace 47–49 shows PLL lock loss/error/zero frequency; 50–52 shows oscillator selection, 20 MHz and PLL disable. Zero frequency is a modeled interruption, not seamless recovery. 53 entries, no overflow. First fault ID 2 correctly classifies PLL hardware error after changing supervision read ordering. Earlier mux failure handling was improved by readback and fallback. Clang caught a `PRIu64` mismatch when division by `1000000ULL` promoted the expression to unsigned long long on LP64.

## 7. Known gaps and production adaptation

PMIC timeout injection currently clears READY before checking whether a transition is pending. DVFS preflight may therefore fail before target write. Move the READY early return before timeout handling (after hardware fault handling), then assert target write and absence of actual voltage change in trace; add downward ordering assertions. This is a proposed change, not applied or reverified. Safety manager branch coverage is 52.13%; add targeted fallback/readback and fault classification tests. Simulator status reads change state; a real timer and hardware status polling would replace this mechanism. Use hardware-specific barriers, device memory attributes, register ownership, real mailbox/shared-memory transport, interrupt or RTOS scheduling, watchdog, verified shutdown path and hardware-in-loop tests. Real safety goals require hazard analysis, independent mechanisms and timing evidence. No real Tegra register or proprietary firmware is used.

## 8. Source reference appendix

The following is the exact uploaded implementation, included to support line-by-line study. Headers are reproduced in section 4; register definitions and implementation follow.

### `include/soc_regs.h`

```c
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
```

### `src/clock_mgr.c`

```c
#include "clock_mgr.h"
#include "hal.h"
#include "pll.h"
#include "soc_regs.h"

clk_status_t clock_set_source(clk_source_t source)
{
    uint32_t requested_mux;

    switch (source)
    {
        case CLK_SOURCE_OSC:

            requested_mux = CLK_MUX_OSC;

            break;

        case CLK_SOURCE_PLL:

            if ((hal_read32(PLL_CTRL_REG) &
                 PLL_CTRL_ENABLE) == 0U)
            {
                return CLK_SOURCE_NOT_READY;
            }

            if ((hal_read32(PLL_ERROR_REG) &
                 PLL_ERROR_FAULT) != 0U)
            {
                return CLK_HW_ERROR;
            }

            if ((hal_read32(PLL_STATUS_REG) &
                 PLL_STATUS_LOCK) == 0U)
            {
                return CLK_SOURCE_NOT_READY;
            }

            requested_mux = CLK_MUX_PLL;

            break;

        default:

            return CLK_INVALID_PARAM;
    }

    hal_update_bits(CLK_MUX_REG,
                    CLK_MUX_MASK,
                    requested_mux);

    /* Verify hardware accepted the request */
    if ((hal_read32(CLK_MUX_REG) &
         CLK_MUX_MASK) != requested_mux)
    {
        return CLK_HW_ERROR;
    }

    return CLK_SUCCESS;
}


clk_status_t clock_set_divider(uint32_t divider)
{
    if ((divider < CLK_DIV_MIN) ||
        (divider > CLK_DIV_MAX))
    {
        return CLK_INVALID_PARAM;
    }

    hal_update_bits(CLK_DIV_REG,
                    CLK_DIV_MASK,
                    divider);

    return CLK_SUCCESS;
}
void clock_set_gate(bool enable)
{
    if (enable)
    {
        hal_set_bits(CLK_GATE_REG,
                     CLK_GATE_ENABLE);
    }
    else
    {
        hal_clear_bits(CLK_GATE_REG,
                       CLK_GATE_ENABLE);
    }
}
uint64_t clock_get_frequency_hz(void)
{
    uint64_t frequency = 0U;
    uint32_t divider;
    uint32_t multiplier;
    uint32_t source;

    /* Clock delivery disabled */
    if ((hal_read32(CLK_GATE_REG) &
         CLK_GATE_ENABLE) == 0U)
    {
        return 0U;
    }

    divider = hal_read32(CLK_DIV_REG) &
              CLK_DIV_MASK;

    if (divider == 0U)
    {
        return 0U;
    }

    source = hal_read32(CLK_MUX_REG) &
             CLK_MUX_MASK;

    if (source == CLK_MUX_OSC)
    {
        frequency = PLL_REF_FREQ_HZ;
    }
    else
    {
        if ((hal_read32(PLL_CTRL_REG) &
             PLL_CTRL_ENABLE) == 0U)
        {
            return 0U;
        }

        if ((hal_read32(PLL_ERROR_REG) &
             PLL_ERROR_FAULT) != 0U)
        {
            return 0U;
        }

        if ((hal_read32(PLL_STATUS_REG) &
             PLL_STATUS_LOCK) == 0U)
        {
            return 0U;
        }

        multiplier = hal_read32(PLL_CONFIG_REG) &
                     PLL_CONFIG_MULT;

        frequency = (uint64_t)PLL_REF_FREQ_HZ *
                    multiplier;
    }

    return frequency / divider;
}

clk_status_t clock_configure_pll(uint32_t multiplier,
                                 uint32_t divider,
                                 uint32_t timeout)
{
    pll_status_t pll_result;
    clk_status_t clk_result;

    /* Validate before modifying hardware */
    if ((multiplier < PLL_MULT_MIN) ||
        (multiplier > PLL_MULT_MAX) ||
        (divider < CLK_DIV_MIN) ||
        (divider > CLK_DIV_MAX) ||
        (timeout == 0U))
    {
        return CLK_INVALID_PARAM;
    }

    /* Switch consumer to safe clock */
    clk_result = clock_set_source(CLK_SOURCE_OSC);

    if (clk_result != CLK_SUCCESS)
    {
        return clk_result;
    }

    /* Disable exclusively owned PLL */
    hal_clear_bits(PLL_CTRL_REG,
                   PLL_CTRL_ENABLE);

    /* Reconfigure and initialize PLL */
    pll_result = pll_init(multiplier, timeout);

    switch (pll_result)
    {
        case PLL_SUCCESS:
            break;

        case PLL_TIMEOUT:
            return CLK_PLL_TIMEOUT;

        case PLL_HW_ERROR:
            return CLK_HW_ERROR;

        case PLL_INVALID_PARAM:
            return CLK_INVALID_PARAM;

        default:
            return CLK_HW_ERROR;
    }

    /* Configure divider before selecting PLL */
    clk_result = clock_set_divider(divider);

    if (clk_result != CLK_SUCCESS)
    {
        hal_clear_bits(PLL_CTRL_REG,
                       PLL_CTRL_ENABLE);

        return clk_result;
    }

    /* Switch consumer back to PLL */
    clk_result = clock_set_source(CLK_SOURCE_PLL);

    if (clk_result != CLK_SUCCESS)
    {
        if (clock_set_source(CLK_SOURCE_OSC)
            == CLK_SUCCESS)
        {
            hal_clear_bits(PLL_CTRL_REG,
                           PLL_CTRL_ENABLE);
        }
        else
        {
            clock_set_gate(false);
        }
    }

    return clk_result;
}
```

### `src/dvfs_mgr.c`

```c
#include <stddef.h>
#include "dvfs_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "hal.h"
#include "soc_regs.h"

#define DVFS_PLL_TIMEOUT  (10U)
#define DVFS_PMIC_TIMEOUT (10U)

typedef struct
{
    uint64_t frequency_hz;
    uint32_t voltage_mv;
    uint32_t multiplier;
    uint32_t divider;

} dvfs_opp_t;

static const dvfs_opp_t g_opp_table[DVFS_OPP_COUNT] =
{
    [DVFS_OPP_LOW] =
        {400000000ULL, 800U, 40U, 2U},

    [DVFS_OPP_NOMINAL] =
        {800000000ULL, 900U, 40U, 1U},

    [DVFS_OPP_HIGH] =
        {1200000000ULL, 1000U, 60U, 1U}
};

static dvfs_state_t g_state = DVFS_STATE_BOOT;

static dvfs_opp_id_t g_current_opp = DVFS_OPP_COUNT;

void dvfs_init(void)
{
    g_state = DVFS_STATE_BOOT;

    g_current_opp = DVFS_OPP_COUNT;
}

dvfs_state_t dvfs_get_state(void)
{
    return g_state;
}

bool dvfs_get_current_opp(dvfs_opp_id_t *opp)
{
    if (opp == NULL)
    {
        return false;
    }

    if (g_state != DVFS_STATE_IDLE)
    {
        return false;
    }

    *opp = g_current_opp;

    return true;
}

static dvfs_status_t dvfs_handle_failure(
    dvfs_status_t reason)
{
    g_state = DVFS_STATE_FAULT;

    g_current_opp = DVFS_OPP_COUNT;

    /* Switch away from the PLL */
    if (clock_set_source(CLK_SOURCE_OSC)
        != CLK_SUCCESS)
    {
        clock_set_gate(false);

        return DVFS_FALLBACK_FAILED;
    }

    /* Verify oscillator selection */
    if ((hal_read32(CLK_MUX_REG) &
         CLK_MUX_MASK) != CLK_MUX_OSC)
    {
        clock_set_gate(false);

        return DVFS_FALLBACK_FAILED;
    }

    /* PLL is no longer selected */
    hal_clear_bits(PLL_CTRL_REG,
                   PLL_CTRL_ENABLE);

    /* Establish deterministic fallback clock */
    if (clock_set_divider(1U) != CLK_SUCCESS)
    {
        clock_set_gate(false);

        return DVFS_FALLBACK_FAILED;
    }

    /* Verify fallback configuration */
    if (((hal_read32(CLK_DIV_REG) &
          CLK_DIV_MASK) != 1U) ||
        ((hal_read32(PLL_CTRL_REG) &
          PLL_CTRL_ENABLE) != 0U))
    {
        clock_set_gate(false);

        return DVFS_FALLBACK_FAILED;
    }

    return reason;
}

dvfs_status_t dvfs_set_opp(dvfs_opp_id_t opp)
{
    const dvfs_opp_t *target;

    uint32_t current_voltage;

    pmic_status_t pmic_result;

    clk_status_t clock_result;

    /* Reject invalid OPP identifiers */
    if ((uint32_t)opp >= (uint32_t)DVFS_OPP_COUNT)
    {
        return DVFS_INVALID_PARAM;
    }

    /* Reject requests after a latched fault */
    if (g_state == DVFS_STATE_FAULT)
    {
        return DVFS_FAULT_LATCHED;
    }

    target = &g_opp_table[opp];

    g_state = DVFS_STATE_TRANSITION;

    /* Read actual hardware voltage */
    current_voltage = pmic_get_voltage_mv();

    /* Verify the current supply state */
    if ((current_voltage < PMIC_VOLT_MIN_MV) ||
        (current_voltage > PMIC_VOLT_MAX_MV) ||
        ((hal_read32(PMIC_ERROR_REG) &
          PMIC_ERROR_FAULT) != 0U) ||
        ((hal_read32(PMIC_STATUS_REG) &
          PMIC_STATUS_READY) == 0U))
    {
        return dvfs_handle_failure(
            DVFS_PMIC_ERROR);
    }

    /* Re-read after checking stabilization */
    current_voltage = pmic_get_voltage_mv();

    /*
     * PHASE 1:
     * Raise voltage before increasing frequency.
     */
    if (target->voltage_mv > current_voltage)
    {
        pmic_result = pmic_set_voltage_mv(
            target->voltage_mv,
            DVFS_PMIC_TIMEOUT);

        if (pmic_result != PMIC_SUCCESS)
        {
            return dvfs_handle_failure(
                DVFS_PMIC_ERROR);
        }
    }

    /*
     * PHASE 2:
     * Configure the target clock frequency.
     */
    clock_result = clock_configure_pll(
        target->multiplier,
        target->divider,
        DVFS_PLL_TIMEOUT);

    if (clock_result != CLK_SUCCESS)
    {
        return dvfs_handle_failure(
            DVFS_CLOCK_ERROR);
    }

    /* Verify the resulting clock frequency */
    if (clock_get_frequency_hz() !=
        target->frequency_hz)
    {
        return dvfs_handle_failure(
            DVFS_CLOCK_ERROR);
    }

    /*
     * PHASE 3:
     * Lower voltage only after frequency
     * has been successfully configured.
     */
    if (target->voltage_mv <
        pmic_get_voltage_mv())
    {
        pmic_result = pmic_set_voltage_mv(
            target->voltage_mv,
            DVFS_PMIC_TIMEOUT);

        if (pmic_result != PMIC_SUCCESS)
        {
            return dvfs_handle_failure(
                DVFS_PMIC_ERROR);
        }
    }

    /* Final voltage verification */
    if (pmic_get_voltage_mv() !=
        target->voltage_mv)
    {
        return dvfs_handle_failure(
            DVFS_PMIC_ERROR);
    }

    /* Commit the new operating point */
    g_current_opp = opp;

    g_state = DVFS_STATE_IDLE;

    return DVFS_SUCCESS;
}
void dvfs_latch_fault(void)
{
    g_state = DVFS_STATE_FAULT;

    g_current_opp = DVFS_OPP_COUNT;
}
```

### `src/hal.c`

```c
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
```

### `src/ipc.c`

```c
#include "ipc.h"
#include "dvfs_mgr.h"
#include "safety_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "thermal_mgr.h"
#include "temp_sensor.h"

static ipc_status_t ipc_handle_set_opp(
    uint32_t argument)
{
    dvfs_status_t result;

    if (argument >= (uint32_t)DVFS_OPP_COUNT)
    {
        return IPC_INVALID_ARGUMENT;
    }
    /* Refresh thermal policy before processing */
    thermal_poll();
    if (!safety_performance_allowed())
    {
        return IPC_ACCESS_DENIED;
    }
    if (!thermal_opp_allowed(
            (dvfs_opp_id_t)argument))
    {
        return IPC_THERMAL_RESTRICTED;
    }
    result = dvfs_set_opp(
        (dvfs_opp_id_t)argument);

    switch (result)
    {
        case DVFS_SUCCESS:

            return IPC_SUCCESS;

        case DVFS_INVALID_PARAM:

            return IPC_INVALID_ARGUMENT;

        case DVFS_FAULT_LATCHED:

            return IPC_ACCESS_DENIED;

        case DVFS_PMIC_ERROR:

            safety_report_fault(FAULT_PMIC);
            break;

        case DVFS_CLOCK_ERROR:

            safety_report_fault(
                FAULT_CLOCK_CONFIG);
            break;

        case DVFS_FALLBACK_FAILED:

            safety_report_fault(FAULT_INTERNAL);
            break;

        default:

            safety_report_fault(FAULT_INTERNAL);
            break;
    }

    return IPC_HW_ERROR;
}


ipc_status_t ipc_dispatch(
    const ipc_request_t *request,
    ipc_response_t *response)
{
    ipc_status_t status = IPC_SUCCESS;

    dvfs_opp_id_t opp;

    safety_fault_record_t fault_record;

    if ((request == NULL) ||
        (response == NULL))
    {
        return IPC_INVALID_MESSAGE;
    }

    *response = (ipc_response_t){0};

    response->version = IPC_PROTOCOL_VERSION;

    response->request_id = request->request_id;

    if (request->version != IPC_PROTOCOL_VERSION)
    {
        response->status =
            (uint32_t)IPC_INVALID_VERSION;

        return IPC_INVALID_VERSION;
    }

    /*
     * Read-only commands do not accept arguments.
     */
    if ((request->command !=
         (uint32_t)MRQ_SET_OPP) &&
        (request->argument != 0U))
    {
        response->status =
            (uint32_t)IPC_INVALID_ARGUMENT;

        return IPC_INVALID_ARGUMENT;
    }

    switch (request->command)
    {
        case MRQ_SET_OPP:

            status = ipc_handle_set_opp(
                request->argument);

            if (status == IPC_SUCCESS)
            {
                response->data =
                    clock_get_frequency_hz();
            }

            break;

        case MRQ_GET_OPP:

            if (dvfs_get_current_opp(&opp))
            {
                response->data = (uint64_t)opp;
            }
            else
            {
                status = IPC_DATA_UNAVAILABLE;
            }

            break;

        case MRQ_GET_CLOCK:

            response->data =
                clock_get_frequency_hz();

            break;

        case MRQ_GET_VOLTAGE:

            response->data =
                (uint64_t)pmic_get_voltage_mv();

            break;

        case MRQ_GET_SYS_STATE:

            response->data =
                (uint64_t)safety_get_state();

            break;

        case MRQ_GET_FAULT:

            if (safety_get_fault_record(
                    &fault_record))
            {
                response->data =
                    (uint64_t)fault_record.first_fault;
            }
            else
            {
                status = IPC_DATA_UNAVAILABLE;
            }

            break;

    	case MRQ_GET_TEMPERATURE:
	{
            uint32_t temperature_mc;

            if (temp_read_mc(&temperature_mc)
                == TEMP_SUCCESS)
            {
                response->data =
                    (uint64_t)temperature_mc;
            }
            else
            {
                status = IPC_DATA_UNAVAILABLE;
            }

            break;
        }
        default:

            status = IPC_UNKNOWN_COMMAND;

            break;
    }

    response->status = (uint32_t)status;

    return status;
}


static uint32_t ipc_read_le32(
    const uint8_t *buffer)
{
    return ((uint32_t)buffer[0])       |
           ((uint32_t)buffer[1] << 8U) |
           ((uint32_t)buffer[2] << 16U) |
           ((uint32_t)buffer[3] << 24U);
}



static void ipc_write_le32(
    uint8_t *buffer,
    uint32_t value)
{
    buffer[0] = (uint8_t)(value & 0xFFU);

    buffer[1] = (uint8_t)(
        (value >> 8U) & 0xFFU);

    buffer[2] = (uint8_t)(
        (value >> 16U) & 0xFFU);

    buffer[3] = (uint8_t)(
        (value >> 24U) & 0xFFU);
}

static void ipc_write_le64(
    uint8_t *buffer,
    uint64_t value)
{
    ipc_write_le32(
        buffer,
        (uint32_t)(value & 0xFFFFFFFFULL));

    ipc_write_le32(
        &buffer[4],
        (uint32_t)(value >> 32U));
}


ipc_status_t ipc_process_message(
    const uint8_t *request_buffer,
    size_t request_length,
    uint8_t *response_buffer,
    size_t response_capacity)
{
    ipc_request_t request;

    ipc_response_t response;

    ipc_status_t status;

    if ((request_buffer == NULL) ||
        (response_buffer == NULL))
    {
        return IPC_INVALID_MESSAGE;
    }

    if ((request_length != IPC_REQUEST_SIZE) ||
        (response_capacity < IPC_RESPONSE_SIZE))
    {
        return IPC_INVALID_MESSAGE;
    }

    /* Deserialize request into local storage */
    request.version =
        ipc_read_le32(&request_buffer[0]);

    request.request_id =
        ipc_read_le32(&request_buffer[4]);

    request.command =
        ipc_read_le32(&request_buffer[8]);

    request.argument =
        ipc_read_le32(&request_buffer[12]);

    /* Process the validated message */
    status = ipc_dispatch(&request, &response);

    /* Serialize response */
    ipc_write_le32(
        &response_buffer[0],
        response.version);

    ipc_write_le32(
        &response_buffer[4],
        response.request_id);

    ipc_write_le32(
        &response_buffer[8],
        response.status);

    ipc_write_le32(
        &response_buffer[12],
        response.reserved);

    ipc_write_le64(
        &response_buffer[16],
        response.data);

    return status;
}
```

### `src/pll.c`

```c
#include "pll.h"
#include "hal.h"
#include "soc_regs.h"

pll_status_t pll_init(uint32_t multiplier,
                      uint32_t timeout)
{
    pll_status_t status = PLL_TIMEOUT;
    uint32_t i = 0U;

    /* Validate input parameters */
    if ((multiplier < PLL_MULT_MIN) ||
        (multiplier > PLL_MULT_MAX) ||
        (timeout == 0U))
    {
        return PLL_INVALID_PARAM;
    }

    /* Configure PLL multiplier */
    hal_update_bits(PLL_CONFIG_REG,
                    PLL_CONFIG_MULT,
                    multiplier);

    /* Enable PLL */
    hal_set_bits(PLL_CTRL_REG,
                 PLL_CTRL_ENABLE);

    /* Poll for hardware fault or PLL lock */
    for (i = 0U; i < timeout; i++)
    {
        if ((hal_read32(PLL_ERROR_REG) &
             PLL_ERROR_FAULT) != 0U)
        {
            status = PLL_HW_ERROR;
            break;
        }

        if ((hal_read32(PLL_STATUS_REG) &
             PLL_STATUS_LOCK) != 0U)
        {
            status = PLL_SUCCESS;
            break;
        }
    }

    /* Failure cleanup */
    if (status != PLL_SUCCESS)
    {
        hal_clear_bits(PLL_CTRL_REG,
                       PLL_CTRL_ENABLE);
    }

    return status;
}
```

### `src/pmic.c`

```c
#include "pmic.h"
#include "hal.h"
#include "soc_regs.h"

uint32_t pmic_get_voltage_mv(void)
{
    return hal_read32(PMIC_ACTUAL_REG) &
           PMIC_VOLT_MASK;
}

pmic_status_t pmic_set_voltage_mv(uint32_t voltage_mv,
                                  uint32_t timeout)
{
    uint32_t i;

    /* Validate request */
    if ((voltage_mv < PMIC_VOLT_MIN_MV) ||
        (voltage_mv > PMIC_VOLT_MAX_MV) ||
        (timeout == 0U))
    {
        return PMIC_INVALID_PARAM;
    }

    /* Reject requests when a fault is latched */
    if ((hal_read32(PMIC_ERROR_REG) &
         PMIC_ERROR_FAULT) != 0U)
    {
        return PMIC_HW_ERROR;
    }

    /* Request new voltage */
    hal_update_bits(PMIC_TARGET_REG,
                    PMIC_VOLT_MASK,
                    voltage_mv);

    /* Wait for voltage stabilization */
    for (i = 0U; i < timeout; i++)
    {
        uint32_t status;

        status = hal_read32(PMIC_STATUS_REG);

        /* Hardware fault takes priority */
        if ((hal_read32(PMIC_ERROR_REG) &
             PMIC_ERROR_FAULT) != 0U)
        {
            return PMIC_HW_ERROR;
        }

        if ((status & PMIC_STATUS_READY) != 0U)
        {
            /* Verify actual voltage */
            if (pmic_get_voltage_mv() != voltage_mv)
            {
                return PMIC_VOLTAGE_MISMATCH;
            }

            return PMIC_SUCCESS;
        }
    }

    return PMIC_TIMEOUT;
}
```

### `src/safety_mgr.c`

```c
#include "safety_mgr.h"
#include "dvfs_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "hal.h"
#include "soc_regs.h"

#include <stddef.h>

static system_state_t g_system_state =
    SYS_STATE_BOOT;

static safety_fault_record_t g_fault_record;

void safety_init(void)
{
    g_system_state = SYS_STATE_BOOT;

    g_fault_record =
        (safety_fault_record_t){0};
}

system_state_t safety_get_state(void)
{
    return g_system_state;
}

bool safety_performance_allowed(void)
{
    return g_system_state == SYS_STATE_NORMAL;
}

bool safety_get_fault_record(
    safety_fault_record_t *record)
{
    if ((record == NULL) ||
        (g_fault_record.first_fault == FAULT_NONE))
    {
        return false;
    }

    *record = g_fault_record;

    return true;
}


static void safety_capture_fault(fault_id_t fault)
{
    if (g_fault_record.first_fault == FAULT_NONE)
    {
        g_fault_record.first_fault = fault;

        g_fault_record.pll_ctrl =
            hal_read32(PLL_CTRL_REG);

        g_fault_record.pll_status =
            hal_read32(PLL_STATUS_REG);

        g_fault_record.pll_error =
            hal_read32(PLL_ERROR_REG);

        g_fault_record.pmic_status =
            hal_read32(PMIC_STATUS_REG);

        g_fault_record.pmic_error =
            hal_read32(PMIC_ERROR_REG);

        g_fault_record.clock_mux =
            hal_read32(CLK_MUX_REG);

        g_fault_record.clock_divider =
            hal_read32(CLK_DIV_REG);

        g_fault_record.clock_gate =
            hal_read32(CLK_GATE_REG);

        g_fault_record.frequency_hz =
            clock_get_frequency_hz();

        g_fault_record.voltage_mv =
            pmic_get_voltage_mv();
    }

    g_fault_record.latest_fault = fault;

    /* Saturating counter */
    if (g_fault_record.fault_count < UINT32_MAX)
    {
        g_fault_record.fault_count++;
    }
}


static bool safety_force_fallback_clock(void)
{
    /* Switch to the independent oscillator */
    if (clock_set_source(CLK_SOURCE_OSC)
        != CLK_SUCCESS)
    {
        return false;
    }

    /* Confirm source selection */
    if ((hal_read32(CLK_MUX_REG) &
         CLK_MUX_MASK) != CLK_MUX_OSC)
    {
        return false;
    }

    /* Disable PLL only after switching away */
    hal_clear_bits(PLL_CTRL_REG,
                   PLL_CTRL_ENABLE);

    if (clock_set_divider(1U) != CLK_SUCCESS)
    {
        return false;
    }

    /* Verify final register configuration */
    if (((hal_read32(PLL_CTRL_REG) &
          PLL_CTRL_ENABLE) != 0U) ||
        ((hal_read32(CLK_DIV_REG) &
          CLK_DIV_MASK) != 1U))
    {
        return false;
    }

    /* Do not re-enable an already gated domain */
    if ((hal_read32(CLK_GATE_REG) &
         CLK_GATE_ENABLE) == 0U)
    {
        return false;
    }

    if (clock_get_frequency_hz() !=
        (uint64_t)PLL_REF_FREQ_HZ)
    {
        return false;
    }

    return true;
}

static bool safety_voltage_is_valid(void)
{
    uint32_t status;
    uint32_t voltage;

    status = hal_read32(PMIC_STATUS_REG);

    voltage = pmic_get_voltage_mv();

    if ((hal_read32(PMIC_ERROR_REG) &
         PMIC_ERROR_FAULT) != 0U)
    {
        return false;
    }

    if ((status & PMIC_STATUS_READY) == 0U)
    {
        return false;
    }

    if ((voltage < PMIC_SAFE_VOLT_MV) ||
        (voltage > PMIC_VOLT_MAX_MV))
    {
        return false;
    }

    return true;
}
static void safety_escalate(void)
{
    dvfs_latch_fault();

    /* Request managed domain clock shutdown */
    clock_set_gate(false);

    g_system_state = SYS_STATE_ESCALATION;
}

void safety_report_fault(fault_id_t fault)
{
    system_state_t requested_state;

    if (fault == FAULT_NONE)
    {
        return;
    }

    /* Unknown fault IDs are internal errors */
    if ((uint32_t)fault >=
        (uint32_t)FAULT_COUNT)
    {
        fault = FAULT_INTERNAL;
    }

    safety_capture_fault(fault);

    /* Prevent any further DVFS transitions */
    dvfs_latch_fault();

    /* Never downgrade an escalated state */
    if (g_system_state == SYS_STATE_ESCALATION)
    {
        clock_set_gate(false);

        return;
    }

    /* Critical thermal fault requires shutdown */
    if (fault == FAULT_CRITICAL_TEMP)
    {
        safety_escalate();

        return;
    }

    switch (fault)
    {
        case FAULT_PLL_TIMEOUT:
        case FAULT_OVERTEMP:

            requested_state = SYS_STATE_DEGRADED;
            break;

        default:

            requested_state = SYS_STATE_SAFE;
            break;
    }

    /* Never downgrade SAFE to DEGRADED */
    if (g_system_state == SYS_STATE_SAFE)
    {
        requested_state = SYS_STATE_SAFE;
    }

    if (!safety_force_fallback_clock())
    {
        safety_escalate();

        return;
    }

    if (!safety_voltage_is_valid())
    {
        safety_escalate();

        return;
    }

    g_system_state = requested_state;
}

void safety_poll(void)
{
    uint32_t pmic_status;
    uint32_t voltage;
    uint64_t frequency;
    uint32_t required_voltage;

    if (g_system_state == SYS_STATE_ESCALATION)
    {
        clock_set_gate(false);

        return;
    }

    if (g_system_state == SYS_STATE_BOOT)
    {
        return;
    }

    pmic_status = hal_read32(PMIC_STATUS_REG);

    if (((hal_read32(PMIC_ERROR_REG) &
          PMIC_ERROR_FAULT) != 0U) ||
        ((pmic_status & PMIC_STATUS_READY) == 0U))
    {
        safety_report_fault(FAULT_PMIC);

        return;
    }

    voltage = pmic_get_voltage_mv();

    if ((voltage < PMIC_SAFE_VOLT_MV) ||
        (voltage > PMIC_VOLT_MAX_MV))
    {
        safety_report_fault(FAULT_PMIC);

        return;
    }

    if ((hal_read32(CLK_MUX_REG) &
         CLK_MUX_MASK) == CLK_MUX_PLL)
    {
        uint32_t pll_status;
        uint32_t pll_error;
        uint32_t pll_ctrl;

        pll_ctrl = hal_read32(PLL_CTRL_REG);

        pll_status = hal_read32(PLL_STATUS_REG);

        pll_error = hal_read32(PLL_ERROR_REG);

        /* Hardware fault takes priority */
        if ((pll_error & PLL_ERROR_FAULT) != 0U)
        {
            safety_report_fault(FAULT_PLL_HW);

            return;
        }

        if (((pll_ctrl & PLL_CTRL_ENABLE) == 0U) ||
            ((pll_status & PLL_STATUS_LOCK) == 0U))
        {
            safety_report_fault(FAULT_CLOCK_CONFIG);

            return;
        }
    }
    frequency = clock_get_frequency_hz();

    if (frequency == 0ULL)
    {
        safety_report_fault(
            FAULT_CLOCK_CONFIG);

        return;
    }

    if (frequency <= 400000000ULL)
    {
        required_voltage = 800U;
    }
    else if (frequency <= 800000000ULL)
    {
        required_voltage = 900U;
    }
    else if (frequency <= 1200000000ULL)
    {
        required_voltage = 1000U;
    }
    else
    {
        safety_report_fault(
            FAULT_SAFETY_VIOLATION);

        return;
    }

    if (voltage < required_voltage)
    {
        safety_report_fault(
            FAULT_SAFETY_VIOLATION);

        return;
    }

    if ((g_system_state == SYS_STATE_SAFE) ||
        (g_system_state == SYS_STATE_DEGRADED))
    {
        if ((frequency !=
             (uint64_t)PLL_REF_FREQ_HZ) ||
            ((hal_read32(PLL_CTRL_REG) &
              PLL_CTRL_ENABLE) != 0U))
        {
            safety_report_fault(
                FAULT_CLOCK_CONFIG);
        }
    }
}

bool safety_start(void)
{
    if (g_system_state != SYS_STATE_BOOT)
    {
        return false;
    }

    if (!safety_force_fallback_clock())
    {
        safety_report_fault(
            FAULT_CLOCK_CONFIG);

        return false;
    }

    if (!safety_voltage_is_valid())
    {
        safety_report_fault(FAULT_PMIC);

        return false;
    }

    g_system_state = SYS_STATE_NORMAL;

    return true;
}
```

### `src/sim_hw.c`

```c
#include "sim_hw.h"
#include "soc_regs.h"
#include "trace.h"

#define SIM_PLL_LOCK_TICKS (4U)
#define SIM_PMIC_SETTLE_TICKS (3U)

typedef struct
{
    uint32_t target_mv;
    uint32_t actual_mv;
    uint32_t status;
    uint32_t error;

    uint32_t settle_ticks;

    bool inject_fault;
    bool inject_timeout;

} sim_pmic_t;

typedef struct
{
    uint32_t ctrl;
    uint32_t status;
    uint32_t config;
    uint32_t error;

    uint32_t lock_ticks;

    bool inject_fault;
    bool inject_timeout;
    uint8_t padding[2U];

} sim_pll_t;

typedef struct
{
    uint32_t mux;
    uint32_t divider;
    uint32_t gate;

} sim_clk_t;
typedef struct
{
    uint32_t temperature_mc;
    uint32_t status;

} sim_temp_t;

typedef struct
{
    uint32_t pll_enable;
    uint32_t pll_lock;
    uint32_t pll_config;
    uint32_t pll_error;

    uint32_t clock_source;
    uint32_t clock_divider;
    uint32_t clock_gate;

    uint32_t voltage_target;
    uint32_t voltage_actual;

    uint32_t temperature;

    uint64_t frequency;

} sim_trace_snapshot_t;

static sim_trace_snapshot_t g_previous_snapshot;

static sim_temp_t g_temp;
static sim_clk_t g_clk;
static sim_pll_t g_pll;
static sim_pmic_t g_pmic;

static uint32_t g_safety_violations;
static bool g_inject_mux_failure;

static uint64_t sim_trace_frequency(void)
{
    uint64_t frequency;

    uint32_t divider =
        g_clk.divider & CLK_DIV_MASK;

    if (((g_clk.gate & CLK_GATE_ENABLE)
         == 0U) ||
        (divider == 0U))
    {
        return 0U;
    }

    if ((g_clk.mux & CLK_MUX_MASK)
        == CLK_MUX_OSC)
    {
        frequency = PLL_REF_FREQ_HZ;
    }
    else
    {
        if (((g_pll.ctrl & PLL_CTRL_ENABLE)
             == 0U) ||
            ((g_pll.status & PLL_STATUS_LOCK)
             == 0U) ||
            ((g_pll.error & PLL_ERROR_FAULT)
             != 0U))
        {
            return 0U;
        }

        frequency =
            (uint64_t)PLL_REF_FREQ_HZ *
            (g_pll.config & PLL_CONFIG_MULT);
    }

    return frequency / divider;
}

static void sim_check_safety(void)
{
    uint64_t frequency;
    uint32_t divider;
    uint32_t required_voltage;

    /* No delivered clock */
    if ((g_clk.gate & CLK_GATE_ENABLE) == 0U)
    {
        return;
    }

    divider = g_clk.divider & CLK_DIV_MASK;

    if (divider == 0U)
    {
        g_safety_violations++;
        return;
    }

    if ((g_clk.mux & CLK_MUX_MASK)
        == CLK_MUX_PLL)
    {
        /* PLL must be enabled and locked */
        if (((g_pll.ctrl & PLL_CTRL_ENABLE)
             == 0U) ||
            ((g_pll.status & PLL_STATUS_LOCK)
             == 0U) ||
            ((g_pll.error & PLL_ERROR_FAULT)
             != 0U))
        {
            g_safety_violations++;
            return;
        }

        frequency = (uint64_t)PLL_REF_FREQ_HZ *
                    (g_pll.config & PLL_CONFIG_MULT);
    }
    else
    {
        frequency = PLL_REF_FREQ_HZ;
    }

    frequency /= divider;

    /* Independently defined safety envelope */
    if (frequency <= 400000000ULL)
    {
        required_voltage = 800U;
    }
    else if (frequency <= 800000000ULL)
    {
        required_voltage = 900U;
    }
    else if (frequency <= 1200000000ULL)
    {
        required_voltage = 1000U;
    }
    else
    {
        /* Unsupported CPU frequency */
        g_safety_violations++;
        return;
    }

    if ((g_pmic.actual_mv < required_voltage) ||
        (g_pmic.actual_mv > PMIC_VOLT_MAX_MV))
    {
        g_safety_violations++;
    }
}

static sim_trace_snapshot_t sim_capture_snapshot(void)
{
    const sim_trace_snapshot_t snapshot =
    {
        .pll_enable =
            g_pll.ctrl & PLL_CTRL_ENABLE,

        .pll_lock =
            g_pll.status & PLL_STATUS_LOCK,

        .pll_config =
            g_pll.config & PLL_CONFIG_MULT,

        .pll_error = g_pll.error,

        .clock_source =
            g_clk.mux & CLK_MUX_MASK,

        .clock_divider =
            g_clk.divider & CLK_DIV_MASK,

        .clock_gate =
            g_clk.gate & CLK_GATE_ENABLE,

        .voltage_target =
            g_pmic.target_mv,

        .voltage_actual =
            g_pmic.actual_mv,

        .temperature =
            g_temp.temperature_mc,

        .frequency =
            sim_trace_frequency()
    };

    return snapshot;
}

static void sim_trace_change(
    trace_event_id_t event,
    uint64_t previous,
    uint64_t current)
{
    if (previous != current)
    {
        (void)trace_record(event, current);
    }
}

static void sim_trace_update(void)
{
    const sim_trace_snapshot_t current =
        sim_capture_snapshot();

    sim_trace_change(
        TRACE_PLL_ENABLE,
        g_previous_snapshot.pll_enable,
        current.pll_enable);

    sim_trace_change(
        TRACE_PLL_LOCK,
        g_previous_snapshot.pll_lock,
        current.pll_lock);

    sim_trace_change(
        TRACE_PLL_CONFIG,
        g_previous_snapshot.pll_config,
        current.pll_config);

    sim_trace_change(
        TRACE_PLL_ERROR,
        g_previous_snapshot.pll_error,
        current.pll_error);

    sim_trace_change(
        TRACE_CLOCK_SOURCE,
        g_previous_snapshot.clock_source,
        current.clock_source);

    sim_trace_change(
        TRACE_CLOCK_DIVIDER,
        g_previous_snapshot.clock_divider,
        current.clock_divider);

    sim_trace_change(
        TRACE_CLOCK_GATE,
        g_previous_snapshot.clock_gate,
        current.clock_gate);

    sim_trace_change(
        TRACE_VOLTAGE_TARGET,
        g_previous_snapshot.voltage_target,
        current.voltage_target);

    sim_trace_change(
        TRACE_VOLTAGE_ACTUAL,
        g_previous_snapshot.voltage_actual,
        current.voltage_actual);

    sim_trace_change(
        TRACE_TEMPERATURE,
        g_previous_snapshot.temperature,
        current.temperature);

    sim_trace_change(
        TRACE_FREQUENCY,
        g_previous_snapshot.frequency,
        current.frequency);

    g_previous_snapshot = current;
}

uint32_t sim_hw_get_safety_violations(void)
{
    return g_safety_violations;
}

void sim_hw_reset(void)
{
    g_pll = (sim_pll_t){0};
    g_clk = (sim_clk_t){0};

    /* Safe reset clock configuration */
    g_clk.mux = CLK_MUX_OSC;
    g_clk.divider = 1U;
    g_clk.gate = CLK_GATE_ENABLE;
    g_pmic = (sim_pmic_t){0};

    g_pmic.target_mv = PMIC_BOOT_VOLT_MV;
    g_pmic.actual_mv = PMIC_BOOT_VOLT_MV;
    g_pmic.status = PMIC_STATUS_READY;
    g_safety_violations = 0U;
    g_inject_mux_failure = false;
    g_temp = (sim_temp_t){0};

    g_temp.temperature_mc = TEMP_BOOT_MC;

    g_temp.status = TEMP_STATUS_VALID;
    trace_reset();

    g_previous_snapshot = sim_capture_snapshot();
}

void sim_hw_tick(void)
{
    /* PLL disabled */
    if ((g_pll.ctrl & PLL_CTRL_ENABLE) == 0U)
    {
        g_pll.status &= ~PLL_STATUS_LOCK;
        g_pll.lock_ticks = 0U;
        return;
    }

    /* Hardware fault */
    if (g_pll.inject_fault)
    {
        g_pll.error |= PLL_ERROR_FAULT;
        g_pll.status &= ~PLL_STATUS_LOCK;
        return;
    }

    /* Simulate PLL failing to lock */
    if (g_pll.inject_timeout)
    {
        g_pll.status &= ~PLL_STATUS_LOCK;
        return;
    }

    /* PLL lock acquisition */
    if (g_pll.lock_ticks < SIM_PLL_LOCK_TICKS)
    {
        g_pll.lock_ticks++;
    }

    if (g_pll.lock_ticks >= SIM_PLL_LOCK_TICKS)
    {
        g_pll.status |= PLL_STATUS_LOCK;
    }
}

static void sim_pmic_tick(void)
{
    if (g_pmic.inject_fault)
    {
        g_pmic.error |= PMIC_ERROR_FAULT;
        g_pmic.status &= ~PMIC_STATUS_READY;
        return;
    }

    if (g_pmic.inject_timeout)
    {
        g_pmic.status &= ~PMIC_STATUS_READY;
        return;
    }

    if ((g_pmic.status & PMIC_STATUS_READY) != 0U)
    {
        return;
    }

    if (g_pmic.settle_ticks < SIM_PMIC_SETTLE_TICKS)
    {
        g_pmic.settle_ticks++;
    }

    if (g_pmic.settle_ticks >= SIM_PMIC_SETTLE_TICKS)
    {
        g_pmic.actual_mv = g_pmic.target_mv;

        g_pmic.status |= PMIC_STATUS_READY;
    }
}

uint32_t sim_hw_read32(uintptr_t address)
{
    uint32_t value = 0U;

    switch (address)
    {
        case PLL_CTRL_REG:
            value = g_pll.ctrl;
            break;

        case PLL_STATUS_REG:
            sim_hw_tick();
            value = g_pll.status;
            break;

        case PLL_CONFIG_REG:
            value = g_pll.config;
            break;

        case PLL_ERROR_REG:
            value = g_pll.error;
            break;

	case CLK_MUX_REG:
             value = g_clk.mux;
	    break;
	case CLK_DIV_REG:
	    value = g_clk.divider;
	    break;

	case CLK_GATE_REG:
	    value = g_clk.gate;
	    break;
	case PMIC_TARGET_REG:
	    value = g_pmic.target_mv;
	    break;

	case PMIC_ACTUAL_REG:
	    value = g_pmic.actual_mv;
	    break;

	case PMIC_STATUS_REG:
	    sim_pmic_tick();
	    value = g_pmic.status;
	    break;

	case PMIC_ERROR_REG:
	    value = g_pmic.error;
	    break;
        case TEMP_VALUE_REG:
            value = g_temp.temperature_mc;
            break;

        case TEMP_STATUS_REG:
            value = g_temp.status;
            break;

        default:
            /* Unsupported register address */
            break;
    }
    sim_check_safety();
    sim_trace_update();
    return value;
}

void sim_hw_write32(uintptr_t address, uint32_t value)
{
    switch (address)
    {
        case PLL_CTRL_REG:

            g_pll.ctrl = value;

            if ((value & PLL_CTRL_ENABLE) == 0U)
            {
                g_pll.status &= ~PLL_STATUS_LOCK;
                g_pll.lock_ticks = 0U;
            }
            else if (g_pll.inject_fault)
            {
                g_pll.error |= PLL_ERROR_FAULT;
                g_pll.status &= ~PLL_STATUS_LOCK;
            }
            else
            {
                /* PLL enabled */
            }

            break;

        case PLL_CONFIG_REG:
            g_pll.config = value;
            break;

        case PLL_STATUS_REG:
	    break;
        case PLL_ERROR_REG:
            /* Read-only registers */
            break;

	case CLK_MUX_REG:

	    if (!g_inject_mux_failure)
	    {
	        g_clk.mux = value;
	    }

	    break;
	case CLK_DIV_REG:
	    g_clk.divider = value;
	    break;

	case CLK_GATE_REG:
	    g_clk.gate = value;
	    break;
        case PMIC_TARGET_REG:

	    g_pmic.target_mv = value & PMIC_VOLT_MASK;

	    g_pmic.settle_ticks = 0U;

	    g_pmic.status &= ~PMIC_STATUS_READY;

	    if (g_pmic.inject_fault)
	    {
	        g_pmic.error |= PMIC_ERROR_FAULT;
	    }

	    break;

	case PMIC_ACTUAL_REG:
	    break;
	case PMIC_STATUS_REG:
	    break;
	case PMIC_ERROR_REG:
	    /* Read-only registers */
	    break;
	case TEMP_VALUE_REG:
	    break;
	case TEMP_STATUS_REG:
	    /* Read-only sensor registers */
	    break;
	default:
            /* Unsupported register address */
            break;
    }
    sim_check_safety();
    sim_trace_update();
}

void sim_hw_inject_pll_fault(bool enable)
{
    g_pll.inject_fault = enable;
}

void sim_hw_inject_lock_timeout(bool enable)
{
    g_pll.inject_timeout = enable;
}

void sim_hw_inject_pmic_fault(bool enable)
{
    g_pmic.inject_fault = enable;
}

void sim_hw_inject_pmic_timeout(bool enable)
{
    g_pmic.inject_timeout = enable;
}

void sim_hw_inject_mux_failure(bool enable)
{
    g_inject_mux_failure = enable;
}
void sim_hw_set_temperature_mc(
    uint32_t temperature_mc)
{
    g_temp.temperature_mc = temperature_mc;
    sim_trace_update();
}

void sim_hw_inject_temp_fault(bool enable)
{
    if (enable)
    {
        g_temp.status = TEMP_STATUS_FAULT;
    }
    else
    {
        g_temp.status = TEMP_STATUS_VALID;
    }
}
```

### `src/temp_sensor.c`

```c
#include <stddef.h>

#include "temp_sensor.h"
#include "soc_regs.h"
#include "hal.h"

temp_status_t temp_read_mc(
    uint32_t *temperature_mc)
{
    uint32_t status;
    uint32_t value;

    if (temperature_mc == NULL)
    {
        return TEMP_INVALID_PARAM;
    }

    status = hal_read32(TEMP_STATUS_REG);

    if ((status & TEMP_STATUS_FAULT) != 0U)
    {
        return TEMP_HW_ERROR;
    }

    if ((status & TEMP_STATUS_VALID) == 0U)
    {
        return TEMP_NOT_READY;
    }

    value = hal_read32(TEMP_VALUE_REG);

    if (value > TEMP_MAX_MC)
    {
        return TEMP_OUT_OF_RANGE;
    }

    *temperature_mc = value;

    return TEMP_SUCCESS;
}
```

### `src/thermal_mgr.c`

```c
#include "thermal_mgr.h"
#include "temp_sensor.h"
#include "safety_mgr.h"

static thermal_state_t g_thermal_state;

void thermal_init(void)
{
    g_thermal_state = THERMAL_STATE_NORMAL;
}

thermal_state_t thermal_get_state(void)
{
    return g_thermal_state;
}

dvfs_opp_id_t thermal_get_max_opp(void)
{
    switch (g_thermal_state)
    {
        case THERMAL_STATE_NORMAL:

            return DVFS_OPP_HIGH;

        case THERMAL_STATE_THROTTLED:

            return DVFS_OPP_NOMINAL;

        case THERMAL_STATE_SEVERE:
        case THERMAL_STATE_CRITICAL:
        default:

            return DVFS_OPP_LOW;
    }
}

bool thermal_opp_allowed(dvfs_opp_id_t opp)
{
    if ((uint32_t)opp >=
        (uint32_t)DVFS_OPP_COUNT)
    {
        return false;
    }

    if (g_thermal_state ==
        THERMAL_STATE_CRITICAL)
    {
        return false;
    }

    return ((uint32_t)opp <=
            (uint32_t)thermal_get_max_opp());
}


static thermal_state_t thermal_next_state(
    uint32_t temperature_mc)
{
    /* Critical state remains latched */
    if (g_thermal_state ==
        THERMAL_STATE_CRITICAL)
    {
        return THERMAL_STATE_CRITICAL;
    }

    /* Higher severity takes priority */
    if (temperature_mc >= THERMAL_CRITICAL_MC)
    {
        return THERMAL_STATE_CRITICAL;
    }

    if (temperature_mc >= THERMAL_SEVERE_MC)
    {
        return THERMAL_STATE_SEVERE;
    }

    if ((g_thermal_state ==
         THERMAL_STATE_SEVERE) &&
        (temperature_mc >
         THERMAL_SEVERE_EXIT_MC))
    {
        return THERMAL_STATE_SEVERE;
    }

    if (temperature_mc >= THERMAL_THROTTLE_MC)
    {
        return THERMAL_STATE_THROTTLED;
    }

    if (((g_thermal_state ==
          THERMAL_STATE_THROTTLED) ||
         (g_thermal_state ==
          THERMAL_STATE_SEVERE)) &&
        (temperature_mc >
         THERMAL_THROTTLE_EXIT_MC))
    {
        return THERMAL_STATE_THROTTLED;
    }

    return THERMAL_STATE_NORMAL;
}


void thermal_poll(void)
{
    uint32_t temperature_mc;

    temp_status_t temp_result;

    dvfs_opp_id_t current_opp;
    dvfs_opp_id_t max_opp;

    dvfs_status_t dvfs_result;

    if (g_thermal_state ==
        THERMAL_STATE_CRITICAL)
    {
        return;
    }

    temp_result = temp_read_mc(&temperature_mc);

    if (temp_result != TEMP_SUCCESS)
    {
        g_thermal_state =
            THERMAL_STATE_CRITICAL;

        safety_report_fault(FAULT_INTERNAL);

        return;
    }

    g_thermal_state =
        thermal_next_state(temperature_mc);

    if (g_thermal_state ==
        THERMAL_STATE_CRITICAL)
    {
        safety_report_fault(
            FAULT_CRITICAL_TEMP);

        return;
    }

    if (!safety_performance_allowed())
    {
        return;
    }

    max_opp = thermal_get_max_opp();

    if (!dvfs_get_current_opp(&current_opp))
    {
        /* No active OPP, e.g. safe boot clock */
        return;
    }

    if ((uint32_t)current_opp <=
        (uint32_t)max_opp)
    {
        return;
    }

    /* Automatically reduce performance */
    dvfs_result = dvfs_set_opp(max_opp);

    if (dvfs_result != DVFS_SUCCESS)
    {
        switch (dvfs_result)
        {
            case DVFS_PMIC_ERROR:

                safety_report_fault(FAULT_PMIC);

                break;

            case DVFS_CLOCK_ERROR:

                safety_report_fault(
                    FAULT_CLOCK_CONFIG);

                break;

            default:

                safety_report_fault(
                    FAULT_INTERNAL);

                break;
        }
    }
}
```

### `src/trace.c`

```c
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
```

### `main.c`

```c
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <inttypes.h>

#include "sim_hw.h"
#include "dvfs_mgr.h"
#include "safety_mgr.h"
#include "thermal_mgr.h"
#include "clock_mgr.h"
#include "pmic.h"
#include "ipc.h"
#include "trace.h"

static uint32_t g_request_id = 1U;

static const char *system_state_name(
    system_state_t state)
{
    switch (state)
    {
        case SYS_STATE_BOOT:
            return "BOOT";

        case SYS_STATE_NORMAL:
            return "NORMAL";

        case SYS_STATE_DEGRADED:
            return "DEGRADED";

        case SYS_STATE_SAFE:
            return "SAFE";

        case SYS_STATE_ESCALATION:
            return "ESCALATION";

        default:
            return "UNKNOWN";
    }
}

static const char *thermal_state_name(
    thermal_state_t state)
{
    switch (state)
    {
        case THERMAL_STATE_NORMAL:
            return "NORMAL";

        case THERMAL_STATE_THROTTLED:
            return "THROTTLED";

        case THERMAL_STATE_SEVERE:
            return "SEVERE";

        case THERMAL_STATE_CRITICAL:
            return "CRITICAL";

        default:
            return "UNKNOWN";
    }
}

static void print_state(void)
{
    printf("System state  : %s\n",
           system_state_name(
               safety_get_state()));

    printf("Thermal state : %s\n",
           thermal_state_name(
               thermal_get_state()));

    printf("Frequency     : %" PRIu64 " MHz\n",
           clock_get_frequency_hz() /
           UINT64_C(1000000));
    printf("Voltage       : %" PRIu32 " mV\n",
           pmic_get_voltage_mv());

    printf("Performance   : %s\n",
           safety_performance_allowed()
           ? "ALLOWED" : "BLOCKED");
}

static bool verify(
    bool condition,
    const char *description)
{
    printf("[%s] %s\n",
           condition ? "PASS" : "FAIL",
           description);

    return condition;
}

static ipc_status_t send_request(
    uint32_t command,
    uint32_t argument,
    uint64_t *data)
{
    const ipc_request_t request =
    {
        IPC_PROTOCOL_VERSION,
        g_request_id,
        command,
        argument
    };

    ipc_response_t response = {0};

    ipc_status_t status;

    g_request_id++;

    printf("[IPC TX] ID=%" PRIu32
           " CMD=%" PRIu32
           " ARG=%" PRIu32 "\n",
           request.request_id,
           command,
           argument);

    status = ipc_dispatch(
        &request, &response);

    printf("[IPC RX] STATUS=%d"
           " DATA=%" PRIu64 "\n",
           (int)status,
           response.data);

    if (data != NULL)
    {
        *data = response.data;
    }

    return status;
}

static void set_temperature(
    uint32_t temperature_mc)
{
    printf("[ENVIRONMENT] Temperature = "
           "%" PRIu32 " mC\n",
           temperature_mc);

    sim_hw_set_temperature_mc(
        temperature_mc);

    thermal_poll();

    safety_poll();
}

static void print_trace(void)
{
    trace_entry_t entry;
    size_t i;

    printf("\n=== Hardware Event Trace ===\n");

    printf("%-6s %-22s %s\n",
           "SEQ", "EVENT", "VALUE");

    for (i = 0U; i < trace_get_count(); i++)
    {
        if (trace_get_entry(i, &entry))
        {
            printf("%-6" PRIu32
                   " %-22s %" PRIu64 "\n",
                   entry.sequence,
                   trace_event_name(entry.event),
                   entry.value);
        }
    }

    printf("Trace entries : %zu\n",
           trace_get_count());

    printf("Overflow      : %s\n",
           trace_has_overflow()
           ? "YES" : "NO");
}

int main(void)
{
    uint64_t data = 0U;
    safety_fault_record_t fault_record;

    printf("====================================\n");
    printf(" SCPM Firmware - System Demonstration\n");
    printf("====================================\n");

    sim_hw_reset();
    dvfs_init();
    safety_init();
    thermal_init();

    printf("\n[1] System boot\n");

    if (!verify(safety_start(),
                "Startup validation"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[2] Request HIGH OPP\n");

    if (!verify(
        send_request(
            MRQ_SET_OPP,
            DVFS_OPP_HIGH,
            NULL) == IPC_SUCCESS,
        "HIGH OPP accepted"))
    {
        return EXIT_FAILURE;
    }

    if (!verify(
        clock_get_frequency_hz() ==
        1200000000ULL,
        "1200 MHz achieved"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[3] Thermal throttling\n");

    set_temperature(85000U);

    if (!verify(
        clock_get_frequency_hz() ==
        800000000ULL,
        "Automatically throttled to 800 MHz"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[4] Reject excessive performance\n");

    if (!verify(
        send_request(
            MRQ_SET_OPP,
            DVFS_OPP_HIGH,
            NULL) == IPC_THERMAL_RESTRICTED,
        "Thermal policy rejects HIGH OPP"))
    {
        return EXIT_FAILURE;
    }

    printf("\n[5] Severe thermal condition\n");

    set_temperature(95000U);

    if (!verify(
        clock_get_frequency_hz() ==
        400000000ULL,
        "Automatically throttled to 400 MHz"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[6] Cooling and hysteresis\n");

    set_temperature(92000U);

    if (!verify(
        thermal_get_state() ==
        THERMAL_STATE_SEVERE,
        "Hysteresis preserves severe state"))
    {
        return EXIT_FAILURE;
    }

    set_temperature(75000U);

    if (!verify(
        thermal_get_state() ==
        THERMAL_STATE_NORMAL,
        "Thermal restriction removed"))
    {
        return EXIT_FAILURE;
    }

    if (!verify(
        clock_get_frequency_hz() ==
        400000000ULL,
        "No automatic performance boost"))
    {
        return EXIT_FAILURE;
    }

    printf("\n[7] Restore performance through IPC\n");

    if (!verify(
        send_request(
            MRQ_SET_OPP,
            DVFS_OPP_HIGH,
            NULL) == IPC_SUCCESS,
        "HIGH OPP restored"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[8] Pre-fault safety verification\n");

    if (!verify(
        sim_hw_get_safety_violations() == 0U,
        "No unsafe voltage-frequency states"))
    {
        return EXIT_FAILURE;
    }

    printf("\n[9] Inject runtime PLL failure\n");

    sim_hw_inject_pll_fault(true);

    safety_poll();

    if (!verify(
        safety_get_state() == SYS_STATE_SAFE,
        "System enters SAFE state"))
    {
        return EXIT_FAILURE;
    }

    if (!verify(
        clock_get_frequency_hz() ==
        20000000ULL,
        "Oscillator fallback achieved"))
    {
        return EXIT_FAILURE;
    }

    print_state();

    printf("\n[10] Verify fault latching\n");

    if (!verify(
        send_request(
            MRQ_SET_OPP,
            DVFS_OPP_HIGH,
            NULL) == IPC_ACCESS_DENIED,
        "Performance request blocked"))
    {
        return EXIT_FAILURE;
    }

    printf("\n[11] Retrieve diagnostics\n");

    if (!verify(
        safety_get_fault_record(&fault_record),
        "Fault diagnostic record available"))
    {
        return EXIT_FAILURE;
    }

    if (!verify(
        fault_record.first_fault == FAULT_PLL_HW,
        "Correct PLL fault classification"))
    {
        return EXIT_FAILURE;
    }

    printf("First fault : %d\n",
           (int)fault_record.first_fault);

    printf("Fault count : %" PRIu32 "\n",
           fault_record.fault_count);

    printf("PLL error   : 0x%08" PRIX32 "\n",
           fault_record.pll_error);

    printf("Voltage     : %" PRIu32 " mV\n",
           fault_record.voltage_mv);

    if (!verify(
        send_request(
            MRQ_GET_TEMPERATURE,
            0U,
            &data) == IPC_SUCCESS,
        "IPC temperature query available"))
    {
        return EXIT_FAILURE;
    }

    printf("Temperature : %" PRIu64 " mC\n",
           data);

    print_trace();

    if (!verify(
        !trace_has_overflow(),
        "Complete hardware event trace"))
    {
        return EXIT_FAILURE;
    }

    printf("\n====================================\n");
    printf(" SYSTEM DEMONSTRATION PASSED\n");
    printf("====================================\n");

    return EXIT_SUCCESS;
}
```

### `Makefile`

```makefile
CC := clang

CPPFLAGS := -DHOST_SIM -Iinclude

CFLAGS := -std=c11 -Wall -Wextra -Wpedantic \
          -Wconversion -Wshadow -Werror -g -O0

TARGET := scpm

DRIVER_SOURCES := $(wildcard src/*.c)
HEADERS := $(wildcard include/*.h)

TEST_SOURCES := $(wildcard tests/test_*.c)
TEST_TARGETS := $(patsubst tests/%.c,build/%,$(TEST_SOURCES))
SAN_TARGETS := $(addsuffix _san,$(TEST_TARGETS))
COV_TARGETS := $(addsuffix _cov,$(TEST_TARGETS))

.PHONY: all run test sanitize coverage clean

all: $(TARGET)

$(TARGET): main.c $(DRIVER_SOURCES) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) main.c $(DRIVER_SOURCES) -o $@

build:
	mkdir -p build

build/%: tests/%.c $(DRIVER_SOURCES) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(DRIVER_SOURCES) -o $@

build/%_san: tests/%.c $(DRIVER_SOURCES) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) \
		-fsanitize=address,undefined \
		-fno-sanitize-recover=all \
		-fno-omit-frame-pointer \
		$< $(DRIVER_SOURCES) -o $@

build/%_cov: tests/%.c $(DRIVER_SOURCES) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) \
		-fprofile-instr-generate \
		-fcoverage-mapping \
		$< $(DRIVER_SOURCES) -o $@

run: $(TARGET)
	./$(TARGET)

test: $(TEST_TARGETS)
	@set -e; for test in $(TEST_TARGETS); do \
		./$$test; \
	done

sanitize: $(SAN_TARGETS)
	@set -e; for test in $(SAN_TARGETS); do \
		./$$test; \
	done

coverage: $(COV_TARGETS)
	rm -f build/*.profraw
	@set -e; for test in $(COV_TARGETS); do \
		LLVM_PROFILE_FILE="$$test.profraw" ./$$test; \
	done
	llvm-profdata merge -sparse build/*.profraw \
		-o build/coverage.profdata
	llvm-cov report $(firstword $(COV_TARGETS)) \
		$(foreach obj,$(wordlist 2,999,$(COV_TARGETS)),-object=$(obj)) \
		-instr-profile=build/coverage.profdata \
		$(DRIVER_SOURCES)

clean:
	rm -rf build
	rm -f $(TARGET) test_pll test_pll_san \
		test_pll_cov *.o *.profraw *.profdata
```
