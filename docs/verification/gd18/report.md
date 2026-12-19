# MSC-024 GD18 · Cleanup extraction and exported storage

**Partial.** The compiler now follows a destructor helper's summarized reference writes and returns. Two examples that produced the right native output but lost the cleanup copy now export the required transfer. Both historical helper laws remain conditional end to end. One cannot infer that the correct row exists from a proof of what happens when that row is supplied.

The candidate is a7824e87e1e38c431e07fed27d3fd40cfe4ac86e on verification/msc024-cleanup-extraction. Git confirmed the direct chain 773f44491c73bf7372e464f2b2456f62051d7814 → 3bb8d5d1cffce1034953da41ab4fafc65240ee08 → b254bea7a7de7d10363275ce00ffbd206c111703 → 05d984901432265351030d6e1c6d976c98cef2b3 → candidate. The fourth commit was the tip of verification/msc024-drop-row-validity. The separate publication history remains untouched.

See [rules and certificate](rules.md), [machine-readable dashboard](dashboard.tsv), [local graph](local.tsv), [strict graph](strict.tsv), [inherited ledger](discharge.tsv), [remaining premises](assumptions.tsv), [production census](functions.tsv), [all direct call rows](graph.tsv), [selected production edges](production.tsv), [export sites](cells.txt), [owner closure](storage.tsv) and [replay](replay.md).

## Two accounting domains

The original local-loop imports at 15e53f57a046261196d229ae878c655edea37d02 are “bitset union reports exact growth” and “weak invalidity propagation”. Their direct consumer is local-loop. Both reach transport, demand, prefix and the downstream packages shown in strict.tsv. For arbitrary valid equal-width rows including self and zero length, union preserves both operands' support and reports precisely whether destination grew. The weak invalidity operation keeps an existing witness and propagates the source witness to a previously valid destination. The statements retain their original row-validity dependency. No strong replacement is justified by these imports.

|Measure|GD15|GD16|GD17 local / strict|GD18 local / strict|
|---|---|---|---|---|
|padding|Conditional|Discharged|Discharged / discharged|Discharged / discharged|
|helper-union|Conditional|Conditional|Derived / conditional|Derived / conditional|
|helper-assign|Conditional|Conditional|Derived / conditional|Derived / conditional|
|Open internal indexed imports|3|2|0 / 2|0 / 2|
|Replaced imports|0|1|3 / 1|3 / 1|
|Inherited leaves|28|27|25 / 27|25 / 27|
|Direct edges|154|153|151 / 153|151 / 153|
|Reachable ordered pairs|1,030|1,018|988 / 1,018|988 / 1,018|
|Conditional whole functions|79|80|83|88|
|Restricted transfer properties|95|96|99|104|

The graph files retain original labels and all 1,030 rows for comparison, including inactive rows. Strict restores two direct edges and 30 pairs relative to local. Padding's twelve removed pairs remain removed. Newly eliminated strict dependencies and net change in unresolved indexed premises are both zero. No new indexed premise was substituted. The 32-entry ledger includes four additional GD14 conditions, 22 overlapping B–F entries, four indexed implementation trust entries (GD-01, T12-C, T12-S and decoder12), checker trust, one grouped OS boundary, hardware and review. These counts do not measure completeness of the semantic dependency graph.

## Mathematical progress

|Relationship|GD16|GD17|GD18 local|GD18 strict|Eliminated here|Remaining premises|Completion test|
|---|---|---|---|---|---|---|---|
|Statement and call effects|Partial|Partial|Finite path saturation|Partial|Direct-call omission for represented writes and returns|GD-09, GD-10|Cover arbitrary nested targets, actual alias closure and all constructors|
|Cleanup reads|Conditional|Conditional|Summary-relative inclusion|Partial|Unchecked read extent in matched scan|GD8-11, GD-10|Show every semantic read reaches an eligible scan|
|Export lifetime|Open|Endpoint arithmetic|Reachable type closure|Conditional|No temporary fields needed in decoded transfer|row-validity, GD7-08|Account for every root initialization and indirect write through last use|
|Caller and returned aliases|Site restricted|Relational|Representable substitutions|Partial|None globally|GD-09, GD14-arrival|Derive all actual projections and caller environments|
|Strong and weak support|Site induction|Plus weak loop|Preserved and transposed|Partial|None globally|GD14-peer, GD14-target|Prove survivor coverage across activations|
|Origin and cleanup demand|Conditional|Local sweep|Matrix composition|Conditional|None globally|GD14-observation|Show every concrete event has a witness at every cut|
|Exclusion and release|Conditional|Conditional|Represented intersection argument|Partial|None globally|GD-02, GD-11, GD-13|Match allocation, generation, flag, descendant and service arguments on both backend paths|

## Production correspondence

55 translation units contain 1,332 definitions (previously 1,331), 4,987 distinct call rows (previously 4,977), 116 structural checks (111), 104 restricted transfers (99), 88 conditional whole-function checks (83), 99 bounded execution classifications and zero complete executable correspondences. The five new conditional classifications cover the complete collector grammar and its transfer on supplied views. They give no universal source extraction guarantee.

|Function|GD17|GD18|Contract|Source evidence|Caller applicability|Lifetime premise|Semantic premise|
|---|---|---|---|---|---|---|---|
|sc_drop_path_add|Unclassified|Conditional|Insert unique pair|Lookup and update induction|All collector additions on supplied sets|Live scratch|Path names valid|
|sc_drop_copy_add|Unclassified|Conditional|Insert non-self tuple|Four-key membership step|Store and helper contributions|Live scratch|Packed ranks|
|sc_drop_collect_call|Absent|Conditional|Substitute formal rows|Actual argument, return and writes branches|Known callee within path grammar|Live callee tables|Writer alias and deeper projection coverage|
|sc_drop_collect_stmt|Unclassified|Conditional|Propagate move, copy, load, store, call|Decoded alternatives and path equations|Finite block scan|Bound views|Other tags accounted elsewhere|
|sc_drop_collect|Unclassified|Conditional|Saturate paths|Seed, nested scan and progress|Called by instantiate|Scratch across solves|Changing summaries cover actual execution|
|sc_region_drop_reads|Conditional|Conditional strengthened|Emit read or mutation|Recursive grammar, checked bounds and rank step|Direct and indirect drops|Persistent ranges|Summary, glue and child views|
|sc_drop_instantiate, sc_drop_union|Conditional|Retained|Close endpoint pairs|GD17 iteration and insertion|Bounded view checks|Persistent row, scratch paths|Concretization of every pair|
|sc_region_bind_holders, sc_region_target_view|Conditional|Retained|Rank and select targets|GD16 and GD17|Bounded ranks|Mapping valid until export|Real roots and generations|
|sc_region_input_holders, sc_region_export_call|Structural|Structural|Publish substituted inputs and effects|Allocation and link checks|Actual arguments in scope|Caller arena|Alias closure and replaced-parent filter|
|sc_region_return_sources|Conditional|Retained|Set argument flags|Single-result scan or all actuals on unknown|Direct reference results|Caller boolean array|Full origin summary|
|sc_region_export_flow, sc_apply_loan_flow|Restricted, conditional respectively|Retained|Carry and age origins|GD16 intermediate replay|Allocation site domain|Persistent flow heads|General surviving support|
|sc_bstate_alloc, sc_bitset_union_with, sc_loan_assign, sc_apply_drop_transfers|GD17 row laws|Retained|Initialize and close weak edges|GD17 replay plus storage checks|Supplied valid rows|Solver-owned state|Complete row set and witness provenance|

A successful region check runs the diagnostic pass after binding persistent holders. Transfer construction copies scalar IDs from the temporary holder map. sc_check_borrows_func validates their bounds and sc_transfer_borrow_block consumes them. The needed strict implication starts with reachable executions, derives a complete current list for that execution and valid solver rows, then uses the two GD17 laws. In particular sc_region_call_inputs can extend origins using alias-triggered writes and sc_region_replaced can remove a returned parent. The collector uses summarized formal bits. Its path relation alone cannot establish that these different computations preserve every required alias. For a deeper selector the current grammar has no path for the result. General coverage cannot be inferred by dropping that case. A complete proof needs correspondence for these operations, addresses constructed inside helpers, indirect actuals, nested drops, partial moves and all enabled exit paths. No change to solver convergence or least fixed point claims follows.

The strongest historical [primitive candidate](../../../verification/primitive_registry.tsv) is w, install, clauses 7–9. An available RHS and valid slot must give initialization and origins through sc_mir_store, sc_lower_expr_impl and sc_region_store. Indirect effects and flag applicability still block promotion. Zero universal families qualify.

## Original acceptance and critical path

The invariant at 4a7ec73e36b46e404a2f17000a01dd4375c279f7 controls. No complete requirement changed status. Padding remains a completed component of 024-A1. The [inherited inventory](assumptions.tsv) records the historical subjects and required evidence.

|Package and requirement|GD17 → GD18|Remaining local or external test|
|---|---|---|
|M1, 024-B1|Strengthened partial → strengthened partial|GD-02, GD7-08 and GD-09 must supply actual root, generation and return coverage. Then GD-10 must cover enabled events and GD14-observation their future demand.|
|P2, 024-B1|Partial → partial|Use those conclusions with GD-11 and GD-13. Prove the same selected allocation, base, alignment, initialized extent, ownership and continuation in exit plans, C23 calls and native LIR. Safety MIR and backend representations are sibling constructions. GD-14 still covers optimization and linking.|
|M2, 024-A2|Strengthened partial → strengthened partial|GD-12 must exclude usable invalid storage on failed publication, nested failure and partial host progress. Retain GD11 successor validity and release before advancing.|
|P1, 024-A1/A2|Partial → partial|Prove allocation, initialization, invalidation, trap and host-call contracts through sc_rt_arena_alloc, sc_open_mode and remaining actual service paths.|
|V1, 024-A3|Partial → partial|Independently cover exhaustion and OS failures for each runtime. Separate controlled substitutions from observed OS behavior.|
|H1|Hardware blocked → hardware blocked|Same-source physical Linux AArch64, Windows x86-64, Intel and Apple Silicon macOS.|
|R1|Pending → pending|Independent external assessment and resolution of findings.|

GD16 grouped row and activation work into one optimistic milestone. GD17 separated local replacement from actual production applicability. The two missing edges in the parent demonstrate why correct endpoint arithmetic did not settle extraction. This is a more precise division of the original caller requirement. For one sustained local effort with current infrastructure, four milestones are optimistic if caller and cleanup extraction combine, followed by demand and authority, backend and runtime contracts, then failure validation and qualification. Six to seven are more defensible when root and alias coverage, cleanup, demand, lowering, runtime, failure and final verification are separable. Eight or more are possible if projection representation and recursive summary substitution require separate production changes. H1 and R1 are outside these estimates. GD19 should first establish alias-triggered caller substitution and deeper returned projections in the destructor collector and prove the resulting events at enabled cleanup cuts.

## Qualification and reproducibility

Only /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb compiled the C23 tooling with -std=c23 -Wall -Wextra -Werror and retained debug and release settings. Policy checked 212 dry-run commands, rejected ten override and two implicit-rule probes and verified 17 installed hashes. No optional benchmark was added. The collector now retains path sets until scratch teardown and revisits calls as summaries grow. No separate performance measurement was made.

Both verification/gd18.sc and verification/gd18_return.sc gave zero captured copies, two reads and one returned alias under the parent. The candidate exports one copy (31 to 30 among 45 holders), two reads and one returned alias on all five target configurations. The observer runs after scratch destruction. Native output 199299399 alone misses this discrepancy. The GD18 certificate is 23 bytes, SHA-256 1393229a1b8debcee72135f743a514c8095f81b4a7f854c14652d7bf31920c45. Replay rejected 23 truncations, 23 byte changes and seven ownership removals. The separate collector gate checked 17 operand mutations. GD8 through GD17 retained their respective 6,826, 1,324, 661, 1,415, 2,153, 637, 418, 94, 112 and 54 refusals.

The retained 4,096 graphs and 131,072 endpoint checks passed. The 919, 920, 921 and 512 input solver exports matched the retained GD16 files byte for byte. The 919 inputs retain 3,780 entries and 76,950 statements, including the six added capture and drop observations in destructor-8.sc, destructor-9.sc and surviving_trace.sc above the original 76,944. The 921 inputs gave 3,813 entries and 77,182 statements. GD12's independent 512-program table matched all 1,280 entries and 27,904 statements (298 accepted and 214 required SC0406). The older and recent allocations and final load each retained one origin. The retained GD15 trace had zero for the older object with the same final load.

All 269 decisions (136 accepted and 133 rejected) and 2,928 code generation comparisons matched. GD8 preserved 240 conflicts, 222 accepted and 114 conservative with zero missed. QEMU matched both reference backends on 60 comparisons each. Three fixed-object relinks matched. Concurrent publication passed 2,472 compiler invocations and 32 forced relinks. The first inventory preflight still expected 1,331 definitions in the separate call graph tool. Updating that denominator to include sc_drop_collect_call gave 1,332 and passed. The initial descriptor command lacked its compiler path and returned 127. The explicit Fil-C retry passed 32 occupied slots, 32 EMFILE failures, 32 reacquisitions and a final write. Stream limit replay preserved failure with empty contents, ABC at three and ABCDEFG at seven. Isolated Wine and Darwin cross-build observations remain separate from physical execution.

The proof, safety and hardware preparation commands succeeded. [Release validation](gates.json) passed all nine gates, with no omitted cases or unexpected resource outcomes. Two unsupported translations and one unsupported register allocation remain. Reporter status 1 and Make status 2 reflect missing same-source target qualification. Linux x86-64 executed locally, Linux AArch64 under QEMU, Windows x86-64 under Wine and both macOS targets were cross-built. The 51 hardware hashes and 136 payload entries passed. Their manifest digests are 2f985634c85c7058a1c5a7ce29bdadf120a1d418fa607cd8a585f39f389383f1 and f93065e53367526cd26e1caaeaf711688c8f8510059be0dcb4050c28e52d2ad0 respectively.

The [three-build comparison](reproduction.tsv) gives subject count, pairwise A–B, B–C and C–A matches and all-three matches. Two permission-preserving extractions rebuilt with Fil-C. All 224 preprocessing, 16 validator, 234 GD17 and 244 GD18 expanded inputs, 44 cross images, two lifecycle subjects, nine LIR snapshots and 200 supplemental objects and executables matched. Of 649 paths, 474 matched, 175 differed and 525 differing instances were retained. This includes 53 identical host objects of 113 and five identical expanded tools of 57. The statement-effects-c and joint-clean-c binaries differed. All GD18 certificate and storage table bytes matched. General host nondeterminism remains unresolved. All three sealed replays gave 24 successes and four expected unsupported results each. The early GD5 executable is still unavailable.

The [historical digest record](../gd17/archives.tsv) identifies the GD17 packages. The 3,533,219-byte source and 27-byte certificate were verified, along with 120 payload hashes and 51 hardware hashes. Reconstructing the 17,288,153-byte hardware archive reproduced its digest. The GD17 hardware and payload manifest digests are 90a6ff60f147f9ff48fd06007d936363c95f125cab75f098d8f1c7f26ab1906e and bf4969883f7e9b614f4d58989e08a59002b30902277908ed7d23e3713c964dfb. The original and compact GD17 review tarballs were unavailable. Their historical 13,408 and 13,409 checksums, 14,014 and 14,015 modes, detached inventory and archive identities could not be independently rechecked here.

Legacy test and pre-tag returned Make 2 with zero failures and four and three unsupported groups respectively. These cover foreign record layout (test only) and Mach-O runtime, argument and owned-array execution restrictions. Two Wine fixture launcher socket messages are retained in test.log. Fuzz replay returned 1 (Make 2) on the historical 60 exclusions. Saved-decision classification passed with zero mismatches and matched all 321 parent rows, including 261 resolved, 33 SC0024, 24 SC0226 and three SC0806. All 294 compression parity rows matched. Three independent source archives had identical bytes (3,614,593 bytes, SHA-256 aea601901f574a5d488d34f7f43933d491fe5f364e67d5be52ce89fe3ec76566).

Both [review archives](archives.tsv) reconstructed byte for byte following permission-preserving extraction. Original mode verified 13,575 checksums and 14,187 modes. Compact verified 13,576 checksums and 14,188 modes. Both verified 2,826 detached entries, the subject manifest and the packaged checksums after replay. Each replay retained 72 successful and 12 expected unsupported sealed outcomes. This was local verification. The external digest table and this final paragraph were recorded after archive construction.
