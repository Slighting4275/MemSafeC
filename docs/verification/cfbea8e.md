# MSC-024 GD7 local validation

[Semantics](../LOAN_MULTIPLICITY.md) · [Reporter](cfbea8e.json) · [Measurements](gd7-results.json) · [Historical assumptions](gd7/premises.tsv) · [Kernel contracts](gd7/kernel.tsv) · [Primitive routes](gd7/routes.tsv)

## Candidate

The published 00a53ae ancestor is reachable through GD5. The GD5 documentation merge a8b275b has parents a417dff and f09e01b. Its child 30021c9 is the GD6 implementation. The clean GD6 checkout was at its documentation child 5180fe8c2f477f4726bad91fd882fa33c9aa09c7. Its production sources, verification subjects, headers, standard library and Makefile match 30021c9. The new branch verification/msc024-loan-multiplicity in ~/src/memsafec-msc024-loan-multiplicity descends through 03b6739 and 7c97983 to cfbea8ee7da90905a6422f06f4e375faf2f061c1. No external publication was performed.

The [first candidate](7c97983.json) used the original read order. It also corrected a stale total in the inventory generator that still expected 71 conditional refinements. Its build directory stays with the branch checkout. To preserve every comparison subject, final validation used the clean detached worktree ~/src/memsafec-msc024-gd7-validation at the implementation commit. All build paths below refer to this second worktree unless stated otherwise. Documentation changes came later.

| Result | GD6 | GD7 |
|---|---|---|
| Mathematical domain | Single carried child and scoped descendant | Distinct shared occurrences at one repeated site. Conditional substitution with two heap tokens and one fresh scratch generation |
| Demand | Assumed completeness of decoded uses in carry | Independent use-before-replacement search and least solution for collect, plus explicit administrative mapping |
| Solver correspondence | Selected carry rows | Independent forward reconstruction at 116 cuts and ten checked aggregate ranges |
| Production proof | 75 conditional functions | 76 including the two-pass caller update |
| Finite execution evidence | Separate 288 heap observations | 2,592 generated-C executions plus 896 interpreted native paths |
| All production routes of a primitive | 0 | 0 |

These changes leave the GD6 theorem intact. The new closed subject independently derives last uses under GD7-02 and checks the range and administrative premises GD7-09 and GD7-10. The site abstraction combines arbitrary finite sets by existential union. The general shift equation has a mathematical prefix argument. Its production instances are sampled. No unrestricted GD6 assumption is retired.

## Production review

The [inventory](gd7/functions.tsv) and [reference graph](gd7/graph.tsv) cover 55 preprocessed production units. Counts before and after are 1,324 definitions, 232 explicit body patterns, 107 structural matches, 92 restricted transfers, 75 to 76 conditional whole-source refinements, 99 bounded executions, zero executable proofs and 4,956 reference relationships. Categories overlap. Regeneration left the reference set identical. The new [caller contract](../LOAN_MULTIPLICITY.md#conditional-whole-source-refinement) checks 128 coordinate valuations and three semantic mutations in each of release and debug. The earlier join, address traversal and partial-move rules still run.

The closed rules cover the particular q, d, r, m, w, u and b events described in the [route matrix](gd7/routes.tsv). Zero additional families have every route independently derived, even within a general restricted grammar. The five loan records and the 38 holder columns are extracted observations. The independent checker uses 313 lines of C plus the 65-line generated-fragment interpreter and a 15-line wire header by wc -l. The extractor has 74 lines and the typed range observer 71. The separate LIR interpreter has 126 lines. The 16,296-byte certificate shares an ABI with the extractor. Replay rejects 830 changes and exercises rejection, unsupported version, capacity and missing input separately from success. Its capacity probe tests representational exhaustion. It does not emulate arbitrary system failures.

The archive's many7 compares exact site and parent sets at widths 2 through 128 by powers of two. The 128-field instance took 130,978.934 ms process CPU in a single loaded run. The whole sweep peaked at 61,860 KiB. The nested cut tests exercised 19,800 comparisons at widths 1 through 8 and nesting depths 0 through 4. All 40 post-use writes were accepted and all 180 conflicting writes produced SC0401. There were zero conservative rejections or unexplained decisions in this family. Two additional negative array and returned-child cases produced SC0401. Neither relay nor array evidence proves completeness of hidden uses. The release and debug compilers do not collect verification traces.

## Qualification

All seven safety gates passed, followed by all nine gates in the clean cross-enabled run with the 300-second timeout and isolated Wine workers. The [report](cfbea8e.json) records stable inputs, zero omitted gates or cases, and no unexpected resource-limited results. The reporter returned 1 and Make returned 2 because same-source target qualification is pending. Linux x86-64 ran physically. Linux AArch64 ran under QEMU, Windows x86-64 under Wine and macOS Intel and Apple Silicon were cross-built. The latter four still require physical executions of the same revision for platform, packed-layout, native alignment and ABI probes with inputs, hashes, provenance and output. Independent reviewers still need to audit the kernel, assumptions and correspondence and reproduce the evidence.

The [original acceptance criteria](e804788.md#original-invariants) require valid allocation, initialization, invalidation, trap and host-service behavior, including service failure. Earlier work supplied local arena, fault, drop and linked guard results. GD7 adds conditional holder invalidation, demand and successful cleanup evidence. Invalid-storage exclusion across all failures, hidden destructor and call effects, physical representation, general lowering, optimization and linked execution remain open. All 28 identifiers remain. MSC-015, 017, 019, 020, 021, 023, 024, 025, 026 and 027 remain partial. The next dependency is deriving the read and replacement relation for weak projected updates and calls directly from typed paths, including hidden cleanup reads, then proving inclusion in the actual range builder.

The Fil-C driver was 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb. The policy check inspected 155 commands and rejected ten overrides and two implicit probes. No unintended compiler invocation was observed. All 17 installation hashes passed. Four forced concurrent relinks allowed 143 successful compiler launches. The launch count depends on scheduling. The snapshot test retained the original image across 32 replacements and 128 rereads.

## Performance

Each paired comparison uses a warm-up followed by nine alternating pairs on the indicated CPU. Values below are process CPU medians in ms. [Primary samples](gd7/timing/long3.tsv) and [confirmation](gd7/timing/confirmation/long3.tsv) have companion tables for each workload, including extrema and interquartile ranges. The archive holds individual logs, commands, build inputs and executable hashes. Other validation was active on this host. These results are machine-specific.

| Workload | CPU 3 GD6 | CPU 3 GD7 | CPU 7 GD6 | CPU 7 GD7 |
|---|---:|---:|---:|---:|
| 10,000 C emissions A | 251.313 | 251.695 | 438.858 | 421.589 |
| 10,000 C emissions B | 256.463 | 257.065 | 419.795 | 438.580 |
| 50 owned-loop builds | 139.187 | 138.911 | 232.083 | 233.148 |
| 50 projected builds | 144.008 | 144.206 | 242.793 | 242.167 |
| 50 collect builds | 84.571 | 81.482 | 142.478 | 140.100 |
| 32 holders | 560.297 | 365.325 | 690.447 | 494.658 |
| Recursive ring | 4.495 | 4.572 | 6.910 | 6.959 |
| Aggregate construction | 5.794 | 5.797 | 6.660 | 6.577 |
| Aggregate destruction | 1.533 | 1.558 | 1.506 | 1.550 |
| Conditional cleanup | 6.580 | 6.580 | 7.882 | 7.882 |

The last three workloads each run 1,048,576 operations. CPU 7 emission changes reversed direction between builds and again on confirmation. A first CPU 3 indexed move increase of 11.59% fell to 1.62% on repetition. Direct borrow processing including regions improved about 9% in both confirmation runs. These stages overlap. Region repetition cannot be subtracted to recover pure holder cost. The recursive comparison retains 147,456 rows, 1,769,472 relationships and 1,443 bit positions. The 102.646 ms historical comparison divided by 4.572 gives about 22.5 times. Candidate scaling peaks were 46,120 and 46,052 KiB.

The extra [shape experiment](gd7/timing/shape3.tsv) takes ten checked compilations per sample. At depth 16 the candidate took 16.900 and 26.803 ms for nested fields, 112.787 and 167.046 ms for 16 nested loops with 49 blocks, and 19.637 and 33.695 ms for a chain of 16 reference-returning calls. These are static build measurements. A separate circular model uses linear memory and constant work per update with 16 cycles. At 1,048,576 slots its second replicate took 357.363 and 499.797 ms, with sweep peaks 74,724 and 72,364 KiB. Both replicates run the same model. This model does not measure production runtime tracking. The Boolean site fold is linear in leaves per coordinate. The fixed-point checks terminate by finite bit growth. The independent path search costs at most one graph walk per cut and coordinate.

| Verification task | CPU 3 median / peak KiB | CPU 7 median / peak KiB |
|---|---:|---:|
| Extract | 7.004 / 43,516 | 11.432 / 43,540 |
| Successful replay | 3.833 / 30,600 | 6.211 / 30,588 |
| Replay including mutations | 32.472 / 44,420 | 42.452 / 39,044 |
| Snapshot certificate | 3.995 / 30,952 | 6.661 / 32,952 |
| Snapshot eleven runtime files | 11.592 / 33,008 | 18.146 / 33,020 |

Process start is included. Extraction and replay peak RSS come from separate measured calls. See build/final/quiet and build/final/confirmation for the raw results.

## Regression and replay

The focused runs included the historical decisions, saved subjects, certificates, frontend simulation and preservation, expression and statement semantics, summaries, surviving and destructor effects, interprocedural checks, roots, origins, alias correspondence, primitive refinement, general derivation and the proof suite. The 136 accepted and 133 rejected historical decisions agreed. All 183 units across 16 configurations matched the GD6 executable byte for byte. The [hash inventory](gd7/certificates.sha256) matched all ten historical entries and GD7 across all three builds. The closed examples still require precise diagnostics, strict unused-variable rejection, the previous assignment ordering and the same-box replacement result of 2.

* GD1 to GD4 retain their previous proofs and negative cases, including the 15 ownership disjunctions, 120 original and optimized decisions, 384 typed comparisons in both phases, 65,536 mixed byte inputs and 100 binary64 cases.
* GD5 supplemental replay checked 256 defined-use cases, 32 frames, eight callee instances, 14 frame mutations, 128 epoch paths, 14 arena mutations, 5,103 nested activations, 6,309 generation transitions and 22,477 emitted-C executions. The supplementary binary64 model retained 6,376 bit transitions, 29 final states and 372 exceptional refinements.
* GD6 retained its 112 transition cases, 44 rejections, eight guard checks with two mutations each, eight emitted-ownership rejections and 288 heap-member cases. The instrumented runs covered 43,560 activations, 74,778 allocations and as many resets. No adjacent numeric reuse was seen. GD7's 960 instances of address reuse in 896 interpreted LIR paths and 311,808 steps are modeled. They do not describe Fil-C allocator behavior.

## Reproduction

The preceding GD6 source archive matched 2,579,654 bytes and SHA-256 e6928a0652de387eb20293e463fb1e57795e342e31bf82bdd254a245049ba4e3. The preceding review matched 1,281,924,564 bytes and 3c8708c72aa32335badd49360064c151880f968df6f49ebfc920527e6447ccb7. All 8,376 checksums and 8,978 modes were checked.

The [three-tree matrix](gd7/reproduction.tsv) gives category, denominator, A=B, B=C, C=A and three-way equality after the TOTAL marker. A is the clean validation checkout. B and C are permission-preserving extractions built independently. The following counts report complete three-way byte matches.

| Inventory | Matching / total |
|---|---|
| Preprocessing, validator | 224/224, 16/16 |
| Borrowing, GD1 through GD7 inputs | 68/68, 74/74, 85/85, 96/96, 111/111, 120/120, 136/136, 150/150 |
| Host objects, historical tools, expanded tools | 52/113, 4/54, 4/57 |
| Additional GD2 through GD7 tools | 0/3, 1/5, 0/5, 0/3, 1/5, 0/6 |
| Supplemental fixed objects and executables | 100/100, 100/100 |
| Native lifecycle, cross-target images, arena LIR | 2/2, 44/44, 9/9 |
| Frontend and expression, statement, simulation, primitive | 27/27, 17/18, 14/15, 14/14 |
| GD1, GD2 certificate, GD3, GD4, GD5, GD6, GD7 artifacts | 8/8, 1/1, 5/5, 8/8, 5/6, 8/9, 5/5 |

The supplemental fixed-object test is separate from the host object matrix. The second GD2 subject is the generated runner. Five generated executables varied across builds. For gd2-run, gd5-fil, gd6-fil, statement-effects-c and joint-clean-c, statuses and both output streams agreed for each argument count from 0 through 31. In the isolated GD5 generated-C experiment, sixteen preprocessings were identical. Compiling a fixed preprocessing yielded five object variants and five corresponding binaries. All fixed-object relinks were identical and all 32 runs agreed. The cause is unresolved. No byte difference was normalized.

There are 2,256 detached comparison checksums. Before and after hashes matched. All 432 differing instances at 144 distinct paths survive in treeA through treeC. The earlier 7c97983 run is separate under build/final/first with 2,241 checksums and its own 417 instances at 139 differing paths. Zero current instances are known lost. The previously overwritten early GD5 executable remains unavailable. Failed setup logs include an unrecognized command in the initial policy probe, a stale inventory expectation, an early benchmark link before extraction C was built and a comparison attempted before the required snapshots existed. Corrected runs are recorded separately.

All 28 sealed outcomes matched in each tree, including four expected unsupported outcomes. All 80 hardware-manifest hashes matched. The review keeps the historical lifetime-proof-inputs directories and the B and C fixture sources. The prior GD5 and GD6 variant records remain under build/final/prior and build/final/gd6-history.

## Legacy results

See [all 321 decisions](gd7/saved.tsv) and the [compatibility matrix](gd7/legacy.tsv). Of 107 subjects across three targets, 264 source checks succeeded. Of those, 261 encoded and three have the SC0806 native exclusion. The remaining 57 were frontend rejections with 33 SC0024 and 24 SC0226 diagnostics. All 321 classifications matched. The original encoding requirement still fails for 60 input and target pairs. Fuzz replay returned Make 2. This group does not test execution.

The isolated legacy test and pre-tag checks returned Make 2 with zero failures and four and three unsupported groups respectively. The external layout comparison remains unsupported in test. Both suites lack three foreign Mach-O trampolines. Wine initialization needed no retry. The eight historical rejection fixtures came from the checked GD6 review extraction through declared staging and checksum prerequisites. The three benchmark targets retained the x86-64 Fil-C references and six supplemental AArch64 QEMU workload comparisons. All 294 compression parity records matched GD6. Make returned 2 for the external AArch64 plain C timing requirement. Neither the fixtures nor the emulated runs constitute a new external compiler comparison.

## Archive locations

The final worktree's build/final/source and build/final/repeat each hold safec23-cfbea8ee7da90905a6422f06f4e375faf2f061c1.tar.gz. The independently generated source distributions matched byte for byte at 2,689,256 bytes, SHA-256 88a506defaa412bf311b057f923238fd55840d965649e31ee404f3de75b51244.

The review includes both candidates' detached inputs. Hard-linking equal content of at least 65,536 bytes with matching modes in the staging tree saved 1,344,819,200 allocated bytes. All 11,327 pre-consolidation digests were checked afterward. After adding final legacy results and manifests, logical size counting each path was 7,862,101,716 bytes and disk allocation was 6,542,286,848 bytes. The review grows from GD6 because it preserves the first run and the final validation separately. Treat the extraction as immutable. Regenerate in a separate directory using REPLAY.md.

The archive build/final/msc024-review-cfbea8e.tar.gz is 1,945,116,714 bytes. Its SHA-256 is 13fdcca56f4b199cd1a6bd9f368788c9dc526303f51bb82e48620012a408d6ed. The permission-preserving extraction passed all 11,332 checksums and 12,057 permission entries. Reconstructing build/final/reproduced.tar.gz from the extraction produced byte-identical output. The offline run passed the simulation, primitive, GD1 through GD7 checks and all 28 sealed outcomes. For a fresh replay, verify the external digest, extract with tar -xzpf into an empty directory and follow REPLAY.md. The final local replay transcript is build/final/offline.log alongside the archive.
