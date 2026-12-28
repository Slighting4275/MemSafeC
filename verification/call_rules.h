/* These grammars constrain the domain of the following interpretation.
 * Their acceptance alone is not an implication about reachable facts. */
static bool call_bodies(const char *unit) {
    return cleanup_body(unit,"static bool sc_region_shared_member(",
        "const ScRegionCheck *check, const ScBitSet *left, uint32_t i, "
        "const ScBitSet *right, uint32_t j) { "
        "for (uint32_t a = 0; a < check->origin_count; ++a) { "
        "if (a == SC_REGION_NULL || !sc_bitset_test(left, a)) continue; "
        "ScRegionView x = check->origins[a].view; "
        "for (uint32_t b = 0; b < check->origin_count; ++b) { "
        "if (b == SC_REGION_NULL || !sc_bitset_test(right, b)) continue; "
        "ScRegionView y = check->origins[b].view; "
        "if (a == SC_REGION_UNKNOWN || b == SC_REGION_UNKNOWN) return true; "
        "if (i < sc_region_width(x) && j < sc_region_width(y) && x.slot + i == y.slot + j) return true; "
        "} "
        "} "
        "return false; "
        "} "
    ) && cleanup_body(unit,"static bool sc_region_nonempty(",
        "const ScBitSet *row) { "
        "for (uint32_t w = 0; w < row->num_words; ++w) "
        "if (row->words[w]) return true; "
        "return false; "
        "} "
    ) && cleanup_body(unit,"static ScRegionBinding sc_region_binding(",
        "const ScRegionCheck *check, const ScBitSet *actual) { "
        "ScRegionBinding binding = { .actual = actual }; "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (id == SC_REGION_NULL || !sc_bitset_test(actual, id)) continue; "
        "if (binding.present) binding.multiple = true; "
        "binding.present = true; "
        "if (id == SC_REGION_UNKNOWN) { "
        "binding.unknown = true; "
        "break; "
        "} "
        "binding.single = check->origins[id].view; "
        "} "
        "return binding; "
        "} "
    ) && cleanup_body(unit,"static void sc_region_add_writer(",
        "ScRegionCheck *check, ScRegionWriter writer) { "
        "if (check->writer_count == check->writer_cap) { "
        "if (check->writer_cap > (18446744073709551615UL) / 2 / sizeof(ScRegionWriter)) abort(); "
        "size_t cap = check->writer_cap ? 2 * check->writer_cap : 8; "
        "ScRegionWriter *rows = ((ScRegionWriter *)sc_arena_calloc_aligned((check->scratch), (cap), sizeof(ScRegionWriter), alignof(ScRegionWriter))); "
        "if (check->writer_count) memcpy(rows, check->writers, check->writer_count * sizeof(*rows)); "
        "check->writers = rows; "
        "check->writer_cap = cap; "
        "} "
        "check->writers[check->writer_count++] = writer; "
        "} "
    ) && cleanup_body(unit,"static void sc_region_index_writers(",
        "ScRegionCheck *check, const ScBitSet *entry, "
        "const ScMirStmt *call, const ScRegionSummary *summary) { "
        "check->writer_count = 0; "
        "if (summary->output_count > check->binding_cap) { "
        "size_t cap = summary->output_count; "
        "if (cap > (18446744073709551615UL) / 2 / sizeof(ScRegionBinding)) abort(); "
        "check->binding_cap = 2 * cap; "
        "check->bindings = ((ScRegionBinding *)sc_arena_calloc_aligned((check->scratch), (check->binding_cap), sizeof(ScRegionBinding), alignof(ScRegionBinding))); "
        "} "
        "for (uint32_t p = 0; p < summary->output_count; ++p) { "
        "const ScRegionOutput *out = &summary->outputs[p]; "
        "const ScBitSet *actual = sc_region_argument_leaf(check, entry, call, out->arg, out->leaf); "
        "check->bindings[p] = sc_region_binding(check, actual); "
        "} "
        "ScRegionBinding left = {}; "
        "for (uint32_t k = 0; k < summary->input_count; ++k) { "
        "const ScRegionInput *in = &summary->inputs[k]; "
        "if (in->member == SC_LOCAL_NONE) continue; "
        "const ScBitSet *actual = sc_region_argument_leaf(check, entry, call, in->arg, in->leaf); "
        "if (actual != left.actual) left = sc_region_binding(check, actual); "
        "if (!left.present) continue; "
        "uint32_t own = (4294967295U); "
        "for (uint32_t p = 0; p < summary->output_count; ++p) { "
        "const ScRegionOutput *out = &summary->outputs[p]; "
        "if (out->arg == in->arg && out->leaf == in->leaf && in->member < out->effect_count) "
        "own = out->first_effect + in->member; "
        "} "
        "for (uint32_t p = 0; p < summary->output_count; ++p) { "
        "const ScRegionOutput *out = &summary->outputs[p]; "
        "if (out->arg == in->arg && out->leaf == in->leaf) continue; "
        "ScRegionBinding right = check->bindings[p]; "
        "if (!right.present || !out->effect_count) continue; "
        "ScRegionWriter edge = {SC_REGION_NULL + 1 + k, own, out->first_effect, 1}; "
        "if (left.unknown || right.unknown) { "
        "edge.count = out->effect_count; "
        "sc_region_add_writer(check, edge); "
        "} else if (!left.multiple && !right.multiple) { "
        "if (in->member >= sc_region_width(left.single)) continue; "
        "uint32_t slot = left.single.slot + in->member; "
        "if (slot < right.single.slot) continue; "
        "uint32_t j = slot - right.single.slot; "
        "if (j >= sc_region_width(right.single) || j >= out->effect_count) continue; "
        "edge.first += j; "
        "sc_region_add_writer(check, edge); "
        "} else { "
        "for (uint32_t j = 0; j < out->effect_count; ++j) { "
        "if (!sc_region_shared_member(check, actual, in->member, right.actual, j)) continue; "
        "edge.first = out->first_effect + j; "
        "sc_region_add_writer(check, edge); "
        "} "
        "} "
        "} "
        "} "
        "} "
    ) && cleanup_body(unit,"static const ScBitSet *sc_region_call_inputs(",
        "ScRegionCheck *check, const ScBitSet *entry, "
        "const ScMirStmt *call, const ScRegionSummary *summary, "
        "const ScBitSet *origins) { "
        "if (summary->output_count < 2 || !sc_region_nonempty(origins)) return origins; "
        "if (check->batch != SC_INDEXED) { "
        "sc_region_index_writers(check, entry, call, summary); "
        "if (check->batch == SC_NEW_CALL) check->batch = SC_INDEXED; "
        "} "
        "if (!check->writer_count) return origins; "
        "ScBitSet *row = &check->call_inputs; "
        "if (row->num_words < origins->num_words) *row = sc_bitset_new(check->scratch, origins->num_bits); "
        "ScBitSet active = *row; "
        "active.num_bits = origins->num_bits; "
        "active.num_words = origins->num_words; "
        "check->active_inputs = active; "
        "sc_region_copy(&check->active_inputs, origins); "
        " "
        " "
        "size_t pending = check->writer_count; "
        "bool changed; "
        "do { "
        "changed = false; "
        "size_t i = 0; "
        "while (i < pending) { "
        "ScRegionWriter edge = check->writers[i]; "
        "if (!sc_bitset_test(&active, edge.trigger) && "
        "(edge.own == (4294967295U) || !sc_bitset_intersects(&active, &summary->effects[edge.own].writes))) { "
        "++i; "
        "continue; "
        "} "
        "check->writers[i] = check->writers[--pending]; "
        "check->writers[pending] = edge; "
        "for (uint32_t j = 0; j < edge.count; ++j) { "
        "const ScBitSet *writes = &summary->effects[edge.first + j].writes; "
        "changed |= sc_bitset_union_with(&active, writes); "
        "} "
        "} "
        "} while (changed && pending); "
        "return &check->active_inputs; "
        "} "
    );
}

/* A call is direct when its callee names a function: the test the lowering
 * asks of sema/ast_query.c. */
static bool call_target(const char *unit) {
    return cleanup_body(unit,"ScSymId sc_call_target(const ScExpr *call) {",
        "const ScExpr *callee = call->call.callee; "
        "if (callee->kind != SC_EXPR_IDENT || callee->ty == nullptr || callee->ty->kind != SC_TY_FUNC) return SC_SYM_NONE; "
        "return callee->ident; "
        "} "
    );
}

static bool call_lowering(const char *unit) {
    return cleanup_body(unit,"case SC_EXPR_CALL: {",
        "uint32_t *arg_locs = nullptr; "
        "uint32_t *ref_args = nullptr; "
        "if (e->call.arg_count > 0) { "
        "arg_locs = ((uint32_t *)sc_arena_calloc_aligned((lc->arena), (e->call.arg_count), sizeof(uint32_t), alignof(uint32_t))); "
        "ref_args = ((uint32_t *)sc_arena_calloc_aligned((lc->arena), (e->call.arg_count), sizeof(uint32_t), alignof(uint32_t))); "
        "} "
        "ScType *callee_ty = e->call.callee->ty; "
        "bool direct = sc_call_target(e) != SC_SYM_NONE; "
        "if (callee_ty != nullptr && callee_ty->kind == SC_TY_PTR) { "
        "(void)sc_lower_expr(lc, e->call.callee, nullptr, false); "
        "callee_ty = callee_ty->ptr.inner; "
        "} "
        "for (size_t i = 0; i < e->call.arg_count; ++i) { "
        "ScType *param_ty = nullptr; "
        "if (callee_ty != nullptr && callee_ty->kind == SC_TY_FUNC && "
        "i < callee_ty->func.param_count) { "
        "param_ty = callee_ty->func.params[i]; "
        "} "
        "if (i == 0 && e->call.arg_count > 1 && "
        "e->call.args[i]->kind == SC_EXPR_UNARY && "
        "e->call.args[i]->unary.op == SC_TOK_AMP && "
        "param_ty != nullptr && sc_type_is_mut_borrow(param_ty)) { "
        "ScMirPlace pl = {}; "
        "uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, param_ty, "
        "e->call.args[i]->span, false, true); "
        "if (sc_extract_place(lc, e->call.args[i]->unary.operand, &pl)) { "
        "sc_mir_emit(lc, (ScMirStmt){ "
        ".kind = SC_MIR_BORROW, "
        ".span = e->call.args[i]->span, "
        ".dst = sc_place_local(tmp), "
        ".src = pl, "
        ".is_mut = true, "
        ".is_two_phase = true, "
        "}); "
        "sc_mir_ref(lc, SC_REF_ADDRESS, e->call.args[i]->span, sc_place_local(tmp), "
        "sc_ref_place(lc, e->call.args[i]->unary.operand)); "
        "sc_lock_lend(lc, e->call.args[i]->unary.operand, tmp, e->call.args[i]->span); "
        "} else { "
        "tmp = sc_lower_expr(lc, e->call.args[i], param_ty, false); "
        "} "
        "arg_locs[i] = tmp; "
        "ref_args[i] = tmp; "
        "} else { "
        "const ScExpr *arg = e->call.args[i]; "
        "if (arg->ty->kind == SC_TY_ARRAY && param_ty != nullptr && "
        "(param_ty->kind == SC_TY_PTR || param_ty->kind == SC_TY_ARRAY)) { "
        "ScType *ptr = ((ScType *)sc_arena_calloc_aligned((lc->arena), 1, sizeof(ScType), alignof(ScType))); "
        "*ptr = (ScType){ .kind = SC_TY_PTR, .ptr.inner = arg->ty->array.elem }; "
        "ScMirPlace storage = sc_ref_array(lc, arg); "
        "uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ptr, arg->span, false, true); "
        "ref_args[i] = tmp; "
        "ScMirPlace array; "
        "arg_locs[i] = SC_LOCAL_NONE; "
        "bool named = sc_extract_place(lc, arg, &array); "
        "if (!named) array = sc_computed_place(storage); "
        "if (named || array.local < lc->fn->local_count) { "
        "bool is_mut = sc_type_is_mut_borrow(param_ty); "
        "sc_mir_emit(lc, (ScMirStmt){ "
        ".kind = SC_MIR_BORROW, "
        ".span = arg->span, "
        ".dst = sc_place_local(tmp), "
        ".src = array, "
        ".is_mut = is_mut, "
        ".is_two_phase = is_mut && i == 0 && e->call.arg_count > 1, "
        ".through = named ? sc_borrow_through(lc, arg, array, storage) : nullptr, "
        "}); "
        "arg_locs[i] = tmp; "
        "} "
        "sc_mir_ref(lc, SC_REF_ADDRESS, arg->span, sc_place_local(tmp), storage); "
        "sc_lock_lend(lc, arg, tmp, arg->span); "
        "} else { "
        "bool arg_moves = (param_ty == nullptr) || sc_type_is_owned(param_ty); "
        "uint32_t value = sc_lower_expr(lc, arg, param_ty, arg_moves); "
        "sc_mir_store(lc, value, param_ty, arg->span); "
        "arg_locs[i] = value; "
        "ref_args[i] = sc_ref_snapshot(lc, value, arg->span); "
        "} "
        "} "
        "} "
        "uint32_t ret_tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true); "
        "ScSymId cname = direct ? e->call.callee->ident : SC_SYM_NONE; "
        "sc_mir_emit(lc, (ScMirStmt){ "
        ".kind = SC_MIR_CALL, "
        ".span = e->span, "
        ".dst = sc_place_local(ret_tmp), "
        ".callee_name = cname, "
        ".callee_type = callee_ty, "
        ".call_args = arg_locs, "
        ".ref_args = ref_args, "
        ".call_arg_count = e->call.arg_count, "
        "}); "
        "return ret_tmp; "
        "} "
    );
}

/* Each coordinate denotes one arbitrary witness (activation, leaf, atom).
 * Bit 1 is concrete membership, bit 0 the production may fact. Compute
 * the least inductive invariant of these paired inference rules. */
enum CallStep {
    CALL_BRANCH, CALL_ENTRY, CALL_PREFIX, CALL_CONTINUE, CALL_RETURN,
    CALL_OUTPUT, CALL_ALIAS, CALL_DEMAND, CALL_DESCENDANT, CALL_STEPS
};

static bool call_induction(unsigned omit) {
    unsigned facts = 1u; /* empty */
    facts |= 1u << 1; /* an unselected branch can have an abstract witness */
    facts |= 1u << (2u | (unsigned)(omit != CALL_STEPS)); /* direct seed */
    unsigned prior;
    do {
        prior = facts;
        for (unsigned p=0;p<4;p++) if (prior & (1u<<p))
        for (unsigned q=0;q<4;q++) if (prior & (1u<<q))
        for (unsigned t=0;t<4;t++) if (prior & (1u<<t)) {
            bool path=p&2, edge=q&2, source=t&2;
            bool reach=p&1, relation=q&1, row=t&1;
            /* One chosen branch. Prefix effects need no normal exit.
             * Demand follows the inverse of a represented substitution.
             * A surviving child inherits all represented ancestors. */
            bool concrete[CALL_STEPS]={
                path, path&&source, path&&edge, path&&edge,
                path&&edge&&source, path&&edge&&source, path&&edge&&source,
                source&&edge, path&&source
            };
            bool image[CALL_STEPS]={
                reach||relation, reach&&row, reach&&relation, reach&&relation,
                reach&&(relation&&row), (reach&&relation)&&row, relation&&reach&&row,
                relation&&row, row&&reach
            };
            for (unsigned i=0;i<CALL_STEPS;i++) {
                bool step=image[i] && i!=omit;
                if (i==CALL_PREFIX && omit==CALL_STEPS+1) step &= row;
                facts |= 1u << (2u*concrete[i]+step);
            }
        }
    } while (facts!=prior);
    return !(facts & (1u<<2));
}

/* Interpret the growth folds and member predicate from the compiled TU. */
static bool call_fold(const char *r) {
    Source local={.next=strstr(r,"check->summary_changed = sc_bitset_union_with(dst, src)")};
    Source sweep={.next=strstr(r,"changed = sc_region_solve(&program.functions[i], nullptr)")};
    Source alias={.next=strstr(r,"if (a == SC_REGION_UNKNOWN")};
    if (!local.next || !sweep.next || !alias.next ||
        !need(&local,"check->summary_changed = sc_bitset_union_with(dst, src)") ||
        !need(&sweep,"changed = sc_region_solve(&program.functions[i], nullptr)") ||
        !need(&alias,"if (a == SC_REGION_UNKNOWN")) return false;
    bool both=borrow_choice(&local,"&&","||");
    bool all=borrow_choice(&sweep,"&&","||");
    bool certain=borrow_choice(&alias,"&&","||");
    if (!need(&local,"check->summary_changed;") || !need(&sweep,"changed;") ||
        !need(&alias,"b == SC_REGION_UNKNOWN) return true;")) return false;
    for (unsigned m=0;m<1024;m++) {
        bool old=m&1, src=m&2, prior=m&4, upper=m&8, left=m&16, right=m&32;
        bool unknown_a=m&64, unknown_b=m&128, equal=m&256, selected=m&512;
        bool hit=(certain ? unknown_a&&unknown_b : unknown_a||unknown_b)||equal;
        bool seen=prior||(left&&right&&hit);
        if (seen!=(prior||(left&&right&&(unknown_a||unknown_b||equal)))) return false;
        bool next=old||src, delta=next!=old;
        if ((both ? delta&&prior : delta||prior)!=(prior||(!old&&src)) ||
            (all ? delta&&prior : delta||prior)!=(prior||(!old&&src))) return false;
        /* One implication in a row saturation. Any closed superset
         * containing the previous prefix still contains the new one. */
        bool add=selected&&seen&&src;
        bool update=old||add;
        if ((!old||upper)&&(!add||upper)&&update&&!upper) return false;
        if (update==old && add && !old) return false;
        /* Selected substitutions and exit/write folds range over a
         * frozen source. No prefix can erase an earlier witness. */
        bool folded=old||(selected&&src);
        if (folded!=(selected ? next : old)) return false;
    }
    return origin_offsets(4);
}

/* Arbitrary-coordinate inductive invariant for the ordered output loop.
 * A prefix denotes the union of every selected exit and the old bit iff
 * the first selected destination was weak (or there was no selection). */
static bool call_output_prefix(unsigned fault) {
    for (unsigned m=0;m<256;m++) {
        bool initial=m&1, written=m&2, retained=m&4, exits=m&8;
        bool selected=m&16, weak=m&32, coarse=m&64, incoming=m&128;
        if (!written && (!retained || exits)) continue;
        bool before=exits||(retained&&initial);
        bool merge=(weak&&fault!=1)||(coarse&&fault!=2)||(written&&fault!=3);
        bool after=selected ? (incoming||(merge&&before)) : before;
        bool preserve=written ? retained : (!selected||weak||coarse);
        if (after!=((preserve&&initial)||exits||(selected&&incoming))) return false;
    }
    return true;
}

/* A,B are two recursive rule antecedents, X the destination. The
 * coordinate of each can be chosen independently, even across SCCs.
 * Compare a growing approximation with an arbitrary closed upper set.
 * Unary edges instantiate B=true. Seeds use A=B=true. */
static bool call_closure(unsigned fault) {
    for (unsigned m=0;m<256;m++) {
        bool a=m&1,b=m&2,x=m&4,ua=m&8,ub=m&16,ux=m&32;
        bool enabled=m&64, upper_enabled=m&128;
        if ((a&&!ua)||(b&&!ub)||(x&&!ux)||(enabled&&!upper_enabled)) continue;
        bool next=(x&&fault!=1)||(enabled&&a&&(fault==2||b)&&fault!=3);
        bool above=ux||(upper_enabled&&ua&&ub);
        if ((x&&!next)||(next&&!above)) return false;
        if (next==x && enabled&&a&&b&&!x) return false;
        if (above==ux && next&&!ux) return false;
    }
    return true;
}

static bool call_proof(char *l,char *r,char *b,char *q) {
    if (!call_output_prefix(0)||!call_closure(0)) return false;
    for (unsigned i=1;i<=3;i++) if (call_output_prefix(i)||call_closure(i)) return false;
    if (!call_bodies(r)||!call_lowering(l)||!call_target(q)||!call_fold(r)||!call_induction(CALL_STEPS+2)) return false;
    for (unsigned i=0;i<=CALL_STEPS+1;i++) if (call_induction(i)) return false;
    for (unsigned i=0;i<64;i++) {
        uint64_t bit=UINT64_C(1)<<i;
        for (unsigned j=0;j<64;j++)
            if (((bit>>j)&1)!=(i==j)) return false;
    }
    if (!reject_cleanup_mutation(r,"changed |= sc_bitset_union_with(&active, writes)",0,'X',call_bodies) ||
        !reject_cleanup_mutation(r,"check->summary_changed = sc_bitset_union_with(dst, src) ||",sizeof("check->summary_changed = sc_bitset_union_with(dst, src) ")-1,'&',call_fold) ||
        !reject_cleanup_mutation(l,"uint32_t *arg_locs = nullptr",0,'X',call_lowering) ||
        !reject_cleanup_mutation(l,"else bb->locks = step",sizeof("else bb->")-1,'X',lock_steps) ||
        !reject_cleanup_mutation(q,"callee->ty->kind != SC_TY_FUNC",sizeof("callee->ty->kind ")-1,'=',call_target) ||
        !reject_cleanup_mutation(b,"pending >>= 1",0,'X',root_body)) return false;
    puts("PASS interprocedural induction: paired prefix closure, shared members and summary growth");
    return true;
}
