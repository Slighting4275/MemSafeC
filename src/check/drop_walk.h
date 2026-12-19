/* Interpret projected paths in the caller. Cycles revisit the same
 * (body slot, caller slot, depth class) instead of extending a string.
 * Class 3 keeps the actual slot and can still take any number of steps. */
typedef struct ScWalkFact {
    uint32_t slot;
    unsigned depth;
    struct ScWalkFact *next;
} ScWalkFact;

typedef struct {
    ScArena pool;
    ScRegionCheck *caller, *body;
    ScRegionView self;
    ScBitSet *state;
    ScMirStmt *event;
    ScDiagEngine *diag;
    ScWalkFact **facts;
    bool changed;
} ScDropWalk;

static void sc_walk_insert(ScDropWalk *w, uint32_t local, uint32_t slot, unsigned depth) {
    if (!local || local >= w->body->slot_count || slot >= w->caller->slot_count ||
        (!depth != !slot)) abort();
    for (ScWalkFact *p = w->facts[local]; p; p = p->next)
        if (p->slot == slot && p->depth == depth) return;
    ScWalkFact *p = sc_arena_alloc(&w->pool, ScWalkFact);
    *p = (ScWalkFact){slot, depth, w->facts[local]};
    w->facts[local] = p;
    w->changed = true;
}

/* A zero slot is only the receiver seed. No bitset row is read for it.
 * Resolve every possible backing independently, including coarse memory. */
static uint32_t sc_walk_select(ScDropWalk *w, const ScWalkFact *base, uint32_t id, uint32_t rank) {
    ScRegionCheck *c = w->caller;
    ScRegionView view = w->self;
    if (base->slot) {
        if (!sc_bitset_test(&w->state[base->slot], id)) return 0;
        view = id == SC_REGION_UNKNOWN ? c->unknown_memory : c->origins[id].view;
    }
    uint32_t width = sc_region_width(view);
    if (!width) return 0;
    if (!view.slot || view.slot >= c->slot_count || width > c->slot_count - view.slot) abort();
    if (view.layout->coarse) rank = 0;
    return rank < width ? view.slot + rank : 0;
}

static void sc_walk_store(ScDropWalk *w, const ScWalkFact *base, uint32_t rank, ScWalkFact value) {
    /* The original correlated substitution already covers short pairs. */
    if (!base->slot || !value.slot || (base->depth == 1 && value.depth <= 2)) return;
    for (uint32_t id = 0; id < w->caller->origin_count; ++id) {
        uint32_t dst = sc_walk_select(w, base, id, rank);
        if (dst)
            w->changed |= sc_drop_union(w->caller, w->state, w->event, id, dst, value.slot, w->diag);
    }
}

static void sc_walk_call(ScDropWalk *w, const ScMirStmt *s) {
    ScRegionCheck *body = w->body;
    const ScRegionCheck *callee = sc_region_callee(body->program, s->callee_name);
    if (!callee || !s->call_arg_count) return;
    const ScRegionSummary *summary = &callee->summary;
    ScRegionView dst = sc_region_local_view(body, s->dst);
    for (uint32_t j = 0; j < summary->input_count; ++j) {
        const ScRegionInput *in = &summary->inputs[j];
        if (in->arg >= s->call_arg_count) continue;
        ScRegionView arg = sc_region_local_view(body, sc_place_local(s->ref_args[in->arg]));
        if (in->leaf >= sc_region_width(arg)) continue;
        uint32_t bit = SC_REGION_NULL + 1 + j;
        for (ScWalkFact *p = w->facts[arg.slot + in->leaf]; p; p = p->next) {
            bool select = in->member != SC_LOCAL_NONE;
            uint32_t count = select && p->slot ? w->caller->origin_count : 1;
            for (uint32_t id = 0; id < count; ++id) {
                ScWalkFact value = *p;
                if (select) {
                    value.slot = sc_walk_select(w, p, id, in->member);
                    if (!value.slot) continue;
                    if (value.depth < 3) value.depth++;
                }
                for (uint32_t i = 0; i < summary->return_count && i < sc_region_width(dst); ++i) {
                    if (sc_bitset_test(&summary->returns[i], bit) ||
                        sc_bitset_test(&summary->returns[i], SC_REGION_UNKNOWN))
                        sc_walk_insert(w, dst.slot + i, value.slot, value.depth);
                }
                for (uint32_t o = 0; o < summary->output_count; ++o) {
                    const ScRegionOutput *out = &summary->outputs[o];
                    if (out->arg >= s->call_arg_count) continue;
                    ScRegionView target = sc_region_local_view(body, sc_place_local(s->ref_args[out->arg]));
                    if (out->leaf >= sc_region_width(target)) continue;
                    for (ScWalkFact *q = w->facts[target.slot + out->leaf]; q; q = q->next) {
                        for (uint32_t i = 0; i < out->effect_count; ++i) {
                            const ScBitSet *writes = &summary->effects[out->first_effect + i].writes;
                            if (sc_bitset_test(writes, bit) || sc_bitset_test(writes, SC_REGION_UNKNOWN))
                                sc_walk_store(w, q, i, value);
                        }
                    }
                }
            }
        }
    }
}

static void sc_walk_stmt(ScDropWalk *w, const ScMirStmt *s) {
    if (s->kind == SC_MIR_CALL) {
        sc_walk_call(w, s);
        return;
    }
    if (s->kind != SC_MIR_MOVE && (s->kind != SC_MIR_REF ||
        (s->ref_kind != SC_REF_COPY && s->ref_kind != SC_REF_LOAD && s->ref_kind != SC_REF_STORE))) return;
    ScRegionCheck *body = w->body;
    ScMirPlace indirect = s->dst.has_deref ? s->dst : s->src;
    ScRegionView src = sc_region_local_view(body, s->src);
    ScRegionView dst = sc_region_local_view(body, s->dst);
    if (!indirect.has_deref) {
        for (uint32_t i = 0; i < sc_region_width(src) && i < sc_region_width(dst); ++i)
            for (ScWalkFact *p = w->facts[src.slot + i]; p; p = p->next)
                sc_walk_insert(w, dst.slot + i, p->slot, p->depth);
        return;
    }
    if (indirect.local >= body->fn->local_count) return;
    const ScType *type = body->fn->locals[indirect.local].type;
    if (type->kind != SC_TY_PTR) return;
    ScRegionView base = {.layout = sc_region_layout(body, type->ptr.inner, false)};
    ScRegionView part = sc_region_project(base, indirect.ref_path);
    for (ScWalkFact *p = w->facts[body->locals[indirect.local].view.slot]; p; p = p->next) {
        for (uint32_t i = 0; i < sc_region_width(part); ++i) {
            if (s->dst.has_deref) {
                if (i >= sc_region_width(src)) continue;
                for (ScWalkFact *q = w->facts[src.slot + i]; q; q = q->next)
                    sc_walk_store(w, p, part.slot + i, *q);
            } else if (i < sc_region_width(dst)) {
                uint32_t count = p->slot ? w->caller->origin_count : 1;
                for (uint32_t id = 0; id < count; ++id) {
                    uint32_t slot = sc_walk_select(w, p, id, part.slot + i);
                    if (slot) sc_walk_insert(w, dst.slot + i, slot, p->depth < 3 ? p->depth + 1 : 3);
                }
            }
        }
    }
}

static void sc_drop_walk(ScRegionCheck *check, ScBitSet *state, ScMirStmt *stmt,
                         ScRegionView view, ScRegionCheck *body, ScDiagEngine *diag) {
    ScDropWalk w = {.caller = check, .body = body, .self = view, .state = state, .event = stmt, .diag = diag};
    sc_arena_init(&w.pool, 4096);
    w.facts = sc_arena_alloc_array(&w.pool, ScWalkFact *, body->slot_count);
    sc_walk_insert(&w, body->locals[0].view.slot, 0, 0);
    do {
        w.changed = false;
        /* Reclose short paths after a deeper edge grows a caller row. */
        sc_drop_instantiate(check, state, stmt, view, body, diag);
        for (uint32_t b = 0; b < body->fn->block_count; ++b) {
            const ScMirBlock *block = body->fn->blocks + b;
            for (size_t i = 0; i < block->stmt_count; ++i) sc_walk_stmt(&w, block->stmts + i);
        }
    } while (w.changed);
    sc_arena_destroy(&w.pool);
}
