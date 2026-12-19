# GD13 qualification record

**MSC-024 remains partial.** The [fixed inventory](acceptance.tsv) and [comparison](completion.tsv) retain the original four requirements. Zero are fully qualified. The [mathematical specification](../../GD13_RELEASE.md) distinguishes two reusable lemmas from the evidence about particular programs.

## Candidate

The local branch verification/msc024-general-release starts at ff851997014bef895082f2309b0eee18987ece29. Git confirmed this direct parent chain in chronological order.

|Commit|Role|
|---|---|
|ba651d13e04b348cfc77c6253dba88d9796b9e47|GD11|
|579a99766524f6423f935d1a429d7ce1523aa4b8|GD11 documentation|
|b7122078e15af59e97d85318a7e19742e0cca8d2|Initial GD12|
|d0323a4704a78bd6c6f1247bd2cd4093375ce5a5|Corrected GD12|
|ff851997014bef895082f2309b0eee18987ece29|GD12 documentation and isolated branch tip|
|81eda1e2a130acadc335196e3f8c888ded41f508|GD13 implementation and mandatory checks|

The separate published history remains untouched. No remote operation is needed. The sibling worktrees are memsafec-msc024-general-release for the branch and memsafec-msc024-gd13-validation for the detached validation. Paths beginning with build/ below are relative to the latter. The two independent parent suite roots are memsafec-gd13-baseline and memsafec-gd13-base-pre. The corresponding candidate roots are memsafec-gd13-legacy and memsafec-gd13-pre. Their logs are in gd13-records and reproduced in build/final/legacy.

## What changed

|Original condition|Result and next missing link|
|---|---|
|024-B1, M1|The carry closure establishes child containment at arbitrary widths. Forward occurrence membership and backward demand compose by existential preimage for any finite relation satisfying the local inclusion constraints. General construction of these relations from dynamic source aliases, layout and all cleanup edges remains open.|
|024-B1, P2|The supplied read of the Watch destructor was replaced on the retained paths by callee execution. The original and optimized LIR and the generated C projection agree on which live object is read. The full lowering relation for heap moves, overlapping replacements and recursive calls remains open.|
|024-A1, P1|The first-free open loop now configures writers before installation. The proof covers acquisition failure, configuration failure with consumption, success, and table exhaustion conditional on the host primitives. Linked allocation, initialization, invalidation, terminal and host results still need complete correspondence.|
|024-A2, M2|Consumption on failed configuration and failed close is checked for the table. Progress can survive a negative result. Universal closure under nested host operations and target-specific heap and page outcomes is missing.|
|024-A3, V1|Real per-process descriptor and file-size limits and deterministic failures complement the earlier campaigns. Exhaustion and service-result validation on each runtime remains incomplete.|
|H1 and R1|Four physical runs remain blocked on hardware. Independent assessment is pending.|

The first five packages remain partial. Neither the qualification denominator nor the 28 invariant classifications changed. The original invariant was located in 4a7ec73e36b46e404a2f17000a01dd4375c279f7.

### Release and destructor evidence

The checked source, safety MIR, generated C and native LIR are parallel observations of the same program. The supplemental body.c and witness.h in build/final check the typed initializer and parameter projections, deferred read, ordered exit actions, definite ownership, assignment and post-reset read. They recompute the rank of the Watch leaf by excluding direct scalar slots. On five layouts the parameter input was 5, the actual slot 9 and the holder 30 with one arena origin. The region summary reads this input, has no mutation on it and exports one read with no transfer. These numbers are observations. The checker derives them from the representation. The split region source is compared with the compiled source before replay. The source identity and accepted AST shape constrain this evidence to gd12.sc.

The production path runs through sc_region_bind_holders, sc_region_drop_reads and sc_region_transfer in src/check/regionck.c and sc_transfer_borrow_block in src/check/borrowck.c. The GD12 bridge compares the pre-reset region state with the independent source projection for 512 programs and the additional loop. It retains 298 accepted and 214 SC0406 cases. The GD10 weak substitutions, masks 3 and 12, disjoint siblings 2 and 8, SC0401 decisions and outputs 35753537 and 337 remain regression obligations. The cleanup loop still emits 119229339.

In the GD13 interpreter, each of five configurations executes four normal and 64 terminal cases per optimization mode, with 23 address recurrences. The 78 out-of-line destructor calls per target disappear after inlining. Total steps are 139800, comprising 15230 original and 12730 optimized per target. The 40 normal paths, 640 terminal paths and 230 recurrences retain the GD12 denominator. The GD11 multi-chunk interpreter separately checks 40 normal and 1440 terminal paths in 220810 steps. The arbitrary-chain induction still assumes the initial proper chain, owner, current generation and absence of outstanding dependents for each chunk. A saved successor only becomes the next live head on the permitted service outcome. Reuse of an address provides no such authority.

### Production inventory and assumptions

The [compiler definitions](../gd12/functions.tsv) and [direct graph](../gd12/graph.tsv) still apply to unchanged src/. The header delta and service observations are in [services.tsv](services.tsv), supplementing [GD12](../gd12/services.tsv), [GD11 callers](../gd11/callers.tsv) and [GD10 runtime](../gd10/runtime.tsv). The compiler census remains 1331 definitions, 79 automated conditional whole functions and 95 restricted transfer properties. The stream decoder is a separate conditional source argument. sc_apply_drop_transfers still needs a proof of row construction, bound and alias correspondence for every caller. sc_rt_arena_alloc needs the backing allocation, alignment and publication helper contracts. Neither is promoted. The [original primitive domains](../gd11/primitives.tsv) still require general creation and initialization (o,w), lifetime and flag fidelity (y), release authority (z) and terminal prefix fidelity (p). Zero universal families.

The [ledger](ledger.tsv) records the replacement of T12-D for these paths, preserving its name. [Declared dependencies](dependencies.tsv) produce [1030 pairs](transitive.tsv), previously 921. A cycle from GD-02 to projection was rejected with status 1. [Selected implementation references](reachable.tsv) and raw Fil-C AST dumps in build/final/audit inform this analysis. Direct references do not determine semantic assumptions. There is no complete historical semantic extraction or defensible total of unique assumptions. No unrestricted historical premise was discharged. T13-S includes the typed source check, T13-L the instruction evaluator, T13-C the induction and replay checker, T13-E the observer and T13-O the acquisition decoder. See also the [trusted computing base](../../TRUSTED_COMPUTING_BASE.md).

## Execution and qualification

The only host compiler was /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb. The policy inspected 189 commands and refused ten overrides and two implicit rules. Seventeen installed hashes were checked. Release and debug flags retain C23, Wall, Wextra and Werror. The driver and built-in native backend remained separate. See build/final/policy.log, runtime.sha256 and proofs.log.

The [reporter JSON](gates.json) records every gate on the clean implementation. The separate proof, safety and hardware preparation invocations succeeded. The cross-enabled release run, pinned to CPUs 0–3, returned reporter 1 and Make 2 because the same-source target evidence was missing. No gate omitted cases. The two unsupported translations and one unsupported register allocation remain visible. Each sealed evidence tree retains 24 successes and four expected unsupported outcomes.

|Gate|Seconds|Status|
|---|---:|---|
|verify-invariants|0.100|pass|
|verify-semantics|0.094|pass|
|verify-proofs|29.371|pass|
|verify-backends|10.215|pass|
|verify-optimizations|12.186|pass|
|verify-coverage|6.214|pass|
|safety-test|32.682|pass|
|verify-cross-targets|131.700|pass|
|verify-vector-targets|0.156|pass|

The Linux x86-64 host ran the native and Fil-C programs. Linux AArch64 used QEMU. Windows x86-64 used Wine. Darwin x86-64 and AArch64 were cross-built. The release probes retained 12 injected failures and four controls on each exercised native runtime and 98 Windows sequence comparisons. The 32 stream effect combinations, 31 rejected stream alternatives and 15 rejected acquisition alternatives are model or controlled results. The real file limits are separate. build/final/slots.c also held 32 real readers, verified capacity rejection before truncation and exercised EMFILE at every first vacancy, restoring the child limit and reacquiring the slot each time.

The hardware package build/qualification-81eda1e-full.tar.gz contains the physical work order and observations template. It is 39758140 bytes with SHA-256 1a2e93c9d3bdca6fb78dcc2fed7dba84735a85643c4a299c988a75e429a1d679. The 80 hardware hashes and 227 payload entries include additional host probes. Run the matching images on each of the four outstanding physical targets with authentic host identity and retain the unedited result files. Local replay cannot supply the external assessment.

## Reproduction

The parent source and both parent archive sizes and hashes matched the requested values. Fresh parent extractions checked 13738 and 13739 checksums, 14428 and 14429 modes and the 2556 detached hashes. An early GD5 executable is still missing.

Two builds of the source distribution produced identical 3317079-byte files named safec23-81eda1e2a130acadc335196e3f8c888ded41f508.tar.gz under build/ and build/second/. SHA-256 is 51843f3387fed2bf2c74e450c40b430ac19b5dc067d02c2531ea6b598d6846b6. Independent permission-preserving extractions B and C were rebuilt and compared against A. The [raw totals](reproduction.tsv) give denominator, pairwise matches and all-three matches. The expanded inventory has 574 paths, 401 identical and 173 different, with all 519 differing instances retained in build/final/treeA, treeB and treeC. GD12 had 559, 394, 165 and 495 respectively. Historical host object equality went from 56 to 49 of 113. The 224 preprocessing, 16 validator, 204 expanded borrowing, 200 supplemental, 44 target, two lifecycle and nine LIR comparisons agreed. Three fixed-object relinks agreed with the compiler. Host compilation variation persists. No binaries were normalized. Concurrent publication exercised 1123 launches and 32 forced relinks.

## Critical path

First derive projected alias and event inclusion for general cleanup and reentrant activations. Then prove that the derived authority selects matching physical arguments across both lowering paths. Target service postconditions and isolated failure campaigns can proceed in parallel, joining the caller proof at continuation and invalidation. Audit the composed dependencies before final qualification. GD14 should close the first link for indirect cleanup and ownership transfer, including non-singleton activations, and use those witnesses to check actual release arguments.

An optimistic two local stages assumes parallel frontend and host completion followed by integration. Three is more defensible if lowering needs its own implementation pass before integrated qualification. Four or more may be required if partial host effects expose additional target corrections. These are engineering estimates. Physical execution and external assessment remain two separate subsequent stages.

## Exact-commit legacy results

|Suite|d0323a4 supplemental|81eda1e final|Make status each|
|---|---|---|---|
|test|0 failures, 4 unsupported|0 failures, 4 unsupported|2|
|pre-tag|0 failures, 3 unsupported|0 failures, 3 unsupported|2|
|fuzz-replay|261 encoded, 60 unencoded|261 encoded, 60 unencoded|2|

The first GD12 run lacked archived rejection inputs. The retained retry used the historical GD4 inputs, native coverage and M6c baseline. The clean results preserve the unavailable foreign record and Mach-O execution routes. Fuzz replay's executable reported failure for the 60 exclusions. All 321 classifications matched the retained table, with 33 SC0024, 24 SC0226 and three SC0806. The two 294-row compression tables agree with the historical table. Six supplemental workloads each made ten QEMU comparisons against generated C under Fil-C and separately against native x86-64. These do not supply a foreign AArch64 C compiler. Code generation matched 183 subjects across 16 configurations.

## Solver comparisons

The dense reference and candidate checks retained 4096 graphs and 131072 endpoint comparisons. Supplemental state exports compare the historical implementation, production solver and experimental empty-block transfer. They agree on all exported rows and diagnostics for 920 inputs, 3805 block entries and 77037 statements, including one additional source beyond the GD12 inventory. The independent 512-source campaign adds 1280 entries and 27904 statements. These exports check loan origin and invalidation rows, ancestry and replayed block endpoints. They do not directly measure all dynamic generations or independently reconstruct all backward demand. All 576 GD8 classifications agree, with 222 accepted, 240 required conflicts, 114 conservative refusals and no missed required conflict.

## Measurements

On an Intel Core Ultra 9 288V the scale harness warmed both independent builds then alternated order for nine measured pairs. Compilation, release validation and compression were idle. The one-minute load samples ranged from 1.47 to 3.31. See [CPU 3](scale3.tsv), [CPU 7](scale7.tsv) for minimum, median, maximum, IQR, percentage and speedup. Raw elapsed, CPU and RSS records are in build/final/scale3.log and scale7.log. The same directory holds perf13.mk, CPU and load records and bench.sha256. Helper suffixes 10 and 11 denote the parent and candidate positions for the reused aggregate and ring recipe.

|CPU|1024 median ms before → after|Paired peak KiB|2048 instrumented ms, single run|2048 peak KiB|
|---|---|---|---|---|
|3|4744.944 → 4752.816 (+0.17%)|222348 → 224916|28574.702 → 28129.782|354452 → 327604|
|7|7263.460 → 7237.626 (−0.36%)|213400 → 212820|45923.475 → 46001.883|295088 → 295052|

At one holder medians increased 0.747 to 0.794 and 1.397 to 1.481 ms. The recursive ring-4-16-4-2 measured 4.472 to 4.531 and 6.953 to 7.056 ms. CPU 3 aggregate construction and destruction measured 5.788 to 5.816 and 1.527 to 1.510 ms. The solver source did not change. Small differences cannot be attributed to the patch.

The separate [empty-block experiment](fast.tsv) joins a monotonically accumulated input directly into its previous output for the identity transfer. This requires the prior output to be contained in the input, including first invalidation details. It leaves all nonempty transfers intact. At 1024 the [instrumented baseline](movement13.log) and [experiment](movement-fast.log) both show 3077 joins, 375787856 words compared, 3161097 changed and 376276368 copied. Reduction was zero on both measures. The experiment did not remove a hot transfer. Its separate CPU 3 median moved from 4767.468 to 4760.367 ms. No additional production metadata or optimization was adopted. The cost runs had 1026 rounds and 3077 transfers at 1024, 2050 and 6149 at 2048.

The [arena observer](memory.log) recorded 152190 requests, 51968362 cumulative bytes, 2886 chunks and 28550928 peak reservation bytes at 1024. Its process peak was 210468 KiB. The difference cannot be assigned to Fil-C alone. The [phase trace](phases.log) uses the smaller cleanup subject.

The 318-byte build/tests/gd13.cert has SHA-256 dff5d84b581c276f1dedf57972cea5f00409eed2b5218ee580112f915e03b5a6. The standalone checker is 145 lines or 5613 bytes excluding headers. It shares the encoding with the separate 72-line observer. The LIR runner and acquisition decoder add 222 and 40 lines for separate checks. CPU 3 and 7 respectively measured generation 6 and 7 ms, standalone acceptance 4 and 7 ms, in-memory trace replay 5.195 and 7.471 microseconds, 637 refusals in 1.764 and 2.737 ms. Peak KiB for generation, acceptance and campaign were 30672, 32844 and 41148 on CPU 3 and 30676, 30788 and 37072 on CPU 7. Standalone values are single rounded elapsed observations. The in-memory timing excludes the induction checks. The unchanged 120345-byte GD12 certificate retains SHA-256 602886a3e6aed8739b464a1ee3d65c0f119d5ef18a85707df4f3f942484afbfb and 2153 refusals.

## Review archives and replay

See [paths, exact sizes, digests and deduplication](archives.tsv), [original-mode validation](pack.log) and [compact validation](compact.log). Both archives independently reconstructed byte-for-byte before replay. Each passed all packaged digests and permission comparisons after extraction, replayed the historical and new certificates, stream and release checks and 72 successful plus 12 expected unsupported sealed cases, and passed all packaged hashes again and 2601 detached checks. Both Make replay jobs exited zero. Instructions are in REPLAY.md at the archive root. Replay logs are build/final/extracted-replay.log and build/compact/final/extracted-replay.log. The archive copies of this report precede this final archive accounting.

The original-mode inventory changed from 13738 to 13672 checksums. Comparing sorted exact path names found 1989 old-only and 1923 new-only entries. Mode paths changed from 14428 to 14274 with 2214 old-only and 2060 new-only. See build/final/removed.paths and added.paths. Temporary translation, verification and target directory names vary across runs. GD12 included 263 initial-attempt and 57 retry paths under build/final/initial and attempts. Those remain in the parent archive. GD13 includes 576 regenerated diagnostic sources under new8, 34 legacy files, 41 supplemental QEMU files across plain and qemu and 15 additional paths per immutable snapshot. B and C each have 299 new-only and 230 old-only paths. Compact adds one original-mode manifest and protects large build files for cross-mode deduplication. The original mode archive retains the build permissions.
