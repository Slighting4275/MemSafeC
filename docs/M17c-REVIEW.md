# M17c review

M17b is on `main` at `66135bb9696cba4d295b0f704e18b080131bc220`. GitHub and GitLab both returned that exact hash. The lock test decoded distinct `DW_FORM_sec_offset` references from `caller.sc` and `probe.sc`, then checked every relocated location range against its owning subprogram. It passed on Linux SSE2, AVX2 and AArch64 and in both Mach-O dSYMs. GDB read `stop = 111` in the first source file and live registers and split slices in the second. M17c remains uncommitted. The built-in and intrinsic freeze continues, and `v17.0.0` remains reserved for M17d. [M17b lock log](../build/m17c-review/m17b-lock.log) · [Remote hashes](../build/m17c-review/m17b-remotes.log)

## DWARF hardening

The optimized stereo interleave loop exposed two separate visibility errors. When GDB unwound to `wav_process_block`, it listed `left_pcm` before its declaration and included the later `i` alongside the inner `i`. Inside the vector implementation of `serialize_stereo_pcm16`, GDB read `lword = 2` and `rword = 33` out of stack slots used by the scalar path. Both came from assigning PC ranges using source spans alone. [M17b reproduction](../build/m17c-review/m17c-on-m17b.log)

The emitter now nests lexical ranges after local declarations so earlier PCs keep the right names in scope. Post-allocation debug tracking walks the final dominator tree in reverse postorder. Each block inherits the stack declarations reached by its immediate dominator and adds declarations as it encounters them. A stack-local location requires both its lexical range and a path that executes its declaration. The vector code can retain the scalar statement's source line while the scalar temporaries report `<optimized out>`. At the scalar tail of the same call, GDB reads `i = 32`, `lword = 264` and `rword = 464`. The pass writes debug metadata after frame layout has been finalized. Type references, the linked text base, `DW_OP_piece` encoding and instruction selection use their existing paths. [Lexical scopes](../src/backend/lir.c) · [Final control flow](../src/backend/regalloc.c) · [Location emission](../src/backend/dwarf.c)

## Optimized CLI debugger matrix

Stock GDB 18.1 used QEMU 11.1.4 on SSE2, AVX2 and AArch64 because the host blocks native ptrace. The new `make test` workflow builds each full CLI both ways, verifies DWARF, compares its code and unwind sections and inspects live frames. It uses `bt`, `info args`, `info locals`, `frame 1` and `frame 2`, along with native slice field and array expressions. Thirty-six breakpoint stops passed over nine executables. [GDB transcripts](../build/m17c-review/gdb/) · [Focused run](../build/m17c-review/m17c-targeted.log) · [Test harness](../tests/filcc_debug.c)

| CLI | Exact observations on all three ISAs |
| --- | --- |
| `sc_inspect` | ELF64 header slice length 64 and ELF magic. The caller's file has 64 bytes. The parsed report has machine 62, kind 2 and entry `0x401020`. Both header counts are 0, `little = true`, and the 64-byte digest is `1529703480225630010`. The report's caller has `argc = 2`. The dead `size` is optimized out. |
| `sc_wav` | RIFF's format length is 16 and its pointer is optimized out. The WAV header reports 44,100 Hz, two channels and 132 data bytes. The decoder's slice has 33 samples and the caller's gain is 2. Packed PCM samples begin at 200 and 400. GDB reads all 33 even left-channel values through 264 at the SIMD load, reports the dead right length and both scalar words as optimized out, then reads the two live words in the scalar tail. |
| `sc_img` | TGA header length 18, width byte 33, input length 132, color mode 0, and a `33 × 1` four-channel image with alpha. BGRA packing reads 33 blue/green words of `0x1804` and a red/alpha word of `0xff2c`. `img_pack` retains `red.len = 33` after losing its pointer. At the vector load, `ra.ptr` remains available and `ra.len` is optimized out. |

The M17b raw XMM and post-transfer checks still run in the full suite. For release-note tracking, GDB over QEMU can misread named x86-64 XMM-only variables. Clang reproduced the issue and LLDB read the MemSafeC value directly. [Debugger control results](M17b-REVIEW.md#gdb-and-verifier-results)

## Structural verification and Mach-O

GNU readelf 2.47 decoded `info,abbrev,str,line,loc` on all nine ELF CLIs with empty stderr. LLVM 23.1.5 reported `No errors.` without warnings on every ELF CLI and all three AArch64 dSYM companions. The structural check includes code, source and location ranges from every input file in each linked CU. [ELF dumps and verifier output](../build/m17c-review/sections-c23/) · [Mach-O audit](../build/m17c-review/macho-audit.log)

The shipped Mach-O target still rejects the checked `argv` form these CLIs use, and native AArch64 CLI I/O currently uses Linux syscall conventions. The full-source Mach-O audit therefore used an isolated compiler copy with only the semantic macOS exclusion in `sc_is_crt_main` removed. It compiled every checked-in `.sc` source at normal optimization under two distinct build roots. The override stays outside the production tree. The Mach-O results cover linking, DWARF, reproducibility and signature structure on Linux. [Normal compiler diagnostics](../build/m17c-review/macho-cli-initial.log) · [Fil-C C23 audit source](../build/m17c-review/audit.c)

| CLI | Matched executable and dSYM UUID | Rehashed SHA-256 code pages, plain and `-g` | Verifier |
| --- | --- | --- | --- |
| `sc_inspect` | `d1403d2a-27e5-8241-9feb-07286f707fa5` | 2 each | [No errors](../build/m17c-review/sc_inspect-macos.verify) |
| `sc_wav` | `1e677b7c-d86b-84dc-97be-f945fbdc131b` | 3 each | [No errors](../build/m17c-review/sc_wav-macos.verify) |
| `sc_img` | `94332a08-aa30-81be-aa53-e3c0526eece0` | 3 each | [No errors](../build/m17c-review/sc_img-macos.verify) |

The two roots produced identical plain executables, identical debug executables and identical dSYM payloads. The audit independently recomputed each UUID from the image and the seven debug section hashes, including `__debug_loc`. The dSYMs' strings and line tables contain relative paths. Every executable payload section, including `__TEXT,__text`, matched across `-g` modes. Mach-O unwind metadata is in the companion's `__debug_frame` and reproduced across roots. The normal compiler separately passed its executable signature checks with and without `-g` on both macOS targets. [Mach-O byte and signature comparisons](../build/m17c-review/macho-audit.log) · [Full suite log](../build/m17c-review/make-test.log)

## Section isolation

All extracted `.text` and `.eh_frame` bytes matched across debug modes and against the compiler built from the exact `v16.0.0` archive, `7870d9b0b75f9ab701622de5098d4b22fc0e64d9`. The Fil-C C23 audit includes the three complete Linux CLIs, four debugger fixtures, 18 integer benchmark pairs, and all 32 FP kernel bodies per ISA in both strict and reassociated modes. The three complete Win64 binaries also matched the baseline. [Baseline source provenance](../build/m17c-review/baseline-provenance.log) · [Section hashes and byte counts](../build/m17c-review/section-hashes.tsv) · [192 individual FP body hashes](../build/m17c-review/fp-bodies.tsv) · [18 integer pairs](../build/m17c-review/integer-baseline.log)

## Full regression run

`make -j4 test` exited 0 through M17c. The compiler, regression runner, and supplemental section, UUID and signature audit all built with `/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror`. [Full verification log](../build/m17c-review/make-test.log) · [Fil-C audit source](../build/m17c-review/audit.c) · [Full-run GDB and readelf files](../build/tests/m17c.UHytqd/)

| Gate | Result |
| --- | --- |
| `sc_inspect` | 135/135 in each of the plain and debug matrices. [Plain](../build/sc-inspect-parity/results.tsv) · [Debug](../build/sc-inspect-parity-debug/results.tsv) |
| `sc_wav` | 174/174 with matching outputs and checksums across six backends. [WAV results](../build/m14b/parity.6cTnO5/results.tsv) |
| `sc_img` | 150/150 CLI cases, 13,056 pixel cases, and 12 checked-access traps. [Image results](../build/m16b/parity.mtGY8j/results.tsv) |
| Image overlap and exceptional gates | Each backend passed 317 alias cases in M16c. M16c2 passed 256 overlaps, 30 exceptional conversions, and 90 packing and metrics fallback cases per backend. |
| Wine Win64 and `--verify-filc` | Both passed their applicable runtime and differential matrices. |
| Mach-O SHA-256 signatures | Both normal compiler targets passed with and without `-g`. The isolated AArch64 full-source audit also verified every signed page of each CLI in both modes. |

## Lock checks

The release compiler retained the macOS exclusion in `sc_is_crt_main`. Git showed an unchanged frontend guard and driver, and the normal AArch64 Mach-O compiler rejected checked `argv` in all three complete CLI builds with and without `-g`. The audit-only change remained in the ignored scratch tree. [Mach-O guard check](../build/m17d-review/m17c-macho-hygiene.log)

Two standalone `make test` workflows run separately from the 36 CLI stops. The first checks that a later local stays absent while GDB reads the inner `phase`, then reads both later locals after their declarations. The second stops inside the SIMD path and the scalar tail, verifying that `lword` and `rword` are unavailable in the former and have their exact initialized values in the latter. Both regressions failed against M17b and passed with M17c, with identical `.text` and `.eh_frame` across `-g` modes on SSE2, AVX2 and AArch64. [Scope test](../build/m17d-review/m17c-scope.log) · [SIMD stack test](../build/m17d-review/m17c-simd-stack.log)
