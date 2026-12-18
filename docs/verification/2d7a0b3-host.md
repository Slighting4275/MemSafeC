# Repeated Fil-C host builds

All historical references below refer to 6290b4f. The new tested tree is 2d7a0b3. The prior trees, their 439 verified archive entries and both full proof-input trees remain available. The current comparison tool requires raw equality, fails on differences and also reports ELF64 section payload changes. It never transforms a compared file. Re-run it with the two roots and a relative path per line on stdin. Check identical sorted file lists separately. Tests using the earlier command lines are diagnostics on the parent sources.

## Attribution

The two historical proof-input trees reproduce exactly the recorded 23 equal and 24 unequal files. See prior.log for both sizes, both SHA-256 values and every differing section payload by file. The original-recipes.log contains the exact Fil-C compile and link commands. The original source Makefile is configs/base.mk. Dependencies are in frozen-release and frozen-debug (.d files) and the command lines, including the complete list of library inputs to the three larger tools. The original 15 preprocessing subjects and the repeat matched. There is no host archive builder in those recipes. Fil-C owns the external archives and runtime inputs listed in runtime.sha256. The configured driver is recorded in driver.txt and link.txt. Host objects embed the compilation directory in DWARF. The original roots differ by 23 bytes. No evidence requires a timestamp or generated-source change to explain these differences.

| Original object relative to build | Prior differing payloads | Independent check and attribution |
| --- | --- | --- |
| tests/translation_values.o | DWARF strings and their relocations only | Fixed root and original relative name reproduced IR and object |
| obj-release/backend/native_storage.o | Same DWARF only | Same controlled result |
| obj-release/common/intern.o | Same DWARF only | IR and object reproduced |
| obj-release/sema/exits.o | Same DWARF only | IR and object reproduced |
| tests/check_translation.o | Text, relocations, data and DWARF | Fixed input still gave differing relocations and read-only data. The two separate IR samples agreed |
| tests/translation_input.o | Text, relocations, data and DWARF | Both IR and objects varied |
| obj-release/front/parse.o | Text length 601455 vs 600767 | IR and object varied |
| obj-release/backend/lir.o | Text length 790701 vs 790941 | IR and object varied |
| obj-release/check/regionck.o | Text length 181728 vs 182320 | IR and object varied |
| obj-release/mir/lower.o | Text length 440110 vs 441166 | IR and object varied |
| obj-release/check/moveck.o | Equal-length differing text and relocations | IR varied, independent object pair matched. Two forward-only pass logs matched |
| obj-release/check/borrowck.o | Text length 47504 vs 47536 | IR and object varied |
| obj-release/sema/typeck.o | Text length 582740 vs 584100 | IR and object varied |
| obj-release/codegen/emit_c23.o | Equal-length differing text and relocations | IR and object varied |

For each of the ten original build/tests tools, both debug and non-debug payloads differed. Same-length sections were compared in full. Every fixed-input link reproduced twice at the same output path. See links.log for the complete replay recipes and relink.log for the ten pairs. The staged compile uses the same source with a controlled debug root. These links establish reproducibility for those chosen input tuples. Transient .o files for single-command historical links were not retained by the original driver, so identifying one unique historical cause for every byte would require unavailable data.

| Executable | Variable inputs in independent compilation |
| --- | --- |
| check_validator_refinement | check_validator_refinement.c varied, validator_logic.c matched |
| check_translation | translation_input, check_translation, translation_x86 varied |
| check_validator_input | Its own translation unit varied |
| ownership_test | Its own translation unit and linked compiler objects varied |
| check_arena_x86 | Its own unit matched, translation_x86 and translation_input varied |
| check_arena_lir | Its own unit and translation_input varied |
| produce_arena_lir | Its own unit, test_process and compiler objects varied |
| check_regalloc | Its own unit, translation_x86 and translation_input varied |
| produce_regalloc | Its own unit, test_process and compiler objects varied |
| core4_validation | Both core4 and test_process varied |

All 27 source pairs in stage-pairs.log matched before compilation. The four marker-free inputs initially acquired different file names in IR, even with the compilation directory fixed. Keep these raw comparisons. For these four use the separate same.log control with identical input names, which ruled out a path explanation for all differences. Combining the 23 marker-bearing controls and four same-name controls gives 19/27 differing IR pairs and 19/27 differing object pairs. Each IR file and each object is a separate invocation. No exact pairing of a saved IR dump with another invocation's object is implied. The abi/pass0 and pass1 diagnostics are paired pass and object observations. The first changed line is 52271 after FilPizlonatorPass at 42831. Lazy-allocation phi order changes even with backward propagation disabled. Different hashes occurred in serial repetition, so parallel make is unnecessary. No user compiler, runtime or installed library was patched.

## Configuration decision

Use the installed /opt/fil/bin/filcc at 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb with -std=c23 -Wall -Wextra -Werror throughout. Retain -O2 -g on release and verification, -O0 -g -fno-inline on debug, and compile from the source root with -fdebug-compilation-dir=. for both. Resolve relative source names from that root when debugging. The [driver reference](https://clang.llvm.org/docs/ClangCommandLineReference.html#cmdoption-clang-fdebug-compilation-dir) and installed help describe this option. No symbol removal, stripping, debug exclusion, binary rewriting or comparison relaxation is used. The -O3 -fwrapv supplemental target keeps its existing forward schedule. Its earlier three-pair result and the original mismatches are in supplemental-prior.

The [exact transformation source](https://github.com/pizlonator/fil-c/blob/36f07a2f8f8141b3488d7ca20a680fd629886eeb/llvm/lib/Transforms/Instrumentation/FilPizlonator.cpp#L5378-L5435) and installed -mllvm -help-hidden distinguish check scheduling from instrumentation. The backward option returns after forward processing. The diagnostic direct configuration skips optimal scheduling. Neither removes required checks. The unordered collection of escaping allocation instructions in [lazifyAllocasInFunction](https://github.com/pizlonator/fil-c/blob/36f07a2f8f8141b3488d7ca20a680fd629886eeb/llvm/lib/Transforms/Instrumentation/FilPizlonator.cpp#L15810-L15879) feeds the vector passed to [PromoteMemToReg](https://github.com/pizlonator/fil-c/blob/36f07a2f8f8141b3488d7ca20a680fd629886eeb/llvm/lib/Transforms/Instrumentation/FilPizlonator.cpp#L15954-L15961). It is a plausible ordering dependency. The earlier citation to lines 15089–15155 was erroneous and concerns exception-handling data. The original report and issue archive retain their recorded hashes locally. The observed pass boundary does not establish the exact internal cause.

* The forward experiment applied the supplemental backward option at host release/verification optimization levels. Debug used only the directory option. Two builds reproduced 30/55 release objects, 44/55 debug objects and 26/47 proof inputs. An initial link-only invocation rejected the unused -mllvm argument under -Werror. The corrected test omits it on pure links. Both logs are retained.
* Direct scheduling in release, verification and debug gave 34/55 release, 45/55 debug and 29/47 proof inputs. The full benchmark retained both integrations. The original variable input and the new seven-function control show that reduced variability on one input cannot establish determinism. The seven-function case varied with a fixed LLVM random seed. Disabling Fil-C inlining gave identical outputs over 12 runs there but five distinct ABI objects over eight trials, and two even when combined with forward-only checking. A broad optimizer change has no demonstrated general reproducibility benefit.
* The separate six-function issue package has a small C23 example, every compared object, raw pass diagnostics, SHA-256 inventory and an unsent issue draft. The fixed supplemental 100-build list, complete byte comparisons and all raw outputs are retained. The original differing binaries were preserved.

## Performance on the unchanged parent

bench.log records one forced six-job compiler build followed by the proof gate for each variant. All eight commands exited zero. Parallel system load varied substantially, so these wall times cannot establish causal speedups. Columns show wall seconds and peak single-child RSS in KiB. Size columns are bytes for release, debug, ownership checker and backend/lir.o after the runs.

| Variant | Release and debug | Proofs | Compiler | Debug | Checker | LIR object |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| Parent | 35.745 / 481432 | 47.799 / 370908 | 13428056 | 30121704 | 13424112 | 2259856 |
| Directory | 84.248 / 479948 | 104.532 / 370808 | 13421568 | 30121608 | 13420896 | 2258984 |
| Forward | 102.010 / 487932 | 68.766 / 357740 | 13497288 | 30121600 | 13497864 | 2235720 |
| Direct | 94.083 / 537344 | 93.378 / 396332 | 14582432 | 37748328 | 14580008 | 2413768 |

A second five-round interleaved run measured median user plus system CPU milliseconds for compiling backend/abi.o, building and running arena_lifecycle.sc with each compiler, and running ownership_test. See profile.log and summary.txt for individual and median wall times, CPU times and maximum RSS. The eight generated images all hashed to 75ed62a6fffca34242259446671a1b002dd3bd16be807bd014e6b4b1322ebb3f and exited zero.

| Variant | Compile | Release execution | Debug execution | Verification execution |
| --- | ---: | ---: | ---: | ---: |
| Parent | 702.57 | 22.32 | 40.22 | 20.65 |
| Directory | 653.05 | 22.97 | 39.42 | 21.13 |
| Forward | 736.14 | 22.99 | 38.62 | 21.73 |
| Direct | 883.60 | 23.23 | 39.49 | 23.24 |

The supplemental compile/link/run took median 374.04 ms CPU and 107516 KiB peak in baseline and 340.04 ms CPU and 107488 KiB peak in forward mode. Wall medians were 583.59 and 765.58 ms. All executions succeeded. These measurements are local observations.

## New candidate and extracted rebuild

In the independent review package see diagnosis for the files above. The early file named objects was incomplete during a build. Use forward-objects.log for the completed experiment. In replay/preprocessed.log all 218 compiler input pairs from the expanded compile recipes match, including repeated inputs. The proof manifest has 27/47 exact matches, up from 23/47. translation_values.o, native_storage.o, intern.o and check_translation.o now match. The other ten objects and all ten programs still differ. In particular a former debug-only difference cannot establish that an object will reproduce on the next invocation.

Under exits, serial recompilation of the same exits.i at the same path, same debug root and release settings produced 7/12 objects with SHA-256 2ae72ee2dcec8bdff4ff3c11cd1da0a6d73eb9b1aef7284a75b8276e2fbc92ce and 5/12 with 724b8eab7dea8e27c1f220cae3d57666618a995145b3abf54b270173e80cc0fe. These equal the complete extracted and candidate objects respectively. The paired -mllvm -print-changed logs pass0.log and pass3.log first differ at byte 1381504, line 19862, following FilPizlonatorPass at line 12850. The operands involving filc_ptr_lower79 and auxiliary stores change. This reproduces both actual outputs before linking, independent of the earlier directory effect.

The broader inventory in replay/objects.log and replay/tools.log gives raw results and changed ELF sections for each file. Of 113 objects, 34/55 debug, 18/55 release and 2/3 separately compiled verification objects match. Of 54 executables, four match. There are 109 differing files in this disjoint inventory. The narrower proof manifest and retained host directory overlap with the broader test and must not be added to it. The 17 installed tool and runtime hashes were checked in place, with one installation shared between builds. No independent rebuild of Fil-C is implied. File equality failed and remains a requirement. Reproducibility of target code, semantic checks and the reduced case's stable behavior under individual trials do not justify accepting unequal host files.

Of the 109 differences, 101 include a changed .text payload. The eight remaining files have equal text but unequal relocations or data. These are debug backend/enc_x86_64.o, backend/inline.o and front/lex.o, release backend/cfi.o, backend/enc_x86_64.o, check/moveck.o and common/span.o, and the check_bounds_theorem executable. None of the 109 has only a debug path discrepancy. The four matching programs are build/package, check_affine_theorems, lir_op_test and spec_limits. The release and debug compilers themselves both differ. The directory change removes a known input variation. The net improvement on the original 47-file inventory is one observation and cannot all be attributed to that change.

The installed driver's supported and hidden option listings are in driver-options.log and options.log in the review package. The latter includes the exact descriptions of both scheduling switches. The selected production setting leaves all host check scheduling at its defaults. A deterministic host configuration has not been established for this installation.

The [subsequent frame-index investigation](8927295.md) found matching complete prepared IR and liveness instruction streams before the observed 16-versus-17 frame-size result. This gives a narrower stage attribution and leaves the role of unordered allocation collections unconfirmed. The previous raw package, SHA-256 and measurements remain independently preserved.
