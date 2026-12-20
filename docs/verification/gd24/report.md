# MSC-024 GD24 qualification report

1. **YES.** T2 remains Class 5. The original 143-byte witness, all 347 refusals, 18/18 obligations, 8/8 operation roots, 6/6 paths, 7/7 semantic observations and independent non-vacuity replayed. [C01–C30](criteria.tsv)
2. **NO.** The false edge from 78 establishes the contract for a represented owner and key. All reachable producers of that predecessor are still unproved.
3. **NO.** The normal rehash return at 80 establishes the contract under the same frame with a fresh bucket generation. Surviving input and old-storage borrows still require caller proofs.
4. **NO.** There are exactly two local entrances. All 132 named references in the 55 checked units were reconciled with direct calls. Indirect storage effects, aliases and repeated activation histories remain unresolved.
5. **NO.** T2 has zero fully qualified insertion-capable sites out of 40 projected. The residual caller mask is 7.
6. **NO.** There is an actual private-owner route and a checked consumer substitution on each edge. Class 7 requires complete applicability, including intervening writers and last uses.
7. **YES.** The entire [sc_pp_text component](text.tsv) earns Class 5 under its explicit memory and service contract. Its 21 expression nodes cover the generated, default, file and decimal results. Each single-node deletion is refused.
8. **NO.** T6 needs an induction that instantiates the origin and frame hypotheses on every actual recursive substitution, rescan, diagnostic observation and retirement.
9. **NO.** Original interner and h assumption removal is zero gross and net. Both incoming propositions have been reduced to specific producer and preservation contracts. These contracts remain visible.
10. **NO for each.** MERGE, PRIOR, NESTED, CONTROL and CONSUMER all retain the outstanding propositions below.
11. **NO.** Historical primitive h remains conditional. Only A, B, E and T are locally checked. [Original qualification matrix](primitive-h.tsv)

## From predecessor to consumer

The [mathematical specification](rules.md) gives the exact unchanged GD23 contract and the separate stronger induction domain for producers. [The original expression subject](../../../src/common/intern.c#L75) is identified by its full release preprocessing, function declaration, decoded syntax and control flow. Its SHA-256 is c8f97de9a03801ed91eb87945915d410f4cfb39d2a8648677c10ef0d36d5890c. The independently generated unit and the release object input compared equal. GD23 T2 retained SHA-256 f941c0b169615e70569a3d839737b1d54ea52935c9ccc3903e70984d9d40000d. The new checker imports its actual path results. Source identity alone would give no expression theorem.

The predecessor at 76 has to supply a readable input s of size_t length N, live owner I, initialized table relation, live strings, arena frame and the relevant noninterference facts. Its successful fold supplies digest h. Let b be bucket capacity, EC entry capacity and C the initialized positive count. The guard is evaluated after the unsigned fold. Each normal arm reaches the same mask, initial slot and probe loop at 83–92. The mismatch at 91 returns to the guard at 85 inside T2. No additional component entry was found.

| Historical edge | Producer and guard | Intervening writes and T2 facts | Replay domain and first gap |
|---|---|---|---|
| [78 → 83](keep.tsv) | sc_intern_n after hashing, 10(C+1) < 7b | No shared write. I, B, E, both epochs, C, capacities, query generation, length, hash and prefix persist. The inverse and strict count bound yield a vacancy. | 650 nonempty capacity pairs. The proof needs valid incoming storage and initialized key bytes at every activation. |
| [80 → 83](grow.tsv) | 10(C+1) ≥ 7b and successful sc_intern_rehash at 34–50 | Zero and migrate into B′, retire B and install B′ and 2b. The same E, entry epoch, C, arena, strings and key must survive. | 325 pairs including terminal cells. A capacity limit at 79 or null allocation at 36 aborts. The proof needs the old borrow frame and legal retirement, including survival of s. |

[Edge inventory](edges.tsv) · [All substitutions and first gaps](composition.tsv) · [Operations](operations.tsv) · [Proof results](join.tsv) · [Certificate identities](certificates.sha256)

| Producer result | Obligation supplied to the next operation | Outstanding production fact |
|---|---|---|
| Initial capacities 64 or 256, count zero, nonnull independent arrays | Empty inverse, initialized vacancy, aligned storage | Initial owner and all later updates on that same owner |
| N initialized bytes live for the fold | Representable cursor, digest and unchanged comparison key | Caller construction, byte identity and lifetime across writes |
| Load test and normal arm | Current generation, power-of-two b, count below EC, initialized prefix and vacancy | External preservation before the test and across retirement |
| Mask, slot and occupied probe | Both reads select B[x], the same positive K and the current E[K] | No internal residual inside T2 |
| Hash and length equality, then empty key or equal bytes | Return K with matching observations, no shared store | Consumer lifetime beyond the returned ID |
| First vacancy | Keep x in the current B, end old entry borrow, possibly rebind E | No external retained entry pointer used after replacement |
| Count increment, successful reservation and copy | Initialized N-byte prefix and terminator, full-length entry before publication | Arena chain, separated destination and surviving source |
| Publish C+1 into x | Extended inverse and consumer ID, or prior terminal failure without publication | All intervening next-call transitions must preserve the new representation |
| PP spelling and two initialized prefixes | Actual calls at pp.c 387–388 preserve the second key under a frame | Constructor/owner continuity throughout nested expansion |

The [private bindgen route](../../../src/tools/bindgen.c#L57) ties actual initialization to the three literal member initializers at pp.c 1180–1182. Six C evaluation orders instantiate the non-growing edge and the vacancy consumer with all three lengths distinct. This result needs a readable path, ordinary file services, successful allocation to reach the calls, and a representable line count. It cannot be propagated to all invocations of those source sites. The review-only [identifier](route.tsv) and [stringification](stable.tsv) supplements connect conditional source intervals and both initialized query buffers to the same production proof.

The [sc_pp_text](../../../src/front/pp.c#L289) result uses an explicit noninterference requirement on the output and a successful ordinary unsigned decimal formatting contract. A negative snprintf result would not supply the required key. The checker does not claim that every host or caller supplies this contract. Zero-length end formation, bounds for each actual read and selection of the current entry after a nested allocation are separate checks. The [production witnesses](witness.tsv) include relocation, decimal miss and rehash hit.

## Dependencies and accounting

| Measurement | GD23 | GD24 |
|---|---:|---:|
| Complete contract-relative components | 1 | 2 |
| Complete Class 6 / Class 7 | 0 / 0 | 0 / 0 |
| Historical T2 implementation obligations closed | 18/18 | 18/18 |
| Independently replayed conditional incoming arms | 0 | 2 |
| Universally proved incoming arms / new local entries | 0/2 / 0 | 0/2 / 0 |
| Open external edge contracts | 2 | 2 |
| Fully established insertion sites / writer candidates | 0/40 / 0/52 | 0/40 / 0/52 |
| Interner parent / open components | 1 / 3 | 1 / 3 |
| Historical assumption removal gross / net | 0 / 0 | 0 / 0 |
| Universal historical primitives / complete executable correspondences | 0 / 0 | 0 / 0 |

The current [function inventory](functions.tsv) and [call graph](graph.tsv) retain 55 units, 1,338 definitions and 5,018 call rows. The projection comprises 3 initializations, 40 insertion-capable calls, 86 observations and 3 retirements in 68 file-and-caller pairs. Sixteen literal sites have direct key facts. The remaining 24 need additional argument proofs. The [52 writer candidates](writer-candidates.tsv) consist of the 48 non-call rows from the GD22 history projection, three free calls and one realloc call. The history projection counts 485 calls including 335 arena and 18 helper operations, in addition to the 132 interner calls. None of the 52 writer candidates has an unrestricted preservation theorem. The [AST projection](callers.tsv), [site obligations](caller-premises.tsv), [T1–T10](theorems.tsv), [I01–I26](matrix.tsv), [seven dependency views](ledger.tsv) and [dashboard](dashboard.tsv) keep the populations separate.

The first unproved implication is production activation to the represented owner and readable s at sc_intern_n line 76, before the load test. The missing capability is an alias-sensitive induction over reentrant operations, including changes to owner and allocation epochs. In the PP path, the next focused proof is that sc_pp_expand_arg at pp.c 413 transfers a current, initialized raw interval through sc_pp_expand, preserving the file allocation and owner through the sc_pp_text access at 294–297. The segment and two-pass inductions solve the relative index and length obligations. They do not supply recursive caller effects. In particular, a future generated ID is not equivalent to a published ID. The checker rejects that substitution.

The 120 structural, 108 restricted transfer, 92 conditional whole-function and 99 bounded execution properties keep their historical denominators. Local dependency counts are 25 leaves, 151 edges, 988 reachable pairs and zero unresolved indexed imports. Strict counts are 27, 153 and 1,018 with two unresolved indexed assumptions. Padding is discharged. Helper-union and helper-assign remain strictly conditional.

| Original h obligation | Least outstanding requirement |
|---|---|
| MERGE | At the pending insertion in sc_parse_block_item, prove the interner and previous parser declarations survive allocation and interning. Then require live source declarations through the suffix and subsequent units. |
| PRIOR | Prove that a nested preprocessing or diagnostic writer preserves the selected content, occupied arena prefix and allocator metadata until the next use. |
| NESTED | At recursive lowering return recover the current array generations, owner and active parent chain. |
| CONTROL | Establish live parent, representable depth and correct restoration for every reachable scope-entry site. |
| CONSUMER | Establish the last read of each published link precedes retirement, including region analysis. |

The six GD20 local rules remain checked. The original 11 subsidiary obligations leave five open, one composite, 36 direct dependencies, 114 reachable pairs and three foundation nodes. The four scope sites and 76 MIR initializers retain ten potential upstream callers, zero proved. Of 6,716 historical candidate writes, 27 have conditional bindings, 129 are selected unresolved and 6,560 unclassified. No unrestricted relevant or irrelevant classification was gained.

## Independent checking and validation

The isolated branch verification/msc024-t2-composition starts at GD23 documentation 6821cbcc0938bea0f35f01a37358939131309e4c. The [parent record](ancestry.txt) verifies the GD22 checkpoint, implementation and documentation, GD23 implementation and documentation, and GD24 implementation ce79946f22365500de5aea3a9b9b884255e42298. The two historical documentation steps affect documentation only. The implementation changes Make orchestration and verification. No production source or optimization setting changed. The implementation checkout is ~/src/memsafec-msc024-t2-composition. Separate clean candidate worktrees are ~/src/memsafec-msc024-gd24-validation, ~/src/memsafec-msc024-gd24-aliases, ~/src/memsafec-msc024-gd24-legacy and ~/src/memsafec-msc024-gd24-test. All work was local.

The [replay procedure](review.md) requires /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb with -std=c23 -Wall -Wextra -Werror. The policy inspection covered 235 commands, up from 232, rejected ten overrides and two implicit rules, and checked all 17 installed hashes. No unintended compiler invocation was observed. All new executables, including review supplements, use the same strict Fil-C requirement. The historical 300-second cross-target limit is unchanged.

* The mathematical base consists of the restricted expression decoder and evaluator, ordinal and bit reasoning, affine implication checker, symbolic memory model and inductive rules, including the imported GD20–23 kernels. The certificate generator and test witnesses do not prove kernel soundness. Shared wire layouts and the dependencies of the imported checker must be reviewed alongside new inference code.
* Source fidelity relies on preprocessing, AST extraction, included declarations and layout, input manifests, digest utilities, ordinary file operations and artifact handling. The limited source decoder rejects changes outside its closed grammar. It cannot infer arbitrary alias histories from a census of declarations.
* Host fidelity relies on Fil-C, runtime memory and provenance behavior, ordinary C library and terminal contracts, the target ABI and operating system. Replayed source theorems do not certify every compiled instruction. The independent replay is local.

Each 241-byte edge witness was tested with 241 individual corruptions. The 294-byte join witness was tested at every byte. The [checker](../../../verification/gd24_check.c) also rejects two independently valid edge proofs with crossed states, 28 broken substitutions, expiry, invalid aliases, omitted edges, deletion of any of the 40 callers, deletion of spelling expression nodes and false Class 6 or 7 promotions. The identifier and two-pass supplements add 42 and 64 refusals respectively. These are negative tests. Historical campaigns, including the original GD19–23 refusal sets, remain separate. The original 443-byte GD20 certificate retains SHA-256 c9e4720d451899308ae397ad3b1c46db1a4bb7a276c82b06b214f2b549d90d3b. The GD23-rooted GD19 and GD20 checks also retain their own identities. No new recovery of the unavailable GD17 review archives or early GD5 executable is claimed.

The [gate report](gates.json) records stable inputs and a clean commit. All nine gates returned zero without omissions. There were no unexpected resource-limited cases. The release reporter returned 1 and Make returned 2 for missing physical evidence. The [command log](status.tsv) records each separate workflow. Six production translations passed and two remain unsupported. Register allocation has three accepted subjects, one unsupported and one linked machine subject.

The historical proof runs retain 28 invariant IDs with ten partial classifications, 23 acceptance refinements, nine dedicated arena helpers, 6/9 general functions, 7/7 exit and 12/12 move refinements, seven optimization instances, 83 blocks, 441 original instructions, eight drains, 14 promoted slots, 15 LIR and 20 machine guard positions, 44 scenarios and 16,268 steps. Earlier GD16 origins and GD18–19 transfers at 31→30 of 45, 34→33 of 50 twice and 37→36 of 55 retain two reads and one returned alias in each of five configurations. The replacement sequence remains capture, install, destroy. Observed results include 199299399 and exit 2.

The graph campaign retains 4,096 graphs and 131,072 endpoints. The 919, 920, 921 and 512 input exports matched all four GD23 data and diagnostic streams after regenerating the complete inputs. An initial attempt ran before all fixtures existed and differed. Its outputs are retained in build/final/solver/incomplete. The 921 set has 3,813 entries and 77,182 statement boundaries. Demand retains 298 acceptances and 214 required rejections. The historical comparisons cover 269 borrowing decisions and 2,928 code-generation pairs. The diagnostic checks retained 222 acceptances, 240 required conflicts, 114 conservative rejections and zero missed conflicts. Development logs preserve failed builds and successful retries, including the two name clashes in the stringification supplement.

## Reproduction

Three independent source distributions were byte-identical at SHA-256 f00d8720e74e9205f5129c3d49198c56a4cc65b7f650aea86f1f0db9b00ad58b. Both permission-preserving extractions rebuilt and replayed the proofs, gates and supplements. The earlier GD23 record for 805 paths had 617 identical, 188 different and 564 raw instances. [All four GD23 package identities](previous.sha256) were freshly verified. The table reports the new comparison, with the first five rows nested.

| Set | Paths | Identical | Differing | Raw differing instances |
|---|---:|---:|---:|---:|
| Historical | 738 | 558 | 180 | 540 |
| GD21 | 762 | 578 | 184 | 552 |
| GD22 | 783 | 597 | 186 | 558 |
| GD23 | 805 | 617 | 188 | 564 |
| GD24 | 833 | 643 | 190 | 570 |
| Additional span and caller review | 10 | 8 | 2 | 6 |
| Spelling | 6 | 5 | 1 | 3 |
| Identifier | 10 | 9 | 1 | 3 |
| Two-pass transport | 11 | 10 | 1 | 3 |

The 833 and 37 supplemental comparisons preserve a total of 585 raw differing instances. The [detached hashes](detached-all.sha256) cover 4,089 files. Fil-C host variations remain open. No stripping or normalization was applied. Original preprocessing comparisons, 16 validator subjects, 255 expanded inputs, 44 target programs, nine LIR snapshots, two lifecycle images and 100 additional object/executable pairs remain reproducible. The [comparison inventory](reproduction.tsv) separates baseline and additional subjects.

The hardware archive has SHA-256 da7ad1229758709eb3d19e5092b487a539f39eeba2a8827f55d9ba693e7a5bba. Its reconstruction matched byte for byte with 217 modes, 200 payload hashes, 51 hardware image hashes and 17 installed hashes. Seven extracted fixtures matched executable observations on Linux x86-64, QEMU AArch64 and Wine. The first and extended review preflights each replayed 72 expected successes and 12 expected unsupported outcomes.

## Original MSC-024 work packages

| Package | GD24 contribution and remaining requirement |
|---|---|
| M1 | Two guarded substitutions and an independent spelling component. Owner frames, all callers and last-use induction remain open. |
| M2 | Capacity, allocation and publication failure cuts checked for represented states. Complete production failure coverage remains open. |
| P1 | No change to the existing runtime fragments. Complete runtime correspondence remains open. |
| P2 | Concrete caller and consumer transfers at T2. Lowering, whole-caller and machine correspondence remain open. |
| V1 | Historical failure checks retained. Per-runtime evidence remains incomplete. |
| H1 | Linux x86-64 physical. Linux AArch64 QEMU and Windows x86-64 Wine. Intel and Apple Silicon macOS cross-built. The latter four need same-source physical evidence. |
| R1 | Independent local checking and sealed replay are available for review. Independent external assessment remains pending. |

## Final legacy results

Test returned 2 with zero failures and four unsupported groups. Pre-tag returned 2 with zero failures and three unsupported groups. Fuzz replay returned 2 with historical exclusions. Saved decisions returned 0 with 321 matches and zero mismatches. Of these 261 resolved and 60 are historical exclusions, comprising 33 SC0024, 24 SC0226 and 3 SC0806. All 294 compression results matched GD23 byte for byte. The concurrent launch campaign covered 2,472 invocations with 32 forced relinks. Three fixed-object relinks were identical. All validation and legacy logs were complete before archive preparation. The archive copy of this report ends here. Final digests and post-replay results belong to the separate documentation commit.

## Final sealed evidence

Both [package hashes](packages.sha256) and [replay hashes](review-replay.sha256) were verified from the validation checkout. The original review is 1,889,079,419 bytes and the compact review is 999,034,399 bytes. The original has 18,347 checksum entries and 19,281 permission records. Compact has 18,348 and 19,282 including analysis/ORIGINAL_MODES, which matches the original manifest byte for byte. Each tree was deduplicated before its final manifests were computed. Shared payload digests match. Package-specific MODES differs as intended.

Each archive was independently extracted with permissions, verified, reconstructed byte for byte, then replayed. Both runs report T2 and text at Class 5, two local edges, caller mask 7, 0/40 insertion sites, zero Class 6 and zero Class 7. Both completed the extra identifier and two-pass refusals, and both yielded 72 successful and 12 expected unsupported sealed translations. Whole-package manifests and all 4,089 detached hashes passed after replay. Extracted gate records and legacy logs match. No historical qualification package was replaced.

| Artifact | SHA-256 |
|---|---|
| Source | `f00d8720e74e9205f5129c3d49198c56a4cc65b7f650aea86f1f0db9b00ad58b` |
| Original review | `470494895f35efc65dca10bc23c5d563991a974a7906267603c48c1e111caa7b` |
| Compact review | `3140f4c415da09f82cb408a624fb6570f0c0a9fdb2c146b1e46c4e4ea8babe72` |
| Hardware | `da7ad1229758709eb3d19e5092b487a539f39eeba2a8827f55d9ba693e7a5bba` |
