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

/* Union over branch arms and iteration counts. A temporary can have
 * several defining copies. Never choose the last syntactic definition. */
static bool sc_drop_collect_stmt(ScRegionCheck *body, ScDropPath **paths, const ScMirStmt *s) {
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
    if (body->summary.copies_ready) return;
    body->summary.copies_ready = true;
    ScDropPath **paths = sc_arena_alloc_array(body->scratch, ScDropPath *, body->slot_count);
    sc_drop_path_add(body->scratch, &paths[body->locals[0].view.slot], SC_LOCAL_NONE, SC_LOCAL_NONE);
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
