# GD11 validation record

## Candidate

The verified direct parent chain, oldest first, is

| Subject | Commit |
|---|---|
|GD9 implementation|756decb0767d89801df4d8f1201cb57bd66bc240|
|GD9 evidence|ca7294b05b621ec3a725a6465ede7a320171dfd5|
|GD9 branch tip|430547d6462d3f2ce8b9ac3ba6b14c1d2e7c68b4|
|GD10 initial|07bb84c29d4250b68e110d628595418e9aa5dd80|
|GD10 validated|25a7274c2890bb1093db9baa0a8c2937920929fc|
|GD10 documentation and starting branch tip|15e53f57a046261196d229ae878c655edea37d02|
|GD11 validated implementation|ba651d13e04b348cfc77c6253dba88d9796b9e47|

The separate publication history including 9f170ee was preserved. No correction to the starting identifiers was needed. Work used verification/msc024-runtime-release in ~/src/memsafec-msc024-runtime-release and a detached clean implementation checkout in ~/src/memsafec-msc024-gd11-validation. Paths below start at the latter checkout. The preceding GD10 source and review hashes match [GD10](../gd10/results.json) at 3,016,810 and 904,088,696 bytes. Verification covered 13,599 packaged hashes, 14,307 mode entries and 2,445 detached checksums. The missing early GD5 executable remains unavailable.

## Outcomes

[Scope](../../GD11_RUNTIME.md) · [Formal and production boundaries](correspondence.md) · [Measured performance](performance.md) · [Seven packages](packages.tsv) · [Local gates](gates.json)

| Measure | GD10 | GD11 |
|---|---|---|
|Original requirements completely discharged|0|0|
|General safety argument|Claim guards and limited failure prefixes|Also a checked failure frame, ordered head transition and conditional arbitrary suffix induction|
|Lowered release|Restricted native arena proof|Additional header, generation, guard and live address comparisons|
|New bounded evidence|Initial and growth failures|Three drain positions, both exit paths, nested renewal, descriptor and file-size exhaustion|
|Unrestricted assumptions removed|0|0|
|Universal primitive families|0|0|
|Declared dependency closure|546|655 core and 734 with supplemental evidence|
|Production census|1331 / 79 conditional / 95 transfer|unchanged|

The production change is confined to loan-state publication. Runtime release order already matched the restricted contract on the tested paths. The evidence does not justify changing the runtime ABI or trap behavior. All 28 permanent invariants remain, with the same ten partial classifications. General host-call failure states, physical alias membership, caller discharge and external assessment remain open.

The source archive contains the automatic GD11 checks. Supplemental programs under build/final in the review archive are independently run validation tools. They include the PE adapter, LIR execution, region invalidation, resource limits, endpoint comparison, timing and AST reachability checks. They are outside the production census. The instrumentation and independent mathematical interpreters are C23 compiled by the project Fil-C driver.

## Validation

The exact implementation passed verify-proofs, safety-validation and prepare-hardware-probes. VERIFY_CROSS=1 with taskset CPUs 0–3 and make -j6 release-validation produced clean_commit, stable_inputs and local_gates_passed true. The [nine gate timings](gates.json) are in seconds. Zero cases were marked omitted. No unexpected resource-limited qualification result was observed. The reporter returned 1 and Make 2 because same-source physical evidence remains missing. Two production translation cases and one register allocation case remain unsupported. In each of the three sealed replays 24 cases returned zero and four returned the expected status 2.

Only /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb was used for C implementation builds. The policy checked 180 dry-run commands, ten rejected overrides, two rejected implicit-rule attempts, zero observed unintended compiler invocations and 17 installed hashes. The release and debug options and native backend remain intact. Sixteen forced relinks completed with 660 concurrent launches. The 183 units × 16 configurations matched the GD10 parent byte for byte. All 269 borrowing decisions matched, 136 accepted and 133 rejected. All [321 saved decisions](saved321.tsv) matched. The 576 alias decisions retained 240 conflicts, 222 acceptances and 114 conservative rejections with zero missed conflicts.

GD10 masks 3 and 12, sibling masks 2 and 8, output 35753537, loop output 337 and SC0401 controls are retained. The 4096 predecessor graphs check 131072 endpoint holder facts against independent reverse reachability. GD8 conflict folds and dense historical solver comparisons remain. In a separate comparison, observers linked the two solver bodies against the same remaining compiler objects. Their 17,526,195-byte state records and diagnostics matched for 918 inputs. There were 419 checked outcomes, 495 stopping at the analyzed stage and four at the parsed stage. Only reached functions contribute to the 2218 function observations, 6723 loans, 3775 blocks and 76853 statement boundaries. Replay includes the invalidation flags, live failure metadata, origin sets, direct parents and ancestors. The observers share transfer code. Their agreement tests the exchange implementation, independently of the reverse-reachability check.

GD8, GD9 and GD10 retained 6826, 1324 and 661 refusals. The 207-line GD11 checker accepted 707 bytes and refused 707 bit flips, 707 truncations and one extra-byte input. Rejection timing covers byte comparisons following the common derivation. In-memory timing reconstructs the closed subject 10000 times, excluding setup and the induction pass. Single-process measurements have millisecond resolution.

|CPU|C / native generation wall ms|Standalone wall ms|Replay peak KiB|In-memory µs|Refusal CPU ms|
|---|---|---|---|---|---|
|3|4 / 56|4|30820|12.960|0.079|
|7|7 / 73|7|30788|19.945|0.104|

## Reproduction

The two source packages match at 3,119,915 bytes and SHA-256 e1b1fa4c30bf8e64044e3cb8c1a2ec4dae0a44b19f961df98ac54fd031c3a0b7. The permission-preserving B and C extractions built independently. The [overlapping inventories](reproduction.tsv) report total paths, AB, BC, CA and all-three matches. All 224 historical preprocessed results, 190 expanded inputs, 44 cross-target programs, nine arena LIR snapshots and two native lifecycle images matched. The fixed-input lifecycle campaign matched 100 objects and 100 executables. This does not establish generally deterministic Fil-C output.

Of the original 522 paths, 362 matched all three builds, compared with 365 in GD10's own run. The extension includes ten more inputs, seven tools and four artifacts. Of 543 paths, 379 matched and 164 differed. Host objects matched on 50 of 113 paths. The differing paths include host tools and Fil-C-generated executables, including statement-effects-c, joint-clean-c, gd2-run, gd6-fil and gd8-fil. Execution checks passed. No cause is attributed to debug metadata or a particular internal compiler pass without evidence. No binaries were normalized. All 492 differing instances remain in the snapshots. No known GD11 comparison instance was lost. The 2508 detached hashes cover three sets of 543 files plus a snapshot index each, 224 preprocessed files and 68 image files per build. The increase of 63 is precisely three sets of 21 additions.

The hardware supplement is build/hardware-ba651d1.tar.gz with SHA-256 49b93de9540436bd6f0ac41c62d9493c70a4567510fb1d040b6d4a113ae46a54. The two manifest pairs matched all 80 hashes. The kit has 183 payload checksums. Follow build/final/probes/README.md. Linux x86-64 ran physically, Linux AArch64 through QEMU, Windows x86-64 through Wine, both macOS targets by cross-build only. Four physical platforms and independent external review are still required.

## Critical path

GD12 should connect the represented pending uses at reset and release to emitted service arguments, then close the remaining service-specific error returns and partial effects. GD13 should complete the local per-runtime campaign, dependency audit and replay on the resulting frozen implementation. Two local stages are a planning lower bound, contingent on the missing correspondence. Physical execution and external assessment are two further stages. No estimates assume that testing alone closes the contracts. The seven packages have not been split.

## Additional checks

Three [fixed-object links](link.sha256) matched the original candidate compiler exactly. The independently compiled B and C compilers each had different bytes and their release borrowck objects also differed. General host nondeterminism remains unresolved. The compiler policy covers repository targets. Supplemental commands use the same driver and flags via the review makefiles. Attempts are retained, including the uppercase PE import, standalone tree without declarations, narrow EXTEND, redundant preprocessing flags on an already preprocessed AST input, and the first snapshot move whose glob included a log. The final snapshots and comparison logs were verified separately.

[Negative checker tests](checker-outcomes.txt) rejected an early header free, retention of the retired head and advancement before releasing the header. Unsupported option, resource bound and missing source returned 2, 3 and 4 respectively. These do not contribute to the successful replay count.

For generated C the descriptor campaign separately reached the 32-slot table limit and the host process descriptor limit. The latter produced EMFILE while preserving another stream, left the random buffer unchanged and selected the documented implementation fallback for the process ID. With the limit restored the next random read obtained three bytes. With a zero child file-size limit the C header returned failure and cleared the slot on close. The native Linux and QEMU tests also preserved the input and left a zero-length file. The QEMU missing file case returned errno 2 and the rejected read and close returned errno 9. These are local service observations with isolated inputs. No system-wide resource pressure was applied.

## Where to replay

The root of the review extraction contains the exact implementation. Read REPLAY.md before running anything. Its analysis directory contains the review-time documentation. The final archive identity, resulting storage counts and post-extraction checks are recorded separately in the documentation child to avoid a self-referential archive hash. The working directory build/final contains status, proofs.log, focused.log, policy.log, safety.log, release.log, pretag.log, test.log, fuzz.stdout, fuzz.stderr, identity.log, comparison.log, the three detached trees and their manifests. The principal gate report is build/verification.RxObbg/report.json. The certificate and checker are build/tests/gd11.cert and build/tests/gd11_check.

## Legacy compatibility

An independent source extraction ran test and pre-tag with zero failures and four and three unsupported groups respectively. Both returned Make status 2. Fuzz replay also returned 2 with 261 encoded subjects and 60 unencoded. The sorted unencoded identities matched the saved set exactly, including 33 SC0024 and 24 SC0226 frontend rejections and three SC0806 encoding exclusions. The 294 compression parity rows agreed and all 60 supplemental QEMU comparisons passed.

## Review archive inventory

The review includes the implementation tree, a separate analysis snapshot and the build evidence. The table compares top-level paths in the GD10 and GD11 SHA256SUMS and MODES files. The latter includes directories and the checksum list itself.

| Path | GD10 hashes | GD11 hashes | GD10 modes | GD11 modes |
|---|---:|---:|---:|---:|
| build | 12189 | 12272 | 12803 | 12950 |
| docs | 557 | 617 | 578 | 641 |
| verification | 257 | 267 | 258 | 268 |
| analysis | 185 | 58 | 194 | 61 |
| attempts | 11 | 0 | 12 | 0 |
| All other paths | 400 | 400 | 462 | 462 |
| Total | 13599 | 13614 | 14307 | 14382 |

GD10 documentation now appears in the source tree. The separate analysis directory contains the GD11 review material. Candidate attempts reside with the build evidence. Historical GD10 attempts remain in the verified parent archive. The detached checksum count rose from 2,445 to 2,508 across the three snapshots. Deduplication preserves separate manifest paths.

Excluding the checksum list itself, the manifest covers 6,438,094,992 logical bytes across 4,674 distinct digests. Unique content accounts for 3,065,971,827 bytes and repeated content for 3,372,123,165 bytes. Distinct files can retain equal content with different metadata. The hard-linked staging tree used 4,993 payload inodes.

The file build/final/msc024-review-ba651d1.tar.gz is 1,018,999,004 bytes. Its SHA-256 is `fbdbad9121779f4539b29b49f8995a32a625745df3b94a1a9e204119267d46fb`. A fresh permission-preserving extraction occupied 3,192,913,920 allocated bytes including directories and manifests. Every listed checksum and permission entry matched before replay.

Reconstruction from that extraction produced byte-identical build/final/reconstructed11.tar.gz. The offline target passed with 72 successful sealed outcomes and 12 expected unsupported outcomes across three trees. All 13,614 packaged checksums and 2,508 detached checksums passed again after replay. See build/final/extracted-replay.log and [the packaging log](pack.log). These are local results. External assessment remains pending.
