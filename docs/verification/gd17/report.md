# MSC-024 GD17 · Mathematical completion dashboard

**Partial qualification.** The checked local drop loop now derives both helper laws from the production operations. The compiler also checks holder and view bounds before consuming transfer endpoints. There is still no universal derivation that the source frontend exports the correct complete list for every destruction in every activation. An absent edge can leave a perfectly well-formed state with a missing dependency.

## Candidate

The verification branch tip was 3bb8d5d1cffce1034953da41ab4fafc65240ee08. Git confirmed the direct parent chain 8c61e71a1cc3d846ed42f0ceb35e8da1c5795a22 → 7c0429cb9a376333146246b56476fc27fb8be1a2 → 773f44491c73bf7372e464f2b2456f62051d7814 → 3bb8d5d1cffce1034953da41ab4fafc65240ee08 → b254bea7a7de7d10363275ce00ffbd206c111703. There were no extra commits on the starting verification branch. Publication history remains separate. The implementation is on verification/msc024-drop-row-validity. The validation and legacy worktrees are detached at the last commit above. See [replay](replay.md) for locations.

The production changes in borrowck.c guard holder addition, loan counts and both endpoints of every drop before solving. Region binding rejects an unrepresentable local domain and an invalid scalar slot. Drop instantiation checks owner and pointee extents before indexing. These guards abort on impossible internal dimensions or malformed rows. They do not recover from an invalid compiler state. No accepted input is known to require an intentional diagnostic change. There is an additional traversal of drop edges during loan counting. GD17 makes no throughput claim. The compiler arena object is built from its retained preprocessed source with the same flags. There was no language extension or optimizer change.

## Mathematical progress

Read [rules and soundness](rules.md) with the [actual source identities](subjects.sha256). Each row ranges over arbitrary finite structures of the indicated kind with representable dimensions. Machine-checked equations, the induction argument lifting those equations, and the semantic correspondence of the inputs have different scopes.

|Mathematical relationship|GD16 status|GD17 status|Historical assumptions|Assumptions eliminated|Remaining assumptions|Exact completion requirement|
|---|---|---|---|---|---|---|
|A1 allocation slack|Proved|Replayed|padding|Already removed|C arithmetic and checker|Closed for the two decoded call sites|
|B1 row extent and initialization|Abstract arena contract|Checked arena and solver shape derivation|row-validity, GD-01|No whole leaf|Live arena and allocator semantics|Connect arena creation and all intervening mutations through replay|
|B1 endpoint containment|Holder loop|Arbitrary-width induction and guarded indexing|GD7-08, row-validity|No whole leaf|Layout and slot inventory|Map every live reference leaf to a bound slot|
|GD-09 actual substitution|Restricted occurrence histories|Checked relational composition and conditional summary instantiation|GD14-arrival, GD-02|None|Formal effect extraction|Derive actual bindings and returned storage for every call and recursion step|
|GD-10 cleanup|Projected witnesses|Duplicate-insensitive edge insertion and weak closure|GD8-11, GD14-target|None|Summary and control events|Derive all indirect helper writes and hidden reads in order|
|local-loop origin union|Conditional helper import|Derived on the original represented row domain|helper-union, row-validity|Local union import|Independent list representation|Universal caller coverage still required|
|local-loop invalidity|Conditional helper import|Derived on the original weak drop calls|helper-assign, row-validity|Local assign import|Independent list representation|Relate selected payload to each relevant dynamic conflict|
|GD14-peer strong and weak support|Recent and older partition|Partition then weak cleanup and transpose|GD14-arrival, GD14-peer|None|Incoming and surviving occurrence coverage|Prove eligibility for projected actuals and returned aliases|
|Demand and exclusion|Conditional transpose|Arbitrary represented edge sequence|GD14-observation, GD-11|None|All future observations and descendants|Show every prohibited observation has a represented reverse path|
|M1 authority and P2 lowering|Partial|Partial|GD-12 through GD-14, ABI|None|Ownership, exit plans and backend interpretation|Join occurrence, generation, base and extent at each actual release call|

## Production refinement

[Definitions](functions.tsv) and [call graph](graph.tsv) cover 55 translation units, 1,331 definitions and 4,977 distinct call rows. The previous graph had 4,976. Structural properties rose from 108 to 111, restricted transfers from 96 to 99, conditional whole functions from 80 to 83. The independent finite execution census remains 99. No universal primitive or complete executable correspondence is claimed. Counts overlap. The three new conditional refinements are the two drop summary functions and the transfer loop. See [GD16 subjects](../gd16/subjects.sha256) for the parent implementations.

|Production function|GD16 classification|GD17 classification|Mathematical contract|Established source correspondence|Remaining helper assumptions|
|---|---|---|---|---|---|
|sc_bstate_alloc|Conditional|Conditional|Common K and initialized storage|Typed calloc loops, arena suffix and array exchange|Host allocation, active arena and valid lifetime|
|sc_region_bind_holders|Conditional|Conditional|Every nonzero slot has a persistent index|Sentinel and local loops with subtraction guard|Complete layouts and incoming range semantics|
|sc_drop_instantiate|Unclassified|Conditional|Saturate in-range summary copies|Direct and indirect selection, same member correlation, coarse rank and sticky growth|sc_drop_collect, actual view semantics and stable environment|
|sc_drop_union|Unclassified|Conditional|Export pair once and join region state|Search, prepend, write recording call and union|Live export context, sc_region_record_write effects|
|sc_bitset_union_with|Conditional|Conditional|OR and exact growth|Arbitrary word position, empty and identical rows|Physical domain at non-drop callers|
|sc_loan_assign|Conditional|Conditional|Copy invalidity witness on first failure|Self, reset and weak branches, payload operands|Strong destination eligibility outside drop|
|sc_apply_drop_transfers|Unclassified|Conditional|Least weak closure on given graph|Decoded sweep, word change and diagnostic propagation|Complete live edge input and state provenance|
|sc_region_target_view|Conditional|Conditional|May destination selection|GD16 view dispatch|Root and projection coverage|
|sc_region_export_flow|Restricted|Restricted|Origin transport|GD16 allocation aging|Other forms of substitution|
|sc_apply_loan_flow|Conditional|Conditional|Copy and replacement|GD16 frozen sources and aging|Eligibility for all possible concrete occurrences|

## Assumption accounting

The [original graph](../gd10/dependencies.tsv) declares helper-union as “bitset union reports exact growth” and helper-assign as “weak invalidity propagation”. Both entered at 15e53f57a046261196d229ae878c655edea37d02. The sole immediate consumer of each is local-loop. The other 14 consumers of each are transport, demand, prefix, M1, P2, V1, 024-B1, 024-A1, 024-A2, 024-A3, H1, R1, MSC-024 and qualification. The graph counts reachable pairs, not the number of possible traversal sequences.

|Indexed relationship|GD15|GD16|GD17 local derivation graph|
|---|---:|---:|---:|
|padding|Conditional|Discharged|Discharged|
|helper-union|Conditional|Conditional|Derived for local-loop|
|helper-assign|Conditional|Conditional|Derived for local-loop|
|Remaining internal helper or arithmetic imports|3|2|0|
|Replaced indexed imports including padding|0|1|3|
|Active inherited leaves|28|27|25|
|Direct edges|154|153|151|
|Transitive pairs|1,030|1,018|988|

**Scope of discharge.** The [gate output](dependencies.tsv) computes the graph after inlining the two laws under the original, separate row-validity node. It verifies the identities, sole consumers, original closure and absence of cycles there. GD17 removes two local imports and 30 reachable pairs. Padding's 12 pairs stay removed. No new indexed premise was added. The [32-entry inventory](assumptions.tsv) retains the 28 historical leaves and four additional GD14 conditions. There are 22 overlapping production and extraction entries, four indexed trust entries (GD-01, T12-C, T12-S, decoder12), the checker implementations, one grouped OS contract, four physical targets and one external review.

For the stricter end-to-end acceptance test requiring every caller premise independently proved, **only padding is unconditionally closed**. The two helper eliminations are conditional at that level. The conservative ledger therefore retains two obligations, 27 leaves, 153 edges and 1,018 pairs as in [GD16](../gd16/dependencies.tsv). Net unrestricted reduction is zero. The [discharge ledger](discharge.tsv) supplies substitutions and residuals. No additional restricted result counts as full elimination. Neither the graph nor the mutation checks establish an exhaustive transitive semantic audit. In particular they cannot discover every implicit contract in arbitrary C. This distinction prevents treating an unchanged input obligation as a successful producer proof.

## Original acceptance and remaining work

The controlling invariant is [MSC-024](../../SAFETY_INVARIANTS.md) at 4a7ec73e36b46e404a2f17000a01dd4375c279f7. None of the four entire requirements changed to complete. A1 covers allocation, initialization, invalidation, traps and host calls. A2 excludes usable invalid storage after failure. A3 requires independent per-runtime exhaustion and OS failures. B1 requires the lowered callers to meet the contracts.

|Package|GD16 → GD17|Remaining condition and smallest next step|
|---|---|---|
|M1, B1|Strengthened partial → strengthened partial|Show that every reachable drop cell belongs to the live export arena from initial empty MIR lists through replay. Prove the owner view maps each formal leaf to every required actual generation.|
|P2, B1|Partial → partial|Derive all cleanup events before connecting exit-plan selection to the same logical allocation and physical extent in both backend constructions.|
|M2, A2|Strengthened partial → strengthened partial|Complete failure composition for nested cleanup, publication and partial host progress. Preserve the finite chain proof requiring release before successor commit.|
|P1, A1/A2|Partial → partial|Complete sc_rt_arena_alloc and sc_open_mode helper and service-result contracts plus terminal continuation at the actual call sites.|
|V1, A3|Partial → partial|Close remaining genuine per-runtime failure observations. Keep controlled substitutions separate from kernel results.|
|H1|Blocked → blocked|Collect same-source physical evidence on Linux AArch64, Windows x86-64 and both macOS architectures.|
|R1|Pending → pending|Obtain independent assessment and resolve findings.|

**GD18 priority.** Start from sc_drop_collect_stmt. Its direct grammar processes moves and REF_COPY, REF_LOAD and REF_STORE. Prove how caller-specific effects of nested destructor helpers, returned aliases and deferred operations enter this grammar or reach an equivalent consumer. In sc_region_drop_reads, a coarse layout or incompatible self summary bypasses precise instantiation. Prove a conservative substitute for every required write and read. Include flags, partial and temporary destruction, return, break, continue, normal and terminal exits. Preserve capture of the old value, installation of the replacement, then destruction of the capture. General root membership, parameter binding, generation preservation and descendant demand are necessary before absence of represented demand implies actual exclusion. No assumption of release authority or runtime argument validity bridges these steps.

The original [primitive family](../../../verification/primitive_registry.tsv) w (install, clauses 7, 8, 9) requires an available RHS and valid slot to establish initialization and origins through sc_mir_store, sc_lower_expr_impl and sc_region_store. The drop edge theorem covers transported origins. Indirect writes and flag correspondence remain. Family d still needs root and address companions, and g and x need complete scope plans and caller resumption. The registry has no standalone family for one successful OR loop.

The local critical path has six separable packages. They cover producer lifetimes and complete root projections, call and return substitution, cleanup event extraction and eligibility, demand and release authority, actual lowered arguments, and runtime failure composition with per-runtime validation. The first four depend on the preceding representation, lowering needs authority, and runtime work can proceed independently. A final clean reproduction is required on the resulting commit. An optimistic four milestones combines the first two, combines extraction with demand, and runs runtime work alongside lowering before qualification. Six to seven is more defensible with one substantial package per milestone. Eight or more allows separate iterations for indirect effects, recursion and backend discrepancies. These are planning estimates based on the depth of the remaining dependencies, excluding physical availability and external assessment.

## Exact-candidate verification

Only /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb compiled C23 with -std=c23 -Wall -Wextra -Werror and the retained release and debug settings. The policy inspected 208 commands, rejected ten overrides and two implicit rules, and matched all 17 component hashes. The development build first exposed an unwanted instrumentation define on the row harness. The corrected target uses the ordinary production branches. An initial decoder signature matched two blocks and was refined before the implementation commit.

The 27-byte GD17 object has SHA-256 84d70c30e740ab569911747fdb7fe8ad54e28fb6451784fbd6c4338a1b30548d. All 54 malformed or truncated variants were refused. The GD8–GD16 campaigns retain 6,826, 1,324, 661, 1,415, 2,153, 637, 418, 94 and 112 refusals respectively. In particular the 56-byte GD16 witness retained 7969f19ef9f4d9a77a41cd59cc33f9e15f4e19e66fa503202f1da0981a52f25a. The 209-byte GD14 and 47-byte GD15 witnesses are in subjects.sha256. The historical 252 coordinate valuations support the proof separately.

The 4,096-graph campaign with 131,072 endpoint holder checks and the intermediate production export were retained. An early observer ran before 140 generated inputs were available. Both premature outputs remain in build/final/solver. After all inputs existed, comparison with GD16 matched byte for byte for 919, 920 and 921 inputs and the independent 512-input corpus. The 919 inputs retain 3,780 entries and 76,950 observations, six more than 76,944 before GD14. These are the added transfer and drop for destructor-8.sc, destructor-9.sc and surviving_trace.sc. The 921-input run has 3,813 entries and 77,182 statement boundaries. The 512 inputs produced 298 acceptances and 214 required SC0406 rejections across 1,280 entries and 27,904 boundaries. Diagnostic counts can exceed subject counts. The older allocation retained one origin, the recent allocation one and the final load one. The retained GD15 comparison has zero for the older allocation with the same final count.

All 269 decisions matched (136 accepted and 133 rejected), as did 2,928 code generation comparisons. GD8 retained 240 conflicts, 222 acceptances, 114 conservative rejections and zero missed conflicts. Supplemental QEMU parity passed 60 comparisons against each reference backend. Three forced fixed-object links matched the candidate. The separate concurrent publication check recorded 2,472 invocations across 32 forced relinks.

The controlled stream limits retained empty output on zero-byte failure, ABC at three bytes and ABCDEFG at seven. The descriptor exercise observed 32 occupied slots, 32 isolated failures, 32 reacquisitions and a subsequent successful write. The GD13 interpreter coverage remains 40 normal paths, 640 terminal paths, 230 recurrences and 139,800 steps. Supplemental Wine observations used isolated prefixes and /usr/bin/wine. Linux x86-64 ran physically, Linux AArch64 under QEMU, Windows x86-64 under Wine and both macOS targets as cross-builds only.

The proof, safety and hardware preparation commands returned 0. The [release report](gates.json) records a clean implementation, all nine gates passing, zero omissions and no unexpected resource limits. Two production translations and one register allocation remain unsupported. The release reporter explicitly returns 1 pending same-source target qualification, giving Make status 2. Independent assessment remains outstanding.

## Reproduction

All three sealed trees replayed with 24 successes and four expected unsupported outcomes each. The [comparison table](reproduction.tsv) lists subject count followed by A–B, B–C, C–A and all-three matches. All 234 expanded inputs, 224 preprocessing comparisons, 16 validator subjects, 44 cross programs, nine LIR snapshots, two lifecycle images and 200 supplemental repeats agreed. Across 633 paths, 456 matched and 177 differed. The three untouched snapshots retain 531 differing instances, including host executables gd17_source and gd17_rows. The GD17 proof and graph agreed. Only 50 of 113 host objects, four of 54 historical tools and four of 57 expanded tools matched in all builds. Fil-C host compilation remains nondeterministic. No binary normalization or stripping was applied. The missing early GD5 executable remains unavailable.

The GD16 source, both reviews and hardware payload matched their historical sizes and SHA-256 identities. The original and compact extractions verified 13,265 and 13,266 checksums, with 13,869 and 13,870 mode entries. GD17 hardware preparation verified 51 hardware subjects and 120 payload entries, including the row proof and observation template. See [the replay guide](replay.md) for all paths.

## Exact legacy and distribution results

Test and pre-tag each returned Make status 2 with zero failures and respectively four and three unsupported groups under the retained Fil-C record-layout and Mach-O execution restrictions. The test log also preserves two fixture launcher socket messages. Fuzz replay returned 1 (Make 2) on the 60 excluded encodings. The independent saved-decision target returned 0 with all 321 classifications identical to GD16, including 261 encoded cases, 33 SC0024, 24 SC0226 and three SC0806. The 294 compression comparisons were identical. Three independent distributions from the implementation, legacy and validation worktrees were byte-identical at 3,533,219 bytes with SHA-256 ef8e9251b3d2bc691997db7dab3ae058a442fc6d89ba8657b39b86cacb5c9b74. The table in archives.tsv is extended outside the archive after reconstruction to avoid self-reference.

## Review evidence

Both [archives](archives.tsv) reconstructed byte for byte from their own permission-preserving clean extractions. Original mode verified 13,408 checksums and 14,014 mode entries. Compact mode verified 13,409 checksums and 14,015 mode entries. Each replay independently produced 72 successes and 12 expected unsupported sealed outcomes, passed the GD17 and historical checks, and reverified the original checksums and detached comparison trees. The reviews were local. R1 remains pending. The original-mode and compact package manifests include the implementation, its source distribution, the hardware package, the development attempts, and the final validation logs.

The two local helper laws are reusable on any represented row satisfying the original local-loop domain. For qualification the unresolved producer chain is the critical distinction. In particular a local replay cannot discharge the global event-to-row relationship in GD-10. No production source census count, finite test or archived result is used as a substitute for that inference.
