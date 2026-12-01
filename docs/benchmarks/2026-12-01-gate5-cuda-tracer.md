# Gate 5: CUDA tracer matches the CPU

**Date:** 2026-12-01. **Code:** `prototypes/04-cuda-tracer/tracer.cu` (uncommitted prototype).
**Environment:** as gate 4 (WSL2, CUDA 13.3, g++ 15.2, RTX 4060), plus 16 CPU threads for the CPU run.

**Workload:** the gate 1 sphere scene, 800 × 450, 256 samples per pixel (92 million paths), in `float`.
The CPU and GPU run the same `__host__ __device__` source for the camera, random numbers and bounces.

## Correctness

| Measure | Result |
|---|---|
| Mean absolute difference (linear light) | 5.7 × 10⁻⁶ |
| Largest single difference | 0.017 |
| Colour values differing by more than 1/255 | 265 of 1,080,000 (0.025%) |
| PSNR, GPU versus CPU | 77.4 dB |
| Tolerance set by this gate | PSNR ≥ 40 dB: **PASS**, identical on every run |

The few larger differences come from paths that branched differently: the GPU fuses multiply and add
into one rounding step and has its own `sinf` and `cosf`, so a bounce can occasionally go a slightly
different way. Averaged over the image this is far below what an eye can see.

## Speed: not yet trustworthy

| Run | CPU, 16 threads | GPU kernel |
|---|---|---|
| Single run, GPU otherwise idle | 771 ms | 63 ms (about 12× faster) |
| 15 repeats in one process | | median 1,123 ms, range 834 to 1,444 ms |

Before the repeats, the GPU was already **41% busy and using 7.3 of 8 GB** for other Windows
applications. WSL2 shares the card with the Windows desktop, so the kernel was competing for it. The
63 ms figure shows what the card can do; the repeats show what it did while shared.

**Re-measure** with other GPU-heavy applications closed, using `./out/tracer 15`, before quoting a
speed-up anywhere public.

## Bug found and fixed

The first version converted random numbers through `double`, and the GPU was barely faster than the
CPU. Consumer GPUs run 64-bit maths about 64 times slower than 32-bit, so a single `double` in the
inner loop dominated. Generating the float directly from integer bits fixed it.

## Gate status

Gate 5 passed on correctness. The speed comparison stays open until re-measured on an idle GPU.
