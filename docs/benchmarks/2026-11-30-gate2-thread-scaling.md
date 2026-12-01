# Gate 2: multithreaded rendering

**Date:** 2026-11-30. **Code:** `prototypes/01-spheres/main.cpp`, mode `scaling` (uncommitted prototype).
**Environment:** Ubuntu 26.04 under WSL2, g++ 15.2, `-std=c++23 -O2`. Desktop CPU with 8 physical
cores and 2 hardware threads per core (16 threads).

**Workload:** demo scene, 800 × 450, 64 samples per pixel. Rows handed out one at a time through an
atomic counter; each pixel's random stream depends only on its position.

## Results

| Threads | Seconds | Speed-up | Identical to 1 thread |
|---|---|---|---|
| 1 | 2.38 | 1.00× | yes |
| 2 | 1.19 | 1.99× | yes |
| 4 | 0.62 | 3.85× | yes |
| 8 | 0.36 | 6.52× | yes |
| 16 | 0.30 | 7.95× | yes |

Single runs, not averaged. Treat the last two rows as approximate.

## Findings

- **Correctness:** every thread count produced a byte-identical image, so rendering order does not
  affect the result. This is the property acceptance test 5 needs.
- **Scaling:** near-perfect up to 4 threads. From 8 to 16 the gain is small (6.5× to 8×) because the
  CPU has 8 physical cores; the second thread on each core shares that core's arithmetic units, and
  this workload keeps those units busy. The remaining gap at 8 is likely thread start-up and the short
  run time; a longer render would show it more clearly.

## Gate status

Gate 2 passed.
