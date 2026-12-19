# MSC-024 GD7 · Last use across repeated loan sites

[Subject](../verification/gd7.sc) · [Kernel](../verification/gd7_check.c) · [Measurements](verification/cfbea8e.md) · [GD6](GENERALIZED_OWNERSHIP.md)

## What changed

GD6 proved conditional segment substitution for carry. Its single child survived the header and its scoped child expired within one pass. Its separate heap example did not travel through that header. Its GD6-10 premise concerned completeness of decoded reference uses. GD7 checks a different source program. It derives demand for collect, joins that demand to a forward solver reconstruction and carries two potentially non-null owned members through the same segment. All prior carry premises still apply to carry.

### Replay

Run `make -j6 verify-gd7` in an isolated checkout. To replay without invoking the compiler, start at the extracted review root.

~~~text
sha256sum -c verification/gd7.sha256
build/tests/gd7_check build/tests/gd7.cert verification/gd7.sc
build/tests/gd7_check build/tests/gd7.cert verification/gd7.sc --mutations
build/tests/gd7_heap
~~~

Always verify the manifest first. It binds both sources, the generated C translation unit and the exact certificate. The standalone checker interprets selected fields. Administrative row metadata outside its interpretation is covered only by the digest. A digest establishes identity relative to the reviewed manifest. It cannot prove extraction fidelity.

## Judgment

Fix a fresh activation, a valid by-value Record and unsigned 64-bit x, end and cut. Each of first and other is null or owns a distinct live int allocation. The tag, holders and scratch occupy separate valid regions. Service calls succeed. Under the [kernel contracts](verification/gd7/kernel.tsv), at entry and after each successful pass the source holder sites are included in the observed header rows. Every demanded use in this fragment has a valid binding. Each returning pass preserves the owned allocation partition. Exit reads both bindings before the conflicting parent write and selects each remaining non-null member once in reverse order. These conclusions concern the interpreted source, solver projection and selected emitted operations. Executable observations have a separate finite denominator.

The frontend generates safety MIR, native LIR and C separately. The proof dependency order is source grammar → holder equations → demand and relative transition cases → comparison with independently reconstructed solver rows and interpreted emitted operations. A separate observer supplies production rows. No row is used to seed the least solution. The static witness does not determine how often a branch runs.

## Holder derivation and last use

A holder is a storage path that transports a reference. Its key contains the activation, declaration occurrence and full member path. An installed reference names an issue event, parent and backing generation. Copying preserves that name. A replacement changes the binding and may leave copies elsewhere. The private name of an occurrence includes iteration, expression and ordinal. For collect, p denotes r.tag, h.older and h.latest are distinct holders of aliases of that same int, and scratch denotes a new arena int. Reading the two fields does not imply separation of their referents.

The closed parser consumes declarations, initializer, loop, reads and continuation. The parser recognizes fixed formatting. Each recognized action generates a use set U and a replacement set K. Copy uses its source even if the destination dies. Issue uses p. Store uses scratch and latest. The reset kills scratch. Both loop exits and the transfer bypass are explicit. For a program point i, iterate from empty

    D(i) = U(i) ∪ ((⋃ D(successor)) ∖ K(i))

The terminal continuation has empty demand. Union and removal of a fixed set are monotone. Each strict update adds at least one of 13 × 4 bits. A bit at round k witnesses a finite path to a use before any replacement, by extending a successor witness or taking the immediate use. Conversely induction on the shortest such path places each required bit in the fixed point. A second search checks this characterization from every point. The equation gives possible CFG demand, allowing infeasible branch combinations. Actual last use is continuation-specific. A finite observation with no later read cannot establish expiration.

At the header all of p, older and latest can be required. At the first assignment only p and latest are incoming demands. Immediately before issue the shifted older and p are required. At the scratch store all four are required. After the first exit read only latest and p remain. After the second only p remains. A write via p between the reads leaves a demanded invalid holder and triggers SC0401 in the negative companion.

## Multiplicity and the back edge

Number seed issues 1 and 2. After i successful iterations, older and latest contain ordinals i+1 and i+2. A pass copies the second binding to the first and issues ordinal i+3 into the second. Abstract ordinals 1 and 2 to site bits 2 and 4 and every later issue to bit 8. Their parent has bit 1. Hence the possible ordered pairs are (2,4), (4,8) and (8,8). The last pair always contains distinct references. The checker uses relative names for previous, current and fresh and checks successor membership. The next application renames current and fresh to previous and current. Activation stays fixed, while the natural iteration advances. There is no bounded dynamic serial number in production.

More generally, at any fixed holder class and site, abstract a finite set of demanded live instances by existential membership. Empty maps to false, singleton to its membership predicate and union to OR. For an arbitrary changed leaf let L and R summarize all unmodified subtrees. Replacing the leaf changes (L ∨ old ∨ R) to (L ∨ new ∨ R). Both parenthesizations agree and either surviving subtree suffices. Induct on the path to the leaf, then on the sequence of updates. Copies introduce another witness. Removing one occurrence can never justify clearing a merged site without excluding all other witnesses. The checker verifies the Boolean laws on subtree summaries. Arbitrary multiplicity follows from this induction for the abstraction. Actual source installation, overlap and use extraction remain separate premises for general programs. The bit alone cannot justify parent restoration.

For N explicit shift fields indexed j from zero, after i passes the issue ordinal is i+j+1. The static site is min(i+j+1,N+1). Thus the header set for j contains exactly j+1 through N+1. The shifted row contains min(j+2,N+1) through N+1. Entry adds j+1. A back edge shifts the neighbor set down one field and supplies the last singleton. Every element has a finite iteration witness. This proves leastness for the specified equations. The archive's many7 checks actual production instances at seven widths. General source lowering of this family remains open.

## Solver connection

The production solver propagates origin sets and invalidation forward. It reports a conflict lazily at use. Backward demand here belongs to the independent semantics. The checker does not attribute an unobserved backward table to production. See [borrowck.c](../src/check/borrowck.c) and [lifetime regressions](../verification/lifetime_cfg.h).

The observer checks the production output against statement-by-statement replay. The independent kernel uses seven block entries initialized to bottom and fixed transfer rules for administrative copies, issues, scoped expiration and overlapping writes. On this graph conflict masks are fixed by the pinned place and ancestor relations. Transfers are monotone on the product of site and invalid bits. The join loop adds bits until stable. Each propagation from bottom is below every solution by monotonicity. At stability every predecessor result is included. The kernel compares all 38 site masks and invalid bits at all 116 boundaries, including temporaries. At the header slots 34 and 35 contain masks 14 and 12. After shift and issue they contain 12 and 8. At the exit dereferences temporaries 28 and 31 contain 14 and 12. The parent write invalidates the children, and the subsequent record drop invalidates the parent. Scratch is reissued from site 4 even if its prior static row is invalid. The solver marks it invalid at arena exit. The source reset precedes that exit with no intervening use.

## Ownership, generation and projections

Each path is exit, body without transfer or body with transfer. The guard x < end guarantees that the increment is representable. Inside the body x < cut chooses the transfer. No termination argument is required to compose finite prefixes. Three age classes times four nullness masks times three paths yield 36 rows. Heap token bits denote distinct opaque allocations. On transfer the first token moves through local and incoming while other stays fixed. The emptied field yields a null captured old value. Installation advances its version, including installation of null. The allocation identity itself survives. The header contains no temporary cleanup duty. Exit releases other then first if present. The C fragment checks copy and issue sequencing, interprets _Take, capture and installation, and checks the final read and drop call. It trusts surrounding guards and the drop helper contract. The heap harness intercepts sized releases and compares actual order. There is no separate Boolean drop flag in this subject.

Scratch belongs to the lexical arena of the current iteration. The symbolic epoch is relative to the header. Freshness follows from the iteration binder even when a later allocation gets the same numeric base. The separate gd7_lir interpreter interprets word operations in both graphs and tracks occurrence labels on selected stores or promoted copies. It checks arena release and permits repeated modeled addresses. Native incoming heap words are opaque and the graph has no general external heap release proof. The checked native executable enters with null fields. Neither physical heap-address reuse nor arbitrary platform services follow.

## Wire and trusted boundaries

The [wire](../verification/gd7_format.h) is a local ABI image with 32-bit version and count, five origins, 128 observation slots and 36 rows of 16 words. Only 116 observation slots are active. Each observation carries a block, offset, kind, operands, path depth and field endpoints, then two byte arrays. Block entries encode 100 plus the terminator kind and both targets. Each edge records relative activation and iteration, age class, ownership mask, path, incoming site pair, outgoing relative names, epoch increment, installation increment, residual ownership, two releases and the continuing descendant indicators. Zero in the first two columns is the current binder. Offline replay reconstructs each edge from its index. No recursive-frame witness is encoded.

Status 0 means accepted, 1 rejected, 2 unsupported version, 3 representation capacity exceeded, 4 missing input or internal failure. The checker, Fil-C execution, observer mapping, source type assignment and macro contracts remain trusted. The [assumption ledger](verification/gd7/premises.tsv), [primitive routes](verification/gd7/routes.tsv) and [production census](verification/gd7/functions.tsv) distinguish conditional implementation evidence from unrestricted correspondence. The next obligation is to generalize the holder-to-slot map beyond fixed fields to production region layout and alias-sensitive range construction, including weak writes and hidden uses at calls and destruction.

## From the source holder to the production slot

During extraction [gd7_slots.h](../verification/gd7_slots.h) walks checked types, counts reference leaves, and compares holder numbering with the region builder. Only the verification build observes the solver. For the pinned subject, two reference fields of h and two of its initializer occupy slots 34 through 37. An independently tabulated list of ten source offsets, widths and input and output intervals checks the actual aggregate flow records. It excludes extra intervals and weak writes in this example. It does not prove the frontend type assignment or generalize to arbitrary arrays. A supplemental four-element array uses one merged slot. The observed mask 62 includes both the repeated and initialization sites. It cannot distinguish elements.

The review bundle's closure7 extends the backward check to the 116 recorded cuts. Its independent use and definition list includes administrative transports through private temporaries. It solves after-statement demand and searches for finite paths from each successor. Of 4,408 coordinates, 269 have demand. For the initial segment and the three relative ages it checks 715 required bindings against valid production site rows. This includes the back edge. At read completion the previously needed older binding disappears from demand, then latest disappears, then p. No generation or authority decision follows from the absence of a use in a finite run. This additional check depends on the pinned transfer list, including which administrative aliases constitute a semantic read. It requires the versioned manifest and main checker first.

The [conflict example](../verification/gd7_conflict.sc) moves the write ahead of a surviving read. The generated cut family in [gd7_cuts.c](../verification/gd7_cuts.c) checks that every write with any subsequent sibling read conflicts, including the cut just before the last read. The cuts are finite evidence for the rule. Parent use through an unrelated abstract alias and disjoint byte ranges outside these roots remain separate obligations.

## Conditional whole-source refinement

For sc_apply_loan_call in src/check/borrowck.c the release unit build/obj-release/check/borrowck.i and debug unit build/tests/gd7_debug.i are the proof subjects. The [row interpreter](../verification/gd7_runtime.c) consumes the complete two-loop body. It decodes accumulation, weak update and growth modes. For an arbitrary coordinate, let F(r) be the disjunction of inputs in row r at call entry. For an empty row F is false. Clearing starts that fold at bottom. Extending a prefix adds the next source by disjunction, for both the site bit and the invalid bit. Only disjoint scratch has been modified at the end of any first-pass prefix. Thus every F is frozen even for destinations aliasing later inputs.

The second pass begins at the same base. After each destination the new bit is F(r) or (weak and previous). Duplicate destinations compose in list order. Growth is the disjunction of changes returned by ancestry extension on returned-parent rows. The 128 Boolean valuations check these successor laws independently for each configuration. Induction over finite range and row prefixes yields the caller postcondition. Valid initialized bitsets, legal finite lists, representable increments, dedicated scratch, correct sc_loan_assign and sc_extend_ancestry contracts and successful helper completion are premises. The routine has no independent failure return. The theorem excludes diagnostic provenance, failure of allocations inside helpers and whether summaries encode every body effect. The relay case checks an additional returned descendant, with parent mask 8 and ancestry 9. It supplies one application of the call rule outside collect. General recursion remains open.

## Read eligibility

For a holder and site surviving the outer filters in sc_invalidate_conflicting, let W denote a write, T a reservation, M mutability and C the disjunction of direct and ancestral conflict. The old update guard is C ∧ (W ∨ ¬T) ∧ (W ∨ M). The new order evaluates the last two factors before C. The update and first matching site are unchanged because the place and ancestor queries are read-only and total on valid states. Shared reads of shared sites and reservations now skip those walks. The transfer and projection proof decoders follow the new body. This reduces redundant work without changing diagnostics, borrow admission or the number of represented sites.
