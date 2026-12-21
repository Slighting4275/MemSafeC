# MSC-024 | Pre-GD36 correctness and qualification report

The second review is complete. The interrupted review's original command and captured exits identify **all four** changes. All four conflicted with the intended fixture history. The fourth also required making a stronger graph convention explicit. The corrected standalone reader rejects each one and accepts the unchanged fixtures and consistent renamings. The seven earlier repairs remain in place. The correction concerns verification. It provides no evidence of a production compiler memory failure.

Use the [finite contract](replay.md), [qualification results](replay-validation.md), [machine record](corrective/results.json) and [prerequisite handoff](replay-handoff.md) together. The [original report](report.md) still describes the original implementation.

## Lineage and scope

The [ancestry record](corrective/ancestry.txt) starts at the corrective implementation. The branch is `verification/msc024-gd35-replay-correctness`.

1. GD34 documentation `a27786da81009a2f4d408fe04532ca73418eb2c8` precedes GD35 implementation `c75a3543b151a85014ed290836843cc743f1c27e`. GD35 documents those results at `4e438163701ba4afa7341ef14b0c1eecdc458464`.
2. Merge `82ecc6573e7164ab8f294ea239770225cc3a59b1` has that documentation as second parent. Its tree differs from that parent only in README and CHANGELOG. The uncommitted work on `verification/msc024-gd35-outputs` starts at the merge. The merge alone lacks all three follow-ups.
3. The first 18 files comprised README, CHANGELOG, the verification dashboard, outputs.md and the 14 [implementation paths](corrective/implementation.tsv) other than live.c. The next review added live.c and the two spelling-trial files. The captured 26 paths also include unrelated tracker setup in .gitignore, AGENTS.md and three docs/agents files. The local snapshot retains them. They are outside the correction.
4. Implementation `5205c5a8e6f7eac7847f7b138fe93032c5b9051b` directly follows the merge. Relative to the preserved extension its changes are in gd35.mk, lineage.h, live.c, observe.c, regression.c and witness.h. The [15 paths and hashes](corrective/implementation.sha256) include the integrated earlier work. Compiler sources, language, optimization, safety settings and reporter are unchanged. The subsequent documentation commit carries no executable changes.

The original tree, index, modes, staged and unstaged diffs, untracked inputs and historical evidence were saved locally before correction. The patch and untracked files reconstructed the non-build tree. The initial staged diff was empty. The final preservation check compares the original status, index, diffs, modes, file lists and 5,774 hashes. The separate historical snapshot has 23,797 checksums. No private inventory, raw session transcript or diagnostic source bundle belongs in this report.

## A. Original follow-ups

| Problem | Before | Corrected and rechecked | Exact scope and limit |
|---|---|---|---|
| Output after 584 | Omission 76, the empty destination was still needed at 600 and 652 | Minimal 1/1, selected 8/8, partial 7/7, embedded 7/7, duplicate identity 77 | Seven observations revisit two embedded destinations, four and three. The field has no separate disposal right. Other caller states remain open. |
| Paste at 462 | Position information admits incompatible completions, demand 75 | Conditional partition and service checks pass. At 502 wid + ge gives widge, at 561 widge + t gives widget, at failed 502 the plus token and x give SC0029. All use indices 0,1,2. | Arbitrary admitted lengths under the [fold hypotheses](operands.md), three actual calls under the [observer premises](outputs.md). Positions do not yield current authority. |
| Optional copy at 508 | Two stale-source trials exited 0 with identical streams | Both [pre-fix trials](spelling-trial.md) retained. Stale copy now exits 81 before append. | A fresh occurrence keeps its parent's spelling relationship through the spacing edit. General scanner construction and service preservation remain open. |

Input omission 74 remains a separate control. Minimal edges progressed from 41 to 42 to 43. In execution order the three series are **62 61 60 59**, **64 63 62 61** and **65 64 63 62**. The paired count covers 15 non-null retirements out of 18 calls at 581–584. The 26 non-null drops across all eight historical observer sites have a different denominator. The minimal case is separate.

A full left write and an adjacent nonoverlapping reference each give Good31. A retained interior byte gives Escape31, insufficient write share gives NoWrite31 and a stale spelling event gives Stale31. These judgments are distinct from control exits 78, 79 and 80. Demand 75 demonstrates failure of the original weaker implication. No stronger production proof is submitted to that mode.

## B. First review

| Original severity | Finding | Retained correction and current outcome | Limit |
|---|---|---|---|
| High | Wrong optional parent | Check occurrence 5 before publishing 6 and again at use. Early, late and changed-source controls exit 82. | The observer now also checks the issued constructor itself. |
| High | Spurious backing generation | Derive change from append and capacity. Unjustified advance exits 83. | No post-allocation replacement occurs here. |
| High | Old word lacks new facts | Eight separate live records, 15/15 original altered inputs rejected at the expected row and operation. | The subsequent lifetime repairs below were necessary. |
| Medium | Substring diagnostic matches | Exact streams and sequence, including SC0029. Missing 581 and substituted 1462 controls caught. | Specified diagnostics only. |
| Medium | Pre-fix spelling trial unidentified | [Patch, probe and stream identities](spelling-trial.sha256) and reconstruction retained. | Local historical experiment. |
| Low | Seven destinations claimed | Dashboard counts observations and identifies the two destinations. | No unique-object coverage claim. |
| Advisory | Repeated backing checks | Shared base, owner, event, capacity and extent comparison used at publication, selection and return. | Physical associations still come from observation. |

## C. Interrupted second review

The preserved command at 05:43:57 UTC on 21 December 2026 applied exactly these four edits and printed four zero exits before the 05:44:10 progress message. The later commands created the other three files. The [diagnostic identities](corrective/diagnostics.sha256) and repeat runs separate them. The rows below identify the first failing check in each corrected replay. Each has exit 84, no standard output and the exact rejection diagnostic.

| Artifact and assessment | Required relationship | Accepted change and cause | Correction and regression | Historical impact |
|---|---|---|---|---|
| wrong-raw.live, high | GD31 drop and GD34 survivor identity at 583 | Dropped 777 instead of live raw 8. The reader first named raw at disposal and trusted a fresh number. | Bind by earlier unique prefix and roots. Check all four raw retirements. Row 415 cut. | The old extended acceptance did not identify the retired raw allocation. |
| alias.live, high | GD35 output freshness after 584 | First output append reused source 1 instead of 24. The source root had never been reserved. | Bind source before append and reserve observed labels. Row 83 append. | The earlier projection could conflate two live allocations. |
| stale.live, high | GD31 event consistency and GD35 current backing | Owner 2 simultaneously had events 1 and 2 at one cut. Closure could retain both. No successful replacement intervened. | Validate every edge and keep against the fixture event. Row 40 edge. | Historical states can differ. A second current generation here is invalid. |
| hidden.live, medium | GD35 active input and rooted walk, stronger than GD34 closure | One input root became an edge from unreachable 999 into retiring 4. Another root preserved reachability. Pure closure ignored the disconnected edge. | Require reached sources and exact direct multiplicity. Row 81 lifetime. | Clarifies a previously implicit walk convention. The isolated edge alone does not demonstrate a reachable loan under GD34. |

Later checks found owner 1024 out of range, now rejected at row 6 edge. A retained byte of 8 alone already failed at row 594 closure. Combining it with 777 previously passed and now fails at row 415 cut. Two valid relabelings, raw 8 to 777 throughout and service 6 to 1023, pass. Identity means a consistent association over time, independent of the particular numbers. Hash checking alone would reject even valid renamings.

The altered optional-source probe changed the completed occurrence from 5 to 2. The earlier observer emitted it despite identical spelling. Standalone replay already rejected the source row. The saved constructor is now checked on the observer side too. The intermediate review also caught service links from an empty input and an argument family. Both now fail at row 225 lifetime. The harness removes its named file on failed replacement or write and after replay, before checking the result. All **14/14** additional negative controls and **2/2** positive controls passed alongside the original 15. See [permanent cases](../../../verification/gd35/regression.c).

### Standards

The final implementation review recorded no documented violation and one low-severity suggestion. In [cleanup](../../../verification/gd35/live.c#L332) four adjacent calls repeat state, activation, parent, body and pending length. **Deferred**. Inspection confirms the same arguments in the same order, with site-specific owner and extent. A context object could reduce future argument mix-ups. The suggestion changes neither a current judgment nor a failing test. No refactor was made after qualification.

### Spec

The final implementation review recorded zero findings against the finite contract after the source-role and fixture cleanup repairs. The review used the saved red and green evidence. The independent qualification below covers the committed implementation. The separate incremental dependency limitation is documented in [validation](replay-validation.md).

Final implementation review totals are one low advisory on standards and zero specification findings.

## D. Independent replay guarantees

The [correspondence table](replay-correspondence.tsv) maps each property to its specification, operation, witness, representation, reconstruction, trusted premise, regression and limit. The [trust supplement](replay-trust.tsv) extends the [historical trust ledger](trust.tsv). The [record grammar and eight mode contracts](replay.md) distinguish structural parsing, mathematical consistency, provenance, byte identity and reproducibility.

| Evidence | Independently checked | Supplied and still limited |
|---|---|---|
| [Eight records](corrective/certificates.sha256) | Frame order, roots, intervals, event, survivor graph, drop target, selected occurrence, paste shares and bytes | Physical association, unrecorded aliases, actual service state and completeness |
| [Fold and input pins](../../../verification/gd35/inputs.sha256) | Inductive coordinate identities, six coefficient mutations refused | Typed append word, caller and frame |
| [Resource pins](../../../verification/gd35/resources.sha256) | Service grammar and conditional preservation, disjoint write partition | Origin initiation, allocator, occupied inverse, legal queries, no hidden writers |
| [Historical checks](check.tsv) | 126 events, 42 positions, six frames, 14 refusal cases, 127 facts, 11 starts, six marked failures, five outcomes | Original projected semantics. The 17/17 ordering rejections and wrong union exit 73 use separate checks. |

## E. Mathematical progress

| Ledger | Result |
|---|---|
| [Twelve obligations](obligations.tsv) | P01, P02 and P04 retain their scoped results. Nine open of twelve. |
| [Cycle](cycle.tsv) | P03, P05, P06, P09, P12 remain interdependent. 0/5 closed. |
| [Subdivisions](facts.tsv) and [parent IDs](premises.tsv) | 18 unchanged. Only 05a in the observer domain, 09a on ordinary unwind and 12a conditionally are discharged at their stated scope. |
| Original premise changes | 0 discharged, 0 new dependencies at original scope, 0 reopened, 0 transferred. Gross 0 and net 0. |
| New local restrictions | Unique fixture prefix signatures, current event 1, rooted edge sources, typed multiplicities and reserved observation labels. These restrict the reader only. |
| [12b.1–12b.5](replay-handoff.md) | Exclusive left write, current spelling, durable history, compatible suspended permissions and common witness all open. |
| Continuous general prefix | pp.c 1056–1076 unchanged. |

GD31 resource semantics and GD32 recursive control induction are unaffected. GD33 and GD34 preserve their original execution projections and relative closure. GD35 input correspondence and coordinate induction retain their domains. The post-GD35 observer and standalone interpretations require clarified service premises and corrected scope for source selection, allocation identity, event and outgoing roles. No earlier universal result was reopened.

## F and G. Qualification and reproducibility

See the [commands, individual exits, retries, archive identities and raw comparisons](replay-validation.md).

## H. Wider qualification

| Measure | Standing |
|---|---|
| A, three literal insertions | Established under the host contract, six initialization orders |
| B, full private bindgen lifetime | Open |
| C, universal shared-site coverage | Open |
| Class 5, sc_intern_n | Local probe under live occupied inverse at each query |
| Class 5, sc_pp_text | Current bytes and bounded formatting |
| Class 5, stringification byte loop | Same text on both passes and disjoint scratch |
| Class 5, sc_pp_push | Typed entry and current-event authority |
| Scalar frames, shared writers, insertion sites | 6/52 local, 0/52 universal, 0/40 universal |
| T2 | 2/2 represented conditional alternatives, 0/2 global edges |
| Class 6, Class 7, universal primitive h | All open. Primitive h retains 36 direct and 114 reachable. |
| MSC-024 | Open |
| M1, M2 | Caller compatibility and every shared writer frame open |
| P1, P2 | Full operation correspondence and upstream applicability open |
| V1, H1, R1 | Complete retained-reference proof, physical evidence and independent external assessment open |

The [historical dashboard](dashboard.tsv) and [seven criteria](status.tsv) retain their dates and scope. Use the [handoff](replay-handoff.md) for the remaining inference.

## Readiness

**READY FOR GD36 WITH DOCUMENTED LIMITATIONS**

The finite reader meets its stated contract, all 27 local gate executions passed without omissions, and the independent 7/7 safety run passed. Use the corrective implementation and its immediate documentation child on the local branch. The historical GD35 documentation base remains an ancestor through the merge. The [qualification record](replay-validation.md) details the incremental Make limitation, remaining platform and assessment requirements, host differences and legacy exclusions. The first missing inference is transport of one actual publication to its paste with the same history, authority and suspended frame. No GD36 or GD37 theorem work was undertaken.
