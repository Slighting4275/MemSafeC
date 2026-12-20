# MSC-024 GD23 qualification report

| Question | Answer | Basis |
|---|---|---|
|1. New complete production component theorem under contract? | **Yes** | One class 5 certification, with independent replay of the live production expressions. |
|2. Complete T2 contract-relative correspondence? | **Yes** | The loop in sc_intern_n from initial mask through hit, advance and vacancy. |
|3. Zero unresolved implementation steps in T2? | **Yes** | 18 of 18 implementation goals under T1. The caller must establish T1. |
|4. Independently inhabited? | **Yes** | An actual initialization, insertion, collision, wrap, repeated lookup, replacement and growth witness. |
|5. All external caller contracts? | **No** | Both no-growth and rehash-return edges require proofs for every reachable incoming state. |
|6. Complete preprocessing token provenance? | **No** | Origin projections and conditional two-pass arithmetic leave the recursive producer and lifetime proof open. |
|7. Full length representability? | **Yes** | Input, stored length, comparison and accessor retain size_t. The allocation guard handles an unrepresentable extra terminator. |
|8. An internal historical h assumption eliminated? | **No** | Implementation proof completion does not remove the history or frame premise. |
|9. Complete MERGE or PRIOR? | **No for each** | The incoming parser frame and prior indirect writes remain open. |
|10. First universal historical primitive? | **No** | Five subsidiary goals and the composite premise remain. |

## Result and evidence

The [theorem and derivation](rules.md) give the quantified domain, minimal footprint, consumed facts, rank argument and exact postconditions. The [flow inventory](control.tsv), [30 decisions](criteria.tsv), [T1–T10 contracts](theorems.tsv), [replay results](component.tsv) and [production witness](witness.tsv) separate implementation from external applicability. The [assumption ledger](ledger.md) connects the model and implementation to every remaining scope obligation. The [26 interner decisions](matrix.tsv) and [20 historical decisions](primitive-h.tsv) retain their original standards.

The independent 143-byte T2 certificate has SHA-256 `f941c0b169615e70569a3d839737b1d54ea52935c9ccc3903e70984d9d40000d`. Its [checker](../../../verification/gd23_check.c) consumes the implementation's preprocessed source, separately regenerated prerequisites and proof operands. The [origin results](origin.tsv) and [supplementary checks](spelling.tsv) are conditional. The [production operations](operations.tsv), [caller list](caller-premises.tsv), [live projection](history.tsv), [token dependencies](origins.tsv) and [argument records](argument-sites.tsv) document why no broader result follows.

| Production component accounting | GD22 | GD23 |
|---|---:|---:|
|Previously certified under all new criteria / newly certified|0 / 0|0 / 1|
|T2 implementation goals / new / discharged / open|18 / 0 / 0 / 18|18 / 0 / 18 / 0|
|External incoming edge contracts / established universally / open|2 / 0 / 2|2 / 0 / 2|
|Operation roots proved / applicable|0 / 8|8 / 8|
|Local paths proved / applicable|0 / 6|6 / 6|
|Observation classes proved / applicable|0 / 7|7 / 7|
|Complete contract / complete composition / universal h|No / No / No|Yes / No / No|

These are retrospective denominators for the new test. The comparison does not remove GD22 mathematical results. The T2 read and selected-entry interpretation had previously been connected to the model by structural cuts. The independent expression semantics, frame and induction close that local gap. Caller preconditions are explicit and receive no elimination credit.

## Historical comparison

| Metric | GD22 | GD23 |
|---|---:|---:|
|Units / definitions / graph rows|55 / 1,338 / 5,018|55 / 1,338 / 5,018|
|Structural / restricted / conditional functions / bounded runs|120 / 108 / 92 / 99|120 / 108 / 92 / 99|
|Universal historical families / complete executable correspondence|0 / 0|0 / 0|
|Local open imports / leaves / direct / transitive|0 / 25 / 151 / 988|0 / 25 / 151 / 988|
|Strict open / leaves / direct / transitive|2 / 27 / 153 / 1,018|2 / 27 / 153 / 1,018|
|Strict elimination / conditional replacements|1 / 2|1 / 2|
|h original / remaining / new obligations|11 / 5 / 0|11 / 5 / 0|
|h gross / net elimination this milestone / composite|0 / 0 / 1|0 / 0 / 1|
|h direct / transitive / trust nodes|36 / 114 / 3|36 / 114 / 3|
|Universal callers / remaining|0 / 10|0 / 10|
|Candidate writes / proved irrelevant / proved relevant|6,716 / 0 / 0|6,716 / 0 / 0|
|Conditional / selected unresolved / unclassified|27 / 129 / 6,560|27 / 129 / 6,560|
|Total universally unresolved / local A–T checks|6,716 / 4 of 20|6,716 / 4 of 20|
|Policy commands|228|232|

The [dashboard](dashboard.tsv) includes the supporting graphs. The [function inventory](../gd21/functions.tsv) and [graph](../gd21/graph.tsv) retain their identities. The current AST coordinates and complete source projections are in build/gd20 and build/gd21 in each review. The six GD20 rules, eight GD21 groups, ten GD22 rules, 28 permanent identifiers and ten partial links remain. The [gate record](gates.json) retains 23 acceptance-path refinements, 9 dedicated and 6 original whole arena functions, 7/7 exit and 12/12 move checks. The seven optimization instances still cover 83 blocks and 441 instructions, mapping and growth, eight drains, reset, fourteen promoted slots, fifteen LIR guard sites and twenty symbolic positions. The 44 native scenarios executed 16,268 steps. The two unsupported production translations and one unsupported register allocation remain classified separately.

## Validation identity

The validated implementation is `39ac11d671011a3d0a390456f02efd99018a68cf` on verification/msc024-production-component. Its direct parent is the requested GD22 documentation commit. [Ancestry](ancestry.txt) records all direct parent IDs back through both GD21 commits and the preserved GD22 checkpoint. Under ~/src the implementation tree is memsafec-msc024-production-component. The detached validation, legacy, test and aliases trees are memsafec-msc024-gd23-validation, memsafec-msc024-gd23-legacy, memsafec-msc024-gd23-test and memsafec-msc024-gd23-aliases. All final qualification builds used the exact implementation. This report is a separate documentation follow-up. No merge, publication or release was performed.

The [command record](status.tsv) and [gate log](gates.json) record the results. /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb was required with -std=c23 -Wall -Wextra -Werror throughout. All 17 installed hashes matched, ten overrides and two implicit rules were rejected, and no unintended compiler invocation was observed. The initial development policy failures concerned publication of new verification tools and were addressed by the existing temporary-name and atomic rename convention. The failed logs, exclusive fixture creation refusal, missing relative path, review macro collision and corrections are retained with the review.

All nine gate exits were zero, with no omitted cases or unexpected resource-limit outcome. The unchanged 300-second timeout applied. The aggregate cross-enabled release command exited 2 because the reporter exited 1 pending qualifying hardware records. Local validation passed. Full release qualification is **incomplete**.

The historical graph checks covered 4,096 graphs and 131,072 endpoints. The 919, 920, 921 and 512 solver exports and diagnostics matched GD22 byte for byte. The 921 set covers 3,813 block entries and 77,182 statement boundaries. The demand inventory retains 298 acceptances and 214 required rejections. All 269 decisions and 2,928 code generation comparisons matched. The diagnostic corpus gave 222 accepted, 240 required conflicts, 114 conservative rejections and zero missed required conflicts. The GD16 occurrence checks, GD18 holder 31→30 of 45 and GD19 34→33 of 50 on both variants and 37→36 of 55, two cleanup reads, returned alias and results 199299399 and 2 remain covered. Replay preserves capture, store, destroy order and all earlier allocation guards.

## Reproduction

The three source archives compare byte for byte. Two permission-preserving extractions passed independent proof and production checks and all the other gates. The [snapshot list](snapshot.list) and [three-way totals](reproduction.tsv) record each comparison group. Every raw instance is retained, including the original bytes of varying host tools. General Fil-C host output variation remains unexplained.

| Comparison | Identical | Differing | Raw instances on differing paths |
|---|---:|---:|---:|
|Historical 738|558|180|540|
|GD21 762|578|184|552|
|GD22 783|597|186|558|
|GD23 805|617|188|564|
|GD22 additional 10|8|2|6|
|Two-pass supplement 6|5|1|3|

The 805 comparison includes the earlier inventories. All 224 original preprocessing comparisons, 16 validator subjects, 255 expanded inputs, 44 target programs, 9 LIR snapshots, 2 lifecycle images, 100 supplemental objects and 100 supplemental executables matched. The GD23 checker and witness executable varied. The proofs, four GD23 preprocessed subjects and three result records matched. See [subject hashes](repro-subjects.sha256), [raw tool identities](raw.sha256) and [replay instructions](review.md).

GD19 and GD20 witnesses were regenerated because the included header changed. The earlier GD22-rooted pair is preserved and independently replayed. The original 443-byte GD20 witness remains `c9e4720d451899308ae397ad3b1c46db1a4bb7a276c82b06b214f2b549d90d3b`. GD21 and both GD22 witnesses retained their digests. All four [GD22 package hashes](../gd22/packages.sha256) were rechecked. The unavailable GD17 review tarballs and early GD5 executable remain unavailable and received no fresh verification.

## Original MSC-024 requirements

| Requirement | Decision |
|---|---|
|M1 live storage and callers|Partial. T2 now has a proof for all represented observations. Establishing entry states is open.|
|M2 safe failure|Partial. Length narrowing is removed. Surrounding service failures and transitions still have separate requirements.|
|P1 runtime correspondence|Partial. No new runtime implementation theorem.|
|P2 lowered callers|Partial. MERGE and PRIOR gain the loop result, with caller state, lowering and restoration still open.|
|V1 per-runtime failure validation|Partial. Existing failure campaigns retained.|
|H1 physical|Incomplete. Linux x86-64 physical, Linux AArch64 under QEMU, Windows x86-64 under Wine and both macOS targets cross-built. Four physical records remain outstanding.|
|R1 external assessment|Outstanding. All replay here is local.|

## Legacy and pre-seal record

The full test returned 2 with zero failures and four unsupported groups. Pre-tag returned 2 with zero failures and three unsupported groups. Fuzz replay returned 2 for historical exclusions, and the saved-decision check returned 0 with 321 matches and zero mismatches. Of these, 261 resolved and 60 remain excluded, comprising 33 SC0024, 24 SC0226 and 3 SC0806. The 294 compression rows matched GD22 byte for byte. The concurrent publication check completed 2,472 launches and 32 forced relinks. Three separate relinks from fixed objects were identical.

The source distribution has SHA-256 `296ae140c5cc7498c034a1b9d88e052a024e929688879296b11a9e0223600ccc`. The hardware package has SHA-256 `bccf7d8063d96403c7eec537f63d0d731902bb45a68d119d0f8cff2063994166`. It reconstructed byte for byte with 199 permission records, 183 payload checksums, 51 image checksums and 17 installed-component checks. Preflight replay in a separate copy passed with 72 successes and 12 expected unsupported results. The staged report ends here. The documentation commit records the sealed outcomes.

## Final sealed evidence

Both review workflows exited 0. Extraction with original permissions, file and directory mode checks, full checksum verification, deterministic reconstruction, independent mathematical and production replay and post-replay verification passed. Each reconstructed compressed file exactly matched its own archive. Each extraction verified 3,894 detached artifacts and reproduced 72 successful and 12 expected unsupported translation outcomes. The validation and legacy log trees match the recorded commands. The compact extraction contains the exact original permission inventory.

| Archive | Bytes | File digests | Mode rows |
|---|---:|---:|---:|
|Original|1,852,605,249|17,894|18,823|
|Compact|978,705,658|17,895|18,824|

Use the [four package digests](packages.sha256) and [replay and manifest digests](review-replay.sha256) relative to ~/src/memsafec-msc024-gd23-validation. The 4,159,911-byte distribution and 19,637,500-byte hardware package remain local with the original logs and failed attempts. The [reproduction instructions](review.md) distinguish these records from the earlier preserved versions.

The [direct parent chain](ancestry.txt) and detached checkout statuses were checked after replay. To identify this documentation revision in Git, use the commit adding this file. Its sole parent is the validated implementation.
