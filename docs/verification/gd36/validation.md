# MSC-024 GD36 · Qualification evidence

The executable candidate for every new result is a51c8e407a14f3d3b000a9a6ca01dc39bcf23b2f. [Implementation identities](implementation.sha256) and [ancestry](ancestry.txt) are independent of the later documentation change. All commands used local files. The original [GD35 qualification](../gd35/validation.md) and [corrective qualification](../gd35/replay-validation.md) retain their own revisions, archives, failures, retries and outcomes. In particular the corrective 27/27 and separate 7/7 belong to that earlier record.

## Historical evidence retained

| Scope | Retained evidence |
|---|---|
| Named processing | 101 call occurrences, 76 pairs, 22 bodies and 199,680 processing cells. The separate restricted write projection spans 55 units and 6,723 rows |
| Scanner width | Token length 4,294,967,296 and offset 4,294,967,297. The full preprocessing width does not change diagnostic span representation |
| Deep declaration | 500,000 stars and 24,000,259 expected output bytes |
| Byte loop | All 256 octets with the original source and destination assumptions |
| Push | 44 complete and 44 partial traces, two allocation refusals, 129 self-appends and 26 rejected cases |
| Output | Four exact drafts, four returning stream errors and three empty failures. The earlier 3/3/3 text is preserved as superseded history |
| GD30 | 320 scanner transitions, 1,024 compactions, 64 guards, 24 temporary scans, 76 nested returns comprising 70 subsequent pops and six exits, 120 operand evaluation permutations |
| GD32 | Eleven abstract entries, 127 certified control facts, six marked failures and five conditional child classes |
| GD33 | 126 ordered events, six frames, 42 occurrences, eleven allocated backings with ten retired and one transferred |
| Separate variadic observations | 5,306 records, 252 snapshots, 21 folds, 35 pastes, 28 temporary scans and 14 resumed pops |
| Original GD35 | Eight active-input observations on success and seven on failure. The corrected descriptor, spelling and lifecycle results have [their own scope](review.md) |
| Prior archive replay | Per GD32 review, 432 accepted and 72 expected unsupported. Per incremental GD33 review, 72 accepted and 12 expected unsupported. GD17 review archives and the early GD5 executable remain unavailable |

For the original proof identities and denominators consult the [historical ledger](../gd35/ledger.tsv), [frontier](../gd35/report.md), [corrective evidence](../gd35/replay-review.md) and [GD36 changes](subdivisions.tsv). These historical totals are not sums over the three GD36 builds.

## Table N · Exact commands and outcomes

The release and safety plans are separate. The extraction plans run the gates directly because the distribution has no Git checkout. Each has a private Wine prefix and its own build directory. Use the full revision shown above for REV. [Recorded commands](workflows.tsv) retain Make arguments and process exits. [Logs](logs.sha256) and [reporter transcripts](reporter.sha256) carry relative identities. Files in the private evidence directory remain local.

~~~sh
make -j6 verify-gd35
make -j6 verify-gd36
make -j6 verify-proofs
make verify-filc-policy
make -j6 verify-universal-scope-entry
make verify-interner-invariant
make verify-interner-history
make -j6 prepare-hardware-probes
make safety-validation
VERIFY_CROSS=1 make -j6 release-validation
make -j6 verify-gd35-replay
~~~

Each extracted root ran this sequence. Proof derivation, byte comparison, conditional, instance, production demand and regression commands follow the [standalone instructions](replay.md) with independent output paths.

~~~sh
REV=a51c8e407a14f3d3b000a9a6ca01dc39bcf23b2f
make prepare-legacy-wine
make -j2 TRANSLATION_REV=$REV verify-proofs
make -j2 verify-invariants
make -j2 verify-semantics
make -j2 verify-backends
make -j2 verify-optimizations
make -j2 verify-coverage
make -j2 safety-test
make -j2 verify-vector-targets
timeout 300 make -j3 TRANSLATION_REV=$REV verify-cross-targets
make -j2 TRANSLATION_REV=$REV prepare-hardware-probes
build/tests/gd35_replay build/gd35/fold.cert
build/tests/gd34_replay build/gd35/word.cert
build/tests/gd35_replay --live pair build/gd35/pair.live
build/tests/gd35_replay --live min build/gd35/min.live
make verify-filc-policy
~~~

The [separate safety plan](safety.json) passed 7/7. Its reporter identifies a clean, stable candidate with input manifest 81ba98693f9d7658cc98a63c441419397dcb912e6cc4cca5e9ffb3db1e7c8a76. The pinned policy now covers 308 dry-run commands, the previous 304 plus derive, check, regress and dependencies for GD36. All ten override and two implicit-rule rejection controls remain. The [17 installed identities](../gd35/runtime.sha256) and [eight historical ABI rejection inputs](../../../verification/gd5_rejection.sha256) matched. The ABI objects were used only as rejection data.

The separate Make regression on a detached copy of this commit exited 0. The [28 GD35 and GD36 decision hashes](incremental.sha256) agreed on a clean build, after timestamp-only changes to both triggering files and after moving the generated live directory aside. All three runs passed both layers of controls. Observe relinked three times and descriptors twice, as expected for the removed generated inputs. [Dependency coverage](dependencies.txt) records the actual translation units, input checks and linked object chains.

### Interpretation of the historical workflows

The separate make test run returned Make 2 with zero failures and four unsupported groups. It adds foreign record dumps for four targets to the three Mach-O groups. Its [294 compression rows](../gd35/compression.tsv) matched byte for byte, including stdout identities.

Pre-tag returned Make 2 with zero failures. Its three unsupported groups remain Mach-O runtime, argument vector and owned arrays. Fuzz replay returned Make 2 and the separate runner returned 1. For each of the three targets 87 of 107 cases resolved. The independently checked [261 resolutions and 60 exact exclusions](fuzz.tsv) preserve the 33, 24 and 3 exclusions at stages 0, 1 and 2. Separate streams prevent interleaved diagnostics from changing case attribution. Saved decisions returned 0, with 321 rows, 57 diagnostics, three unsupported and zero mismatches. These denominators are separate from the mandatory gates.

### Gate decisions and reporter

The [complete gate matrix](gates.tsv) records **9/9 A, 9/9 B, 9/9 C**, or **27/27**, with zero omissions and zero unexpected resource-limited outcomes. There was no mandatory gate retry. The additional safety plan is counted only once, separately. The release reporter ran every gate with its existing 300-second bound. Cross-target execution in A took 144.380 seconds. The B and C commands also kept the 300-second limit and exited 0. Both extracted transcripts passed the same omission and proof-summary predicates applied offline by the pinned Fil-C inspector ([B](B.omissions), [C](C.omissions)). Native SSE2 and QEMU AVX2 and NEON each retained the expected vector execution. The two unsupported production translations and one unsupported register allocation match the historical report. There are 28 documented invariants, 28 regression links, ten marked partial and zero full invariant proofs.

All listed focused commands in A exited 0 except release-validation. The [release record](validation.json) shows stable_inputs, clean_commit and local_gates_passed true with the same candidate and manifest as safety. fully_validated is false and full_target_evidence is missing. The [reporter](../../../verification/report.c#L945) emitted only the same-source physical qualification notice at its final decision, exited 1 and Make returned 2. No unstable candidate or failed local gate was reported. No release is justified. The 120 top-level fields of the report retain the prior inventory and classifications with the candidate, manifest and timings updated.

Both extractions regenerated the proof independently, matched the produced bytes and status, accepted conditional and instance modes and rejected the original claim with the expected 86. The regression command exited 0 on each. Its explicit check of the earlier 75 and the production refusal prevents an aggregate pass from hiding an unsupported promotion.

### Inventory and historical decisions

* Historical GD2 through GD35 targets, GD36, the related aliases and the wide test exited 0. The 269 comparisons with the retained GD34 executable preserve 136 accepts and 133 rejects. Code-generation identity passed all 183 units by 16 configurations, or 2,928 comparisons.
* The local concurrent replacement check recorded 2,472 successful launches across 32 forced relinks. Three separate fixed-object relinks each yielded 1ee62aac7aeb0361da6554a629163d8c3f5e7637b9b4d40b173e0fb01d751eec. This compares a single set of objects. Independent builds can still differ.
* All 1,433 existing solver subject hashes and the [four exports and diagnostics](../gd35/solver.sha256) matched. These are the existing internal checks. No external solver ran.
* The restricted GD30 comparisons exited 0 on two independent roots and 1 on each missing or altered control. Across A, B, C and the corrective root the private 6,723 records were byte-identical. The 55 units preserve 27 conditional, 129 unresolved and 6,567 unclassified rows, with no additions, removals or remappings.

## Table O · Reproducibility and raw comparison

| Current artifact | SHA-256 | Independent check |
|---|---|---|
| Source A, T, L | 61994419b630bcaa167c5c6dc87621aee551f8640b39de892015a452e0b37455 | All three byte-identical. B and C separately extracted and verified |
| Primary review | 21f696d92afa63214b883e2ef4a13446af4757d9ce85009500450b5ed5b37fab | Repacked exactly, three replays and final integrity pass |
| Compact review | 5272a3b551bef2506ddcb72d695e51d937eeb47a0fc2d598667668c5dc492a1e | Repacked exactly, separate writable replay copies and final integrity pass |
| Hardware | 0df6f80bbcb75e659cbb0272bd6a7903bc25d361f2da8e6a73c1955bddb640d0 | Repacked exactly, 21 local comparisons |

See the [package manifest](packages.sha256), [source replicas](sources.sha256), [reconstruction record](archives.md), [local inventory identities](inventory.sha256) and [helper identities](helpers.sha256). Both reviews checked 8,996 hashes and 9,440 mode entries before and after replay. Each included all 18 forced-order invocations across the three roots and all three GD36 proof and regression replays. All 145 selected paths per root matched both of that root's archived copies. B and C matched all 2,765 source hashes and 2,887 modes after qualification, with no shared regular files.

All rows below compare the **new** A, B and C. Scope names identify lists of paths. In each result, mask bits 1, 2 and 4 denote AB, BC and CA byte equality.

| Path scope | Total | AB | BC | CA | All |
|---|---:|---:|---:|---:|---:|
| [Original review](old-review.tsv) | 103 | 85 | 86 | 85 | 85 |
| [Corrective review](corrective-review.tsv) | 125 | 107 | 108 | 107 | 107 |
| [GD36 review](review.tsv) | 145 | 124 | 125 | 124 | 124 |
| [Original extended](reference.tsv) | 1,263 | 1,046 | 1,051 | 1,052 | 1,035 |
| [Corrective extended](corrective-extended.tsv) | 1,286 | 1,069 | 1,074 | 1,075 | 1,058 |
| [GD36 extended](extended.tsv) | 1,309 | 1,089 | 1,094 | 1,095 | 1,078 |
| [Syntax](ast.tsv) | 55 | 0 | 0 | 0 | 0 |

The 231 differing extended paths give [693 differing ELF instances](raw.sha256), 147 object files and 546 executables. Among GD36 tools derive matched, while check, dependencies and regress differed. All four preprocessed units, the proof and status matched. The overlapping [review subset](review-raw.sha256) includes 60 executable instances and three pp dumps. [All 165 raw syntax dumps](ast.sha256) are preserved. This time the initial pp labels in A begin with 0x55 and those in B and C with 0x56. Against the [GD33 reference](dump.sha256) the [two-way check](labels.tsv) gave 11,516 lines, 14,156 occurrences and 11,221 distinct labels in each. No broader semantic equivalence follows from these counts. The differences remain evidence of host variation. There is no determinism improvement claim.

### Provenance of the records

The recorded workflow list preserves the actual exit for each command. For the two private historical comparisons the roots and payloads are restricted. Only their dispositions and hash identities are carried here. The source, primary, compact and hardware archives are outside Git. The proof and status recorded here are copies of the exact candidate outputs. A documentation-only descendant has a new Git identity and is outside the measured executable candidate.
