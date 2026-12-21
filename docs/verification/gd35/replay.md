# MSC-024 | Finite replay after GD35

Implementation `5205c5a8e6f7eac7847f7b138fe93032c5b9051b`. The [follow-up](outputs.md) describes the physical observer and the conditional arithmetic. This contract governs the extended reader. [Review and qualification](replay-review.md) records the narrower interpretation of earlier results. [Historical instructions](review.md) still target the original GD35 revision.

## What an acceptance means

| Path | Proposition | Excluded inference |
|---|---|---|
| SHA-256 manifests | Given trusted pins, the inspected bytes have the recorded identity. | Semantic validity and production origin |
| GD32–34 historical readers | Their encoded control derivations, ordered words, projections, event and constructor checks meet the corresponding [GD32](../gd32/rules.md), [GD33](../gd33/rules.md) and [GD34](../gd34/rules.md) rules. | The old word omits the full extended graph, output history and 508 parent. |
| GD35 fold | Accepted coefficients satisfy the base, step and exit identities and inequalities in [operands](operands.md). Includes the 09a ordinary unwind. | Arbitrary real executions providing the typed word and its frame |
| GD35 resources | The fold passes, the service grammar matches, and the partition and preservation implications hold given their stated hypotheses. | Establishing those hypotheses at each production call |
| Standalone `--live min` or `--live pair` | The selected header bytes and source grammar match, and the given record admits the finite interpretation below. | Artifact identity, actual pointer equality, execution of the producer or complete TokenRep |
| Integrated `verify-gd35`, also `verify-gd35-replay` | Regenerate native, minimal and all six orders, check both words and live records, compare streams, negative controls and pins. `verify-proofs` depends on this target. | Host executable determinism, external assessment or any universal application theorem |
| Fixed diagnostics | For the specified perturbation the named check detects the discrepancy. Exit 75 exhibits rival completions of a weaker projection. | A stronger certificate rejected at 75, or a reachable unsafe compiler execution |
| General production acceptance | No such 12b mode exists. | A general claim from a sample or digest |

### Current record and state

The original unversioned format remains selected by `--live` plus the fixture name. One record starts with a single minimal header or with the successful and then the failed header in a shared numbering history. No new fields or version are needed. See [live.c](../../../verification/gd35/live.c). Numbers are unsigned decimal without leading zeros except zero, separated by single spaces. The line terminator is LF. The final LF is followed by EOF. Text is the exact known token spelling. Orders need not agree on service graphs. Order attribution comes from the integrated run and pins.

| Row | Fields in order |
|---|---|
| enter | line epoch, input frame, count, enclosing family or zero, slot, input backing |
| append / resume / leave | frame and new length, capacity, event, owner / frame and remainder after first pop / frame and Boolean result |
| slot then text | frame, word owner, event, capacity, pre-shortening length, index, site, occurrence, copy parent or zero, epoch, generated flag, key or file, start, byte length. Next row carries bytes. |
| source | optional owner, event, compacted length, slot, selected occurrence, line epoch |
| store / residual | owner, event, left, operator, right, left parent, left and right byte offsets, both shares, residual count, interior flag / offset, length and share for each residual |
| query / result | left index then epoch, start and length for each query / owner, event and success |
| cut | cleanup site, edge count, retained count, retiring owner, event, capacity bytes, represented prefix bytes, stride |
| edge / keep | source followed by target owner, event, start and bytes / same target fields without source |
| out / in | frame, enclosing owner, extent, offset, output owner, event, length and capacity / frame, descriptor ID, input owner, event, pending length and capacity |
| end | non-null cuts, resumed first pops, paste attempts |

Use one evolving assignment of logical identities for the entire record. For each cut c, build a fresh multiset of required edges from current state. Let R(c) be the least set containing direct environment targets and closed under every edge from a reached owner. The proposed unique keep rows must equal R(c) by GD34 relaxation. Recompute by worklist as a second check. Every supplied edge must originate at 0 or a reached object. This last restriction describes the rooted fixture walk. An isolated cycle can still contribute nothing under general GD34 closure.

A logical owner is an integer from 1 through 1023. Zero denotes the environment in an edge source and absence in specified optional fields. Each graph has 1–256 edges. A backing keeps its owner across observations and carries an event. A successful replacement ends the old event and transports initialized elements under the [GD31 rules](../gd31/rules.md). A refusal creates no new successful event. A nonreturning stop supplies no successor record. Physical address reuse neither extends a generation nor implies transfer. On transfer only the receiver keeps retirement authority. A readable reference does not confer that right. These fixtures allocate 16 token slots initially and never exceed them. Each active reference therefore requires event 1. This rule is local to this grammar. A prior event in a historical record of a different state is not a second current event. There is no growth or transfer witness in this format for an arbitrary execution.

1. Bind the input and enclosing family at entry. Reconstruct output length, capacity and generation on each append. A standalone descriptor has a fresh 24-byte observation label. An embedded output occupies [48j+16,48j+40) of its one enclosing allocation. A separate backing begins on first append. No extra free right is created for the field.
2. Bind source and raw vectors **before** reading a raw retirement. At first use their full zero-based prefixes have unique unclaimed lengths for these headers. Source counts are 1 or 9 and 10. Raw counts are 2 for J and 6 or 7 for D. Require an unambiguous owner, one source root and two raw roots (registry and scope). Check the suspended family link to D raw and, when populated, its expansion backing. The first and second J cuts retain the same raw owner. D raw persists through J and through D's first two cuts. A consistent fresh renaming preserves acceptance.
3. A registry root and a frame or scope root cover each active input, allocated output and surviving body. The bytes equal 88 times the logical length, including empty allocated stacks. A family has one root, with exactly the prescribed links. Automatic descriptors, empty vectors and the exhausted family have no outgoing links. Only populated vectors, environment and services may target opaque services. Service and automatic observation names are fresh per snapshot and reserved against later reuse. Service intervals require a representable end. Their physical sizes, payload contents and actual pointer associations remain supplied facts.
4. Compare every edge into a claimed object against its remaining multiplicity and interval. A previously retired owner has no remaining demand. The four possible retirements consume the selected cache backing, its family, raw and body respectively. Drop checks the actual designated owner, event, full extent, represented initialized prefix and stride. For each non-null cut require GD31 Good31 with no retained reference to that owner, even of zero length. The full right and authority are modeled from the fixture operation. The record does not prove production exclusivity. Dropping a vector cannot drop arena text, files or hide nodes. Compaction can leave initialized cells beyond the current logical prefix. The drop projection does not claim those bytes have become uninitialized.
5. An occurrence names a construction, independent of the physical slot or equal text. The observer saves its issued ID across compaction. Selection at 508 must match that ID and source history before publication. The new slot retains the source spelling, with the specified spacing edit, and a fresh occurrence records its parent. The reader derives occurrence 5 from 2, 3 and 4, then checks parent 5 of occurrence 6 before reading it again at 561. The source storage for the spelling survives optional vector cleanup under the service premise. A new spelling requires a constructor such as a successful paste. Earlier symbol meanings survive permitted rehash and entry relocation. No stable entry address is assumed. Hide and full typed-token equivalence remain observer and historical-word responsibilities.
6. The fixture has two successful pastes and one failed attempt, all using slots 0, 1 and 2 with the right operand at byte 176. Check reads, exclusive left write after capture, two disjoint remaining claims and zero reported interior loan. Check the file intervals, generated keys, concatenation bytes and expected outcome. The failed call can affect the interner. No rollback is inferred.

The [correspondence table](replay-correspondence.tsv) and [trust additions](replay-trust.tsv) supplement the historical ledgers. The accepted statement is consistency relative to supplied observations. A real alias omitted from every row, a different physical service with the same projection or a fabricated but internally consistent record cannot be excluded.

## Reproduction

Use a clean checkout of the implementation or a permission-preserving extraction. Use separate build roots for independent invocations. The explicit Make rules use `/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror` with the existing release options. No observer is linked into the standalone reader.

~~~sh
/opt/fil/bin/filcc --version
sha256sum -c docs/verification/gd35/runtime.sha256
make verify-filc-policy
make -j6 verify-gd35-replay
sha256sum -c verification/gd35/inputs.sha256
sha256sum -c verification/gd35/resources.sha256
build/tests/gd35_replay build/gd35/fold.cert
build/tests/gd35_replay --resources build/gd35/fold.cert
build/tests/gd35_replay --live min build/gd35/min.live
build/tests/gd35_replay --live pair build/gd35/pair.live
build/tests/gd35_replay --live pair build/gd35/CBA.live
build/tests/gd34_replay build/gd35/word.cert
build/tests/gd35_regression
~~~

The eight [live identities](corrective/certificates.sha256) match the preserved extension. With a distribution outside Git supply `TRANSLATION_REV=5205c5a8e6f7eac7847f7b138fe93032c5b9051b` on Make invocations that need a revision. Use a fresh build after changing transitive inputs such as bindgen.c. See [dependency evidence](replay-validation.md).

Run the [individual diagnostics](outputs.md) separately. The replay reader uses the prepared production inputs at the project root. A malformed live record with those inputs present exits 84 with the exact row and operation. Invocation errors and missing source prerequisites are outside this classification. The standalone command does not consult certificate hashes.
