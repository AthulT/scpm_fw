# Requirements traceability

Retrospective engineering requirements, not formal safety requirements. Evidence is from named test groups in the uploaded source/log; passing tests do not prove all possible behaviors.

| ID | Requirement | Implementation | Test evidence |
|---|---|---|---|
| CLOCK-01 | Safe boot clock | `src/clock_mgr.c` | `tests/test_clock.c`: Safe boot clock |
| CLOCK-02 | Frequency transitions | `src/clock_mgr.c` | `tests/test_clock.c`: Frequency transitions |
| CLOCK-03 | Invalid requests preserve state | `src/clock_mgr.c` | `tests/test_clock.c`: Invalid requests preserve state |
| CLOCK-04 | Unavailable PLL rejected | `src/clock_mgr.c` | `tests/test_clock.c`: Unavailable PLL rejected |
| CLOCK-05 | PLL timeout fallback | `src/clock_mgr.c` | `tests/test_clock.c`: PLL timeout fallback |
| CLOCK-06 | Hardware fault fallback | `src/clock_mgr.c` | `tests/test_clock.c`: Hardware fault fallback |
| CLOCK-07 | Clock gate control | `src/clock_mgr.c` | `tests/test_clock.c`: Clock gate control |
| CLOCK-08 | 64-bit frequency calculation | `src/clock_mgr.c` | `tests/test_clock.c`: 64-bit frequency calculation |
| CLOCK-09 | Clock mux write failure detection | `src/clock_mgr.c` | `tests/test_clock.c`: Clock mux write failure detection |
| DVFS-01 | DVFS boot state | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: DVFS boot state |
| DVFS-02 | Safe upward transition | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: Safe upward transition |
| DVFS-03 | Safe downward transition | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: Safe downward transition |
| DVFS-04 | All 9 OPP combinations | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: All 9 OPP combinations |
| DVFS-05 | Invalid request handling | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: Invalid request handling |
| DVFS-06 | PMIC failure containment | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: PMIC failure containment |
| DVFS-07 | PLL failure containment | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: PLL failure containment |
| DVFS-08 | Downward PMIC failure | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: Downward PMIC failure |
| DVFS-09 | Fault latching | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: Fault latching |
| DVFS-10 | Unsafe sequencing detected | `src/dvfs_mgr.c` | `tests/test_dvfs.c`: Unsafe sequencing detected |
| IPC-01 | IPC performance request | `src/ipc.c` | `tests/test_ipc.c`: IPC performance request |
| IPC-02 | IPC read commands | `src/ipc.c` | `tests/test_ipc.c`: IPC read commands |
| IPC-03 | Protocol version validation | `src/ipc.c` | `tests/test_ipc.c`: Protocol version validation |
| IPC-04 | Unknown command rejection | `src/ipc.c` | `tests/test_ipc.c`: Unknown command rejection |
| IPC-05 | Argument validation | `src/ipc.c` | `tests/test_ipc.c`: Argument validation |
| IPC-06 | Safety policy enforcement | `src/ipc.c` | `tests/test_ipc.c`: Safety policy enforcement |
| IPC-07 | IPC hardware fault propagation | `src/ipc.c` | `tests/test_ipc.c`: IPC hardware fault propagation |
| IPC-08 | Unavailable data handling | `src/ipc.c` | `tests/test_ipc.c`: Unavailable data handling |
| IPC-09 | Null pointer validation | `src/ipc.c` | `tests/test_ipc.c`: Null pointer validation |
| IPC-10 | Byte-level serialization | `src/ipc.c` | `tests/test_ipc.c`: Byte-level serialization |
| IPC-11 | Message boundary validation | `src/ipc.c` | `tests/test_ipc.c`: Message boundary validation |
| IPC-12 | Unaligned message buffers | `src/ipc.c` | `tests/test_ipc.c`: Unaligned message buffers |
| PLL-01 | Normal PLL initialization | `src/pll.c` | `tests/test_pll.c`: Normal PLL initialization |
| PLL-02 | Invalid parameter handling | `src/pll.c` | `tests/test_pll.c`: Invalid parameter handling |
| PLL-03 | PLL timeout and cleanup | `src/pll.c` | `tests/test_pll.c`: PLL timeout and cleanup |
| PLL-04 | Hardware fault handling | `src/pll.c` | `tests/test_pll.c`: Hardware fault handling |
| PLL-05 | Register bit preservation | `src/pll.c` | `tests/test_pll.c`: Register bit preservation |
| PLL-06 | Timeout boundary handling | `src/pll.c` | `tests/test_pll.c`: Timeout boundary handling |
| PMIC-01 | Safe boot voltage | `src/pmic.c` | `tests/test_pmic.c`: Safe boot voltage |
| PMIC-02 | Voltage increase | `src/pmic.c` | `tests/test_pmic.c`: Voltage increase |
| PMIC-03 | Voltage decrease | `src/pmic.c` | `tests/test_pmic.c`: Voltage decrease |
| PMIC-04 | Invalid voltage requests | `src/pmic.c` | `tests/test_pmic.c`: Invalid voltage requests |
| PMIC-05 | Voltage stabilization timeout | `src/pmic.c` | `tests/test_pmic.c`: Voltage stabilization timeout |
| PMIC-06 | PMIC hardware fault | `src/pmic.c` | `tests/test_pmic.c`: PMIC hardware fault |
| PMIC-07 | PMIC timeout boundary | `src/pmic.c` | `tests/test_pmic.c`: PMIC timeout boundary |
| PMIC-08 | Latched fault protection | `src/pmic.c` | `tests/test_pmic.c`: Latched fault protection |
| SAFETY-01 | Safety startup verification | `src/safety_mgr.c` | `tests/test_safety.c`: Safety startup verification |
| SAFETY-02 | No-fault handling | `src/safety_mgr.c` | `tests/test_safety.c`: No-fault handling |
| SAFETY-03 | Degraded state entry | `src/safety_mgr.c` | `tests/test_safety.c`: Degraded state entry |
| SAFETY-04 | Safe state entry | `src/safety_mgr.c` | `tests/test_safety.c`: Safe state entry |
| SAFETY-05 | First-fault snapshot | `src/safety_mgr.c` | `tests/test_safety.c`: First-fault snapshot |
| SAFETY-06 | Performance request blocking | `src/safety_mgr.c` | `tests/test_safety.c`: Performance request blocking |
| SAFETY-07 | Fault severity preservation | `src/safety_mgr.c` | `tests/test_safety.c`: Fault severity preservation |
| SAFETY-08 | Failed fallback escalation | `src/safety_mgr.c` | `tests/test_safety.c`: Failed fallback escalation |
| SAFETY-09 | PMIC fault escalation | `src/safety_mgr.c` | `tests/test_safety.c`: PMIC fault escalation |
| SAFETY-10 | Critical temperature response | `src/safety_mgr.c` | `tests/test_safety.c`: Critical temperature response |
| SAFETY-11 | Runtime PLL fault detection | `src/safety_mgr.c` | `tests/test_safety.c`: Runtime PLL fault detection |
| SAFETY-12 | Repeated fault containment | `src/safety_mgr.c` | `tests/test_safety.c`: Repeated fault containment |
| THERMAL-01 | Temperature sensor validation | `src/thermal_mgr.c` | `tests/test_thermal.c`: Temperature sensor validation |
| THERMAL-02 | Normal thermal operation | `src/thermal_mgr.c` | `tests/test_thermal.c`: Normal thermal operation |
| THERMAL-03 | Automatic thermal throttling | `src/thermal_mgr.c` | `tests/test_thermal.c`: Automatic thermal throttling |
| THERMAL-04 | Severe thermal throttling | `src/thermal_mgr.c` | `tests/test_thermal.c`: Severe thermal throttling |
| THERMAL-05 | Thermal hysteresis | `src/thermal_mgr.c` | `tests/test_thermal.c`: Thermal hysteresis |
| THERMAL-06 | No unintended performance boost | `src/thermal_mgr.c` | `tests/test_thermal.c`: No unintended performance boost |
| THERMAL-07 | Critical thermal containment | `src/thermal_mgr.c` | `tests/test_thermal.c`: Critical thermal containment |
| THERMAL-08 | Temperature sensor fault handling | `src/thermal_mgr.c` | `tests/test_thermal.c`: Temperature sensor fault handling |
| THERMAL-09 | IPC thermal policy enforcement | `src/thermal_mgr.c` | `tests/test_thermal.c`: IPC thermal policy enforcement |
| THERMAL-10 | IPC temperature query | `src/thermal_mgr.c` | `tests/test_thermal.c`: IPC temperature query |
| THERMAL-11 | Thermal throttling failure containment | `src/thermal_mgr.c` | `tests/test_thermal.c`: Thermal throttling failure containment |
| TRACE-01 | Trace event recording | `src/trace.c` | `tests/test_trace.c`: Trace event recording |
| TRACE-02 | Trace parameter validation | `src/trace.c` | `tests/test_trace.c`: Trace parameter validation |
| TRACE-03 | Trace overflow containment | `src/trace.c` | `tests/test_trace.c`: Trace overflow containment |
| TRACE-04 | Voltage before frequency | `src/trace.c` | `tests/test_trace.c`: Voltage before frequency |
| TRACE-05 | Frequency before voltage | `src/trace.c` | `tests/test_trace.c`: Frequency before voltage |
| TRACE-06 | PLL lock before clock selection | `src/trace.c` | `tests/test_trace.c`: PLL lock before clock selection |
| TRACE-07 | Failed voltage prevents boost | `src/trace.c` | `tests/test_trace.c`: Failed voltage prevents boost |
| TRACE-08 | Fault containment ordering | `src/trace.c` | `tests/test_trace.c`: Fault containment ordering |

PMIC failure containment and failed-voltage trace checks have limited evidence of an actual pending transition; see verification report.
