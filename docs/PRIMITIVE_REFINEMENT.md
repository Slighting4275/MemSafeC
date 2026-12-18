# MSC-024 primitive transition refinement

## Claim and scope

For the control graphs extracted from the checked subjects below, replay establishes a forward simulation on cut positions and ordered projected events. Every finite walk starting at the initial cut has a matching path in the corresponding production safety MIR. This includes walks repeating a cycle arbitrarily many times. A selected branch is a label on a walk. Feasibility under a particular integer valuation is a separate question. A designated terminal call ends the projection at the call. This result is conditional on the source graph interpretation, the initial bindings and the stated projection. It supplies local path evidence to [the existing calculus](FRONTEND_SIMULATION.md). General S10.24 remains open.

The [registry](../verification/primitive_registry.tsv) quantifies over a compatible pair of input states and an arbitrary indicated query. The word column specifies required observations. Entries describe individual routes. Codes 1 through 11 denote open, external, defined, local algebra, bounded comparison, conditional transition, inductive model, conditional source, checked instance, general production and executable evidence respectively. They overlap. No route is promoted to 10 or 11. Replay checks the alphabet, field structure and classification syntax. The English interpretation still needs review.

The [constructor audit](verification/primitive-constructors.tsv) separates ordered lowercase atoms from uppercase recursive premises. Reading a row left to right threads one history, endpoint and projected output through all premises. Child premises use strict subderivations of the indicated sort. Concatenation has the empty word as identity. An empty production consumes neither a child nor a visible event. Scope and activation must be current at each cut. X cuts at termination and supplies no normal state. See the [route inventory](verification/expression-routes.tsv) and [statement branches](verification/statement-routes.tsv) for individual dispatcher paths. A route annotation is an applicability judgment, not proof of every branch.

## Order audit

The original 70 rules and 14 sorts remain byte-compatible. Seven PR1 clauses add alternatives. D describes an evaluated place, including address effects. Extracting a structural path alone cannot discharge D. Direct-root permits a silent local destination. Plain-store and place-compound order destination, RHS, optional old read, write. The old EDw and EDrw commute only with separately justified independence, for example an inert local address. The owned EDcwu path records a particular lowering order. A pre-install demand is not destructor execution. Require stable destination and distinct incoming, old and external views, then capture, install and destroy. Effectful owned addresses still need separate evidence.

A direct address requires D before q. Indexing needs base, index, check and access, while subslicing needs base, lower, upper and a valid derived descriptor. Collapsed places still need those computations. Preserve the independent [range and projection premises](EXPRESSION_SEMANTICS.md). The scalar-result and binary-result alternatives materialize a temporary after the value. The two-argument summary observes both evaluations then the call. General calls require parameter substitution, activation freshness and an actual summary or a body derivation. A move needs a live source. Return capture precedes cleanup, and output effects follow cleanup. Defer-step selects then evaluates the registered syntax with current values. General repeated registration needs a separate lifetime argument.

A diagnostic probe put printing calls in the index and RHS of plain and compound assignments. Both parent backends printed 213456. MIR called the index before the RHS in each pair. The new native scalar store computes the address before lowering the RHS for an index call through zero or more casts. Generated C binds that address in the existing statement-expression dialect before assignment. The permanent probe requires 123456 on both backends. The original compound route already sequenced these calls. This covers direct call subscripts. Arbitrary nested address expressions, base versus index evaluation, aliasing RHS writes to an index, trapping computations and other C operand sequencing remain outside this correction.

## Transition certificates

PR1 is the exact ASCII header in primitive_rules.h followed by seven named cut proofs in sim_case format and four named relations encoded by sixteen rows of bit masks each. See primitive_producer.h for the deterministic writer. The prover saturates a product graph. Acceptance reconstructs the clause cuts and checks the relation independently. For each machine with initial set I, source step F, target step G and interpretation J, require all diagonal I pairs in C, C contained in J, and (F(s,a), G(t,a)) in C for every (s,t) in C and enabled source action a. A negative F disables an action. Thus by induction on word length, every enabled finite word preserves J. The bound of sixteen is on state indices only. A larger closed relation satisfying the inclusions also suffices. The following machines are separate projections.

* Owner tracks empty, live, incoming, captured, installed, moved and terminal phases against receiver, incoming, snapshot and stop bits. Transfer back and ordinary destruction have different transitions. Terminal destruction preserves the prefix without promising completion.
* Epoch queries one fresh generation. Open, allocate, acquire and discharge demand, reset, release and observe preserve open, valid and pending bits. Reset and release are disabled under demand. Reuse of physical storage requires an independent freshness argument.
* Projection compares paired equal, distinct or barrier components, each either retained or erased. A definite distinction in the abstract path requires a distinction in the full path. Loss of a suffix may lose precision. Physical overlap is an additional premise.
* Suffix preserves a queried outer binding bit while a current suffix is appended or removed. Identity lookup requires the existing symbol and declaration theorems. Sibling scopes cannot substitute for ancestors.

These machines use local action indices, including distinct occurrences of repeated letters. The tables define their semantics. They do not automatically form a product on a common production history. The earlier possible-fact inclusion, definite-fact reverse inclusion and path-relative joins still require compatible object, activation, generation, origin, authority, lifetime, pending cleanup and surviving storage witnesses. Exactly-once physical destruction also needs unique registration, guards, execution and progress. No new arbitrary alias, interprocedural completeness or runtime assumption is discharged.

## Cut witnesses and derivation existence

For each generated scalar function, primitive_source.h traverses checked objects without MIR decisions. It builds a graph of source obligations, retaining both conditional successors and closing the while back edge. It resolves identifiers and checks cleanup order against the registered suffix. Each cut carries one rule, a span, required keys, a projected action and successor information. Terminal extraction in primitive_stop.h separately checks the syntax and builtin identity of a deferred exit. No other arbitrary terminal or live summary is admitted.

Let M map cuts to (block, statement index) and let ⇒ denote zero or more goto-only transitions from block ends. The relation is “at cut i with production position able to reach M(i) by ⇒ and the same projected history”. The initial position must reach M(0). A silent node h,g,f,s,v,d is allowed only on the specified administrative, pure or direct-place paths. For an event node require the corresponding production statement and advance one statement. For b require the actual matching branch terminator, with true and false checked separately. Each resulting position must reach the corresponding mapped successor by ⇒. Stop a goto search after the block bound, since further repetition cannot yield a new destination. Return x requires a return terminator. Terminal p requires the checked exit call and argument, has no successor and relies on the exit service. There is no requirement to delete a statically present continuation.

The empty walk instantiates the zero prefix. Extend any live prefix by its last named step. Local elimination supplies a fragment and the same successor relation, so concatenating words supplies Pl. A final terminal edge instead supplies Pp. All cuts are checked even when a particular execution skips them. This constructs a derivation for any finite walk by length induction, with no circular appeal to completed loops. The checker verifies the finite simulation relation and the calculus checks prefix composition. Their interpretation as source execution still depends on the graph abstraction. In particular this is not a serialized E/S derivation tree for arbitrary input, a proof of arithmetic feasibility, a progress theorem or a verification of lowered binaries.

primitive_witness.h separates worklist proposal from acceptance. Each line starts with two eight-digit lowercase hexadecimal positions followed by PR1 and decimal function offset, cut, rule letter, source offset and length, successors, operation (256 plus kind for terminators), two local or target fields, production offset and callee. Replay reconstructs the graphs, parses positions, checks bounds and the redundant rendering, then checks the relation against actual objects, including spans, locals, temporaries, argument keys, region labels and CFG consistency where applicable. The trace alone cannot reconstruct the full compiler objects. Trust includes checked-tree access, source extraction, selected event semantics, front_place, front_cfg, the relation checkers, compiler and platform. The generator is outside the acceptance rule. Agreement of two consumers of the same extractor cannot validate a shared extraction mistake.

Eight masks select combinations of deferred update, nested arena reset and nested arithmetic calls. Each runs with seven bounds from zero through six. The ordinary interpreter and both executable backends check concrete results. The additional add function is checked at its own entry. Calls in the caller graph are atomic summaries. Dynamic activation and storage freshness remain supplied except for the individual interpreter checks. The 1024-entry limits and inherited interpreter limits are implementation bounds. The verifier is specialized to these inputs and fails closed on missing obligations. It is not a general user-facing admission procedure. Additional slice, partial-move, tagged switch, jump and destructor cases retain their older classifications.

For N cuts, B blocks and E edges the witness stores O(N) positions. Goto closure costs O((N+E)B) worst case in addition to CFG and key lookup. This verification pass is absent in ordinary compilation. Production predecessor construction remains amortized O(V+E). A closure certificate requires O(states² × actions) checks. The benchmark separates replay from generation.

## Source correspondence and replay

Under valid initialized prefixes, representable extents, sufficient resources and preserving reallocation, sc_mir_add_block appends a fresh initialized block and sc_push_var appends one current-depth declaration. sc_enter_scope increments a representable depth. Under a well-bracketed depth-sorted stack sc_leave_scope decreases the remaining current suffix at each pop and restores all earlier entries. Capacity and depth guards now fail before wrapping. The block allocation contract assumes the supported 64-bit host. These are conditional refinements using complete preprocessed body predicates and local laws. The C execution model, allocation contracts, scan argument and correspondence of caller inputs remain trusted.

Run make verify-primitive-refinement from an extracted tree with Fil-C. Replay the archived files using the following commands with REVIEW pointing to the extracted review directory.

```sh
build/tests/check_validator_input --check-atoms "$REVIEW/evidence/primitive.rules" build/obj-release/mir/lower.i verification/primitive_registry.tsv build/tests/replayed.tsv
cmp build/tests/replayed.tsv "$REVIEW/evidence/primitive.tsv"
build/tests/lifetime_control --primitive-replay "$REVIEW/evidence/primitive.cert"
```

The review package includes REPLAY.md with the historical certificate, sealed evidence and comparison commands.

## Dependency graph

```text
checked syntax + source interpreter + scoped keys -> source obligations
production checked trees -> safety MIR -> positions and projected observations
obligations + observations + proposed map -> verified initial cut and local edges
local edges + P / X prefix rules -> finite walks on the checked graphs

preprocessed helpers + allocation and stack premises -> conditional source refinements
model definitions + PR1 rows -> inductive owner, generation, projection and suffix invariants
v1 child proofs + justified atoms -> ordered composition under PR1 alternatives
```

The last three lines support the first four only where the models refer to the same objects and history. In particular, no implicit rule converts independent closure certificates into simultaneous ownership, authority and lifetime preservation.

## Before and after

The [assumption ledger](verification/primitive-assumptions.tsv) names each old premise, new disposition and residual assumption. Source queries quantify over one selected history, arbitrary input objects and their related abstract facts. A local event appends its projection to both histories and advances the mapped positions. A silent cut appends nothing. Projection closure proves no false distinction in the model. Suffix closure proves restoration of a queried outer presence bit. Ownership and epoch closure prove only the phase and flag implications above. These four conclusions no longer need to be supplied for the abstract machines. Identifying actual production events with their inputs remains a separate obligation.

For direct generated assignments, w consumes WRITE_PLACE and its RESET_TAG companion as two cuts. Compound += also requires the old read after RHS evaluation, and value materialization has its own INIT. The scalar arithmetic slice here uses integer literals, direct reads, addition, less-than and equality on the generated range. Neither an arbitrary terminal arithmetic transition nor a whole source prefix may be substituted for l. The terminal cut is independently recognized as SC_BI_EXIT in checked syntax. Its nonreturn and status remain an explicit external contract. There is no unwinding or cleanup after termination.

The trust boundary includes the exact token matching of helper bodies. Boolean elimination checks old-slot preservation, shadow resolution and selected edge membership for an arbitrary queried bit. It cannot recover a source condition value from a MIR branch, prove array allocation correct, or prove execution of the matched C tokens.
