# MSC-024 GD5 · Local verification

[State and proof rules](../DYNAMIC_OWNERSHIP.md) · [Reporter](a417dff.json) · [Measured summary](gd5-results.json) · [Route matrix](gd5/routes.tsv) · [Dependencies](gd5/premises.tsv) · [Trusted rules](gd5/kernel.tsv)

## Identification

The clean isolated worktree at ~/src/memsafec-msc024-dynamic-ownership uses verification/msc024-dynamic-ownership. The direct chain from 6ae392c through b89d749, adac849 and 092f13c was checked, including ancestry of 00a53ae. The previous worktree was clean at f09e01b, with only README and changelog changes relative to 092f13c. The requested start was 092f13cd8846a0c5bab77cf495ca18d752922ac8. Its child 1bd7de097bba38ee4d5afa1589554024db60d909 declared rejection data. The next commit **a417dff995bd0c6cd08ed196efbcae6edcc35cbd** is the clean implementation. Qualification predates the documentation follow-up.

|Evidence|Before|GD5|
|---|---|---|
|Conditional mathematical result|Scalar counting step and separate ownership joins|One symbolic ownership step through six condition origins, two native phases and the actual move and loan observations|
|Whole-function C subset|71 conditional|74 conditional including both enum joins and ordered call search|
|Bounded execution|GD4 scalar visits and GD3 conditional moves|Ten walk visits, five activations, two complete executions plus separate supplemental runs|
|Universal production families and executable proofs|0 and 0|0 and 0|

The [production inventory](gd5/functions.tsv) records 1,324 definitions in 55 units. [References](gd5/graph.tsv) remained byte-identical at 4,956. Explicit patterns went from 231 to 232, structural from 103 to 106, restricted transfers from 88 to 91, conditional whole-source from 71 to 74 and bounded executions stayed at 99. Columns overlap. The two joins already had explicit patterns. These are new evidence classifications under the GD5 restricted interpreters, separate from historical counts in the reporter. Only two function locations moved, both in borrowck.c. The verification-only observer adds no ordinary symbol. With line directives and blank lines ignored, the release preprocessing of that unit matched the parent. The byte comparison of unmodified input trees is reported separately.

Branch b, move m, installation w and destruction u have closed event rules on the walk quotient. Whole production correspondence remains conditional even there. In particular b requires provenance and header live-ins, m requires by-value and nullable origin fidelity, w requires layout and installation behavior and u requires guard and callee fidelity. There is no basis for raising any family to complete production qualification. The two join functions are total on their stated enum domain. The address search result concerns its specified child graph.

## Validation and regressions

Fil-C 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb was the sole compiler driver. The policy accepted 143 dry-run commands, rejected ten invalid overrides and two accidental implicit targets. Zero unintended invocations were observed. Four isolated forced relinks changed the inode on each trial with 35, 40, 30 and 42 successful launches. Atomic publication protects a single file. Separate build roots and pinned inputs protect a campaign against a different concurrent build. Shared mutable directories do not provide a transaction across arbitrary Make processes.

The focused checks, historical comparison, verify-proofs, safety-validation and prepare-hardware-probes succeeded. The release run used VERIFY_CROSS=1, CPUs 0–3, six jobs, isolated Wine workers and the 300-second timeout. The reporter saw clean stable inputs and all nine gates returned zero with zero omitted cases and zero unexpected resource outcomes. Reporter exit 1 and Make exit 2 record missing same-source physical target evidence. The 28 sealed outcomes in each of three trees were 24 accepts and four expected unsupported. These are separate from legacy statuses.

All 2,928 code-generation comparisons matched the retained GD4 executable, SHA-256 `0ce7db90079a6c009dd75e2199b6c0806394201144c9e864d64bb3da79cfb9c6`. All 269 prior source decisions matched (136 accept, 133 reject). Indexed closure retained 147,456 origin rows, 1,769,472 relations and 1,443 boundary positions. All eight historical rules and certificate hashes matched, including 18,094, 458,216 and 78,280 bytes for GD2 through GD4. The 44,272-byte GD5 certificate uses a standalone 385-line C checker and nine-line wire header. All 35 semantic mutations were rejected. Truncation, unknown version, excessive row count and missing input exercise four distinct non-success codes. Two mutated join units were also rejected. The checker uses C library operations and the independently pinned manifest. Its trusted boundary is in the [specification](../DYNAMIC_OWNERSHIP.md).

## Supplemental evidence in the review archive

The following checks live under build/final and are outside the nine automatic gates. The new helpers are Fil-C C23. Source fixtures are MemSafeC.

* helpers/dynamic.c compared the generated walk to an independent trace for 22,477 calls including values near UINT64_MAX, with 18,356 iterations. It observed 15,379 empty calls, 1,300 breaks, 2,600 early returns, 7,375 continues and 7,081 ordinary iterations.
* helpers/epochs.sc substitutes arena-backed outer and loop-local storage with a reset between two inner allocations. helpers/epochs.c and epoch-step.h reuse the GD5 source rule and monitor to check 64 symbolic valuations times two outcomes of the post-reset zero test against the live MIR. The exceptional arm checks cleanup on early return. Its inclusion is conservative. Region identity, inner expiration and outer survival are checked, assuming site meaning and the existing lifecycle contract. The graph observation covers this variant only. The seven observed conditions match the ordered source operands. Removing the region identity at any of 14 sites was rejected. The earlier attempt to include the checker with a renamed main failed strict compilation. The local supplemental copy adds an explicit return. The production checker is unchanged.
* Native and generated C of that variant agreed on the five calls. helpers/epoch-watch.c interposed on the C runtime allocation, release and print calls, retaining the actual allocator. It matched 5,103 activations with 6,309 nested resets and cleanup sequences. The monitor checks that the new allocation starts zeroed, the active outer slot stays distinct, and prints and release obey the expected order. This is bounded evidence about physical storage.
* helpers/fp.c propagates all four extensions of each reachable pair of magnitude prefixes through 11 exponent and 52 fraction bits. It checked 6,376 steps, 29 final summaries and 372 sign and exceptional refinements. An unconstrained fraction-nonzero mask overapproximates feasible refinements. For a real pair select its actual mask. Exponent order then fraction order gives finite magnitude order, reversed for negative operands, with both zeros equal, infinities ordered and NaNs unordered. Conditional on nontrapping IEEE flags and preserved subnormals, six comparison masks match the x86 UCOMISD and AArch64 FCMP condition sequences found in both native images. Presence of the windows cannot establish operand transport, scheduling or reachability. Signaling effects, exception modes, conversions, arithmetic and payload behavior remain open. The 100 actual GD4 binary64 pairs are a separate execution sample. The Linux x86 and QEMU AArch64 outputs matched.

## Performance

[Per-workload tables](gd5/timing) give milliseconds, median, extrema, interquartile spread and result digests. Raw measurements and binary identities are in build/final/quiet and bench.sha256. Each comparison uses warm-up and nine alternating measured pairs on the same CPU. The first series coincided with heavy validation and is retained in loaded. The primary repeat and independent compilation comparison follow. Other legacy runs were active, so system load and frequency remain confounders.

|Workload|CPU 3 GD4 → GD5|CPU 7 GD4 → GD5|
|---|---|---|
|10,000 emissions A, 2,230 bytes|258.385 → 259.552|417.297 → 424.667|
|10,000 emissions B|297.155 → 287.066|430.928 → 446.367|
|50 checked loop builds through optimization|146.640 → 146.237|232.177 → 235.487|
|Native lowering within those builds|13.240 → 12.480|22.961 → 23.291|
|Optimization within those builds|21.504 → 20.705|33.888 → 33.906|
|Recursive summary|4.730 → 4.604|7.062 → 6.902|
|Aggregate construction|5.789 → 5.761|7.062 → 7.141|
|Aggregate destruction|1.527 → 1.578|1.594 → 1.550|
|Conditional cleanup|7.077 → 7.081|7.929 → 7.940|

[Additional measurements](gd5/timing/confirmation) reversed the CPU 7 emission deltas to −1.59% and −2.00%. The second CPU 3 measurements were −1.39% and −2.92%. No stable production regression or optimization opportunity emerged. The CPU 3 summary median is about 22.3 times faster than historical 102.646 ms. Primary scaling RSS reached 47,780 KiB and 43,812 KiB respectively, with repeat peaks of 47,904 and 45,736. Construction and destruction each cover 1,048,576 generated objects and include no compiler analysis. The check and lower workloads include interacting field moves, initialization, loans and exits. They do not isolate each individual analysis. Verification-only extraction medians were 10.183 and 15.408 ms, peaks 49,328 and 49,292 KiB. Independent replay including mutations took 11.102 and 16.829 ms, peaks 33,272 and 33,276 KiB.

## Reproduction

The GD4 source archive matched 2,391,861 bytes and SHA-256 `39877874f1c09bcf0bdd73440b7fa5b1ade3b5edc4c8324c9910295e904c0cfb`. Its review archive matched 902,987,386 bytes and `d3682e559f57298397779f9bbd8de0200d8130aea1132661800177bfbd0737d1`, with 5,914 checksums and 6,267 permission entries.

Two independent GD5 source packages under build/final/source and build/final/repeat are identical at 2,479,834 bytes, SHA-256 `28313c264ff8462655e39915bf9b84bae74b11575dab054c0d38867b994a7986`. Both permission-preserving extractions rebuilt using Fil-C. All 80 hardware manifest and 17 tool and runtime hashes verified. The [three-tree comparison](gd5/reproduction.tsv) records category, denominator, A/B, B/C, C/A and three-way matching counts after the TOTAL label. The raw logs retain per-file mismatch masks.

Preprocessing matched 224/224. Validator and borrowing input sets matched all 16, 68, 74, 85, 96, 111 and 120 files. Host objects matched 50/113, historical tools 5/54 and expanded tools 5/57. Thus 115 of 170 host artifacts varied. Additional GD2 through GD5 tools matched 2/3, 0/5, 1/5 and 0/3 respectively. All 100 supplemental objects and 100 executables matched. Both lifecycle images, 44 cross-target programs, nine arena LIR snapshots, 27 frontend and expression artifacts, 14 primitive, eight GD1, one GD2 certificate, five GD3, eight GD4 and six final GD5 artifacts matched. Statement artifacts matched 17/18, simulation 14/15. The independent GD2 runner varied. The prior three varying runners agreed in all three builds on output and status at argument counts 0 through 31.

An earlier comparison during overlapping validation rounds found only 5/6 matching GD5 files. Later automatic checks rebuilt gd5-fil at the same path. Its early mismatch mask survives, but the original differing A bytes were not separately snapshotted. The final three binaries matched. The controlled follow-up kept every split artifact. Sixteen preprocessings were identical, sixteen compilations of one fixed preprocessed input produced five different objects, and sixteen relinks of one object matched. All 32 executions and 96 three-tree observations agreed. Host compilation can vary at this stage. Its internal cause remains unknown.

## Qualification decision

The original MSC-024 requirement covers runtime allocation, initialization, invalidation, traps and host calls, including failure behavior that cannot expose usable invalid storage. The preexisting differential and fault probes, 16 arena rules, linked arena checks (44 scenarios and 16,268 instruction steps) and optimizer correspondence remain evidence for specified paths. GD5 strengthens the caller side with checked initialization joins, live-bit handling and selected repeated cleanup. It does not complete any universal service contract. All 28 invariant identifiers and ten partial classifications remain unchanged.

The Linux x86-64 host ran directly. Linux AArch64 used QEMU. Windows x86-64 used Wine. Intel and Apple Silicon macOS were cross-built. The latter four require authentic same-source physical runs of the platform, packed-layout, native alignment and ABI probes with hashes, expected outputs and provenance. Independent reviewers still need to rebuild the pinned sources, audit the rule and observer boundaries and challenge the proof and execution assumptions. These local replays do not count as external review.

The next mathematical dependency is a substitution lemma extending the checked native frame to projected non-null member origins and surviving loan demand. It should relate a newly installed version to the exact production flag and storage generation through the next header. General call effects, opaque destructors, recursive borrowing, non-null partial aggregate movement, arena generation transport through calls, terminal prefixes and arbitrary backend and linked execution remain open.

## Further back-edge check

The supplemental header lemma in the review bundle checked 256 defined-use cases (64 valuations × two incoming values of n × two phases). In 32 returning-to-header cases it checked every retained definition after substitution. It rejected eight missing inputs and six inserted stale or corrupt operations. This checks the frame condition of the restricted symbolic interpreter. It shares that interpreter's representation assumptions. The check ran separately after the automatic qualification of a417dff.

A second review-only checker bound the original and optimized walk records to fresh production lowering and interpreted each possible callee input in that domain. The eight results confirmed the four call summaries in both phases, including by-value transfer and right-before-left destruction. The call-frame and host output contracts remain explicit. Replay instructions are in REPLAY.md in the bundle.

## Regression scope

The historical gates retained 4,096 lifetime graphs, 49,152 production boundaries and 196,608 backward coordinates. The previous assignment-order results are 123456, 123456789, 123 and 123 for the original, extended, bit-cast and compound-literal subjects. Same-box replacement yields 2, constant deferred binding 3, shadowing 34, nested cleanup 78645436, combined cleanup 27324855631 and terminal prefix 273248556 with status 37. The GD3 aggregate yields 81219438343921 with status 8. The GD5 executable pair yields 821998216582177217219821659721219 with status 4. The checks retain SC0401, SC0406, SC0221, SC0504 and strict unused-variable rejection.

The [321 saved decisions](gd5/saved.tsv) matched. The 107 sources on three targets produced 33 SC0024 and 24 SC0226 frontend rejections, leaving 264 frontend admissions. Three SC0806 native wide-integer exclusions leave 261 encodings. The corpus has no execution oracle. The all-encoded requirement of fuzz-replay still fails with Make status 2. These decisions have a separate denominator from the 269 borrowing comparisons.

The eight foreign object fixtures are negative data for SC0008. The test target now requires atomic staging from GD4_INPUTS and SHA-256 verification. This succeeded with the archived input on a fresh extraction. The first legacy run on 1bd7de0 had zero failures and five unsupported groups because it also lacked the nine M6c support objects. The clean a417dff run used the archived native-coverage inputs (native-inputs.sha256) for M6c and passed all three M6c target checks. The first pre-tag attempt encountered an unexpected first-use Wine setup diagnostic. The isolated retry using the initialized prefix had zero failures and three unsupported groups, Make 2. No tag was created.

All three benchmark targets retained independent x86-64 Fil-C comparisons. Each reported unsupported AArch64 plain C timing, Make 2. The six supplementary QEMU AArch64 outputs matched the references over ten runs. Median emulated milliseconds were 850.880 and 990.753 for WAV, 805.482 and 564.711 for images, 610.403 and 423.711 for compression and decompression. These are emulation measurements.

The [compatibility matrix](gd5/legacy.tsv) records the exact extracted test outcome of zero failures and four unsupported groups, Make 2. The foreign record layout dumps and three Linux Mach-O trampoline groups (runtime, argv and owned arrays) remain unavailable under the driver policy. Pre-tag shares the last three. The 294 M18a output rows and header matched byte for byte between the first and exact runs. All incomplete legacy outcomes are outside the nine local gates.

## Independent reconstruction

From the isolated implementation worktree the source files are build/final/source/safec23-a417dff995bd0c6cd08ed196efbcae6edcc35cbd.tar.gz and build/final/repeat/safec23-a417dff995bd0c6cd08ed196efbcae6edcc35cbd.tar.gz. The local review bundle build/final/msc024-review-a417dff.tar.gz is 722,254,564 bytes with SHA-256 `bf1a8b507101f8ccbe8c2501ec069f92467a091387d07b1035cf96ee3bbbcfee`. Its extraction under build/final/reproduced passed all 6,205 checksums and all 6,564 mode entries including the root and manifest. The reconstruction build/final/reproduced.tar.gz matched byte for byte. The extracted replay again gave 24 passes and four expected unsupported outcomes. Launch instructions are in REPLAY.md. The measurement summary and this final digest are outside the archive to avoid self-reference.

Compared with GD4 there are 291 more hashed files and 297 more permission entries. By root path, src adds 98, verification adds 200, the three borrowing input sets add 27 together, build decreases by two and docs by one. The earlier 29 gd4 files and two standalone GD4 metadata paths remain in the predecessor archive. The candidate retains the three historical lifetime-proof-inputs/build/tests paths and all historical comparison denominators. Exact duplicate large files share storage in staging, accounting for a smaller compressed archive despite the higher entry count. Content variants are separate. The early gd5-fil limitation described above applies.

To recreate the review package from its pristine extraction run the following there, before executing tools. Preserve modes with tar -xzpf. Compare the sorted mode inventory against build/final/modes in the local campaign and the reconstructed image against the recorded digest.

~~~text
sha256sum --quiet -c SHA256SUMS
find . -printf '%m %p\n' | LC_ALL=C sort >../replayed-modes
LC_ALL=C tar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --format=gnu -cf - . | gzip -n -1 >../replayed.tar.gz
sha256sum ../replayed.tar.gz
~~~

The documentation follow-up merges f09e01bc3697f848154b6323696eb2572d522e10 to preserve the GD4 README and changelog additions. Its first parent is the qualified local implementation candidate. No implementation changes are in that merge.
