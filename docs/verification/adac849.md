# MSC-024 GD4 local qualification

[Semantics and dependencies](../CONDITION_WITNESSES.md) · [Gate report](adac849.json) · [Measured summary](gd4-results.json) · [Primitive routes](gd4/gd4-routes.tsv) · [Legacy matrix](gd4/legacy.tsv)

## Candidate identity

The clean verification/msc024-condition-witnesses worktree at ~/src/memsafec-msc024-condition-witnesses began at 6ae392c370884e0ec7b8537989375e814a1e0a6a. Direct ancestry in ascending order runs from published merge 00a53ae4f97c69e531e277a3b70cbc64c2d9be71 through 308bd26, 8da2dbf, 19d42bb, 3a43d8e and 6ae392c. The [GD3 record](3a43d8e.md) preserves the merge parents. The old worktree also contained 7aabe8e, a clean documentation follow-up. Its README and changelog edits carry forward in the GD4 documentation.

The first local candidate b89d749e7ee3651c4e33dfbf6cd21c49edcf2902 passed the nine gates. Its child **adac8490fcd3b5d62b58748976a4b9cb601775e3** added the live width check and separated GD3 and GD4 output files. The two have identical production sources. All final qualification results below use the latter clean commit. The only production edit from GD3 is conditional observation in src/mir/lower.c. No backend stage, optimization setting, memory protection or source feature changed.

|Evidence|GD3|GD4|
|---|---|---|
|Symbolic branch rule|12 signed and unsigned 64-bit functions, five ordering cases, 120 LIR decisions|Preserved and extended to 384 ordered type and operator combinations in both LIR phases under the specified bit interpretation|
|Safety MIR|Predicate associated by reads and labels|Observed condition identity, operand locals, result and both initialization solutions for 14 certified guards. Separate live typed checks|
|Induction|No loop in the comparison certificate|Entry, arbitrary body iteration, back edge and exit for climb, including the optimized rotated test|
|Ownership|15 disjunctions over two roots|Pointwise must and may closure and conditional guard selection for any finite product of independent roots|
|Bounded observations|Two-root moves and reborrow|Seven witness visits in two activations, six short-circuit inputs, countdown from four, 100 binary64 pairs and exhaustive signed-byte versus unsigned-byte less-than execution|
|Unrestricted primitive proofs|0/24|0/24|

The restricted b judgment now derives a decision from the same input binding and the observed lowering site. It still requires the observer, representation, integer and control-label contracts in the [before and after ledger](gd4/gd4-premises.tsv) and [new premises](gd4/gd4-new.tsv). There is no closure of all production routes for b or the secondary i, h, g, r and v judgments. The scalar loop has empty loans and drops. The separate conditional-ownership example does not establish cross-projection execution of an arbitrary owned loop. The [checker](../../verification/gd4_check.c) is 188 lines plus 195 lines of GD3 replay and record and compiler headers. GD4 adds a 78,280-byte image and rejects 28 edits. The 176-line mixed-width live test and 104-line Pair flag checker are separate from the image. Replaying the image alone does not run them.

The [function inventory](gd4/functions.tsv) and [reference graph](gd4/graph.tsv) cover 55 release translation units before and after. Both have 1,324 definitions and 4,956 references. Classification stays at 231 explicit patterns, 103 structural correspondences, 88 restricted transfers, 71 conditional whole functions, 99 bounded executions and zero complete executable proofs. In src/sema/ctype.c at line 7, sc_address_calls is a may-contain-call predicate on finite ASTs. The updated inventory checks the 23 tags and preserves 32 truth valuations over eight constructors, the list fold, take and five negative recurrence tests. It cannot establish evaluation order or expression semantics by itself. No additional whole-function credit was assigned.

## Validation

The pinned Fil-C 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb checked 139 dry-run routes with ten rejected overrides and two rejected implicit recipes. Zero unintended compiler invocations were observed. See [policy and concurrency limits](../FILC_POLICY.md). Four forced release relinks at an isolated path replaced the inode each time while 145 version probes succeeded. Compiler hashes verified before and after comparisons. The historical decision target ran after fixture production. Both independent extractions built release and debug, proof tools, coverage and hardware probes. Initial development evidence includes a failed build using the wrong member name, a premature supplemental preprocessing attempt before the generated arena input existed and the first shared GD3 runtime output. A rerun after generation, separate runtime filenames and final clean builds resolved these. No failed run contributes to the reported passes.

All nine gates exited 0. No cases were omitted and no resource limits were reported. Proofs, safety validation and probe preparation returned 0. The release command used VERIFY_CROSS=1, CPUs 0–3, six jobs, isolated Wine workers and the 300-second timeout. **The reporter returned 1 and Make returned 2** because same-source physical qualification is pending. The [machine report](adac849.json) records stable inputs and the individual gate times. Physical Linux x86-64, QEMU Linux AArch64, Wine Windows x86-64 and cross-built Intel and Apple Silicon macOS keep their distinct evidence classes. Authentic same-source physical runs are still required on the latter four targets. Independent external review remains outstanding. The ten partial identifiers among 28 remain MSC-015, 017, 019, 020, 021, 023, 024, 025, 026 and 027.

The verified parent matched 183 units in 16 configurations (2,928 byte comparisons) and 136 accepted plus 133 rejected borrowing decisions. The seven historical certificate and rules hashes matched, including the 18,094-byte GD2 image and 458,216-byte GD3 image. Each tree replayed 24 successes and four expected unsupported statuses across 28 sealed cases. No mismatch occurred. The preserved checks include 4,096 CFGs, 49,152 boundary states, 196,608 demand queries, 147,456 origin rows, 1,769,472 relationship checks and 1,443 bit positions. The two linked arena subjects retained 44 scenarios and 16,268 instruction steps. The 601 GD1 cuts, 20 GD2 frames, 331 events, 16 branch visits, 12 cleanups, 20 GD3 mutations and four flag edits remain separate from GD4.

Existing execution expectations include assignment traces 123456, 123456789, 123 and 123, same-box 2, deferred binding 3, shadowing 34, nested cleanup 78645436, combined cleanup 27324855631, terminal prefix 273248556 with exit 37 and Pair 81219438343921 with status 8. Strict unused-variable rejection and SC0401, SC0406, SC0221 and SC0504 remain required.

## CPU time and memory

[Timing tables](gd4/timing) include extrema, medians, interquartile ranges and executable hashes. Raw pairs are in build/final/quiet in the review archive. Each CPU used a warm-up and nine alternating pairs, with an independently built second pair for the 10,000-emission workload. A separate trial overlapped validation and is retained in build/final. CPU milliseconds below use the later series. Absolute times vary with machine load.

|Operation|CPU 3 GD3 → GD4|CPU 7 GD3 → GD4|
|---|---:|---:|
|2,230-byte emission A|259.220 → 256.714|422.045 → 429.980|
|Emission B|259.836 → 259.896|421.602 → 426.646|
|Recursive summary|4.526 → 4.632|6.877 → 6.819|
|Pair moves|42.120 → 42.217|65.339 → 66.029|
|Field takes|29.798 → 29.707|44.928 → 46.708|
|Solver and demand|22.891 → 22.947|32.570 → 33.559|
|Cleanup planning|3.381 → 3.279|4.316 → 3.879|
|Construct|5.480 → 5.495|6.733 → 6.952|
|Destroy|1.498 → 1.525|1.537 → 1.607|
|Conditional cleanup with checksum|5.968 → 5.910|7.978 → 7.844|
|GD4 extract / replay|8.332 / 4.183|13.778 / 7.441|

Construction and destruction each process 1,048,576 generated-C Pair values. Every field is checked outside the two timed intervals. The conditional run calls generated choose with alternating inputs, substituting a volatile checksum for printing. It includes consumption and cleanup. These are Fil-C host execution costs. The lower tables separately time frontend plus lowering and optimization, with components for original and optimized LIR. Scaling peak RSS in KiB was 46,340 → 48,292 and 46,372 → 46,224. Extraction and replay peaks were 45,232 / 31,348 and 47,284 / 31,328. CPU 3 maintains about 22.2× versus 102.646 ms historically. The CPU 7 emission increases of 1.88% and 1.20% are small relative to the IQR. Frequency, placement and allocation counts were not isolated. No speculative production optimization followed.

## Reproduction

Both GD3 distributions verified at their [recorded sizes and hashes](3a43d8e.md), with 5,405 packaged checksums and 7,173 mode entries. The GD4 source archives in build/final/source and build/final/repeat are identical at 2,391,861 bytes, SHA-256 `39877874f1c09bcf0bdd73440b7fa5b1ade3b5edc4c8324c9910295e904c0cfb`. Both were extracted with permissions preserved.

|Equal across three trees|GD3|GD4|
|---|---:|---:|
|Preprocessing / validator|224/224 and 16/16|224/224 and 16/16|
|Borrow inputs through GD3|68, 74, 85, 96 complete|Same, plus 111/111 GD4|
|Objects / tools|54/113 and 4/57|50/113 and 4/57, including 4/54 historical|
|Supplemental objects and programs|100/100 each|100/100 each|
|Lifecycle / cross-target / arena LIR|2/2, 44/44, 9/9|Same|
|Frontend / statements / simulation|27/27, 17/18, 14/15|Same|
|Primitive / GD1 / GD2 certificate / GD3|14/14, 8/8, 1/1, 5/5|Same, plus 8/8 GD4|

116 of 170 host artifacts varied versus 112 previously. Additional GD2, GD3 and GD4 tools matched 1/3, 1/5 and 0/5. Keep raw bytes separate from the matching observations. For statement-effects-c, joint-clean-c and the separate gd2-run binary, all three trees agreed on status and both output streams for argument counts 0 through 31. Prior sixteen-trial investigations saw seven, three and two object variants respectively with identical preprocessing, matching fixed-object relinks and 32 matching executions per subject. The Fil-C mechanism remains unknown. All 80 hardware manifest hashes and 17 tool and runtime hashes verified.

## Legacy and supplemental comparisons

[Every archived decision](gd4/saved.tsv) is tied to the [manifest and 107 source digests](../../verification/gd4_saved.sha256). Replay requires the archived m6c-baseline and native-coverage objects. The classifier checks the actual diagnostic prefix and stage. It requires 33 SC0024 preprocessing rejections, 24 SC0226 checked-source rejections and three SC0806 lowering exclusions for case-006206 with _BitInt wider than 64 bits. The remaining 261 encode with entry support. All 321 matched. The original encoding gate still returns Make 2 with 60 unencoded. A matching archived diagnostic is evidence of stability, not an independent proof that every historical decision is semantically correct.

The [legacy matrix](gd4/legacy.tsv) separates incomplete external comparisons from the nine gates. The longer suites and x64 comparisons used independent extractions of b89d749 with unchanged production sources and legacy runners. The initial test lacked eight retained data objects used solely as rejection inputs. The isolated retry supplied all eight. No alternative compiler was invoked to create them. The three x64 benchmark families used independent plain C compiled with Fil-C. Their AArch64 C comparison remains unsupported.

A separate AArch64 native run used QEMU on CPU 1. Output and diagnostics matched the x64 Fil-C reference for all ten executions per workload. After warm-up the median emulated child CPU times in ms were 494.053 mono, 548.973 stereo, 514.180 PPM, 421.672 TGA, 417.697 compression and 313.128 decompression. These are neither physical ARM timings nor comparisons against a newly compiled ARM C reference. The first supplemental log duplicated buffered text across fork. The retained rerun flushes before fork and has exactly 60 timing records.

The first legacy test reported two failed groups and three unsupported groups. The retry finished with zero failures and four unsupported groups (Make 2). Both compression runs produced identical 294-row parity tables. The remaining gaps are the foreign record layouts and three Mach-O trampoline groups.

Pre-tag completed with zero failures and the three unsupported Mach-O groups (Make 2). No tag was created. Saved replay on the final compiler and the isolated legacy build agreed.

## Independent replay

The review package contains the exact source distribution, raw comparison outputs, separate earlier attempts, both extracted build outputs, the independent checkers and REPLAY.md. Its copy of this report ends before the package digest to avoid self-reference. Start with the [offline commands](../CONDITION_WITNESSES.md#run-the-standalone-checker). For a clean rebuild use the source tarball and set TRANSLATION_REV to the full implementation hash. The archive instructions also cover sealed replay using the original executable images.

### Local archives

Relative to the GD4 worktree, the source file is build/final/source/safec23-adac8490fcd3b5d62b58748976a4b9cb601775e3.tar.gz. The review file is build/final/msc024-review-adac849.tar.gz, 902,987,386 bytes, SHA-256 `d3682e559f57298397779f9bbd8de0200d8130aea1132661800177bfbd0737d1`. Permission-preserving extraction verified all 5,914 checksums and all 6,267 mode entries. The reconstruction build/final/reproduced.tar.gz matched byte for byte. The extracted checker reproduced the historical and new decisions, including the four incorrect flag identities.

Compared with GD3 the number of hashed files rose by 509. Directories fell from 1,767 to 352, so including SHA256SUMS the mode list fell by 906. The old diagnosis subtree alone contained 1,531 directories. It stays in the GD3 archive. The GD4 package consolidates current experiments under build, keeps the original tree plus two extracted output trees, and retains the five proof-input groups for each tree. Both evidence and lifetime-proof-inputs/build/tests retain the four historical lifetime artifacts in each of the three locations. The historical comparison denominators above are independent of directory counts. Separate experiments and earlier attempts remain local.
