# Canonical roots and first-edge conflicts

[Interprocedural substitution](INTERPROCEDURAL.md) extends this result to aligned caller member rows. [Updated scope](verification/call-domain.tsv).

Revision `3350c99aba2ee0917931be26ce6b9db779c86191`. Read alongside
[the original closure](ORIGIN_COMPLETENESS.md), [the domain and S05 matrix](verification/root-domain.tsv),
[the cumulative ledger](verification/storage-dependencies.tsv) and [the inventory](verification/root-function-inventory.tsv).
All earlier theorem domains remain available. The stronger implication below
has explicit conditions. No claim covers arbitrary unknown external aliases.

## Concrete coordinates

At an execution point, a live allocation key is (allocator, allocation event,
generation). For arena storage include the arena identity and current epoch.
Stack frames, by-value parameters, locals and materialized temporaries get
creation events per activation. Static objects use their specified persistent
identity. An external provider must supply keys, lifetimes and possible sharing.
Fresh events differ even if numerical addresses repeat. A reset, release or
scope exit closes the affected lifetime. A new occupant of reused bytes has a
new object lifetime even when its allocation survives.

A view consists of key, typed object and subobject path, half-open byte range
[b,e), and region constraint. Holder identity names the cell containing a
reference value. Loading that value selects its target key, subject to
initialization, ownership, mode and region validity. Copying preserves this
target. A returned binding uses the selected argument or supplied result
contract. Shared reference arguments and distinct aggregate leaves may
designate exactly the same bytes. A loan instance includes a dynamic issue
event and parent history. Its static site can occur repeatedly in a history.

Normalize an empty projection to the current view. A field shifts by the
parent layout offset and takes the field extent. A constant or evaluated
index i shifts by i times stride and takes the element extent. A subslice
[l,h) adds l times stride and spans (h-l) strides in the backing sequence.
Use natural arithmetic with 0 ≤ l ≤ h ≤ count and i < count, checked
scaling, addition, endpoint representability, layout, alignment and
containment. Dereference restarts normalization on the loaded target.
A reference-bearing field has both its own cell and that independent target.
Conditionals select one path concretely and union possible views abstractly.

Induction on one more contained selector adds its offset to the previous
base and bounds the new end by the parent end. The allocation key stays
unchanged. Thus equal typed choices and equal summed offsets and extents
give the same backing interval. Applying the empty projection to a normalized
view is identity. This argument uses associativity in mathematical integers.
The checker reuses origin_offsets and storage_intervals for scaled containment,
ordinal bounds and separated descendants. Compiler arithmetic, address
allocation, and physical layout remain premises. Empty views have no common
byte but retain lifetime constraints. Adjacency gives separation.

## Representation and initial state

Relate a concrete execution to the may state by inclusion of each live
selected origin in its region lane, its site in the assigned holder, direct
parent in the site's parent row and each represented ancestor in the
transitive row. Preserve relevant invalidity and demanded uses. The relation
is upward closed on semantic bits. Source locations and explanations are
witness metadata. The region solver and the borrow solver have different
coordinates. A region ID alone never constitutes a borrow site.

In src/check/regionck.c sc_region_layout assigns a scalar reference one slot,
concatenates record child widths in order and collapses arrays to one child
shape. sc_region_parameter allocates formal origins and tracked pointee input
intervals. sc_region_collect reserves closed slot zero, constructs layouts,
records addressable roots via sc_region_address_object and gives arena sites
recent and older views. sc_region_allocate_solver supplies empty storage.
sc_region_transfer seeds parameters on MIR INIT. sc_region_bind_holders
uses scalar local IDs where applicable and successive synthetic IDs for
remaining slots. Its incoming list contains aggregate parameter ranges and
tracked pointee ranges. sc_check_borrows_func adds their widths after the
issue sites and scalar arguments. It initializes each entry holder with its
own fresh symbolic site before solving, including functions without local
issues. Incoming sites have no local place and no known parent. For the
additional leaves mutable is an upper bound on interference, never an
authorization. This fixes the former absence of a common site after two
loads of one imported leaf. Separate input sites do not exclude common
caller storage. Incoming ancestry outside the function is contractual.

For a valid lane j of a width w at p, p+j < p+w ≤ next ≤ next+k.
The weighted affine consequence in root_image proves noninterference of
ordered spans. With canonical zero bits, singleton writes establish the
formal seed at each iteration. Induct over initialized members, then
parameters, then the exported ranges. Each next holder preserves the
earlier rows by separation. Site index equals issue count plus already
processed incoming count. Initial invalidity is empty under the valid
call boundary. This derives inclusion for represented formal values,
conditional on complete, nonoverlapping typed layouts, matching argument
events, representable counters and valid caller permissions. It does not
establish alias alignment between distinct formals or recover pre-entry
loan histories. The range construction and its link to concrete layout
remain written arguments with source recognition and finite tests.

## Region targets

For a selected address set A, the abstract address image is the union
over a in A of the projected origin if a layout exists and a otherwise.
For a direct place use the storage classification below. The empty input
of an iteration is distinct from a set containing UNKNOWN. NULL is excluded
from store and load destinations. Induct on processed origin IDs. A true
entry bit contributes its mapped bit even when the destination is the
pointer itself, because sc_region_address copies A before clearing.
Likewise sc_region_load gathers all indirect alternatives in call_entry
before replacing the destination. sc_region_store already stages its
source. This removes a stability premise for those overlapping buffers.
Direct copies retain their earlier shape and alias requirements.

An indirect store reserves a single weak summary lane per function.
sc_region_target_view maps UNKNOWN to that lane where allocated. A width
mismatch joins every source lane and broadcasts. Unresolved loads preserve
UNKNOWN in addition to accumulated origins. sc_region_export_flow conveys
the summary's **stored loans** to the borrow pass. Repeated writes cannot
kill earlier alternatives there. Without a store the absent view keeps
the prior fallback. One exact destination with a unique nonweak view
can replace the old binding. Multiple destinations or weak views retain
old bits. These operations are monotone under fixed target semantics.
No empty-set interpretation for UNKNOWN is justified. Missing offsets,
extents, generations, partial input summaries or unknown backing do not
prove separation. A write through an unknown address followed by a read
through only a precise address, or the converse, still requires an
alias bridge. No blanket rejection was introduced.

## Conflict and descendant theorem

For a valid copied parent P, consider an incompatible access through P
and a demanded descendant D formed by contained projections. Suppose the
access and D share a byte. Select the first child F of P on that history.
Containment puts the byte in F. Compare paths in P's coordinate system
after changing the holder local only. At the first divergent component,
two genuinely separated ordinary fields of the same typed parent cannot
contain that byte. Equal prefixes and whole-object accesses remain possible
conflicts. A variant barrier stops separation at or below the overlapping
selector. The earlier divergent ordinary field of an enclosing record can
still separate the paths. A truncated prefix or erased index can cost
precision. No proof uses field numbers across unrelated types. The MSC-015
packed example retains size 9, alignment 1, offsets 0 and 1, stride 9,
pair extent 18 and packed and ordinary enclosing sizes 12 and 13.
Alignment restrictions on taking references still apply.

sc_extend_ancestry unions parents into both direct and transitive rows and
inherits transitive rows. Both growth signals participate in iteration.
root_chain computes the least closed set of four-bit witnesses for a fixed
dynamic edge. Initially F is current, P is in its row and its direct edge
exists. One derivation puts F into the new row directly or by inheritance,
retains P and leaves F's direct edge intact. Joins add arbitrary may bits.
Closure terminates on at most sixteen states. Induction on derivation and
join steps covers any finite history, including repeated static IDs. A
static cycle gives no dynamic cycle assumption. Direct rows add at most
K² increasing bits for K sites. The old finite-height solver argument
extends by this factor in the product order. Projected conflict is a
positive existential over these bits for fixed places. The stable solution
covers admitted paths under the existing solver premises.

sc_ancestor_conflict reaches the projected check through intersection
with P. F is either current or visited by the ancestor scan. Thus the
projected check succeeds for the shared byte under the conditions above.
The other direct and ancestor place disjuncts can add conservative hits.
sc_invalidate_conflicting marks an eligible non-skipped binding on write
or on a read of an exclusive loan outside reservation. The old invalid bit
also suffices. sc_report_if_invalid observes it at an applicable use.
Argument observation and ordered activation still precede continuation
effects and result replacement. Temporary suspension ends only after all
incompatible demanded descendants end and ownership, initialization,
allocation generation, region and lifetime guards still hold. Expiration
never clears permanent invalidity. This is a conditional implication.
Independent sibling sites lacking a copied parent, non-contained pointer
loads, arbitrary returned paths and hidden demands need further evidence.

## Proof graph and source correspondence

Run `make verify-canonical-roots` or `make -j6 verify-proofs`.
The storage validator consumes release preprocessed units from the actual
object rules. Subject SHA-256 for revision 3350c99 follows.

| Unit under build/obj-release | SHA-256 |
|---|---|
| check/borrowck.i | a4b82e09ebd9be7659d0f0ffb1fec50b063a2c1d24fb28f680e681b17bde0b61 |
| check/regionck.i | b7d457b733825a138f2ee2afecfbcaf53a39f2a9881fc7f104e4aa59cd28572c |
| mir/lower.i | 5e3ced944d1ef1cfe3a8caf239642b67f3e0d4803f2f6279f341940e5574f145 |

Each row below assumes valid memory and lifetime, canonical bitsets of matching
size, initialized layout metadata, valid IDs, separated scratch and
representable counters and sums. Loop variants are the remaining widths or
IDs. All other state is preserved except the listed writes and scratch.
Source refinement is conditional on the restricted C interpretation.

| Source and caller | Branches, invariant and conclusion | Trusted helper boundary |
|---|---|---|
| src/check/regionck.c:500 sc_region_seed_arguments from sc_region_transfer | Each completed outer lane has exactly its parameter bit. Inner prefix j has singleton first_input+k for every k below j. Empty widths skip. | sc_region_width, clear_all and set, allocated disjoint spans |
| src/check/regionck.c:453 sc_region_storage from sc_region_address and sc_region_store | No local maps to STATIC, other out-of-range to UNKNOWN. Special roots pass through. Ordinary roots use projected ID or root if layout absent. Pure branch partition. | sc_region_local_view and valid sentinel convention |
| src/check/regionck.c:667 sc_region_address from sc_region_transfer | Direct fill or indirect singleton destination with the image of all processed source bits, as proved above. | local_view, fill, storage, pointer, target_view, copy, bit operations |
| src/check/borrowck.c:61 sc_projected_conflict from sc_ancestor_conflict | Test child when direct parents intersect or row absent, then scan represented ancestors with matching direct parents. Until a hit all processed candidates failed. Result is existential over rebased path hits. Pure. | test, intersects, sc_place_conflicts, aligned parent coordinates |

The complete body grammars constrain statement order and helper calls.
root_image decodes projection tests and snapshot order, checks arbitrary
membership and prefix steps plus span arithmetic. root_chain checks closure
and scan, separation and mode implications. Thirteen bad mathematical
variants and three source mutations must fail. The zero-iteration scan is
false with no prior match. OR with a qualifying next hit is exactly the
existential prefix extension. This uses existing Boolean exhaustion and
affine implication rules. The trusted boundary includes the guard and
effect transcription, the typed coordinate interpretation, closure checker,
lexer, body recognizer, arithmetic kernel, Fil-C and execution environment.
These checks neither evaluate unrestricted C nor verify compiled binaries.

### Composition into the nine origin rules

| Rule | Input to the checked step and remaining premises |
|---|---|
| KEEP | Unchanged coordinate, including earlier disjoint parameter spans |
| ISSUE | Parameter seed or valid local issue mapping. External backing still contractual |
| CLEAR | Definite replacement or expiration, authorized by move and init guards |
| STORE | Image membership and staged source, old bit retained for weak alternatives. Complete underlying targets still required |
| JOIN | Either incoming fact implies union membership |
| DERIVE | Represented parent, direct edge or inherited ancestor. Closure supplies first edge for contained projections |
| CONFLICT | Overlap and mode imply a hit for aligned copies as above. Other alias relationships need a witness |
| DEMAND | Observed use, propagation or survival past a non-kill. Hidden reads remain open |
| RETURN | Snapshot input and supplied summary relation. Deriving every summary remains open |

The local implications discharge the indicated premises in the existing
one-bit closure. The connection from typed concrete events to that quotient
is a written simulation. Start with represented formal inputs and fresh
local issues, apply one rule per effect in order, then include incoming
states by union at each CFG edge. Induction covers finite prefixes of loops
and early exits. The existing block theorem and stable solver equations
supply the abstract transitions. Syntactically unreachable blocks can only
supply extra may facts under monotone transfers. No exact collecting equality
or program termination follows. This dependency is one way. Solver convergence
does not prove concrete coverage.

### Event and cleanup boundary

Retain the [ordered event matrix](ORIGIN_COMPLETENESS.md#frontend-event-inventory)
and [25-kind dispatch](BLOCK_TRANSFER.md). Additional obligations follow.

| Operation and producer | Required and implemented route | Status |
|---|---|---|
| Formal initialization, sc_lower_to_mir | INIT for parameter value, region seed at INIT, symbolic borrow suffix at solver entry | correspondence requires matching formal order and valid incoming values |
| Member path, sc_extract_place_impl, sc_named_field_read, sc_lower_expr_impl | retain first overlapping selector before appending its field, then projected access or BORROW, REF flow for reference values | source guard and paired observations, all forms open |
| Same-holder address or indirect load, sc_ref_place_impl and sc_lower_expr_impl | REF ADDRESS or LOAD reads prestate before destination replacement | conditional transfer, evaluation order remains a premise |
| Indirect assignment and aggregate replacement, sc_lower_expr_impl and sc_lower_stmt_impl | RHS temporary and address ready at STORE, gather before scatter, observe write via companion access | scope, move guard and precise target completeness required |
| Calls and exits, sc_ref_snapshot, sc_lower_expr_impl, sc_lower_exit | argument snapshots before outputs, dependent reads and drops before arena exit | supplied summaries and explicit cleanup demand |

Of the twelve ordinary borrow identities, INIT needs the above seeds or
companion value transfer. NULL_CHECK, ASSUME_NONNULL, ASSUME_NULL and
NONNULL_STORE rely on their separate checks and access events. TAG_CHECK,
ASSUME_TAG and RESET_TAG rely on active variant and move validity.
BOUNDS_CHECK relies on base and element observations. ARENA_ENTER,
ARENA_RESET and ARENA_FREE require region allocation and invalidation
events, with ARENA_EXIT for loan effects where applicable. None of these
identities proves the absence of source effects.

Only initialized owned leaves may feed the existing flag and exit theorems.
Replacement captures the old value, stores the replacement and destroys the
capture. All dependent cleanup must run while its backing generation is live
on normal paths. Traps use their own terminal contract. These are interfaces
to existing restricted lifecycle results. Safety MIR and native LIR project
separately from checked source. Erased borrowing constrains accepted traces.
General native lowering, optimization and executable preservation stay open.
