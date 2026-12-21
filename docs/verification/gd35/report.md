# MSC-024 | GD35 qualification

| Decision | Result |
|---|---|
| Descriptor fix integrated in GD35 verification | **YES** |
| Selected header, eight successful observations | **YES** 8/8 |
| Partial header, seven failed-path observations | **YES** 7/7 |
| General VecRep established at all production operations | **NO** |
| Production root correspondence | **NO** |
| Complete retained-reference set | **NO** |
| Publication at 536 establishes the general operand requirement | **NO** |
| Publication at 546 establishes the general operand requirement | **NO** |
| General operand theorem at 462 | **NO** |
| General survivor theorem at 572–579 | **NO** |
| Universal cleanup at 581, 582, 583 and 584 | **NO** at each |
| Exact arbitrary child return at 414 | **NO** |
| All actual bindgen entries | **NO** |

The original run on [min.h](../../../verification/gd35/min.h) was a successful bindgen execution. Its independent witness returned 74 twice at 584. The graph had 41 edges and the traversal lost zero. The backing was present, but the live caller's input.len interval [8,16) was absent before traversal. The observer now registers each active stack descriptor as a separate environment target while keeping the backing. The isolated omission control still returns 74. The repaired minimal case has 42 edges, covers one cut and follows one pop. The two larger headers are separate tests. Their 15 observations count non-null retirements only. The original 18 calls across sites 581–584 include three null operations. There are 26 non-null drops across all eight observer sites in the two historical headers. Neither denominator includes the minimal case.

The successful inner J has two active stack descriptors. Each adds one distinct per-cut range to the [GD34 observations](../gd34/retained.txt). The four counts change from 62, 61, 60, 59 to **64, 63, 62, 61**. Two pops in the successful execution matched their pre-cleanup descriptors. No such pop followed failure. Snapshot owner numbers are not cross-cut identities.

The 8/8 and 7/7 results concern the input descriptor. A separate [reachable omission](correspondence.md#a-second-reachable-omission) affects the caller's empty expanded destination at 584. On the same successful minimal run it is later written at 600 and read at 652. The supplemental output trial is outside the validated implementation. This gap in 05c prevents complete production state coverage. No escaping pointer was demonstrated.

## Cycle and accounting

| Original row | GD34 | GD35 increment | Still required |
|---|---|---|---|
| P03 | Observed slots, slices and returns | Input activation correspondence, continued partial-output check | Parent payloads and exact child emissions at arbitrary calls |
| P05 | Relative graph closure | Input descriptor coverage, direct origin replay, separate observation and retirement arguments | All concrete roots and indirect effects with active permissions |
| P06 | Populated history tests | Source deduction separating stable arena strings from entry and bucket moves | Every formatting, scanner and writer premise |
| P09 | Selected optional paths | Source-bound false-selection unwind and publication tracking | Arbitrary compatible argument families and recursive returns |
| P12 | Merged chronology and actual union constructor | Last-chain index induction and live operands from publications | Same-heap TokenRep, durable scan return and hide history |

The [twelve original implications](obligations.tsv), [nine stable IDs](premises.tsv), [twenty dependencies](graph.tsv) and [ten cycle edges](cycle.tsv) retain the GD34 denominator. P01 keeps the first lexical window, P02 the named-write projection, and P04 the conditional five outcomes. P07 lacks the complete processing loop. P10 needs all parser cursors and appends. P08 needs the corresponding immutable graph. P11 needs all consumer and disposal paths. None of these rows changes scope.

Before checker edits the [freeze](freeze.sha256) split the nine open IDs into [18 review questions](facts.tsv). The [delta](delta.tsv) discharges 05a within the observation domain, 09a for ordinary control flow and 12a under the previously stated typed append and frame premises. GD32 already covered the abstract failure projection. No duplicate credit is taken. The remaining 15 include local conditional results. The missing permissions and service histories are charged back to 05c, 06a, 06b and 12c. No earlier original row is reopened or transferred away. The stronger interpretation of GD34 coverage for stack fields is withdrawn. No new original assumptions or general closures are claimed. Gross and net elimination at original scope are both **0**. The continuous general prefix remains pp.c 1056–1076.

[Descriptor proof](correspondence.md) and [operand induction and design handoff](operands.md) give the forward and backward judgments, affected IDs and first unmatched implication. See the [unchanged trust baseline](trust.tsv), [trust changes](trust-changes.tsv), [route ledger](route-ledger.tsv) and [historical ledger](ledger.tsv). The [dashboard](dashboard.tsv) retains A under its host contract, B and C open, four conditional Class 5 components, 6/52 local scalar frames, 0/52 universal writers, 0/40 universal insertion sites and 0/2 global T2 edges. Class 6, Class 7 and primitive h remain open. Bindgen bypasses MIR scope entry. The lower MERGE, PRIOR, NESTED, CONTROL and CONSUMER claims keep their composite premise and ten upstream callers. The previous four of twenty local criteria and padding discharge are unchanged. Helper union and assignment remain conditional.

[Individual criteria](status.tsv) retain M1, M2, P1, P2, V1, H1 and R1 separately. No new physical target evidence or independent external assessment was obtained. See [validation](validation.md), [machine results](results.json) and [reproduction](review.md).
