# M17b review

M17a is locked on `main` at `0ff40d7d0d2f4cbbd1c80e071b30466881d1db97`. GitHub and GitLab both resolved to that exact commit after the push. M17b remains uncommitted. The built-in and intrinsic freeze continues, and `v17.0.0` remains reserved for M17d. [M17a lock results](M17a-REVIEW.md#lock-checks) · [Caller and UUID transcripts](../build/m17b-review/m17a-lock/) · [Remote branch checks](../build/m17b-review/m17a-remotes.log)

An independent rebuild of M17a produced byte-identical Mach-O executables and dSYMs in two separate source roots. Shifting source lines changed both UUIDs while preserving `__text`, confirming that the UUID incorporates DWARF content. [Independent source-root and UUID comparison](../build/m17b-review/m17a-independent-roots.log)

## Location tracking

M17b runs the named-value liveness pass after register allocation on the final target LIR. It walks the final reachable blocks and notes the named fragments live at entry, live through, and live at exit. The encoders associate those observations with the actual byte ranges, mask values whose definitions were fused into another operation or retained only in flags, and record the PCs where an existing register move or reload actually carries a value. The pass leaves the allocation, frame, and emitted instructions alone. [Post-allocation liveness](../src/backend/regalloc.c) · [x86-64 encoder](../src/backend/enc_x86_64.c) · [AArch64 encoder](../src/backend/enc_aarch64.c)

The emitter intersects those observations with source scope. An entry-only value is available at the first PC of the expansion. A live-through value keeps its assigned home across the expansion. A spill store describes the source register during the store, and the next live range describes the stack home. A reload describes its destination at the first PC after the load. When the evidence ends, the location list has a gap. Retained constants use `DW_OP_consts` and `DW_OP_stack_value`. The emitter uses final constant and copy definitions as well as the optimizer's recorded constants. [DWARF emission](../src/backend/dwarf.c)

The ELF and Mach-O writers share the location emitter. Each variable's `DW_FORM_sec_offset` refers to the location section. A list selects the linked text base, uses text-relative half-open PC ranges and ends with `(0, 0)`. Multiple source files are linked into one native CU, with the same final address base for all of its code. GPRs use the architecture's DWARF register numbers, with `DW_OP_regx` for numbers beyond 31. The SIMD banks start at 17 for x86-64 XMM and 64 for AArch64 V registers. Stack locations retain `DW_OP_fbreg` against the subprogram's CFA. [ELF debug sections](../src/backend/link_elf.c) · [Mach-O companion](../src/backend/link_macho.c)

A split slice emits two eight-byte `DW_OP_piece` entries in ABI order. Each word can carry a different register, stack or constant expression. A bare piece marks an unavailable field, and a range with both fields unavailable is omitted. The parent and child frames use the same type DIE for the 16-byte descriptor.

## GDB and verifier results

The stock GDB 18.1 matrix used QEMU 11.1.4 on SSE2, AVX2 and AArch64. The host blocked native ptrace. [GDB transcripts](../build/m17b-review/gdb/) · [Focused test log](../build/m17b-review/m17b-expanded.log)

| Observation | Runtime result |
| --- | --- |
| Original register and slice fixture | `scalar = 41`, subview `{20, 30, 40, 50}`, input `{10, 20, 30, 40, 50}` |
| Store, spill and reload | `p9 = 109` at the register-to-spill store, after the store and after the reload. The following dead point reports `<optimized out>`. |
| Caller selected from `gate` | `val = 111`, `p9 = 109`, `held.len = 4` and `held.ptr[0]@held.len = {5, 11, 17, 29}`. The caller combines an FP-relative pointer with a register length on all three configurations. |
| Dead local | `val` reports `<optimized out>` at the final return. |
| Full and partial dynamic slice | The full view has length 3 and elements `{11, 17, 29}`. After the pointer's last use, GDB prints `{ptr = <optimized out>, len = 3}`. |
| Constant-length loop slice | At the loop stop `i = 1`, `known.len = 4` and `known.ptr[0]@known.len = {5, 11, 17, 29}`. The length piece uses `DW_OP_stack_value`. |
| FP argument | AArch64 GDB reads the named value `2.5` in the vector bank and after the GPR transfer. On x86-64 the test checks the actual XMM low lane and the named value after the XMM-to-GPR transfer. |

GDB on the x86-64 QEMU connection misread the named XMM-only value before the transfer. The same issue reproduced with an independent Clang DWARF 4 build using `DW_OP_reg17`. LLDB resolved the MemSafeC variable directly to `2.5` at that PC on SSE2 and AVX2. The compiler keeps the ABI register number in its DWARF. [SSE2 LLDB check](../build/m17b-review/sse2-lldb-xmm.log) · [AVX2 LLDB check](../build/m17b-review/avx2-lldb-xmm.log) · [Clang/GDB control](../build/m17b-review/clang-gdb-xmm.log)

GNU readelf 2.47 decoded `info,abbrev,str,line,loc` on the ELF audit images without diagnostics. LLVM 23.1.5 reported `No errors.` without warnings on the 24 ELF images and 10 Mach-O companions in the section audit. The fixture also compared repeat Mach-O executables and dSYM payloads byte for byte and checked matching UUIDs and relative source names. [Verifier output](../build/m17b-review/sections/)

## Section isolation

On SSE2, AVX2 and AArch64, the extracted `.text` and `.eh_frame` matched with and without `-g` and against the rebuilt v16.0.0 compiler. This covered the M17b multi-file fixture, the complete Linux `sc_inspect`, `sc_wav` and `sc_img` images, all 18 integer cases, and all 32 FP kernel bodies per ISA in strict and reassociated builds. Both macOS targets retained byte-identical `__text` across plain and debug builds. The audited plain Mach-O and Win64 binaries also matched the baseline in full. [Section byte counts and SHA-256 hashes](../build/m17b-review/sections.tsv) · [Integer baseline runner](../build/m17b-review/integer-baseline.log) · [Comparison procedure](../build/m17b-review/section-audit.py)

## Full regression run

`make -j4 test` exited 0 through M17b. [Full verification log](../build/m17b-review/make-test.log)

| Gate | Result |
| --- | --- |
| `sc_inspect` | 135/135 in each of the plain and debug matrices. [Plain](../build/sc-inspect-parity/results.tsv) · [Debug](../build/sc-inspect-parity-debug/results.tsv) |
| `sc_wav` | 174/174 across the six backends, with matching output checksums and metrics. [Results](../build/m14b/parity.ByAt5U/results.tsv) |
| `sc_img` | 150/150 CLI cases, 13,056 pixel cases and 12 checked-access traps. [Results](../build/m16b/parity.l8zStm/results.tsv) |
| Overlap and exceptional cases | Both image matrices passed across six backends. M16c verified 317 alias cases per backend. M16c2 verified 256 overlaps and 120 exceptional conversion and fallback cases per backend. |
| Wine Win64 and `--verify-filc` | Both passed their full applicable matrices. The M17b fixture also passed through `--verify-filc` independently. [Fixture log](../build/m17b-review/probe-filc.log) |
| Mach-O signatures and reproducibility | Both targets passed the SHA-256 page-hash checks with and without `-g`. Repeated debug builds matched their binaries and UUID-linked companions byte for byte. Mach-O debugger checks covered structure and symbol lookup on Linux. [Signature log](../build/m17b-review/macho-signature-final.log) |

## Multi-TU lock check

The lock test requires separate `DW_FORM_sec_offset` locations in `gate` from `caller.sc` and `partial` from `probe.sc`. It independently bounds every decoded location range against its owning subprogram after applying the linked base. The check passed on SSE2, AVX2, Linux AArch64 and both Mach-O companions with clean structural verification. GDB read `stop = 111` in the first source file and the live register and split-slice values in the second. [Lock log](../build/m17c-review/m17b-lock.log) · [DIE and GDB transcripts](../build/m17c-review/m17b-lock/)
