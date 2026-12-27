# MSC-024 production block and caller composition

The [surviving-effects extension](SURVIVING_EFFECTS.md) composes represented DROP writes with the earlier ancestry and block rules. The 25-kind classification is unchanged.

Implementation ace89846cb1a2afabeb0b563b7715ad11f5b1759. Read with the [state definitions and earlier source judgments](BORROW_REFINEMENT.md), [Q6](SPEC.md), [loan authority](LOAN_AUTHORITY.md), [semantic preservation](SEMANTIC_PRESERVATION.md) and [measured results](verification/ace8984.md). This argument concerns the borrow projection of well-formed MIR. It makes no blanket claim about the accuracy of lowering or the correctness of every region summary.

## Production subjects and replay

Run make -j6 verify-proofs. For the combined source check use the following command from a built tree.

```text
build/tests/check_validator_input --borrow-transfer build/obj-release/selfhost/bitset_sc.i build/obj-release/common/bitset_host.i build/obj-release/common/bitset.i build/obj-release/check/borrowck.i build/obj-release/check/regionck.i
```

| Subject | Release preprocessed SHA-256 |
|---|---|
| src/common/bitset.c | 143ef0b26aca5993f150e5b6e8e767482abef53fb1a47c6194d1e8dc57b4985e |
| src/check/borrowck.c | 06d6b9f008c51b03321462f98d213f34da890d979936a1f743fbfb572c76bfc8 |
| src/check/regionck.c | 507f57da7a2d1f836a2cf14eed96adc54743a75c090ed30a3c716f1af71128b4 |

Since self-hosting stage 7 the rows for `src/common/bitset.c` hold for `src/common/bitset.sc` and `src/common/bitset_host.c`, whose `.i` files the check reads and the release objects are compiled from. `bitset.c` is in stage 0 only, and the third argument above is its `.i` file, which the check must refuse. A loop over the slice length replaces the `memset` call. [Stage 7](SELF_HOSTING_ASSESSMENT.md#stage-7-the-bit-sets)

The compiler uses those .i inputs for its release objects. The proof chain combines exact restricted C syntax in ownership_source_rules.h, operator and prefix proofs in loan_state_rules.h, borrow_transfer_rules.h and borrow_solver_rules.h, and composition in borrow_block_rules.h. The release objects are never called by this source reader. Bounded probes in ownership_test.c include production definitions separately.

### Dependencies and judgments

Rows below specify the new conditional whole-source results. Line numbers are definition starts for this revision. All five have separate execution evidence. Existing source judgments are imported at their documented domains. The [inventory](verification/block-function-inventory.tsv) classifies dependencies outside the five.

| Definition | Specification and dependency |
|---|---|
| src/common/bitset.c:27 sc_bitset_clear_all | For a writable canonical descriptor, leave dimensions unchanged and empty the represented set. Zero words skip the call. Requires the memset byte contract. |
| src/common/bitset.c:33 sc_bitset_set | Insert the supplied ID if in range. Otherwise identity. Equal quotient selects one word and the shift selects exactly the residue. All other words and padding survive. Neither helper has a source loop. |
| src/check/borrowck.c:216 sc_transfer_borrow_block | Under the state and map domain below, return exactly ancestry gain, perform the ordered fold and append the specified diagnostics. Uses the two helpers, sc_bitset_test, sc_bitset_union_with, sc_extend_ancestry, sc_ancestor_in_region, sc_invalidate_conflicting and sc_report_if_invalid. Place construction and mode classification are contracts. |
| src/check/borrowck.c:411 sc_check_borrows_func | Given immutable descriptors and writable fresh arena space, skip the empty cases or construct the dense site inventory, seed parameters, solve and emit the stable block diagnostics in index order. Uses sc_bitset_new, sc_bitset_set, sc_bstate_alloc, sc_bstate_copy, sc_solve_borrow_states and the preceding block rule. |
| src/check/borrowck.c:490 sc_check_borrows | Given a valid program, arena and sink, run sc_check_regions before all local visits, then accept exactly on region success and absence of errors. Requires terminating annotation, lifetime and cumulative diagnostic contracts. |

The prior solver at line 388 uses sc_bstate_join, sc_bstate_copy, sc_bstate_equals and the new block result. The conflict fold uses sc_place_conflicts, sc_ancestor_conflict, sc_bitset_intersects and membership. Allocation uses sc_words_for_bits and sc_bitset_new. The region boundary consists of sc_check_regions (token pattern only), sc_region_solve (restricted transfers and finite observations), sc_region_return_sources (conditional source proof) and the summary builder and callee lookup contracts. The frontend driver pass_borrows is outside the source theorem. Its result is one input to frontend acceptance. The native layout helpers from the earlier twenty are independent of the solver.

## State and domain

Fix ordered MIR arrays, valid edges and operand guards, static callee types, issue descriptors, field paths and regions. Every array access permitted by the code is in range. Counts and byte extents fit their types, including K+63 for K loans. Reference parameters and argument maps have valid types. Returned masks occur only on calls with valid result holders, argument arrays and ref_args. Missing nonissue IDs use UINT32_MAX. Live objects are initialized and aligned, with successful disjoint zero allocation and stable descriptor pointers. Zero-size arrays need no dereference. The storage and diagnostic APIs preserve their frame contracts. The abstract solver ignores diagnostic provenance.

Write L[h] for held sites, I[h] for invalidity and A[d] for the optional ancestry row. Use inclusion on L,A and false ≤ true on I. A missing row is fixed empty. Each holder has an arena marker, span and reason copied with its invalidity but consulted only when invalid. Loan identities, places, modes, two-phase status and arena binders are immutable. Only the populated ancestry words mutate. A dynamic occurrence projects to its static statement site or parameter. Loops and joins can create positive cycles and combine distinct dynamic ancestors.

Let U(h) observe a valid-index holder by reporting its invalid bit using the earlier source judgment. A null sink erases this event. Let F(x,w,h) mark every holder other than h with a held conflicting loan and either write mode w or mutable unreserved loan. Use the earlier direct or ancestor conflict relation, including indirect intersection. The first mark records ordinary provenance. Let E(d,P) extend A[d] by P and the populated rows of its members. Let B(h,d) replace L[h] by {d} and set I[h] false. Old provenance may be stale while invalidity is false. These operations require only their designated rows and guards. All unmentioned components, including unrelated holders, are framed. None writes the independent initialization or move state.

## MIR operation matrix

Names omit SC_MIR_. Each row is one statement's ordered postcondition on this projection. The final column identifies the necessary companion effect or assumption. A dash as the skipped holder means no exclusion. Source and destination below refer to the operands selected by production. Invalid local observations are silent. Empty blocks have no effects.

| Kind | Reads and updates, including diagnostics | Companion obligation |
|---|---|---|
| BORROW | Missing ID exits. For a populated derived row and valid source, E from old source holdings then U(source). Unless reserved, F(place,mutable,destination). B on valid destination. | Source available, destination initialized, legal mode. |
| COPY_BORROW | Distinct valid locals copy source L,I and all provenance to destination. Otherwise identity. | Value copy and region equality. |
| REF | COPY executes COPY_BORROW. ADDRESS, LOAD, STORE, USE and ZERO leave holder rows unchanged. | Region operations implement these flows. Indirect coverage remains a premise. |
| ARENA_EXIT | Scan each valid holder for direct or ancestral binder match. First witness sets I and arena provenance. | Epoch ends. No immediate report. |
| READ_PLACE | F(source,false,–). | Initialized access. |
| WRITE_PLACE | F(destination,true,–). | Initialization and replacement effects separately checked. |
| MOVE | F(source,true,–). | Ownership transfer and source consumption. |
| TAKE | F(source,true,–). | Source null replacement and destination ownership. |
| DROP | Check each exported drop_reads holder for prior invalidity, then F(destination,true,–). | Guard, leaf state and [destructor contract](DESTRUCTOR_EFFECTS.md). |
| DEREF_READ | On projected access F(source,false,source holder), then U(source holder) even without projection. | Valid reference and pointee. |
| DEREF_WRITE | On projected access F(destination,true,destination holder), then U(destination holder). | Mutable authority and storage validity. |
| CALL | Observe and activate, apply continuation conflicts, then extend and bind returned reference as below. | Argument and result type, mode, lifetime and effect contracts. |
| RETURN_VAL | U(source). | Escape, ownership and exit obligations. |
| INIT | Identity. | Initialization facts are tracked by move analysis. A binding needs its own event. |
| NULL_CHECK | Identity. | Nullability observation creates no binding. |
| ASSUME_NONNULL | Identity. | Edge refinement belongs to flow analysis. |
| ASSUME_NULL | Identity. | Same, with opposite polarity. |
| TAG_CHECK | Identity. | Variant check only. |
| ASSUME_TAG | Identity. | Refines variant knowledge. |
| RESET_TAG | Identity. | Forgets variant knowledge. A write requires its own event. |
| ARENA_ENTER | Identity. | Establishes a lexical region without issuing a reference. |
| ARENA_RESET | Identity. | Epoch invalidation belongs to region analysis. |
| ARENA_FREE | Identity. | Region analysis handles invalidation and release. |
| BOUNDS_CHECK | Identity. | Spatial guard, with effects of evaluated operands separate. |
| NONNULL_STORE | Identity. | Nonnull obligation, with actual write represented separately. |

The twelve identity arms contain only a shared break. The proof reads the exact ScMirStmtKind enumeration and requires one label per member, including both fallthrough pairs. The eligibility of these identities at the source level depends on the companion events above. An omitted event during lowering would violate the premises.

## Block proof and call order

1. **Primitive rules.** Fix a bit and any ordered pair of states. Constants, fixed coordinate selections, AND and OR preserve order. A scan adds a disjunct for the next eligible witness. The bounds and static mode tests select fixed branches. A direct place witness is constant. An ancestor witness can require both an ancestor bit and a holder bit. Extension adds direct parents and inherited bits selected by parent membership. Reading the row being updated via a self-edge only ORs it with itself. Thus every such dynamic guard introduces a positive product. Invalidation skips already invalid holders, which is extensionally I OR witness. Diagnostic labels do not enter this formula.
2. **Strong updates.** B clears a row and inserts one fixed in-range ID. A distinct-row copy clears and unions while the source remains intact. A self-copy is skipped. Unrelated bits are preserved and unused bits stay zero. These transfers are monotone and can remove old facts. Activation can require two witnesses that occur separately on different paths. Each predecessor can lack a conflict which their union introduces. No distributivity law is used.
3. **Call prefix.** On entry L contains evaluated argument bindings. Observe argument a using the current I, then scan all its held reservations in ascending ID order. For each, apply F at the reserved place as a write, excluding that argument. The next observation sees earlier activations. After the full argument prefix, visit typed mutable formals in order and apply F through each actual as a write excluding itself. These continuation effects do not retroactively emit argument errors. Both passes leave L and A fixed. On a marked result visit the selected in-range ref_args and fold E on their holdings before B replaces the destination. A repeated or aliased input still denotes the pre-call holder set. No later selection reads the new result. The returned ancestry fold is positive even when the result site is among its own ancestors.
4. **Block prefix.** After i iterations the concrete projected state equals the first i transfers on the input, the unvisited suffix begins at i, the emitted word is the ordered concatenation of their observations and growth denotes any ancestor gain. At zero the state is unchanged, the word empty and the flag false. For one more statement, the earlier whole-source helper judgments and the selected clause above give its state and observation. The next semantic state is ordered by the primitive rules and composition. The previous flag OR the new gain is exactly inequality between entering and current ancestry, because ancestry never shrinks. Advancing i decreases the remaining length. At exhaustion this gives the block contract, including identity on the empty block. All nested scans have finite remaining prefixes. The same induction works with arbitrary initial provenance because observations never write semantic facts.

The machine checks use the existing token reader and affine kernel. The exact grammar constrains branch guards, frame conditions and loop structure. block_word extracts ordered primitive calls and invalidity assignments for the active labels. A records extension, D observation, I mode-selected issue conflict, R and W read and write conflicts, C clear, S insert, U union, V invalidity store, M membership and E ancestor-region search. The word is the guarded syntax for a prefix step, not a claim that all effects execute unconditionally. effect_step, nested_witnesses, prefix_steps and replay_step check local Boolean implications at arbitrary coordinates. site_rank checks affine coefficient identities. Mutation checks test sensitivity, including malformed and legal alternative operators. The seven mutations are separate from the two rejected rank certificates. The structural inductions here lift those local obligations to arbitrary lengths. Trusted links include grammar interpretation, specialization to C control and memory, and the induction schemas. This is a conditional source argument with machine-checked local obligations, not a machine derivation of unrestricted C semantics.

## Site inventory, solver and final traversal

A function with no blocks, locals or syntactic sites returns without local diagnostics. Parameters alone do not override this early exit. Their obligations remain with signature, region and argument checks. Otherwise K counts each BORROW or marked result once, followed by reference parameters. At each flattened prefix, lid equals the number assigned. The affine invariant is

    K = lid + remaining statement sites + remaining reference parameters.

The two scans use equivalent predicates. A selected item gives at least one unit of remaining capacity, is assigned the current lid and advances it once. An unselected statement receives the sentinel. The statement prefix is therefore dense and injective and the parameter pass ends at K. Returned sites use no local root and derive mode from the destination type. Other sites copy source, mode, reservation, region and span. Returned or dereferenced sites start with empty K-bit ancestry. All other rows are absent. Parameter placeholders have no storage root. Allocation gives disjoint bottom IN, OUT and scratch, then one singleton per reference parameter at block zero. The function arena retains scratch until its owner's reset. There is no allocation-failure recovery theorem.

Use the [sweep argument](BORROW_REFINEMENT.md#fixed-point-theorem) with the preceding block result, derived without solver correctness. All B blocks are visited in order every sweep. Every predecessor join is inflationary and the next output is at least the last output by monotonicity on increasing inputs and ancestry. With H holders and D populated ancestry rows there are at most 2BH(K+1)+DK single-bit gains. Each repeating sweep consumes at least one. On a quiet sweep outputs and ancestry stay fixed throughout. Inputs receive every current predecessor even if input changes alone do not reschedule. They equal the seed and predecessor union. Recomputing each block now returns its stored output and unchanged ancestry. Hence the state is stable and satisfies the closed inequalities of the earlier theorem. Induction below any closed upper bound, starting at bottom plus seeds, gives leastness for these equations. No least diagnostic metadata or program termination follows.

The final loop copies IN to scratch for each block. Silent and reporting transfer differ only in the appended word. Since the silent solution has no gain, even intermediate ancestry additions are impossible. The replay leaves all IN, OUT and ancestry intact. It may write scratch and sink. This proves the final traversal premise rather than relying on the absence of a returned growth check.

Every syntactic block contributes. An unreachable issue can produce a singleton at bottom, affect a reachable join, add a spurious ancestor or conflict and produce an error on replay. Prefix induction over reachable executions gives conservative inclusion assuming edge and event completeness. Equality with collecting semantics requires more, including absence of infeasible combinations. Reachability filtering could improve precision, but would change these equations and potentially suppress existing diagnostics. No such filtering was applied. Finite uses on nonterminating paths are covered by finite prefixes. Last-use completeness remains conditional on the [demand model](BORROW_REFINEMENT.md#ancestry-demand-and-authority).

## Program and ownership composition

Region analysis starts with summary construction and a silent solve to quiescence, then visits functions with diagnostics and exports return masks before freeing temporary origin data. Given sound summaries, each selected formal supplies the caller snapshot row for its argument. Formal union followed by actual substitution preserves inclusion by choosing the same two witnesses. Conditional returns union origins. Multiple views may share a witness. Mutable output effects still use frozen right sides and ordered writes on collisions. Recursive convergence uses finite monotone summary growth under the earlier assumptions. Soundness of arbitrary production summary construction, unknown effects, interprocedural authority and all opaque contracts is still required. The mask exporter alone does not establish them.

After region analysis, the program prefix contains the incoming errors, region errors and diagnostic words from exactly the functions already visited. Region failure does not skip local checking. The final conjunction returns true precisely when region analysis succeeded and the accumulated sink contains no errors. The frontend still has other stages. This conditional decision theorem requires a cumulative sink and valid annotations even on diagnosed programs.

On a represented execution, forward inclusion plus a demand witness at the use transports the invalid bit to an actual observation. Thus acceptance excludes these represented invalid uses. A surviving incompatible descendant blocks restoration until its last relevant use. Epoch, region, initialization, mode and owner validity must survive independently. The mapping from physical aliases to logical witnesses and the completeness of future-use events remain hypotheses. For the same declaration, field, epoch and point, combine permitted access with initialization and ownership to supply the existing runtime flag interpretation. Flagged leaves and temporary transfers select ordered exit obligations. Replacement still requires capture, store and destruction of the old value. Nested destructor effects, service failures and arena completion need their existing trace contracts. Erase static authority events only after preserving their consequences on legal memory, cleanup and terminal observations. Safety MIR and native LIR are separate checked-AST projections. Only matched native observations can enter the existing optimization and linked-machine instance judgments. The result adds no general projection, ABI, runtime or executable proof.

The [storage extension](STORAGE_CORRESPONDENCE.md) instantiates this syntactic solution with represented concrete prefixes. It supplies local inclusion results and leaves event completeness and common storage witnesses explicit.
