# SCPM Firmware

A C11 host-simulated system control and power management firmware prototype inspired by heterogeneous SoC management processors. This is an independent educational project, not NVIDIA firmware or an ASIL-certified implementation.

## Features

- Register-level HAL, PLL, clock mux/divider/gate and PMIC drivers.
- Three operating points with ordered voltage/frequency transitions.
- Versioned little-endian IPC, thermal hysteresis, fault latching and oscillator fallback.
- Hardware invariant monitoring, fault injection and bounded event tracing.

## Build and verify

Install Clang, LLVM tools and Make. From the repository root:

```sh
make clean
make run
make test
make sanitize
make coverage
```

## Results

76 test groups pass; 100% function, 84.51% line, 78.03% branch and 86.91% region coverage across `src/*.c`. The integrated demonstration passes with 53 trace events and no overflow. Host-only results; no hardware timing or safety certification claims.

## Documentation

- [Technical guide](docs/SCPM_Technical_Guide.md)
- [Verification report](docs/Verification_Report.md)
- [Requirements traceability](docs/Requirements_Traceability.md)
- [Interview preparation](docs/Interview_Preparation.md)

The existing GitHub Actions workflow runs the verification pipeline on pushes and pull requests.
