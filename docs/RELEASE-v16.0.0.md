# MemSafeC v16.0.0 release notes

MemSafeC v16.0.0 adds SIMD lowering for stereo PCM16 serialization and packed image processing on SSE2, opt-in AVX2, and AArch64 NEON. The compiler recognizes existing Safe C23 patterns. The freeze on new `sc_*` built-ins and intrinsics stayed active throughout M16.

## Changes

- `sc_wav` interleaves left and right PCM16 samples in little-endian frame order. Whole-range guards preserve scalar behavior for overlap and address wrap. Identical read-only channel inputs can share the vector path. [WAV tool](../tools/sc_wav/README.md)
- `sc_img` is a multi-translation-unit streaming CLI for binary P6 PPM and uncompressed 24/32-bit TGA. It applies exposure, contrast, alpha compositing and grayscale transforms and reports deterministic pixel metrics on stderr. A Plain C `-O3` implementation provides an independent output reference. [Image tool](../tools/sc_img/README.md)
- Native lowering recognizes packed RGB and BGRA, unsigned-byte widening to binary32, planar color transforms, and both clamp-before-conversion and truncate-before-clamp byte packing. It also recognizes unsigned byte metrics and the bounded integer luma calculation. These changes optimize the original M16b image source.
- Exceptional float packets resume at the original scalar conversion so each backend keeps its established NaN and out-of-range behavior. The restart merges completed vector sums and extrema, then processes the rejected packet and remaining pixels in scalar order.
- The compiler, test and benchmark runners, fuzz harness, and archive packager build with `/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror`. The `build` command defaults to Fil-C. Plain C references still build with their independent toolchains.

## Paired benchmarks

Each reference comparison uses 66 alternating pairs on logical CPU 1, with 11 pairs per workload and target. Every pair checks output SHA-256 and stderr metrics. Ratios are the median of the candidate time divided by the paired reference time. QEMU AArch64 NEON benchmark numbers are TCG-emulated and directional.

| `sc_wav` workload | Target | vs. Plain C `-O3` | vs. v15.0.0 |
|---|---|---:|---:|
| Mono, half gain | Native SSE2 | 0.8880× | 0.9930× |
| Stereo, double gain | Native SSE2 | 0.6292× | 0.6313× |
| Mono, half gain | Native AVX2 | 0.7933× | 1.0001× |
| Stereo, double gain | Native AVX2 | 0.5881× | 0.6578× |
| Mono, half gain | QEMU AArch64 NEON (TCG) | 1.5459× | 0.9929× |
| Stereo, double gain | QEMU AArch64 NEON (TCG) | 1.3761× | 0.9554× |

| `sc_img` workload | Target | vs. Plain C `-O3` | vs. M16b |
|---|---|---:|---:|
| P6 color | Native SSE2 | 0.7070× | 0.1080× |
| TGA32 alpha gray | Native SSE2 | 0.8129× | 0.0742× |
| P6 color | Native AVX2 | 0.6939× | 0.1066× |
| TGA32 alpha gray | Native AVX2 | 0.8519× | 0.0796× |
| P6 color | QEMU AArch64 NEON (TCG) | 1.2011× | 0.2122× |
| TGA32 alpha gray | QEMU AArch64 NEON (TCG) | 1.0873× | 0.1207× |

## Verification

The `make -j4 test` release gate passed both `sc_inspect` matrices at 135/135, `sc_wav` at 174/174, and 150 `sc_img` CLI cases, 13,056 pixel cases, and 12 checked-access traps. Additional M16c and M16c2 matrices passed SIMD bounds and overlap checks. The M16c2 matrix passed 720 exceptional cases across all six backends, including Wine Win64 and `--verify-filc`. It checked the first, middle, and final full packets for correct scalar restart and metrics. The suite verified DWARF 4 line spans, `.text` and `.eh_frame` parity with and without `-g`, and Mach-O SHA-256 signatures on both macOS targets.

The 18 integer benchmark image pairs and all 32 FP kernel bodies per ISA match v15.0.0. The complete FP fixture `.text` and `.eh_frame` sections match on SSE2, AVX2 and NEON, including with and without `-g`.

All three integer performance limits passed over 21 CPU-1 runs of `SC_BENCH_AVX2=1 make bench`, each with checksum exit status 76.

| Configuration | Pooled median vs. Plain C `-O3` | Limit |
|---|---:|---:|
| Backend A | 0.9869× | 1.00× |
| Native SSE2 | 1.3534× | 1.50× |
| Native AVX2 | 0.6195× | 1.00× |

The seed-0 suite completed 10,020 mutations and 20 fixed seeds under Fil-C across Linux x86-64, Linux AArch64 and Windows x86-64 without compiler or harness traps, crashes, or Fil-C panics. Replay resolved all 321 target cases with external definitions supplied.

GDB verification ran under QEMU because the host `ptrace` policy blocked native launch.

## Canonical release archive

The canonical `make dist` tarball and its `.sha256` checksum are published byte-for-byte on GitHub and GitLab. They are the authoritative release archive and checksum and supersede the hosts’ auto-generated source tarballs. [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v16.0.0) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v16.0.0)
