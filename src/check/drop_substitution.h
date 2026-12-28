/* Included by regionck.c after layout construction. A path starts at the
 * formal self pointer, selects a packed pointer leaf, then optionally
 * selects a packed reference leaf in its pointee. */
typedef struct ScDropPath {
    uint32_t member, leaf;
    struct ScDropPath *next;
} ScDropPath;

struct ScDropCopy {
    uint32_t destination, source;
    ScDropPath value;
    struct ScDropCopy *next;
};

static bool sc_drop_path_add(ScArena *arena, ScDropPath **set, uint32_t member, uint32_t leaf) {
    for (ScDropPath *p = *set; p; p = p->next)
        if (p->member == member && p->leaf == leaf) return false;
    ScDropPath *p = sc_arena_alloc(arena, ScDropPath);
    *p = (ScDropPath){member, leaf, *set};
    *set = p;
    return true;
}

static void sc_drop_copy_add(ScRegionCheck *body, uint32_t destination, uint32_t source,
                             const ScDropPath *value) {
    if (value->member == SC_LOCAL_NONE) return;
    for (struct ScDropCopy *p = body->summary.copies; p; p = p->next)
        if (p->destination == destination && p->source == source &&
            p->value.member == value->member && p->value.leaf == value->leaf) return;
    struct ScDropCopy *p = sc_arena_alloc(body->scratch, struct ScDropCopy);
    *p = (struct ScDropCopy){destination, source, {value->member, value->leaf, nullptr}, body->summary.copies};
    body->summary.copies = p;
}

/* Interpret each callee input in the destructor's formal path space.
 * The path relation only grows. A scan reads every possible input
 * before the next fixed point, even if two actuals share a slot. */
static bool sc_drop_collect_call(ScRegionCheck *body, ScDropPath **paths, const ScMirStmt *s) {
    const ScRegionCheck *callee = sc_region_callee(body->program, s->callee_name);
    if (!callee || !s->call_arg_count) return false;
    const ScRegionSummary *summary = &callee->summary;
    ScRegionView dst = sc_region_local_view(body, s->dst);
    bool changed = false;
    for (uint32_t j = 0; j < summary->input_count; ++j) {
        const ScRegionInput *in = &summary->inputs[j];
        /* Deeper memory has no such path. The walk follows it. */
        if (in->arg >= s->call_arg_count || in->deep) continue;
        ScRegionView arg = sc_region_local_view(body, sc_place_local(s->ref_args[in->arg]));
        if (in->leaf >= sc_region_width(arg)) continue;
        uint32_t bit = SC_REGION_NULL + 1 + j;
        for (ScDropPath *p = paths[arg.slot + in->leaf]; p; p = p->next) {
            ScDropPath value = {p->member, p->leaf, nullptr};
            if (in->member != SC_LOCAL_NONE) {
                if (p->leaf != SC_LOCAL_NONE) continue;
                if (p->member == SC_LOCAL_NONE) value.member = in->member;
                else value.leaf = in->member;
            }
            for (uint32_t i = 0; i < summary->return_count && i < sc_region_width(dst); ++i) {
                if (sc_bitset_test(&summary->returns[i], bit) ||
                    sc_bitset_test(&summary->returns[i], SC_REGION_UNKNOWN))
                    changed |= sc_drop_path_add(body->scratch, &paths[dst.slot + i], value.member, value.leaf);
            }
            for (uint32_t o = 0; o < summary->output_count; ++o) {
                const ScRegionOutput *out = &summary->outputs[o];
                if (out->arg >= s->call_arg_count) continue;
                ScRegionView target = sc_region_local_view(body, sc_place_local(s->ref_args[out->arg]));
                if (out->leaf >= sc_region_width(target)) continue;
                for (ScDropPath *q = paths[target.slot + out->leaf]; q; q = q->next) {
                    if (q->member == SC_LOCAL_NONE || q->leaf != SC_LOCAL_NONE) continue;
                    for (uint32_t i = 0; i < out->effect_count; ++i) {
                        const ScRegionEffect *effect = &summary->effects[out->first_effect + i];
                        if (sc_bitset_test(&effect->writes, bit) || sc_bitset_test(&effect->writes, SC_REGION_UNKNOWN))
                            sc_drop_copy_add(body, q->member, i, &value);
                    }
                }
            }
        }
    }
    return changed;
}


/* Union over branch arms and iteration counts. A temporary can have
 * several defining copies. Never choose the last syntactic definition. */
static bool sc_drop_collect_stmt(ScRegionCheck *body, ScDropPath **paths, const ScMirStmt *s) {
    if (s->kind == SC_MIR_CALL) return sc_drop_collect_call(body, paths, s);
    if (s->kind != SC_MIR_MOVE && s->kind != SC_MIR_REF) return false;
    if (s->kind == SC_MIR_REF && s->ref_kind != SC_REF_COPY &&
        s->ref_kind != SC_REF_LOAD && s->ref_kind != SC_REF_STORE) return false;
    ScMirPlace indirect = s->dst.has_deref ? s->dst : s->src;
    ScRegionView src = sc_region_local_view(body, s->src);
    ScRegionView dst = sc_region_local_view(body, s->dst);
    bool changed = false;
    if (!indirect.has_deref) {
        for (uint32_t i = 0; i < sc_region_width(dst) && i < sc_region_width(src); ++i)
            for (ScDropPath *p = paths[src.slot+i]; p; p = p->next)
                changed |= sc_drop_path_add(body->scratch, &paths[dst.slot+i], p->member, p->leaf);
        return changed;
    }
    if (indirect.local >= body->fn->local_count) return false;
    const ScType *ptr = body->fn->locals[indirect.local].type;
    if (ptr->kind != SC_TY_PTR) return false;
    ScRegionView base = {.layout = sc_region_layout(body, ptr->ptr.inner, false)};
    ScRegionView part = sc_region_project(base, indirect.ref_path);
    for (ScDropPath *p = paths[body->locals[indirect.local].view.slot]; p; p = p->next) {
        if (p->leaf != SC_LOCAL_NONE) continue;
        for (uint32_t i = 0; i < sc_region_width(part); ++i) {
            uint32_t offset = part.slot + i;
            if (s->dst.has_deref) {
                if (p->member == SC_LOCAL_NONE || i >= sc_region_width(src)) continue;
                for (ScDropPath *q = paths[src.slot+i]; q; q = q->next)
                    sc_drop_copy_add(body, p->member, offset, q);
            } else if (i < sc_region_width(dst)) {
                bool self = p->member == SC_LOCAL_NONE;
                changed |= sc_drop_path_add(body->scratch, &paths[dst.slot+i],
                                            self ? offset : p->member, self ? SC_LOCAL_NONE : offset);
            }
        }
    }
    return changed;
}

static void sc_drop_collect(ScRegionCheck *body) {
    /* Callee summaries grow across interprocedural rounds. Retain paths,
     * but visit calls again instead of freezing the first approximation. */
    if (!body->summary.drop_paths) {
        body->summary.drop_paths = sc_arena_alloc_array(body->scratch, ScDropPath *, body->slot_count);
        sc_drop_path_add(body->scratch, &body->summary.drop_paths[body->locals[0].view.slot],
                         SC_LOCAL_NONE, SC_LOCAL_NONE);
    }
    ScDropPath **paths = body->summary.drop_paths;
    bool changed;
    do {
        changed = false;
        for (uint32_t b = 0; b < body->fn->block_count; ++b) {
            const ScMirBlock *block = body->fn->blocks + b;
            for (size_t i = 0; i < block->stmt_count; ++i)
                changed |= sc_drop_collect_stmt(body, paths, block->stmts + i);
        }
    } while (changed);
}

static bool sc_drop_union(ScRegionCheck *check, ScBitSet *state, ScMirStmt *stmt,
                          uint32_t target, uint32_t dst, uint32_t src, ScDiagEngine *diag) {
    if (diag && check->export_fn) {
        uint32_t from = check->holders[src], to = check->holders[dst];
        ScDropTransfer *row = stmt->drop_transfers;
        while (row && (row->from != from || row->to != to)) row = row->next;
        if (!row) {
            row = sc_arena_alloc(check->export_arena, ScDropTransfer);
            *row = (ScDropTransfer){from, to, stmt->drop_transfers};
            stmt->drop_transfers = row;
        }
    }
    sc_region_record_write(check, target, dst, &state[src]);
    return sc_bitset_union_with(&state[dst], &state[src]);
}

/* Correlate both projections of the same pointer. Distinct formal
 * pointers may alias, so use all compatible pairs for those. */
static void sc_drop_instantiate(ScRegionCheck *check, ScBitSet *state, ScMirStmt *stmt,
                                ScRegionView view, ScRegionCheck *body, ScDiagEngine *diag) {
    if (sc_region_width(view) && (!view.slot || view.slot >= check->slot_count ||
        sc_region_width(view) > check->slot_count - view.slot)) abort();
    sc_drop_collect(body);
    bool changed;
    do {
        changed = false;
        for (const struct ScDropCopy *p = body->summary.copies; p; p = p->next) {
            if (p->destination >= sc_region_width(view) || p->value.member >= sc_region_width(view)) continue;
            uint32_t source = view.slot + p->value.member;
            for (uint32_t id = 0; id < check->origin_count; ++id) {
                if (!sc_bitset_test(&state[view.slot+p->destination], id)) continue;
                ScRegionView dst = id == SC_REGION_UNKNOWN ? check->unknown_memory : check->origins[id].view;
                if (!sc_region_width(dst)) continue;
                if (!dst.slot || dst.slot >= check->slot_count ||
                    sc_region_width(dst) > check->slot_count - dst.slot) abort();
                uint32_t index = dst.layout->coarse ? 0 : p->source;
                if (index >= sc_region_width(dst)) continue;
                if (p->value.leaf == SC_LOCAL_NONE) {
                    changed |= sc_drop_union(check, state, stmt, id, dst.slot+index, source, diag);
                    continue;
                }
                bool same = p->destination == p->value.member;
                for (uint32_t k = same ? id : 0; k < check->origin_count; ++k) {
                    if (same && k != id) break;
                    if (!sc_bitset_test(&state[source], k)) continue;
                    ScRegionView src = k == SC_REGION_UNKNOWN ? check->unknown_memory : check->origins[k].view;
                    if (!sc_region_width(src)) continue;
                    if (!src.slot || src.slot >= check->slot_count ||
                        sc_region_width(src) > check->slot_count - src.slot) abort();
                    uint32_t leaf = src.layout->coarse ? 0 : p->value.leaf;
                    if (leaf < sc_region_width(src))
                        changed |= sc_drop_union(check, state, stmt, id, dst.slot+index, src.slot+leaf, diag);
                }
            }
        }
    } while (changed);
}
