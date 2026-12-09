# MemSafeC v17.0.0 release notes

MemSafeC v17.0.0 extends native DWARF 4 so GDB can inspect optimized Safe C23 programs. Native Linux `.text` and `.eh_frame` are byte-identical with and without `-g`. The freeze on new `sc_*` built-ins and intrinsics continues through M17.

## Changes

- Native `-g` emits types, named parameters and locals, and lexical scopes across the linked program's source files. The type graph covers integers, floating point, pointers, arrays, records, unions and enums. GDB can inspect stack homes in the current frame and callers through the existing unwind rules.
- DWARF location lists describe live registers, spills and constants at their final machine-code locations. A slice appears as a 16-byte record with `ptr` at offset 0 and `len` at offset 8. GDB can use `p view.ptr[0]@view.len` when both fields are live. A piece whose location is unavailable reports `<optimized out>` independently of the other piece.
- Optimized debug coverage exercises all three multi-file tools, `sc_inspect`, `sc_wav` and `sc_img`. Standalone regressions verify that later declarations stay out of earlier frames and that scalar-only stack values remain unavailable on a SIMD path.
- Native Mach-O `-g` emits a deterministic UUID-linked dSYM with relative source paths. The signed executable preserves its machine-code bytes across debug modes.

## Paired CLI benchmarks

Each reference comparison uses 66 alternating pairs on logical CPU 1, with 11 pairs per workload and target. Every pair verifies output SHA-256 and stderr metrics. Ratios are medians of per-pair candidate time divided by reference time. The complete `sc_wav` and `sc_img` executables match v16.0.0 byte-for-byte on all three targets.

| Tool and workload | Target | vs. Plain C `-O3` | vs. v16.0.0 |
| --- | --- | ---: | ---: |
| `sc_wav` mono, half gain | SSE2 | 0.9019× | 1.0121× |
| `sc_wav` stereo, double gain | SSE2 | 0.6238× | 0.9949× |
| `sc_wav` mono, half gain | AVX2 | 0.7925× | 0.9979× |
| `sc_wav` stereo, double gain | AVX2 | 0.5457× | 1.0286× |
| `sc_wav` mono, half gain | QEMU NEON (TCG) | 1.5313× | 0.9960× |
| `sc_wav` stereo, double gain | QEMU NEON (TCG) | 1.3523× | 1.0040× |
| `sc_img` P6 color | SSE2 | 0.7044× | 1.0051× |
| `sc_img` TGA32 alpha gray | SSE2 | 0.8093× | 1.0090× |
| `sc_img` P6 color | AVX2 | 0.6807× | 0.9818× |
| `sc_img` TGA32 alpha gray | AVX2 | 0.8637× | 0.9658× |
| `sc_img` P6 color | QEMU NEON (TCG) | 1.1723× | 1.0167× |
| `sc_img` TGA32 alpha gray | QEMU NEON (TCG) | 1.0982× | 0.9891× |

## Integer benchmark gate

The CPU-1 control used 21 `make bench` runs per revision, with the revision order alternated per sample. Each program returned the expected checksum exit status 76. The generated Backend A C and `.text` match v16.0.0 byte-for-byte. The first batch measured Backend A at 1.0114×. The interleaved control passed all three limits.

| Configuration | v17.0.0 vs. Plain C `-O3` | v16.0.0 control | Limit |
| --- | ---: | ---: | ---: |
| Backend A | 0.9728× | 0.9945× | 1.00× |
| Native SSE2 | 1.3693× | 1.3676× | 1.50× |
| Native AVX2 | 0.6048× | 0.6011× | 1.00× |

## Release verification

The full suite passed both 135/135 `sc_inspect` matrices, 174/174 `sc_wav` runs, and 150/150 `sc_img` CLI cases, 13,056 pixel cases, 12 traps, and the overlap and exceptional matrices. All 36 optimized CLI GDB stops and 12 standalone stops passed. DWARF section checks and signature checks passed, as did Wine Win64 and `--verify-filc`. The Fil-C fuzz suite completed 10,020 mutations and 20 fixed inputs and resolved all 321 replay cases. The 18 integer benchmark pairs, 32 FP kernel bodies per ISA and complete Linux CLIs retained byte-identical `.text` and `.eh_frame` across `-g` modes and against v16.0.0.

## Verification notes

- QEMU AArch64 NEON benchmark numbers are TCG-emulated and directional.
- GDB ran under QEMU because the host's `ptrace` policy blocked native launch. x86-64 GDB over QEMU misreads named XMM-only values. A Clang DWARF reference reproduced the issue. Raw XMM lanes, post-transfer reads and LLDB verified the value.
- Mach-O dSYM structure, UUIDs and SHA-256 signatures were verified on Linux. macOS runtime execution remains unverified. The full-CLI Mach-O structural audit used an isolated compiler build. The shipping compiler retains its Mach-O checked-`argv` guard.
- The canonical `make dist` archive and its `.sha256` checksum are published byte-for-byte on GitHub and GitLab. They are the authoritative release assets and supersede the hosts' auto-generated source tarballs. [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v17.0.0) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v17.0.0)

## Further reading

[M17 architecture](SPEC.md#415-m17--native-debug-types-and-variable-locations) · [DWARF types and stack locations](M17a-REVIEW.md) · [Live location lists](M17b-REVIEW.md) · [Optimized CLI debugger checks](M17c-REVIEW.md)
