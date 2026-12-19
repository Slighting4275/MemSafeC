# MSC-024 GD19 qualification report

**NO.** No historical primitive reaches universal production qualification. The strongest new source result is the conditional scope-entry induction for h. For any valid chain, the production transition either links a fresh child with the successor depth and empty observable word, or terminates on the checked depth or allocation guard. The proof covers the four entry sites syntactically. The smallest missing caller step is to prove that the shared frontend arena at pass_mir still owns a valid chain of distinct chunks with used ≤ capacity, and that writes through aliases between calls to sc_enter_scope preserve the occupied prefix. Checking explicit uses of lc and a handoff to sc_lower_to_mir cannot rule out those writes. Next, track the allocation owner and writable subranges through the frontend pass table and context aliases. The [matrix](matrix.tsv) compares w and h under the historical criteria.

## Candidate and results

On verification/msc024-universal-primitive, Git confirmed a7824e87e1e38c431e07fed27d3fd40cfe4ac86e → 132e4f4f843cad8818070fa6696135c71353d8e5 → 18f023e3fac5f054bfc88663d0debb4b8022bb27, each an immediate parent. The middle commit was the tip of verification/msc024-cleanup-extraction. The separate published history and previous worktrees were preserved. See the [evidence map](replay.md), [proof rules](rules.md), [subject hashes](subjects.sha256), [caller inventory](production.tsv), [cell sites](cells.txt), [all call rows](graph.tsv), [function census](functions.tsv), [dashboard](dashboard.tsv), [assumption inventory](assumptions.tsv), [discharge ledger](discharge.tsv) and [measured deltas](accounting.tsv).

|Measure|GD18|GD19|
|---|---:|---:|
|Universal production families|0|0|
|Fully eliminated historical premises|1|1|
|Strict unresolved indexed assumptions|2|2|
|Conditional helper replacements|2|2|
|Local unresolved / replaced|0 / 3|0 / 3|
|Local / strict leaves|25 / 27|25 / 27|
|Local / strict direct edges|151 / 153|151 / 153|
|Local / strict transitive pairs|988 / 1,018|988 / 1,018|
|Translation units|55|55|
|Definitions|1,332|1,338|
|Structural|116|120|
|Restricted transfer|104|108|
|Conditional whole functions|88|92|
|Finite execution classifications|99|99|
|Call rows|4,987|5,016|
|Executable correspondence|0|0|
|Newly completed original criteria|0|0|

The [local](local.tsv) and [strict](strict.tsv) lists retain their original milestone and proof annotations. The checker recalculated both closures. Gross and net strict reduction are zero. There are no new indexed imports. The walk has explicit unresolved dependencies on projection meaning and summary effects already within GD-02, GD-09 and GD-10. Its extra source checks cannot remove a strict edge. Padding stays discharged. The 30 local pairs removed by GD17 stay absent locally.

## Production correction and limitations

The GD18 two-level representation could lose a transfer through a further reference-bearing field. sc_region_drop_reads now runs sc_drop_walk for a precise body, retains sc_drop_instantiate for short correlated pairs and revisits it after growth. The six additions and their complete direct call inventory appear in graph.tsv under src/check/drop_walk.h. No definitions were removed. The new work uses temporary arena space and may repeat a full scan. Performance optimization was deferred.

|Function|GD18|GD19|Production relationship and residual|
|---|---|---|---|
|sc_walk_insert|Absent|Conditional|Distinct slot and class pairs, assuming live private heads and allocator contract|
|sc_walk_select|Absent|Conditional|Membership, coarse selection and bounded rank, assuming complete origin views|
|sc_walk_store|Absent|Conditional|Selected deeper pairs weakly union and accumulate growth, assuming short-pair closure and union contract|
|sc_drop_walk|Absent|Conditional|Seed, scan, revisit and teardown, assuming inflationary and complete body steps|
|sc_walk_call, sc_walk_stmt|Absent|Unclassified|Observed on fixtures. Need actual summary, alias and address semantics|
|sc_region_drop_reads|Conditional|Conditional|Delegation now includes walk. Complete implicit read extraction remains open|
|sc_enter_scope|Conditional|Conditional|Stack, depth and direct caller checks. Shared frame proof outstanding|

Each new fixture previously yielded zero captured transfers with two reads and one returned alias. The observer deliberately rejected each missing row. With the candidate, gd19.sc and gd19_return.sc export 34 → 33 of 50 and gd19_outer.sc exports 37 → 36 of 55. All keep two reads and one returned alias on all five target configurations after region teardown. GD18's two probes still give 31 → 30 of 45, compared with GD17's zero transfers. The native result 199299399 did not reveal the missing edge. All three new fixtures produced those digits on native Linux x86-64, generated C23 and QEMU AArch64. Cross-built target checks are distinct from target execution.

### Strict composition

For each applicable actual destructor observation, a complete extraction proof must first resolve its activation, enabled cleanup, generation and typed backing. sc_walk_stmt handles selected moves and copy, load and store paths. The address-producing case and all dynamic index, slice and overlapping storage interpretations still need a concrete membership simulation. sc_walk_call transports direct summary bits. It does not prove closure of the alias-triggered input additions in sc_region_call_inputs or justify removing a returned parent in sc_region_replaced when a sibling survives. The depth quotient alone gives neither result. Ordered capture, store and old-value destruction still require actual flag eligibility through sc_mark_drop_flags and sc_lower_exit, including partial moves, deferred work, exceptional prefixes and repeated activations.

* helper-union requires each actual sc_apply_drop_transfers source and destination to denote the intended live represented equal-width rows. The earliest semantic gap is a missing required pair when a summary input becomes relevant only after alias substitution. GD17's exact OR and growth law and bounds checks cannot supply this pair.
* helper-assign additionally needs the correct activation's origin, invalidity and first diagnostic witness at the selected endpoints. An unresolved returned parent can lose that support before weak propagation. The GD16 recent and older partition still supplies the site-specific survivor theorem. It gives no authority to kill another activation with the same abstract holder.
* The seven exported classes retain GD18's [closure](storage.tsv). The 76 checked designated initializers improve root evidence. General indirect write provenance and initialization of every reachable nested component throughout actual consumption remain open.

For a represented witness, forward origin inclusion and backward demand inclusion put the same prohibited coordinate in their intersection. An empty intersection excludes that witness by contradiction. To quantify over all concrete future observations, derive the common coordinate for each path, including descendants, aliases and selected cleanup. The restricted chain theorem can consume valid successors and release authority only after this step and the separate owner, generation and cleanup checks. There is no general lowering conclusion. Safety MIR and backend construction are separate consumers of the checked frontend.

## Original acceptance

|Work and requirement|GD18 → GD19|Evidence and objective completion condition|
|---|---|---|
|M1, 024-B1 live storage|Strengthened partial → strengthened partial|Resolve the caller frame, overlap, descendant and event gaps above in every reachable state.|
|P2, 024-B1 lowered callers|Partial → partial|Map those conclusions to each service, physical base, generation, alignment, initialized extent, ownership and continuation in C23 and native LIR. GD-14 remains open for optimization and linking.|
|M2, 024-A2 failure safety|Strengthened partial → strengthened partial|Preserve the allocation guards and prove no usable invalid storage escapes failed service, partial publication or nested failure.|
|P1, 024-A1/A2 runtime|Partial → partial|Complete allocation, initialization, invalidation, terminal trap and host-call correspondence for every service. Padding is complete independently.|
|V1, 024-A3 independent failures|Partial → partial|Replay exhaustions and OS failures independently per runtime, including remaining host paths.|
|H1|Blocked → blocked|Physical Linux AArch64, Windows x86-64 and both macOS architectures on identical source.|
|R1|Pending → pending|Independent external assessment and disposition of findings.|

## Validation and reproduction

Fil-C 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb compiled the implementation and new executable verification. Policy passed 215 commands, ten rejected overrides, two rejected implicit rules and 17 component hashes. The 197-byte proof has SHA-256 7ac49690e93005141939b78b7f8d98e2e775447e13e74babf9a5068330ed6970. All three builds replayed it with 425 refusals plus separate walk checks. The GD18 23-byte certificate retains 1393229a1b8debcee72135f743a514c8095f81b4a7f854c14652d7bf31920c45 and 53 refusals. The failed development checker and premature inventory, solver and offline attempts are retained. In particular the first solver run began before all authority fixtures existed. The complete rerun matched GD18 byte for byte on all four files.

|Solver inputs|Entries|Statements|
|---:|---:|---:|
|919|3,780|76,950|
|920|3,805|77,043|
|921|3,813|77,182|
|512|1,280|27,904|

The 919 set retains the six GD14 destructor boundaries above 76,944. The 512 set retains 298 accepts and 214 SC0406 subjects. Dense comparison checked 4,096 graphs and 131,072 endpoints. Borrowing decisions were 136 accepts and 133 rejects. The diagnostic campaign retained 240 conflicts, 222 accepts, 114 conservative rejections and zero missed conflicts. GD16 older, recent and loaded counts remain 1, 1, 1. Code generation matched 183 units across 16 configurations. Three fixed-object relinks were identical with 2,472 launches during 32 forced relinks. Supplemental QEMU checked 60 rows per reference backend. Isolated stream and descriptor checks retained empty, ABC and ABCDEFG under 0, 3 and 7 bytes and 32 failures and reacquisitions.

Proofs, safety validation and hardware preparation exited 0. The [nine release gates](gates.json) all returned 0 with no omitted cases or unexpected limits. Two production translations and one register allocation remain unsupported. Reporter 1 and Make 2 reflect missing same-source physical qualification. The 28 identifiers and ten partial classifications remain. Linux x86-64 ran locally, AArch64 under QEMU and Windows probes under Wine. macOS was cross-built.

The [comparison results](reproduction.tsv) include 490 identical and 174 differing paths of 664. All 522 raw differing instances remain in the snapshots. The original 649-path subset gave 476 identical here, compared with 474 on GD18. Host compilation remains nondeterministic. Only 53 of 113 host objects and four of 57 tools matched across all three. All 224 preprocessing comparisons, 16 validator subjects, 255 expanded inputs, 44 target programs, nine LIR snapshots, two lifecycle images and 200 supplemental artifacts matched. All three sealed trees together yielded 72 successes and 12 expected unsupported outcomes. The GD18 source, review archives and hardware digest matched the GD18 record. The historical GD17 review tarballs and early GD5 executable remain unavailable.

Legacy test and pre-tag returned Make 2 with zero failures and respectively four and three unsupported groups. Foreign record dumps are unsupported in test. Both suites report Mach-O runtime, argument and owned-array execution restrictions. Fuzz replay returned Make 2 with 261 resolved and 60 historical exclusions. Saved-decision verification returned 0 with all 321 classifications matching, including 33 SC0024, 24 SC0226 and three SC0806. All 294 compression comparisons matched.

Three independently produced 3,706,307-byte sources matched byte for byte with SHA-256 a8fc824d5c06d1bbee48ed1fb1bd4711eda369ee8ce1d2572cf047e5cbcbe3e3. The 19,121,781-byte hardware package has SHA-256 cbb56f5751effa1f32f88cdd112eae1950594e958df5612d7348e63de5fb79f6. Its extracted copy verified 158 payload hashes and 51 hardware hashes. The first offline preflight preceded hardware manifest creation and failed at that check. The full subsequent offline replay passed. Review hashes and reconstruction results are recorded separately after packaging.

Both [review archives](archives.tsv) reconstructed byte for byte. The original and compact copies verified 13,781 and 13,782 packaged checksums and 14,401 and 14,402 permission entries respectively. Each passed 2,871 detached hashes, subject verification, the GD19 checker, all 72 successful and 12 expected unsupported sealed results, and post-replay checksum verification. These final results and the digest table were added after packaging. No external assessment or release is claimed.
