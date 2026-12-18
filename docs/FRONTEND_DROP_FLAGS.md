# MSC-024 ownership dataflow and runtime drop flags

This increment continues the [conditional frontend cleanup theorem](FRONTEND_CLEANUP.md) from validated implementation `fcc7b594393a8dbe821a6d1ccbb464b6e2b3825b` and documentation record `c9da9c83f5d2dc12294b6c962db3fbfbdff5d04f`. The production function implementations retain their original source. The new proof gate establishes additional conditional source correspondence, extends the fixed exit and move-analysis inventories, and independently observes destructor traces on both backends.

## Initialization and ownership projection

Let the concrete state of a whole declaration activation be U (uninitialized), I (initialized owner), M (moved from), or D (retired). An initialized nullable pointer or aggregate may contain no resource token, so the flag represents initialization of the whole owning place, not the number or nonnullness of its resources. A distinct component of the semantic state holds the resource identities and subobject obligations. A declaration executed again on a loop edge creates a fresh activation.

The two existing compiler lattices are finite. The new [projection rules](../verification/drop_flag_rules.h) give separate concretizations for the same six names:

| Compiler state | Must interpretation | May interpretation |
| --- | --- | --- |
| UNREACHABLE | empty | empty |
| UNINIT | {U} | {U} |
| INIT | {I} | {U,I,M,D} |
| MOVED | {I,M} | {M} |
| DROPPED | {D} | {D} |
| MAYBE_UNINIT | {U,I,M,D} | {U,M,D} |

At a reached program point the possible concrete state lies in the intersection of the two concretizations. The new checker independently checks the inclusion law for every pair of abstract elements in each join and every concrete member in each of the four production pointwise transfer classes (identity, initialize, move, drop). For arbitrary predecessor sets, repeated binary join preserves inclusion by induction on the list of predecessors. For arbitrary finite execution paths, induction on the selected instruction preserves inclusion at every related point. The previously checked monotonicity and finite ascending iteration of the block solver establish its fixed-point property under correct predecessor, entry and MIR transfer classification. Unreachable information may be overapproximated by the nonstrict constant transfers. No exact reachability claim follows from this result.

For any represented reached state, `sc_record_owns` must choose YES only if the state is I, NO only if the state is non-I, and MAYBE permits either. The checker proves inclusion of the concrete occupancy in the resulting abstract set across both lattice concretizations. Union of the action annotations and the existing cleanup guard law then apply to the actual selected path. UNKNOWN is still outside this reached-state guarantee.

## Runtime flag relation

The mathematical runtime projection is a flag cell with a presence predicate and a Boolean value. For U, I and M the cell is present and equals (state = I). D means the binding has retired; a stale stored bit is unobservable. The relation is specifically for a local requiring a flag under `sc_mark_drop_flags`. Locals with statically determined occupancy use the existing ALWAYS/SKIP proof. The declaration identity and activation, including its generated flag name, must resolve to the corresponding runtime binding.

| Event | Abstract postcondition | Runtime projection |
| --- | --- | --- |
| Declaration without initializer | U, new activation | Fresh false cell |
| Completed initializer, parameter binding | I, new activation | Fresh true cell |
| Whole-place assignment | I | True after store |
| Whole-place move | M | False in the moving identifier's evaluation |
| Valid `_Take` from nullable field | Root remains I, field transferred and null | Root flag unchanged |
| Read or borrow | State unchanged | Cell unchanged |
| Normal scope exit | D, with one selected destruction or no live obligation | Retire the cell; no subsequent read through the retired binding |
| Defined terminal trap | No subsequent normal state | No successful-exit postcondition |

The checker partitions the complete finite domain of concrete states, flag presence and Boolean values. The base is a retired/inactive binding. For each admitted event, the abstract lifetime transition and separately defined flag operation preserve the relation on all related pairs. A completed scoped drop has the exact destruction selection in the prior guard theorem. Each variable activation has an independent cell; a transition touching one identity frames others, except explicitly transferred obligations. The step relation composes along arbitrary selected edges and loop iterations, using the projection law at joins. A whole transfer consumes the source obligation and initializes the destination. The replacement theorem continues to require evaluating the RHS, capturing the prior value and its occupancy after the RHS, storing the replacement, and consuming only the captured obligation. The selected guarded block uses the saved flag, regardless of the new destination's flag. These are checked induction schemas over the finite pointwise domain, with the structural induction/composition rules and semantic interpretation trusted as specified.

The exact exit helper body for `sc_drop_flag_name` constructs the fixed nine-byte prefix plus the complete interned name; equality of such prefixed byte sequences implies equality of the suffix names, by prefix cancellation. The interner must preserve and identify exact byte strings, lengths must be representable, and generated names must resolve to the correct lexical binding independently of other names. `sc_exits_free` frees the owned stack buffer and zero-initializes its fields. This rule requires the realloc-owned stack (an arena-owned snapshot is not freed through this function) and no live aliases to its released backing allocation. The independent copied exit plans remain framed.

The remaining four move-analysis source functions now have exact admitted bodies. For a reached named local that is neither a temporary nor an excluded MIR place, the readable predicate authorizes only INIT, by the must concretization. MOVED, UNINIT, MAYBE_UNINIT and DROPPED select their existing diagnostics. Owned field writes to tracked root locals require INIT or unreachable. The named owned-record partial move check retains its rejection contract; supported nullable-field `_Take` and temporary residual glue retain their different semantics. `sc_check_moves` invokes the checked per-function pass across the finite program and returns the diagnostic gate result. Diagnostic emission, valid MIR classification, type ownership, and function traversal input contracts remain premises.

## Production correspondence scope

The existing `--cleanup` proof and all 26 original body checks and eight dispatch checks remain unchanged. The new `--drop-flags` command consumes the same six release preprocessing units as the corresponding production compiler objects, using the existing syntax-directed source machinery and Horn inference kernel.

| Additional admitted bodies | Count and scope |
| --- | --- |
| `sc_drop_flag_name`, `sc_exits_free` | 2, original exit inventory now 7/7 |
| `sc_check_local_readable`, `sc_check_partial_move`, `sc_check_field_write`, `sc_check_moves` | 4, original move inventory now 12/12 |
| `lir_store_drop_flag`, `lir_declare_drop_flag`, `lir_lower_expr`, `lir_lower_lvalue_addr`, `lir_begin_temporary_drops`, `lir_lower_drop` | 6, native instruction-builder and destructor routing |
| `sc_emit_drop_flag_decl`, `sc_emit_temporary_decls`, `sc_emit_expr_value`, `sc_emit_short_drop` | 4, C text construction and destructor routing |
| `sc_overwrite_body`, `sc_is_temporary_record`, `sc_plan_temporary_move_in`, `sc_plan_temporary_move` | 4, including the inline selector checked in both backend subjects and type checking |

Ten additional dispatch-site checks cover two MIR origin-emission sites, three native routing regions (local/static declaration, expression replacement, parameter declarations) and five C routing regions (identifier move, assignment, parameter, variable declaration and overwrite statement). These are scoped checks within larger functions. The existing `sc_mark_drop_flags`, `sc_overwrite_block`, `sc_drop_record_fields`, `sc_exit_drop_plan`, and plan consumers connect the checked source shapes across the stages. The previously checked body counts remain recorded separately, including overlaps with the original arena evidence.

Native flag creation emits a constant/store or initializes a static data cell, and the move/assignment wrappers perform the indicated before-move clear or after-store set. The native declaration routing may initialize a true flag before complete object initialization; the relation applies on successful completion of that declaration, with no observable flag use during incomplete initialization. The C emitter creates the corresponding Boolean declaration and comma-sequenced updates. The entry state, ABI parameter storage, correct symbol resolution, successful expression evaluation, MIR-to-AST origin association, native register/memory builder, actual emitted C evaluation, full loop/switch/branch CFG generation and all downstream instruction correspondence remain explicit premises. The theorem does not claim actual machine flags for arbitrary programs.

The overwrite selector admits only YES or MAYBE bodies; NO and UNKNOWN yield the plain-store path according to the existing specification. The constructor and selection rules remain subject to correct runtime occupancy. Both emitters' short/drop-call routing is checked, including null guard selection and the order of destructor versus release in the C emitter. Actual destructor contracts, heap/arena memory effects, nullness, recursive array and tagged-union semantics still require their own proofs.

## Temporary objects

The type-checker source rule checks the supported temporary-expression classification and recursive traversal of ternary/cast expressions. It checks the moved-field path construction, exclusion of custom-destructor paths, residual glue generation, fresh capture plan attachment and insertion of a guard around the residual destructor call. As in the previous leaf theorem, the transferred subtree is excluded and all remaining live active leaf obligations are retained under the field/glue premises. The required temporary lifetime is one full-expression activation.

The emitter rules check that the capture cell starts false, the selected value is copied before the flag becomes true, and the existing ordered completion list consumes the guard once. The finite activation/leaf partition proves the cleanup versus transfer count for an arbitrary leaf under that relation. It relies on correct selected-expression evaluation, one capture per plan in the admitted activation, correct field identities, representation-copy semantics and ordinary destructor effects. Unselected alternatives have no captured obligation. The proof includes the earlier replacement law and composes with the previously checked ordered cleanup and open-arena drain domain. It leaves full temporary and destructor executable correspondence open.

## Borrow and epoch projection

The new `--borrow-projection` stage consumes `check/borrowck.i` from the actual release object. It admits four original borrow-checker bodies, `sc_bstate_copy`, `sc_bstate_join`, `sc_bstate_equals` and `sc_invalidate_conflicting`, and the inline `sc_place_conflicts` body. Three dispatch sites check the BORROW, COPY_BORROW and ARENA_EXIT source shapes. The original nine region-source functions and existing MIR routing checks remain unchanged.

An arbitrary loan membership bit and invalidity bit each join by disjunction. The checker establishes pointwise union, growth and change detection; the relations extend over arbitrary finite locals and loans by product and list induction. A conflict invalidates an existing member with overlapping MIR bases/field paths if a write conflicts or a non-two-phase mutable loan conflicts with a read. Already invalidated and explicitly skipped locals frame their marker. The prefix/exists accumulator checks that such conflict witnesses are preserved. The lexical arena-exit site marks holdings of a loan of that arena identity. Region retirement and reset retain the prior epoch projection. Diagnostic witness metadata is outside the equality projection.

The comparator's premise is correctly classified MIR local identities and disjoint field paths. It does not determine semantic aliasing for arbitrary indirect storage. Complete alias construction, borrow/reborrow authority, suspended-parent and two-phase activation semantics, full borrow CFG fixed point, diagnostic witness choice, region summary correspondence, allocation origin construction and dynamic epoch binding remain open. These restricted checks complement the earlier bounded Core 4 loan and region results.

## Replay and qualification

Run `make -j6 verify-proofs`. The new proof outputs separately report 20 extra exit/move/emitter/constructor body checks, ten scoped routing sites, twelve source mutation rejections and ten missing-premise rejections; borrow projection additionally checks four borrow bodies, one inline comparator, three scoped dispatch sites and four mutated source rejections. The concrete drop-flag fixture uses an independent token and destructor-trace oracle for both conditional paths through unset initialization, replacement, movement, loop continue/break and early return. It runs through driver Fil-C, optimized emitted C23 built with Fil-C, retained-check native and optimized native, eight traces. The previous Core 4 fixture and hardware subjects retain their own accounting. The proof gate and unified report require all the previous evidence and these additional results.

MSC-024 remains partial. The original containment, aligned initialized storage, allocation exhaustion and host-service failure acceptance criteria remain. Further proof requires complete frontend object/loan/alias binding correctness, full expression and CFG refinement, general destructor effects, arena lifetime and layout correspondence across supported cases, LIR artifact fidelity and complete native selection/regalloc/encoder relations. Physical Linux AArch64, Windows x86-64, both macOS architectures, and independent external review remain required. Reproduced proof and runtime evidence does not fulfill those missing physical qualifications.
