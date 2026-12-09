# M17a review

M17a starts from `v16.0.0` at `7870d9b0b75f9ab701622de5098d4b22fc0e64d9`. The implementation is uncommitted. The freeze on new `sc_*` built-ins and intrinsics continues, and `v17.0.0` remains reserved for M17d.

## DWARF architecture

M11 already emitted DWARF 4 line, subprogram, inline, variable and basic type DIEs on x86-64 and AArch64 ELF. Its linker placed `.debug_info`, `.debug_abbrev`, `.debug_line`, `.debug_str`, `.debug_ranges` and `.debug_loc` beyond the last mapped byte. M11 used type-pointer identity for deduplication and had register and composite location expressions. The native Mach-O linker supported signed executables and rejected `-g`. [DWARF emitter](../src/backend/dwarf.c) · [ELF writer](../src/backend/link_elf.c) · [Mach-O writer](../src/backend/link_macho.c)

The driver merges Safe C23 source files before lowering and emits one DWARF32 v4 compile unit for the resulting native image. The line table preserves all source file IDs. Formal parameter, variable and subprogram declarations use the file, line and column from their original spans. Encoders attach source spans and inline call sites to final PC ranges. Lexical blocks select ranges within their source spans, so GDB resolves shadowed names by the active PC. Type references use `DW_FORM_ref4` offsets within that unit. The DWARF string table interns names and stores one section-relative offset per string. [Driver](../src/main.c) · [LIR lowering](../src/backend/lir.c) · [DWARF emitter](../src/backend/dwarf.c)

The type graph deduplicates primitives and structural pointer, array, slice and qualifier types. Record and enum identities follow semantic analysis, so recursive record pointers terminate at an existing type entry. Sizes and offsets come from target layouts. Enums reference their underlying scalar types and carry signed or unsigned enumerator values. Arrays use `DW_AT_upper_bound = length - 1` for nonempty arrays. Tagged records group their variant fields in an anonymous union at the computed payload offset. [Type graph](../src/backend/dwarf.c) · [Target layout](../src/sema/layout.c)

| Slice DIE | Byte size or offset | Type |
| --- | ---: | --- |
| `DW_TAG_structure_type` | 16 bytes | Display name such as `slice<const int32_t>` |
| `DW_TAG_member` named `ptr` | 0 | Pointer to the element, including applicable qualifiers |
| `DW_TAG_member` named `len` | 8 | Unsigned `size_t` |

## Frames and locations

LIR retains the original stack-allocation vreg for each named variable. Register allocation assigns surviving allocations negative FP offsets after the callee-save area, reserves separate eight-byte slots for scalar spills, and aligns the completed frame to 16 bytes. The x86-64 prologue starts with CFA at `RSP + 8`, then establishes `RBP + 16`. AArch64 starts with CFA at `SP`, then establishes `X29 + 16`. CFI follows the saves and epilogues. A subprogram's frame-base expression is `DW_OP_call_frame_cfa`. A native home at FP offset `off` has `DW_OP_fbreg(off - 16)`. [Register allocation](../src/backend/regalloc.c) · [x86-64 encoder](../src/backend/enc_x86_64.c) · [AArch64 encoder](../src/backend/enc_aarch64.c) · [CFI writer](../src/backend/cfi.c)

The emitter reads the assigned slots and final PC ranges. Stack expressions are restricted to the variable's scope after its declaration, and a scalar spill is described only at PCs where the existing liveness information confirms its value. Existing function-local static data keeps its address description. A register-only value or split slice retains its type and declaration DIE with no location. M17a's `.debug_loc` lists carry stack or static locations and PC ranges. The register and composite expressions from M11 are deferred to M17b. Earlier debugger tests now check the expected optimized-out results where the old expectations required a register or split descriptor. Their line, unwind, trap and stack-value coverage remains in the suite. [Location emitter](../src/backend/dwarf.c) · [GDB regressions](../tests/filcc_debug.c) · [Location DIE comparison](../build/m17a-review/location-scope-diff.log)

For macOS, `-g` writes an adjacent `MH_DSYM` companion at `<output>.dSYM/Contents/Resources/DWARF/<name>`. The companion mirrors the executable's section addresses and carries `S_ATTR_DEBUG` sections in `__DWARF`, with `__debug_frame` aligned to eight bytes. The encoder records the same CFI events and the companion writer serializes them in debug-frame format. The executable's text and data locations stay fixed. The matching `LC_UUID` is written before SHA-256 page hashing. Linux host LLDB resolved the Mach-O `inspect` symbol and `Sample` type with the companion explicitly attached. macOS verification covered file structure, section parity, code signatures and static debugger lookup on Linux. [Mach-O writer](../src/backend/link_macho.c) · [LLVM dSYM format implementation](https://llvm.googlesource.com/llvm-project/+/43a2ec483fe08064b53a6293682e9bab97df61a0/llvm/tools/dsymutil/MachOUtils.cpp)

## GDB and structural verification

GDB 18.1 stopped at three source breakpoints across the two fixture translation units on SSE2, AVX2 and AArch64 NEON. The Linux host rejected native ptrace, so the x86-64 tests retried with `qemu-x86_64`. AArch64 ran via `qemu-aarch64`. Both emulators were version 11.1.4.

| GDB check | Result on all three Linux targets |
| --- | --- |
| `bt`, `info args`, `info locals` | `inspect` in `inspect.sc`, called from `main` in `caller.sc`, with `param = 9`, typed `record` and both slice descriptors visible |
| `p scalar`, `p node` | `41` and `{value = 41, next = 0x0}` |
| `p record.state`, `p record.values` | `WAITING` and `{11, 22, 33}` |
| `p view.len`, `p view.ptr[0]@view.len` | `3` and `{4, 8, 15}` |
| `p input.ptr[0]@input.len` | `{21, 34, 55}` |
| `p shadow` | `61` inside the nested block and `5` in the outer block |
| `p split`, `p register_only`, `p anchor` | Both unavailable values report `<optimized out>`. The nearby stack local reads `9` |

GNU readelf 2.47 decoded the Linux `info,abbrev,str,line` sections without diagnostics. LLVM 23.1.5 returned `No errors.` without warnings on 24 audited ELF images and 10 Mach-O dSYM bundles. The Mach-O fixtures also verified the executable-to-companion UUIDs and decoded the companion frame rules. [ELF and Mach-O verifier output](../build/m17a-review/sections/) · [GDB transcripts](../build/m17a-review/gdb/) · [Mach-O LLDB lookup](../build/m17a-review/macho-lldb.log) · [Mach-O section flags and data address](../build/m17a-review/macho-data.log) · [ELF string deduplication](../build/m17a-review/dedup.log)

## Byte isolation from v16.0.0

The baseline compiler was rebuilt from a clean archive of the requested commit with Fil-C 0.687. The audit extracted and compared raw section bytes for baseline and M17a, each with and without `-g` on Linux. All 18 integer comparisons passed across slice, multi-slice and inspector workloads. All 32 FP kernel bodies per ISA were covered by complete `.text` and `.eh_frame` comparisons in both strict and reassociated builds. Complete native ELF `sc_inspect`, `sc_wav`, `sc_img` and the M17a fixture also matched on all three ISAs. There were zero differences in either section. The 24 ELF comparisons also kept `.debug_line` and `.debug_ranges` byte-identical to v16.0.0. `.debug_info`, `.debug_abbrev`, `.debug_str` and `.debug_loc` changed with the new type graph and location scope. [Debug section differences](../build/m17a-review/debug-sections.tsv) · [Section sizes and SHA-256 hashes](../build/m17a-review/sections.tsv) · [Integer baseline runner output](../build/m17a-review/integer-baseline.log) · [Baseline build](../build/m17a-review/baseline-build.log)

Complete Win64 tool images matched v16.0.0 byte for byte. On both macOS targets the plain M17a images matched v16.0.0 in full, and the fixture, the FP images, and the WAV and image kernel images retained identical `__text` with `-g`. Mach-O unwind verification used the companion's `__debug_frame`. The full `sc_wav` and `sc_img` CLI checks use Linux and Win64, where the tools have their checked argument and I/O runtime. [Section comparison procedure](../build/m17a-review/section-audit.py)

## Full regression run

`make -j4 test` exited 0 through M17a. [Full verification log](../build/m17a-review/make-test.log)

| Gate | Result |
| --- | --- |
| `sc_inspect` | 135/135 plain and 135/135 with debug enabled on supported configurations. [Plain results](../build/sc-inspect-parity/results.tsv) · [Debug results](../build/sc-inspect-parity-debug/results.tsv) |
| `sc_wav` | 174/174, including 48 successful WAV outputs with matching reports and SHA-256 hashes and 126 rejected inputs. [WAV results](../build/m14b/parity.Kpl16o/results.tsv) |
| `sc_img` | 150/150 CLI cases, 13,056 pixel cases and 12 checked-access traps. [Image results](../build/m16b/parity.rdElRE/results.tsv) |
| Image planar and metrics matrices | M16c passed 272 width/offset cases, 317 alias cases and three traps per backend. M16c2 passed 272 width/offset cases, 256 overlaps, one trap, 30 exceptional conversions and 90 fallback cases per backend, including first, middle and final packets. |
| Wine Win64 and `--verify-filc` | Both passed in the applicable ABI, tool, numeric, alias and trap matrices. |
| Mach-O SHA-256 | Every code-page hash matched on AArch64 and x86-64, with and without `-g`. The stress images covered three 16 KiB pages on AArch64 and ten 4 KiB pages on x86-64 per build. |

## Lock checks

GDB stopped in `view_length` and selected the suspended `inspect` frame on SSE2, AVX2, and AArch64. In frame 1 it read the caller's `param = 9`, `scalar = 41`, `record.values[2] = 33`, both slice lengths of 3, and the view elements `{4, 8, 15}`. These checks exercise CFA-based locations through the caller's unwind frame. [Targeted lock run](../build/m17b-review/m17a-lock.log) · [Caller and UUID transcripts](../build/m17b-review/m17a-lock/)

The Mach-O fixture compares full executables and dSYM payloads built with relative and absolute input paths under different output names. Both formats match byte for byte on both macOS targets. The UUID is computed from the image and emitted DWARF, so Mach-O now emits working-directory-relative source paths in the CU and line table. Absolute external source paths use file names. The lock check scans the DWARF paths and verifies the matching executable and dSYM UUID.
