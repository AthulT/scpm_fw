# Verification report

Baseline: uploaded source archive and verification log; independent host rerun completed with matching coverage. A clock-skew warning was observed due to timestamps; no source changes were made.

| Suite | Groups |
|---|---:|
| Clock | 9 |
| DVFS | 10 |
| IPC | 12 |
| PLL | 6 |
| PMIC | 8 |
| Safety | 12 |
| Thermal | 11 |
| Trace | 8 |
| Total | 76 |

All groups passed in regular, sanitizer and coverage builds (same groups, not 228 unique groups). Integrated demo passed; 53 trace entries, no overflow. No reported ASan/UBSan errors.

| Metric | Covered | Total | Coverage |
|---|---:|---:|---:|
| Functions | 67 | 67 | 100% |
| Lines | 1238 | 1465 | 84.51% |
| Branches | 373 | 478 | 78.03% |
| Regions | 850 | 978 | 86.91% |

Safety manager: 63.74% line, 52.13% branch. Host model only; no timing, hardware, MC/DC or certification evidence. PMIC timeout injection can fail preflight instead of pending transition; test intent needs strengthening. See technical guide for details.

## Coverage tool output

```text
Filename                      Regions    Missed Regions     Cover   Functions  Missed Functions  Executed       Lines      Missed Lines     Cover    Branches   Missed Branches     Cover
-----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
clock_mgr.c                       142                16    88.73%           5                 0   100.00%         162                36    77.78%          60                15    75.00%
dvfs_mgr.c                         92                12    86.96%           6                 0   100.00%         129                32    75.19%          40                12    70.00%
hal.c                               5                 0   100.00%           5                 0   100.00%          23                 0   100.00%           0                 0         -
ipc.c                              74                 5    93.24%           6                 0   100.00%         198                14    92.93%          62                 5    91.94%
pll.c                              35                 0   100.00%           1                 0   100.00%          36                 0   100.00%          14                 0   100.00%
pmic.c                             41                 1    97.56%           2                 0   100.00%          40                 3    92.50%          16                 1    93.75%
safety_mgr.c                      221                61    72.40%          11                 0   100.00%         273                99    63.74%          94                45    52.13%
sim_hw.c                          247                26    89.47%          18                 0   100.00%         390                26    93.33%         122                18    85.25%
temp_sensor.c                      21                 1    95.24%           1                 0   100.00%          24                 3    87.50%           8                 1    87.50%
thermal_mgr.c                      71                 5    92.96%           6                 0   100.00%         130                13    90.00%          52                 7    86.54%
trace.c                            29                 1    96.55%           6                 0   100.00%          60                 1    98.33%          10                 1    90.00%
-----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
TOTAL                             978               128    86.91%          67                 0   100.00%        1465               227    84.51%         478               105    78.03%
```
