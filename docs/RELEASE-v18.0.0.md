# MemSafeC v18.0.0 release notes

MemSafeC v18.0.0 adds `sc_pack` and improves native scalar code for irregular integer loops. The built-in and intrinsic freeze continues. [Compiler specification](SPEC.md#416-m18--irregular-integer-workloads) · [Pack CLI and frame format](../tools/sc_pack/README.md)

## Changes

- `sc_pack` is a streaming lossless compressor and decompressor with independent 16 KiB blocks, an LZ77-style codec, stored fallback, IEEE CRC32, and deterministic metrics. Its Safe C23 implementation and independent Plain C reference produce identical framed bytes.
- Native code keeps eligible narrow integer accumulators in registers. Range analysis uses promoted operand widths, proven unsigned offsets, and the available slice extent to reduce checks in lookahead and token parsing.
- Eligible byte comparisons, literal copies, and overlap copies use a checked prefix without per-byte trap branches. Forward overlap still observes earlier writes. A mismatch can finish before an invalid element, and a copy retains completed writes if it traps at the first invalid element.
- From M18b to M18c, `sc_pack` match search static trap sites fell from eight to four and decoder sites from seven to one on SSE2, AVX2, Linux AArch64, and Mach-O AArch64. Match search retains the first probe, hash-table and match-list capacity checks, and cold exhaustion trap. The decoder retains a cold overlap exhaustion trap. The CRC and match-extension hot loops have no frame-slot reloads.

## Paired CLI benchmarks

Each reference comparison uses 66 alternating pairs on logical CPU 1, with 11 pairs for each target and workload. Every run checks output SHA-256 and exact stderr metrics. Wall times are in milliseconds. Ratios are medians of individual paired candidate/reference times. The two v18.0.0 columns in each table come from separate paired comparisons. AArch64 QEMU benchmarks are TCG-emulated and directional.

### Pack

The workload contains 8,388,608 raw bytes, 3,049,655 framed bytes, 512 blocks, and CRC32 `f7949217`. M18a uses the v17.0.0 compiler with the same pack sources.

| Target | Operation | Plain C `-O3` ms | v18.0.0 ms | v18.0.0 / Plain C | M18a ms | v18.0.0 ms | v18.0.0 / M18a |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| SSE2 | compress | 30.081 | 41.729 | 1.3823× | 55.821 | 39.765 | 0.7195× |
| AVX2 | compress | 29.854 | 41.582 | 1.3913× | 55.855 | 39.644 | 0.7073× |
| QEMU AArch64 NEON (TCG) | compress | 71.709 | 101.534 | 1.4139× | 139.887 | 99.943 | 0.7166× |
| SSE2 | decompress | 24.237 | 28.187 | 1.1367× | 33.078 | 25.575 | 0.7884× |
| AVX2 | decompress | 23.019 | 26.222 | 1.1362× | 33.450 | 26.350 | 0.7927× |
| QEMU AArch64 NEON (TCG) | decompress | 45.118 | 53.346 | 1.1851× | 79.378 | 53.472 | 0.6724× |

### WAV

The workloads process approximately 16 MiB of PCM16, using half gain for mono and double gain for stereo.

| Target | Workload | Plain C `-O3` ms | v18.0.0 ms | v18.0.0 / Plain C | v17.0.0 ms | v18.0.0 ms | v18.0.0 / v17.0.0 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| SSE2 | mono | 43.120 | 37.620 | 0.8701× | 43.540 | 43.276 | 0.9850× |
| SSE2 | stereo | 57.512 | 36.416 | 0.6428× | 41.039 | 41.556 | 1.0259× |
| AVX2 | mono | 47.191 | 37.588 | 0.8037× | 39.174 | 39.608 | 1.0036× |
| AVX2 | stereo | 68.409 | 39.516 | 0.5547× | 38.478 | 38.955 | 1.0124× |
| QEMU AArch64 NEON (TCG) | mono | 356.327 | 541.086 | 1.5386× | 546.342 | 532.835 | 0.9840× |
| QEMU AArch64 NEON (TCG) | stereo | 434.357 | 598.077 | 1.3869× | 602.019 | 610.422 | 1.0014× |

### Image

| Target | Workload | Plain C `-O3` ms | v18.0.0 ms | v18.0.0 / Plain C | v17.0.0 ms | v18.0.0 ms | v18.0.0 / v17.0.0 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| SSE2 | P6 color | 44.960 | 32.461 | 0.7156× | 34.457 | 34.183 | 0.9945× |
| AVX2 | P6 color | 46.676 | 31.956 | 0.6880× | 32.017 | 32.299 | 1.0047× |
| QEMU AArch64 NEON (TCG) | P6 color | 411.521 | 505.425 | 1.1958× | 491.095 | 530.817 | 1.0518× |
| SSE2 | TGA32 alpha gray | 47.699 | 37.807 | 0.8115× | 37.583 | 37.387 | 0.9963× |
| AVX2 | TGA32 alpha gray | 46.518 | 39.780 | 0.8649× | 40.999 | 39.926 | 1.0140× |
| QEMU AArch64 NEON (TCG) | TGA32 alpha gray | 385.108 | 431.712 | 1.1279× | 418.944 | 448.944 | 1.0024× |

Additional CPU-1 runs used 31 alternating pairs for each of the two largest timing increases. SSE2 WAV stereo measured 1.0073× against v17.0.0, and the same v17.0.0 binary measured 1.0114× against itself. QEMU AArch64 P6 color measured 0.9934× against v17.0.0, and the same v17.0.0 binary measured 1.0084× against itself. The timed WAV and image executables match M18c byte-for-byte on all three targets.

## Integer benchmark gate

The 21-run CPU-1 control alternated the v17.0.0 and v18.0.0 revisions. All integer benchmark executables were byte-identical between those revisions and returned checksum 76. The first pool measured Backend A at 1.0071× on v17.0.0 and 1.0018× on v18.0.0.

| Configuration | v18.0.0 / Plain C `-O3` | v17.0.0 control | Limit |
| --- | ---: | ---: | ---: |
| Backend A | 0.9786× | 0.9709× | 1.00× |
| SSE2 | 1.3660× | 1.3786× | 1.50× |
| AVX2 | 0.6123× | 0.6103× | 1.00× |

## Release verification

The release gate covers both 135/135 `sc_inspect` matrices, 174/174 WAV runs, 150/150 image CLI cases, 13,056 pixel cases, 12 pixel bounds traps, the image overlap and exceptional matrices, and all 294 six-backend pack checks. It includes the M18b and M18c deliberate trap matrices, Wine Win64, and `--verify-filc`.

GNU readelf and LLVM verify native DWARF 4. GDB covers 21 pack, 36 existing CLI, and 12 standalone stops across SSE2, AVX2, and AArch64. Linux `.text` and `.eh_frame` are byte-identical across `-g` modes. All 192 FP bodies match v17.0.0. Six of the 18 integer benchmark comparisons match v17.0.0, and the other 12 plus the three existing Linux CLIs preserve the intentional M18b scalar codegen differences through M18c and M18d.

The Fil-C suite completed 10,020 seed-0 mutations plus 20 corpus inputs on Linux x86-64, Linux AArch64, and Win64. Replay resolved all 321 target cases that needed external definitions. Two independent checkouts are used to verify the canonical archive, with strict Fil-C C23 rebuilds and WAV, image, pack, and debugger smoke tests from the extracted trees.

## Verification notes

- QEMU AArch64 NEON benchmark numbers are TCG-emulated and directional.
- GDB verification ran under QEMU because the host's `ptrace` policy blocked native launch. x86-64 QEMU/GDB misreads named XMM-only values. A Clang reference reproduced the issue. Raw XMM lanes, post-transfer reads, and LLDB verified the value.
- Mach-O `dSYM` structure, UUIDs, and SHA-256 signatures were verified on Linux. macOS runtime execution remains unverified. The shipping compiler keeps its Mach-O checked-`argv` guard intact.
- The canonical `make dist` tarball and its `.sha256` checksum are the authoritative assets for the GitHub and GitLab releases. Both hosts receive the same bytes. These assets supersede host auto-generated source tarballs.
