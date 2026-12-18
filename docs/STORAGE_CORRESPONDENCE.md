# MSC-024 storage correspondence at e804788

The [origin extension](ORIGIN_COMPLETENESS.md) adds leaf transfer before ordinary dispatch and call rows inside CALL. The following baseline describes the preceding revision.

The result is conditional inclusion at every reachable finite prefix. It is useful even for a nonterminating loop. It does not establish that all source programs produce faithful events. See [dependencies and qualification](verification/storage-dependencies.tsv), [production inventory](verification/storage-function-inventory.tsv), [block equations](BLOCK_TRANSFER.md) and [loan semantics](LOAN_AUTHORITY.md).

## Independent operational domain

A state consists of a control point and call stack, live allocation table, typed object tree, initialized and owned leaves, reference values, dynamic loans, cleanup stack and trace. Allocate a fresh serial a with region r and generation g, capacity n and aligned base p. Storage identity is (a,g). A live object additionally has a construction serial and typed path. Replacement changes that serial even within the same allocation. A stack activation, temporary or argument binding has its own identity. Copying a reference copies its target descriptor, never its holder's address. A descriptor records allocation, epoch, object, offset, extent, mode, loan and permitted region. A concrete branch chooses one origin. Calls bind evaluated descriptors and a returned value retains its actual admissible origin.

Offsets are natural numbers. A view [u,v) requires 0 ≤ u ≤ v ≤ n. A physical byte belongs iff u ≤ x < v, in that allocation and epoch. Intersection is symmetric and requires both nonempty, u₁ < v₂ and u₂ < v₁. Equal nonempty intervals intersect, adjacent intervals do not. Empty views still carry lifetime and release obligations. For field offset or subslice displacement d and count m at stride s, require d ≤ v−u and m·s ≤ v−u−d. Add d to u and then m·s. For a machine endpoint limit M require p+n ≤ M before absolute addressing. Check multiplication by division when s>0. Stride zero contributes no bytes and does not authorize a typed access. Scalar access requires the target layout's size, alignment and initialization and the right to read or write. Indices require in-range element selection even if the byte arithmetic fits. No assumption about padding as separate fields. Distinct simultaneously live allocations have nonoverlapping occupied storage. Reset ends the old generation, free or exit ends lifetime. Reuse of an address does not revive a reference.

Interpret a root by looking up the current activation and binding. A dereference follows the descriptor after lifetime and mode checks. Project fields by layout, arrays and slices by checked element offsets, and nested paths by composition. Paths compose because each successive child is contained in its parent and offsets add. Whole objects contain their leaves. Logical equality requires the same object and path. Distinct aliases can have equal extents. Captures and results use the descriptor at the evaluation point. Uninitialized leaves have storage but no readable value. A move transfers ownership and consumes the source obligation. A take leaves the specified empty value. A trap has no normal successor.

## Overlap and its limits

ScMirPlace has a local, up to eight field ordinals, index and dereference markers and a separate persistent ref_path. The borrow comparator in src/mir/mir.h compares valid equal roots and only the shorter field prefix. The region checker follows the full path parent first. Numeric indices are coarsened to element views. A slice descriptor is distinct from its backing. No inequality of declarations is physical separation evidence.

For a direct access require a common canonical root whenever storage can be shared. For an ancestor root comparison require the same correspondence for that root. Along either path require aligned field levels and disjoint layout for divergent ordinals. If two descendants share byte x and the first divergent siblings are ordered left then right, sum right.lo−left.hi, left.hi−leftChild.hi, rightChild.lo−right.lo, leftChild.hi−x−1 and x−rightChild.lo. These nonnegative quantities sum to −1. Reverse the names for the other order. Thus no divergence is possible. Induction on matched fields gives prefix agreement up to exhaustion, including truncation. Conversely a split with these premises proves disjointness. Exact overlap follows for nonempty whole subtrees on the same path without erased projections. Prefix agreement alone allows disjoint indices, slices and shortened paths.

For indirect access require a represented common ancestor site in the access holder or a covering ancestor root. sc_ancestor_conflict uses the former for dereferenced accesses with an ancestry intersection and the latter even if the intersection check fails. Different holders with a represented intersection can thus conflict without comparing their field ordinals. Same-holder field comparisons still require aligned levels. These witness conditions are independent obligations on origin construction. Missing roots, arbitrary pointers in aggregates, shifted slices, union overlap and unknown cross-holder relationships cannot be discharged by sc_place_conflicts. SC_REGION_UNKNOWN in the region analysis is not a universal borrow loan. In particular do not apply the split rule to union arms or assume a region check supplies a holder bit. The implementation retains existing conservative comparisons for represented coarse views. General coverage remains open.

## Simulation

Let C(q) be the union of states reached by any finite execution from a legal entry to q. Interpret each concrete holder by its current issue site, parent history by positive-length pairs of sites, invalidity by a bit and each reference leaf by the possible region origins of its target. Parameter placeholders stand for incoming descriptors under the call contract. Map each dynamic issue to the statement's static number. Alpha unions these facts over C. Gamma contains all states whose projected facts are included in a given tuple, subject to the storage and event contracts above. Order is componentwise inclusion with empty bottom and union join. Provenance, diagnostic selection and iteration counters are absent. Initialization and ownership remain separate predicates provided by move and cleanup analysis.

1. At entry no local loans have issued. Include required incoming parameter sites and origin facts. The zero-issue fast path relies on region and argument contracts.
2. Issue creates a fresh dynamic loan with mode no stronger than permitted. A child records its actual parent and inherits the parent's ancestors. Given a represented parent bit and an older edge, sc_extend_ancestry unions both into the site row. Induction on dynamic depth preserves every ancestor. Reissue replaces the holder, resets its invalidity and preserves unrelated holders. Static cycles add possibilities without making dynamic ancestry cyclic. Copy transfers the old source including invalidity. Interference before replacement is still observable.
3. A precise strong assignment requires a definitely selected singleton destination, with stable source. A may-store leaves every other possible target unchanged, so union old and new per leaf. A load through several origins includes the selected one by the load prefix lemma below. A set of origins cannot stand in for a set of loans unless the corresponding holder witnesses are supplied.
4. On a nonexcluded holder conflict, write or mutable nonreserved read sets invalidity. Reservation permits shared observation before activation. Reporting tests the holder at use. The overlap lemma and positive membership preserve the concrete bad bit under a represented conflict. A new binding can kill that bit. This argument covers holder-relative invalidation, not every mode of an implicit call effect.
5. The empty sequence is identity. Given representation after i events, the next event's lemma supplies it after i+1. Apply the [block theorem](BLOCK_TRANSFER.md) at the end. Each reachable successor includes that output by union. The same inclusion at a back edge is the loop induction step. For if, switch, fallthrough, jump, break, continue, early return and scope cleanup require the corresponding edge and ordered cleanup events. A terminal edge ends the induction. The finite ascending solver on syntactic blocks supplies a closed solution under the previous monotonicity assumptions. Path induction needs only closure and an entry bound. Each C(q) therefore lies in gamma at the stable prefix. The solver's conditional least solution of its own equations can include infeasible combinations and unreachable issuances. No distributivity or equality with collecting semantics follows.
6. Concrete demand is a finite future path to a relevant use before replacement, following copies, returned values and demanded descendants. Reverse induction starts at use, propagates surviving demand across nondefinitions and routes demanded destinations to their snapshot sources. Union admits each predecessor witness, including on an infinite execution with a finite use. For each represented path an invalidation followed by such a use must be observed provided the use is reported or invalidity is carried to a reported holder. This is conditional on the complete use and kill relation, including destructor and deferred reads. The independent backward checker is not a production backward solver.

### Authority, calls and cleanup

Let V require current allocation, epoch, region, initialization, ownership support, permitted operation and no permanent invalidation. For a parent operation fold OR over demanded overlapping descendants whose mode is incompatible (write or exclusive child, with the production reservation exception). The empty fold is false. Adding a child changes the blocker to rest OR childConflict. Removing that child permits an operation exactly when V still holds and rest is false. This is an availability predicate on a concrete history. There is no production restoration flag. A parent operation can instead invalidate a child whose future use would be diagnosed. No use means no such diagnostic. Permanent invalidity, suspension and region termination are different conditions. The local truth table checks this fold and the last dependent release guard. Determining the complete descendant and use sets remains conditional.

Apply sc_region_call and the [block call ordering](BLOCK_TRANSFER.md) separately. Evaluate actuals left to right, observe and activate reservations in argument order, apply implicit continuation effects, collect return origins before replacing the result binding. A selected return origin i contributes the actual's old descriptor because the argument snapshot precedes replacement. Union over possible returns contains that choice. For mutable outputs use the production ordered substitutions from a snapshot, retaining successive strong overrides for collisions. Weak destinations retain prior members. Recursive summary inclusion requires monotone positive equations on a finite inventory and adequate initial and opaque contracts. Convergence alone says nothing about missing effects. Complete derivation of summaries, escape behavior and arbitrary recursive or external effects remain open.

Move analysis must supply initialized leaves, ownership and matching drop flags at each normal cleanup. Guarded destruction requires a valid owned initialized obligation and live storage for its entire effect. Capture the previous value, store the replacement, destroy the captured previous value. Induct on the exit plan, removing the current obligation only after its effect finishes and preserving remaining descriptor validity. End the arena after dependent obligations. Trap prefixes carry no promise of normal completion. An arbitrary destructor might use an unrecorded alias, so require explicit read, write, release and termination contracts. Project away analysis-only loans, retaining ordered memory, cleanup, arena and return observations. Checked AST projects separately to safety MIR and native LIR. Only where those projections agree can existing restricted LIR optimization, allocation and machine observations be reused. The storage lemma does not certify either emitter.

## Event audit

Each kind below has the exact SC_MIR_ prefix. Read each row together with the same row of the [25-kind matrix](BLOCK_TRANSFER.md#mir-operation-matrix) for abstract updates, exclusions and diagnostic order. Unmentioned components are preserved in the borrow projection. The last twelve rows are borrow identities. Their concrete obligations still apply.

|Kind|Concrete effect and condition needed for simulation|
|---|---|
|BORROW|Create descriptor, issue child or root, require legal mode and recorded site and parent.|
|COPY_BORROW|Replace with old binding, preserve target, carry invalidity.|
|REF|Address, copy, zero, load, store or observe reference leaves. Require region view and companion holder effects where live loans change.|
|ARENA_EXIT|Expire matching direct and inherited descriptors after dependent cleanup.|
|READ_PLACE|Read initialized bytes, require overlap witness for incompatible child.|
|WRITE_PLACE|Mutate bytes, require same witness and origin write when reference-bearing.|
|MOVE|Consume source ownership, require destination and move/flag events.|
|TAKE|Extract value and store empty, require null and region effects.|
|DROP|Consume obligation, require destructor effects and release order.|
|DEREF_READ|Use live descriptor and read its target, require holder observation and projected access.|
|DEREF_WRITE|Use writable descriptor, require target mutation and indirect origin updates.|
|CALL|Ordered argument and result effects as above, require supplied summaries.|
|RETURN_VAL|Observe value and escape, require region and exit-plan checks.|
|INIT|Set initialization facts, require distinct reference issuance or copy.|
|NULL_CHECK|Observe nullability or stop. Operand evaluation separate.|
|ASSUME_NONNULL|Restrict successor without changing binding.|
|ASSUME_NULL|Restrict opposite successor.|
|TAG_CHECK|Inspect discriminant or stop, require access event for payload read.|
|ASSUME_TAG|Refine edge knowledge only.|
|RESET_TAG|Forget variant, require independent storage write.|
|ARENA_ENTER|Create region, require independent allocation events.|
|ARENA_RESET|Advance epoch, require region invalidation of all older descriptors.|
|ARENA_FREE|End storage, require region effects and prior release checks.|
|BOUNDS_CHECK|Check index or stop, require separate element access.|
|NONNULL_STORE|Check restriction, require separate write and reference transfer.|

sc_lower_expr_impl now routes named nonunion pointer member reads through sc_named_field_read, sc_ref_projected_place and sc_ref_place_impl. The holder is checked, access projected and DEREF_READ emitted before a reference-bearing result is loaded. sc_extract_place_impl supplies the short path. This fixes stale nested reads and overbroad sibling reads for arrow and explicit star. sc_lower_stmt_impl and expression lowering still owe general path, evaluation, temporary, branch, call and cleanup event completeness. No new holder representation is assumed for untracked values.

## Conditional whole-body judgments

Revision e80478866d5fcd2a4930605482c8ac69dfa8bbf0. Run make verify-alias-correspondence. Release preprocessed SHA-256 values below bind the source, not the mathematical conclusions.

* L is src/mir/lower.c including mir.h, 9fc8769ad999cc7deffe503e7d602cae6988672c621d80c4925d7c01050d41a8
* R is src/check/regionck.c, 507f57da7a2d1f836a2cf14eed96adc54743a75c090ed30a3c716f1af71128b4
* B is src/check/borrowck.c, 06d6b9f008c51b03321462f98d213f34da890d979936a1f743fbfb572c76bfc8

Assume valid typed acyclic syntax and paths, adequate stack and arena, fresh aligned allocations, valid table indices, representable offsets and loop counts, initialized canonical equal-length bitsets, separated scratch and stable sources. No shifted overlapping copies. All effects below are limited to the stated result, arena allocation, scratch or destination. The judgments use exact preprocessed bodies, machine-checked local obligations and written induction. They assume C evaluation, helper contracts and the correspondence of the reader's rule templates to C. They are not mechanized C executions.

|Subject and clients|Conditional result and proof rule|
|---|---|
|L mir.h 31 sc_place_local, MIR construction and borrow inventory|Initializer gives requested local with empty path and all other fields zero by aggregate initialization. Sentinel remains a sentinel.|
|L 440 sc_ref_project, sc_ref_member and projection building|Fresh node points to unchanged previous tail, index flag OR element, other fields unchanged. Induct on append count.|
|L 571 sc_named_field_read, sc_lower_expr_impl|Each loop iteration strips one checked ordinary struct member. Reject nonstruct, union and tagged union. Accept named arrow or named explicit star endpoint exactly when sc_extract_place succeeds with in-range local and nonempty prefix. Output only relied on on success.|
|R 201 sc_region_child, sc_region_project, sc_region_address_object and sc_region_fill_parameter|Null unchanged, coarse or nonarray element weak, array selects child zero, invalid ordinal empty. Otherwise add layout offsets and propagate weak through element and union. Require layout coverage.|
|R 224 sc_region_project, sc_region_local_view and sc_region_target_view|Null path identity, parent first then child. Induct on decreasing parent length, sticky weakness for valid nonempty descendants.|
|R 261 sc_region_width, region transfer helpers|Null layout zero, else allocated leaf count. This counts origin slots, not bytes.|
|R 467 sc_region_copy, writes and call effects|Self unchanged, otherwise memcpy distinct word ranges. Equal padding and word count give identical member sets including empty sets under valid memory contract.|
|R 512 sc_region_write_values, sc_region_load, sc_region_store and sc_region_transfer|Zero width no effect. On unequal nonzero widths accumulate the union of exactly the source prefix before writing. Otherwise select corresponding leaf or stable fallback. Processed destination prefix equals replacement or old union value for either weakness flag. Suffix unchanged. Terminate by remaining slot counts.|
|R 627 sc_region_load, sc_region_transfer|Direct write uses local view with static or unknown fallback. Indirect destination must be fresh and separate from address and all backing leaves. Clear prefix then accumulate the union for selected nonnull origins. Use projected backing if nonempty, otherwise retain parameter/static identity or unknown for each leaf. Induct on remaining origin and slot counts. Require sc_region_pointer and target view coverage.|

B retains the previous sc_extend_ancestry, sc_ancestor_conflict, sc_ancestor_in_region, sc_invalidate_conflicting and sc_report_if_invalid dependencies. See the [production block dependency graph](BLOCK_TRANSFER.md#dependencies-and-judgments). Reusing these results requires actual site, region and mode witnesses.

### Proof boundary

verification/storage_rules.h reuses the affine consequence kernel and source reader. It checks separation, representable projections, per-bit inclusion for updates, invalidation, join and demand, ancestry extension, blocker removal and load prefix accumulation. Booleans stand for arbitrary single witnesses. Lifting to sets uses pointwise inclusion. alias_bridge excludes divergent overlapping aligned siblings using the affine result, with the alignment and origin class supplied as premises. Five omitted inequalities and eight wrong operators, events or inference variants are rejected. The kernel, extraction and decoding, explicit rule selection and lifting argument remain trusted. The induction over arbitrary source executions is written and conditional. verification/storage_collect.h independently explores a finite quotient with branch choices, reissue, copy, read, back edge and return. Its 41 points and 61 checks are bounded observations. verification/storage_cases.h checks actual source decisions and selected ordered MIR events. Neither establishes general event completeness.
