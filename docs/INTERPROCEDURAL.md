# Calls, retained references and recursive summaries

[Indexed propagation](VERIFIED_SCALING.md) preserves the shared-writer operator under the existing substitution premises.

[Destructor effects](DESTRUCTOR_EFFECTS.md) extends S11.10 for represented self-member demand. General surviving writes, opaque effects and physical execution remain open.

This extension to [canonical storage](CANONICAL_ROOTS.md) applies to implementation e374243.
Run make verify-interprocedural. The call checks also run under verify-proofs.
The [ledger](verification/call-domain.tsv) retains the previous domain. The
[effect decomposition](verification/call-effects.tsv) separates construction from use.

## Concrete interpretation

A configuration consists of a live allocation table, store, dynamic loan graph,
observable prefix and stack of activations. Each activation has a fresh token,
definition, control point, locals including evaluation temporaries, initialized
and owned leaves, incoming capabilities, pending exits and a continuation.
An origin carries allocation and generation, arena epoch if applicable, byte
interval, logical path and dynamic loan. A dynamic loan also identifies the
activation and issuance occurrence. Recursion can repeat a static site without
repeating either identity. Storage overlap requires live matching generations
and intersecting nonempty byte ranges. Authority additionally depends on
access mode, permitted derivation and outstanding uses.

Evaluate actuals in order. Snapshot a reference value at evaluation, retaining
its target rather than copying the target. At entry allocate fresh value
slots, transfer owned obligations and bind each initialized incoming reference
leaf to its actual. A projection composes checked offsets within the live
allocation. Dereference follows the stored origin. A store replaces the
selected concrete leaf. A subsequent load through any path to that leaf
observes the replacement. A normal return captures the result, performs the
exit plan, pops private storage and resumes with the captured result and
surviving writes. No callee stack reference may escape. Replacement retains
the capture, store, destroy order. Traps have no normal continuation. A
diverging execution contributes every finite observation prefix, even without
an exit. Nested, repeated, conditional and recursive calls use the same push
and pop rules. Collect at a point by union over reachable prefixes.

## What a summary means

Use a finite universe per definition of special atoms, formal leaves,
address projections, incoming pointee members and other origin indices.
The summary has a may-return bit, read row, return row per reference leaf
and two rows per described output member (writes on prefixes and values
at normal exit). Their order is pointwise inclusion with false below true.
Empty rows and false form bottom. Joining is OR. No row proves an effect
definite. Body-local loans, ownership, destructor behavior and exact
read/write chronology cannot be recovered from this product. An exit
row can include an unchanged incoming value. A write row alone cannot
justify killing an old binding.

Let E be the caller relation at the call, built from evaluated actuals.
Formal (a,l) denotes actual a's leaf l. Address projection q selects the
corresponding origin offset on matching layouts, otherwise retains the
covering index. Correct coverage on mismatch is a contract. Member i
denotes the union of E[v.slot+i] over represented valid pointees v.
Null supplies no pointee. Unknown includes the unresolved lane where
allocated and keeps the unknown atom. Out-of-view local or arena origins
lose precision to unknown, other unmatched origins retain their index.
The unknown atom alone supplies no loan. Formal renaming preserves the
interpretation of a represented actual by substitution. Two distinct
formals can denote the same cell. Fresh value slots give no separation
of the storage they designate.

### Caller-specific closure

For two different formal leaves and members i,j, use an edge if some
non-null actual pair has either an unknown origin or two in-range equal
absolute region slots. This predicate covers a shared represented cell
when both member maps assign it the same slot, or an endpoint is explicitly
unknown. This conditional slot theorem follows by choosing the two
representing atoms in the existential scan. Distinct certified sibling
slots retain separation. Equal slots can also arise from coarse layouts.
A missing origin is not evidence for a universal edge.

For a row R set X0 = R. Whenever X contains an incoming member with an
edge to an output member, add that member's prefix write row to X. Use
the least closed X and substitute E over its atoms. This implements a
caller-specific relation without specializing every function. The input
table must describe each applicable member's parameter as an output
descriptor, including unwritten ones, for the fewer-than-two fast path.
A value loaded through b after a write through a is covered if the
symbolic computation retains b's incoming member and records the
source of the write through a. Induction on the number of such feeds
adds each next source. Edges compose through rows that themselves name
members. This removes the prior need to supply an already alias-expanded
row for these paths. It cannot reconstruct a killed symbolic dependency
or establish the order of two stores to independent formal slots.
For example a load before a write can acquire an extra alternative.
Unaligned imported roots, deeper hidden memory and calls erasing the
necessary member before a wrapper exports it remain open.

For outputs freeze E before applying rows. Visit descriptors and members in
order. A first singleton precise target permits replacement only given a
complete normal exit row. Weak, coarse or repeated targets accumulate by
union. The unknown lane always accumulates. For a fixed lane after any
prefix the result is the union of selected exits plus its original value
iff no selection occurred or the first one was weak. This describes the
ordered algorithm and does not assert that concrete output order commutes.
Return rows see E even when replacing an input. With no output descriptors
use separate result scratch until every lane has been gathered. Prefix
induction leaves E untouched during gather. During scatter exactly the
processed prefix equals its gathered value. With outputs the whole entry
is already copied. These arguments require disjoint writable scratch.

## Induction and fixed points

The dependency chain is S01–04 and the seed theorem → actual leaf
interpretation → member closure → substituted reads, writes and exits →
loan export and the nine origin rules → first-edge conflict and block
transfer → S07/S08, subject to S09–12. The same entry and index map
must be used by region substitution and loan export. ScRegionInput is
translated to holder lists by sc_region_input_holders. Return rows for
reference results feed the returned parent relation. Aggregate results
use per-leaf destinations. The earlier rules remain necessary for
issuance, moving values and projecting between these observations.

For an arbitrary fact at an arbitrary activation encode membership by
2c+a where c is concrete and a abstract. In verification/call_rules.h
call_induction computes closure from absent, extra abstract and direct
represented seed pairs. The seed corresponds to a represented local
event or the previous formal seed rule. It does not assume any callee
summary. Branch uses a selected premise against a union. An entry combines
reach and actual membership. A prefix effect combines reach and the
effect without requiring return. A continuation needs reach and normal
exit. Return and output witnesses combine reach, selected row membership
and an actual atom. Member feeds combine an active member, edge and
write source. Demand uses the transpose edge. A descendant transports a
represented parent fact. Each existential uses one witnessing tuple,
with other alternatives allowed by union. Closure excludes 2. Induct
on finite inference trees, using a shorter subtree for each nested
effect, then concatenate local prefixes. Back edges and recursion require
no well-founded order on static sites. A prefix before a recursive call
can seed a read even if the stack never unwinds.

call_closure checks inflation, comparison with a larger enabled rule,
and closure at stability for x := x OR (enabled AND a AND b). Unary,
seed and longer positive rules follow by constants and fresh intermediate
coordinates. From bottom every iterate stays below every closed set by
induction. A fair stable sweep therefore gives the least closed solution
for these fixed positive rules. The argument applies directly to the
caller row closure with frozen inputs and to recursive positive effect
equations with faithful body extraction. It needs no distributivity.
call_fold reads the growth operators from the preprocessed source and
checks sticky changes, existential accumulation and union. call_output_prefix
checks the ordered invariant above. The one-hot shift check uses the
64 basis bits of a word. Logical shift routes each bit independently,
so after j shifts the low bit is original bit j. A zero suffix has no
remaining witness. Canonical padding and representable indices ensure
the word scans visit precisely the former set bits in order.

sc_check_regions uses repeated complete sweeps, without SCC decomposition.
sc_region_collect and sc_region_allocate_solver prepare fixed shapes.
sc_region_solve joins reachable predecessors and unions block outputs,
then replays reachable inputs with summarization enabled. sc_region_transfer
records local reads, stores and return values, and exit rows only at a
return terminator. sc_region_call processes reads and writes even when
may_return is false. Outer convergence precedes holder binding, diagnostic
replay and sc_region_return_sources. For U atoms, L result lanes and M
effect lanes the summary can gain at most 1+U(1+L+2M) bits per function.
Each changing sweep adds at least one bit under the growth contracts.
Local reachable flags and output bits have an analogous finite bound.
Thus the final inflationary iteration is closed under a quiet replay.
This is a post-fixed bound in the sense F(S) ⊆ S. Global leastness for
arbitrary MIR is open, since changing targets, absent rows, strong kills
and opaque effects need separate monotonicity or simulation arguments.
Termination of this analysis says nothing about program termination.

Demand before a call includes evaluation and represented reads. During
the activation keep required argument authority. A demanded continuation
leaf pulls demand back along its return or output edge, then through the
actual mapping. This transpose law holds for each witness, including
recursive finite use paths. Terminal prefixes require prefix reads alone.
An outstanding incompatible overlapping descendant suspends the parent
while demanded, including through a retained result. Restoration also
requires live generation, initialized storage, retained ownership,
valid region, unexpired lifetime and no permanent invalidation. No
return alone establishes these conditions. The proof checks transport
of represented facts. Completeness for arbitrary callee-created loans,
deferred observations and destructor uses remains conditional.

## Source bindings and trusted base

All six conditional source arguments use src/check/regionck.c in
e374243ed3a1e5eb308e64b3a30a88542df61db0. The compiled preprocessed
regionck.i has SHA-256 62d771fd54c9bbe8a787a8cc249ce0f09275c120e92361e6687364a1242f1903.
The manifest also binds lower.i and borrowck.i. The complete grammars in
flow_source_rules.h, ownership_source_rules.h and call_rules.h constrain
these bodies. The table supplies the interpretation connecting their
control flow to the checked coordinate lemmas. This interpretation is
reviewed by hand where operators are not decoded. It is not a C evaluator.

|Function and line|Callers|Postcondition, invariant and dependencies|
|---|---|---|
|sc_region_add_summary 518|sc_region_record_write, sc_region_exit_summary, sc_region_transfer|sc_bitset_union_with updates exactly the chosen row. The sticky bit is prior growth OR any newly present bit. Straight line.|
|sc_region_record_write 703|sc_region_record_store, sc_region_call_writes, sc_region_opaque_call|Outside summary mode, nonparameter or outside view leaves state unchanged. Inside, the guarded difference is a valid local ordinal by sc_region_width and origin_offsets. Add to exactly first_effect plus that ordinal via sc_region_add_summary. Require representable intermediate first_effect + slot.|
|sc_region_shared_member 884|sc_region_call_inputs|Before each test all earlier lexicographic origin pairs failed. sc_bitset_test skips absence and null. The two sc_region_width guards precede offset equality. Unknown witnesses return early. Exhaustion means no qualifying pair.|
|sc_region_call_inputs 902|sc_region_substitute, sc_region_export_call|Empty source or no distinct descriptors gives identity. Otherwise sc_bitset_new and sc_region_copy initialize reusable scratch. sc_region_argument_leaf supplies entry rows. Each visited active input, descriptor and written member applies one implication via sc_bitset_test, sc_bitset_count, sc_region_shared_member and sc_bitset_union_with. Row remains below every closed superset. At most U changing sweeps plus one. Consume before reuse.|
|sc_region_substitute 935|sc_region_call, sc_region_call_writes|After sc_region_call_inputs and sc_bitset_clear_all the processed prefix contributes precisely its union. sc_bitset_test skips absent bits. sc_bitset_set preserves special atoms, or adds unknown for other unexportable indices. Assume the stated sc_region_substitute_input image on formal indices.|
|sc_region_exit_summary 1121|sc_region_transfer|Set normal return and mark its first transition. The processed prefix of the parameter, leaf and pointee product contributes corresponding state rows via sc_region_add_summary. sc_region_width bounds both inner indices. Parameter locals must be a contiguous prefix.|

All counted loops decrease the number of remaining indices. Require valid
typed MIR, fixed initialized descriptor spans, allocated and aligned tables,
nonwrapping counts and offsets, canonical equal-width rows, no illegal
scratch overlap and successful allocation. C semantics, the grammar parser,
Boolean image/closure checks, affine kernel, hand interpretation, build
selection, Fil-C and execution platform remain trusted. Negative tests drop
individual rules, seed, prefix effects, weak or collision handling and
closure conditions, and corrupt four production fragments. They test
rejection capability. They do not establish checker correctness.

## Frontend observation matrix

|Operation|Implementation and observed order|Required link and boundary|
|---|---|---|
|Direct or indirect call|sc_lower_expr_impl resolves a direct identifier or evaluates a pointer callee before looping in index order|Callee identity requires resolution. Only the call case has a new full structural grammar.|
|Mutable address|sc_extract_place, fresh temporary, SC_MIR_BORROW two-phase, sc_mir_ref SC_REF_ADDRESS, fallback sc_lower_expr|Preserve projection and reservation until activation. Operand extraction is assumed faithful.|
|Array argument|sc_ref_array, address temporary, SC_MIR_READ_PLACE if extracted|Backing origin via ref_args, local via call_args. Bounds and shifted views retain S03.|
|Other values and aggregates|sc_lower_expr, sc_mir_store, sc_ref_snapshot|Owned move permission from parameter, reference leaves frozen for substitution. Recursive lowering and move events required.|
|Invoke|fresh result temporary then SC_MIR_CALL carrying both arrays|sc_transfer_borrow_block observes arguments and activates reservations in order before implicit continuation effects. sc_region_export_call supplies holder rows to sc_apply_loan_call. Read parents before replacing destination.|
|Early or final value return|sc_lower_stmt_impl evaluates and stores, emits SC_MIR_RETURN_VAL, sc_lower_exit, sc_mir_term_return|Capture origins before cleanup and collect output exits after cleanup. Deferred, trap and destructor coverage conditional.|
|Native observation|Checked source separately projects to safety MIR and native LIR|Keep the common observation theorem for cleanup and restricted arena traces. Compile-time loans constrain decisions. No MIR-to-LIR stage.|

For a missing body, unresolved function pointer or opaque runtime operation,
use a supplied contract (allowed reads, writes, escapes, retained capabilities,
normal results, prefix effects and permitted terminal paths). sc_region_opaque_call
uses the formal memory and writable tests, unknown and exposed inputs subject
to noescape filtering. The signature cannot prove that concrete behavior
satisfies this contract. Foreign behavior outside checked admission has no
new theorem. Likewise a checked body with incomplete event extraction is
not covered by the positive closure argument alone.

### Interface to the original nine rules

Both kernels use the same pair encoding. KEEP applies to unmodified
bindings. ISSUE receives a seed for a represented actual or newly issued
site. CLEAR requires a genuine kill. STORE takes the chosen source with
alternative preservation supplied by the output prefix invariant. JOIN
injects the selected branch. DERIVE receives the exported parent edge
and inherited ancestors. CONFLICT still requires the first-edge witness,
mode and overlap guard. DEMAND receives observations and retained inverse
edges. RETURN takes a union of witnessed formal/actual products. These
interfaces compose by substitution of facts excluding pair 2. The
connection between event extraction and these premises is conditional.
