# Shared storage and cross-holder origins

[Canonical roots](CANONICAL_ROOTS.md) extends these nine rules with input seeds and copied-parent conflict witnesses. The table below records the earlier baseline.

This extends [the storage model](STORAGE_CORRESPONDENCE.md) and
[the 25 statement equations](BLOCK_TRANSFER.md) for implementation
`8b7656d710e9232128f48a0166fae8867db805e4`. Run
`make verify-origin-completeness` or `make -j6 verify-proofs`.
[Evidence ledger](verification/storage-dependencies.tsv) and
[production definitions](verification/origin-function-inventory.tsv).

## Domain and result

A live byte has key (allocation, generation, offset). The allocation table
also records owner, arena, current epoch, extent, alignment and open status.
Reset or release closes old entries. Reuse of an address does not revive
one. A value holder is a local, temporary or addressable reference-bearing
leaf. Its binding contains a dynamic loan, mode, covering view and origin.
A view is a key prefix and half-open interval [b,e) with 0 ≤ b ≤ e ≤ size.
A slice of length n at b and stride s has end b+ns. Element i has interval
[b+is,b+is+w) with i<n and 0≤w≤s. The same allocation and generation
and a nonempty intersection define byte overlap. Empty and adjacent views
can still have lifetime obligations. Physical overlap alone grants no
permission. Declaration equality neither establishes nor excludes it.

For each path start with the allocation entry and add field offsets,
slice starts times stride and element offsets in evaluation order. A
dereference restarts from the referenced view. A nested start j in a
slice starting at i gives offset b+(i+j)s by distributivity in the
naturals. Each legal projection is contained in its parent by the two
endpoint inequalities. Thus by path induction root and generation are
unchanged between dereferences. The affine checker combines scaled byte
inequalities and checks the flattened ordinal bound p+j<n from j<w and
p+w≤n. Multiplication, valid physical layout, representability of every
sum and product before machine conversion, alignment and freshness remain
premises. Zero stride gives no byte witness. Distinct ordinary siblings
are separate only given a disjoint layout certificate. This also applies
to packed offsets with legal access alignment. The MSC-015 fixture retains
size 9, alignment 1, offsets 0/1, stride 9, pair 18 and enclosing sizes
12 packed and 13 ordinary. Overlapping tagged payloads require active
variant evidence. No separation follows from different variant names.
Untagged union definitions and partial moves out of a tagged payload
remain outside admission.

**Conditional theorem.** For every finite path from a represented entry,
at each reached point every live tracked leaf's issued site is present in
its abstract holder and every dynamic ancestor projects into its site's
ancestor row. Hence two holders covering the same byte retain their
common covering issue or the two aligned covering places, even through
independent finite histories of copies, projected storage, joins and
derivation. The result needs the following local premises.

* The byte originates at a represented issue from a unique canonical
  direct storage root with a sound path, or a represented incoming binding.
  Independent issues of a common byte use compatible root coordinates.
  This is a premise at allocation and entry, no longer a fresh joint
  witness required at each downstream copy.
* Every concrete step has its ordered MIR events and each selected leaf
  belongs to the supplied layout and region target sets. A strong write
  names the unique represented destination, including all aliases to the
  same cell. No hidden live alternative is killed. Source leaves are
  evaluated snapshots. Calls supply covering summaries and no unmodeled
  escape, mutation or demand.
* Sites, predecessor lists, entry seeds and memory satisfy S27–28.
  Initialization, ownership, region liveness and demand come from their
  respective analyses. A conflict conclusion additionally requires a
  production comparison covering this access, correct activation and mode,
  and a demanded future observation.

Two arbitrarily related siblings having a common ancestor is weaker
than the access holder itself holding that ancestor. The latter suffices
for the intersection branch of sc_ancestor_conflict, subject to the
same-holder field test. The former alone does not prove that branch
fires. The direct-root loop tests each ancestor place. Independent
unanchored parameters, lost storage targets and sibling-only comparisons
remain gaps. The theorem concerns inclusion, never exact diagnostics.

## Representation and transfer

`sc_region_layout` flattens a struct by prefix sums of reference widths.
A scalar reference or array view has width one. Arrays share the child
layout of element zero across indices. At more than 4096 slots or 8192
origins the parent collapses to one coarse slot. A selected element,
union child or coarse descent is weak. A zero-width path carries no
descriptor. A view stores slot and origin offsets separately. A child
adds its own two prefixes. By induction the selected leaf j is inside
the enclosing interval and the resulting holder index is its base plus j
provided the layout is contiguous and all sums fit. Physical byte offsets
and these ordinals have different units.

After region convergence sc_region_bind_holders reserves slot zero,
maps width-one reference locals to themselves and assigns other slots
fresh IDs after the locals in slot order. Distinct non-scalar slots have
distinct IDs by the increment invariant. A projected leaf of that storage
reuses the same ID. This needs noninterleaved local layout ranges and
valid sentinel bounds. Region bit numbers never become loan numbers.
During final region replay sc_region_export_flow reads the incoming
address set, excludes null, projects each alternative and freezes
ScLoanRange lists in MIR. Unknown region facts contribute no invented
loan. Missing or width-zero inputs can leave no flow. Such cases require
separate evidence. Frozen ranges avoid a state-dependent strong/weak
choice in the borrow iteration. This does not prove region inference
monotone when its own target cardinality changes.

For a holder h write B(h)=(sites,invalid). Order by inclusion and
false≤true, join by union and OR. Provenance records the first cause and
is outside equality. For each exact input collect its j-th leaf in G[j].
For different widths collect every input leaf in C. Replace G[j] by
G[j] ∨ C, then C by C ∨ ⋁G. Scatter the matching G[j] or C at differing
width. Strong assignment replaces, weak assignment joins. Zero has
empty input. This preserves sources even for shifts within one object.
The region store independently snapshots source slots into call_entry
before recording or writing any target. Pure REF_COPY and MOVE region
writes still require stable inputs or exact self-copy. Repeated writes
require the implemented ordering or weak retention. A may-write omitted
on one concrete path must preserve the old source through a summary or a
weak edge.

An initialized leaf must be included. Possibly initialized leaves join
the live alternatives. A moved or dead leaf need not have an empty row,
but it cannot be observed until a valid new definition. Partial moves
retain siblings. The drop flag and move analyses must supply these guards.
Replacement still captures the previous value, stores the replacement,
then destroys the capture. This relies on distinct capture storage through
the last dependent cleanup before arena reset or destruction. Terminal
traps have no assumed normal suffix.

## Checked inference and composition

For an arbitrary site and holder encode membership as 2c+a where c is
concrete and a abstract. The inductive invariant is {0,1,3}. The checker
seeds empty, extra and represented entry facts. For every invariant pair
of auxiliary coordinates and every selection guard it computes edges for
keep, issue, clear, store, join, derive, conflict, demand and return.
It saturates from the seeds and rejects reachable 2. For example the
concrete store selects y or old x. A possible abstract target gets Y and
also X if ambiguous. The join carries both predecessor alternatives.
Derivation adds a direct parent or inherits its ancestors. Return carries
the product of summary membership and actual origin. Conflict requires
both holder membership and a relevant conflicting witness. Demand runs
in reverse, propagating a use, a surviving old demand or a demanded copy.

This is a finite proof of closure on the Boolean quotient. At length
zero use the seeds. For n+1 choose the last edge, instantiate all its
inputs using inclusion at n and apply closure. Thus arbitrary finite
prefixes of the rule system are covered. The second closure starts at a
direct covering site, admits extra may bits, and sends direct or inherited
coverage to inherited coverage on derivation. Taking its Cartesian square
checks two independently chosen histories. The common byte and compatible
issue premise supply the choice of common site versus aligned roots. The
checker does not discover allocation roots by comparing physical addresses.
A loop can repeat the same site and give a cyclic static row even though
each dynamic parent predates its child.

Substitute the leaf rule into the ordered block prefix invariant before
the ordinary statement clause. Call rows execute inside CALL. Join
retains every predecessor witness. At a stable solver solution each
reachable block output is bounded by successor input and ancestry has
stopped growing. Induction over traversed edges therefore lifts the
prefix result to reachable points including back edges, exits and jumps.
Unreachable syntactic blocks can add excess facts. The existing least
solution argument applies to the fixed monotone equations under their
contracts. There is no distributivity requirement. Nontermination of the
program permits arbitrarily long finite prefixes. A concrete demand has
a finite witnessing suffix ending at a use, so the reverse induction
applies if all uses and kills are faithful. An outstanding incompatible
descendant suspends authority. Its completion removes only that blocker.
Restoration requires every other blocker discharged, initialized owned
storage, compatible mode, valid region and generation and no permanent
invalidation. A copied invalid bit is a lazy diagnostic obligation, not a
runtime restoration flag.

The link from general source execution to rule inputs remains a written
conditional simulation. The checker verifies the projected closures and
local operators. It does not automatically translate arbitrary C steps
into these rules. Safety MIR and original native LIR remain separate
checked-AST projections. Erased authority events constrain permitted
access and cleanup observations. The lifecycle theorem still needs
matching initialization, capture, exit and runtime events before using
its restricted optimization and linked guard results.

## Production proof boundary

All paths below are relative to src. Manifest validator-refinement.sha256
binds the preprocessed release units. SHA-256 identities follow.

| Unit | Digest |
|---|---|
| check/borrowck.i | c3dcde51ffc4ff6d780cad76b983e37eb553ced1dcb9fed101884bc17f0753f2 |
| check/regionck.i | 13260a4f1ffcbde61339b5928f124c2b28f753fe4f93276a184d376b0a67f654 |
| mir/lower.i | 21155229ff55764ee824be0f9a4a4b3d6c52b3586a1a2e5ae45572b858ce59d3 |

Two additional conditional source arguments apply to the whole bodies
in check/borrowck.c. Both require canonical equal-length site bitsets,
zero padding, valid nonaliasing allocations for different rows and valid
provenance for invalid rows. They depend on the earlier clear and union
lemmas. The actual command is
`build/tests/check_validator_input --storage build/obj-release/{mir/lower,check/regionck,check/borrowck}.i`
in Bash. The grammar checks full bodies and order. The decoded choices
and the lane proof check selected operators. Relating syntax to loop
semantics still requires a reviewed C interpretation.

* Line 218, sc_loan_assign, called by both application helpers. Self
  returns immediately, which gives x or x∨x. Otherwise strong clears
  both coordinates first and weak retains both. Union establishes the
  site result. The conditional copies source metadata just when the
  destination first becomes invalid. Inactive provenance is unspecified.
  No other row changes. There is no loop beyond the bitset contracts.
* Line 235, sc_apply_loan_flow, called by sc_transfer_borrow_block.
  Finite acyclic ranges must lie wholly below base, scratch must extend
  through base+width with this sum strictly below UINT32_MAX. List nodes,
  counters and every endpoint must be valid, with increasing counters
  representable. After clearing prefix k the first k scratch rows are
  bottom. After each input prefix each exact lane equals its processed
  column union and the last row the processed mismatches. Broadcasting
  the last row preserves it. Recollection folds the completed prefix
  into it. Scatter leaves the suffix unchanged except where a prior
  destination already wrote it. By assignment each processed destination
  equals the ordered fold of its selected values. Inputs are never
  reread during scatter. This includes self and overlapping ranges.
  Each remaining list length or remaining width decreases. The only
  effects are scratch, destinations and first diagnostic metadata.
  No claim that every constructed range is valid follows from this.

sc_apply_loan_call (257) gathers all effect rows before scattering in
summary order. A returned scalar extends the mapped site's ancestry.
Arguments are observed and reservations activated in order, continuation
conflicts applied, then rows transferred, then the existing scalar result
issued. A colliding later output joins. Argument snapshot validity,
unconditional overwrites, preservation of old values on unwritten paths,
recursive summary completeness, unknown effects and external contracts
remain obligations. sc_region_store (714) has a checked grammar and
bounded shifted-store evidence. Its source snapshot is separate from
the target bitset and the combined fallback. Full source refinement of
this store, exported call rows and their producer loops remains open.

### Frontend event inventory

These are required and observed routes in mir/lower.c. Conditions after
the last column remain interfaces to be proved generally. REF denotes
SC_MIR_REF with the indicated SC_REF operation.

| Source operation and producer | Required and observed order | Limits |
|---|---|---|
| Named direct and projected reads, sc_lower_expr_impl and sc_named_field_read | READ_PLACE or DEREF_READ on selected path, REF LOAD for reference value | prior projected-read controls, all other expression forms need path fidelity |
| Borrow and reborrow, sc_extract_place_impl and sc_lower_expr_impl | evaluate base and projections, BORROW with destination, address origin events | valid site mapping, mode and parent |
| Assignment, sc_ref_place_impl and sc_lower_expr_impl | evaluate address and RHS, WRITE_PLACE or DEREF_WRITE, REF STORE for represented leaves | stable RHS and address, no silent alias kills |
| Aggregate construction and copy, sc_lower_stmt_impl and sc_lower_expr_impl | initialization and projected stores or REF COPY, MOVE where ownership transfers | nested initialized leaves, special aggregate and temporary paths |
| Element and slice, sc_ref_array, sc_ref_indirect and sc_lower_expr_impl | base snapshot, index or endpoints, BOUNDS_CHECK, slice read via DEREF_READ or subslice BORROW, projection LOAD where needed | borrowed indexed places mark indirection, precise offsets erased, no full expression proof |
| Arguments and results, sc_ref_snapshot and sc_lower_expr_impl | evaluated arguments, CALL, returned holder or projected result transfer | reads and effects from fixed summaries, indirect calls conditional |
| Scope exits, sc_lower_stmt_impl and sc_lower_exit | selected move/drop, dependent cleanup, ARENA_EXIT as scheduled | hidden reads, user destructors, trap paths and exact exit edges |

sc_region_export_flow (1152) handles STORE, LOAD, ZERO, COPY and MOVE
before ordinary borrow dispatch, bypassing duplicate scalar copies.
sc_region_range (1055) constructs spans. sc_region_export_call (1089)
uses sc_region_input_holders (1071) and sc_region_leaf_holder (1064)
to select argument leaves and reachable backing members. sc_region_read_value
also records by-value aggregate input demand. The order depends on
sc_region_solve final replay after summary iteration, followed by
sc_region_return_sources before the borrow site scan. The existing
25-kind partition still describes ordinary dispatch. REF and MOVE now
have a potentially nonidentity prefix even when their older projection
was identity. Remaining identity cases still rely on companion events.

### Dependency graph and trust

S01 → S02/S03 → S04/S05 → S06, with S10/S11 supplying ordered
events and targets. Initial facts and forward rule closure give S07.
The syntactic fixed point plus S07 gives S08. Reverse suffix closure and
event completeness give S09. S06, S08 and S09 feed guarded diagnostic
replay S28. S12–S23 are independent additional lifecycle and execution
premises. S24–S26 concern reproducibility, hardware and external review.
S27 and S29 underlie the source and kernel claims throughout.

New trusted code in verification/origin_rules.h includes operator decoding,
Boolean quotient construction, coverage of all nine rules, reachability
saturation and product closure. For a finite relation adding every
outgoing edge until unchanged yields precisely finite reachability by
induction on shortest paths. The Cartesian product is sound for independent
may histories because discarded correlations only enlarge the set.
The existing affine rule checks nonnegative linear combinations.
Rejection checks remove four arithmetic weights, nine rules, seven
step/seed contributions, four coverage alternatives, six lane choices
and three source anchors. The generated grammar in origin_source_rules.h
is a change detector. The independent collector and fixtures test the
interpretation and are outside the proof kernel. No proof here certifies
the kernel, Fil-C translation, machine code or arbitrary source lowering.

## S05 before and after

Each item refines the original common-site or aligned-root witness.
The machine-readable ledger retains the earlier columns for S01–S29.

| ID | Previous dependency | New result and production evidence | Discharged and remaining | Class |
|---|---|---|---|---|
| S05.1 | aligned root per use | direct issue seeds product closure | propagation preserves seed, independent roots need canonical entry | conditional |
| S05.2 | per-field holder supplied | prefix ordinal bound, region children and spans | selection within an admitted field, layout premise remains | affine and source |
| S05.3 | array paths | shared child and weak merge, fixtures 18–20 | retention of alternatives, no index separation | conditional |
| S05.4 | shifted descriptors | scaled containment, subslice snapshot and index demand 28–31 | modeled endpoint and observed uses, general offset lowering open | checked arithmetic and regression |
| S05.5 | no aggregate carrier | synthetic leaf holders, gather and scatter | preservation for given ranges, active variant and move guards open | conditional source |
| S05.6 | stable source across writes | sc_region_store snapshot, shifted strong and weak tests | overwrite hazard removed, target inference remains | bounded and written |
| S05.7 | pair witness after every transfer | two histories preserve root coverage | propagation from covering issues, arbitrary sibling access test remains | checked quotient |
| S05.8 | branch-specific holders | may union, conditional fixtures and collector | union retains selected branch, correlations lost | checked quotient |
| S05.9 | repeated sites | closure and back-edge collector | finite prefixes of rule system, full lowering remains | checked quotient |
| S05.10 | result supplied by callee | substituted aggregate rows and scalar ancestry, 21–23 and 32–35 | membership with supplied effects, summary derivation open | scoped and bounded |
| S05.11 | generation validity | separate generations and reused address in collector | model distinguishes reuse, runtime epoch premise remains | bounded |
| S05.12 | unknown address | retain weak alternatives when represented | no conversion of UNKNOWN to a site, missing backing remains open | outstanding |
