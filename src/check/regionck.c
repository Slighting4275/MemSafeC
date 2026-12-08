#include "check/check.h"
#include "common/bitset.h"

#include <string.h>

typedef enum ScRegionKind : uint8_t {
    SC_REGION_UNKNOWN,
    SC_REGION_STATIC,
    SC_REGION_NULL,
    SC_REGION_LOCAL,
    SC_REGION_PARAM,
    SC_REGION_ARENA,
} ScRegionKind;

/* Origin IDs are stable for the whole function. A parameter's incoming
 * reference and the stack slot that holds that parameter have different IDs. */
typedef struct ScRegionOrigin {
    ScRegionKind kind;
    uint32_t local;
    const ScStmt *arena;
    const ScMirScope *arena_scope;
} ScRegionOrigin;

typedef struct ScRegionCheck {
    const ScMirFunc *fn;
    ScRegionOrigin *origins;
    uint32_t origin_count;
    uint32_t *storage;
    uint32_t *params;
    ScBitSet unknown;
    ScBitSet static_value;
    ScBitSet null_value;
    ScBitSet targets;
} ScRegionCheck;

static bool sc_region_tracked(const ScMirLocal *local) {
    return sc_type_is_reference(local->type) ||
           (local->type->kind == SC_TY_ARRAY && (local->is_param || local->is_temp));
}

static bool sc_region_is_static(const ScType *type) {
    return type->kind == SC_TY_PTR && type->ptr.is_static_lt;
}

static uint32_t sc_region_arena(const ScRegionCheck *check, const ScStmt *arena) {
    for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) {
        if (check->origins[id].arena == arena) return id;
    }
    return SC_REGION_UNKNOWN;
}

static void sc_region_collect(ScArena *arena, ScRegionCheck *check) {
    const ScMirFunc *fn = check->fn;
    size_t capacity = (size_t)fn->local_count * 2 + SC_REGION_NULL + 1;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
            if (fn->blocks[b].stmts[i].kind == SC_MIR_ARENA_ENTER) ++capacity;
        }
    }
    check->origins = sc_arena_alloc_array(arena, ScRegionOrigin, capacity);
    check->origin_count = SC_REGION_NULL + 1;
    for (uint32_t id = SC_REGION_UNKNOWN; id <= SC_REGION_NULL; ++id) {
        check->origins[id].kind = (ScRegionKind)id;
    }
    check->storage = sc_arena_alloc_array(arena, uint32_t, fn->local_count);
    check->params = sc_arena_alloc_array(arena, uint32_t, fn->local_count);
    for (uint32_t l = 0; l < fn->local_count; ++l) {
        const ScMirLocal *local = &fn->locals[l];
        if (local->is_param && sc_region_tracked(local)) {
            check->params[l] = sc_region_is_static(local->type) ? SC_REGION_STATIC : check->origin_count++;
            if (check->params[l] != SC_REGION_STATIC) {
                check->origins[check->params[l]] = (ScRegionOrigin){ .kind = SC_REGION_PARAM, .local = l };
            }
        }
        if (local->is_static) {
            check->storage[l] = SC_REGION_STATIC;
        }
    }
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
            const ScMirStmt *stmt = &fn->blocks[b].stmts[i];
            if (stmt->kind == SC_MIR_ARENA_ENTER) {
                check->origins[check->origin_count++] = (ScRegionOrigin){
                    .kind = SC_REGION_ARENA, .arena = stmt->arena_region,
                    .arena_scope = stmt->arena_scope,
                };
            }
            if (stmt->kind != SC_MIR_REF) continue;
            ScMirPlace place;
            if (stmt->ref_kind == SC_REF_ADDRESS) {
                place = stmt->src;
            } else if (stmt->ref_kind == SC_REF_STORE) {
                place = stmt->dst;
            } else {
                continue;
            }
            if (!place.has_deref && place.local < fn->local_count &&
                check->storage[place.local] == SC_REGION_UNKNOWN) {
                uint32_t l = place.local;
                check->storage[l] = check->origin_count;
                check->origins[check->origin_count++] = (ScRegionOrigin){ .kind = SC_REGION_LOCAL, .local = l };
            }
        }
    }
    check->unknown = sc_bitset_new(arena, check->origin_count);
    check->static_value = sc_bitset_new(arena, check->origin_count);
    check->null_value = sc_bitset_new(arena, check->origin_count);
    check->targets = sc_bitset_new(arena, check->origin_count);
    sc_bitset_set(&check->unknown, SC_REGION_UNKNOWN);
    sc_bitset_set(&check->static_value, SC_REGION_STATIC);
    sc_bitset_set(&check->null_value, SC_REGION_NULL);
}

static const ScBitSet *sc_region_value(const ScRegionCheck *check, const ScBitSet *state, uint32_t local) {
    if (local == SC_LOCAL_NONE) return &check->static_value; /* Function designator */
    if (local >= check->fn->local_count) return &check->unknown;
    if (state[local].num_bits != 0) return &state[local];
    if (check->fn->locals[local].type->kind == SC_TY_NULLPTR) return &check->null_value;
    return &check->unknown;
}

static void sc_region_copy(ScBitSet *dst, const ScBitSet *src) {
    if (dst != src && dst->num_words != 0) {
        memcpy(dst->words, src->words, dst->num_words * sizeof(*dst->words));
    }
}

static uint32_t sc_region_storage(const ScRegionCheck *check, ScMirPlace place) {
    if (place.local == SC_LOCAL_NONE) return SC_REGION_STATIC;
    if (place.local >= check->fn->local_count) return SC_REGION_UNKNOWN;
    return check->storage[place.local];
}

static bool sc_scope_encloses(const ScMirScope *outer, const ScMirScope *inner) {
    while (inner->depth > outer->depth) inner = inner->parent;
    return inner == outer;
}

static bool sc_arena_encloses(const ScStmt *outer, const ScStmt *inner) {
    for (; inner != nullptr; inner = inner->arena_s.parent_arena) {
        if (inner == outer) return true;
    }
    return false;
}

static bool sc_region_outlives(const ScRegionCheck *check, uint32_t value, uint32_t target) {
    const ScRegionOrigin *src = &check->origins[value];
    const ScRegionOrigin *dst = &check->origins[target];
    if (value == target || src->kind == SC_REGION_STATIC || src->kind == SC_REGION_NULL ||
        src->kind == SC_REGION_UNKNOWN || dst->kind == SC_REGION_NULL) return true;
    if (src->kind == SC_REGION_LOCAL) {
        const ScMirScope *scope = check->fn->locals[src->local].scope;
        if (dst->kind == SC_REGION_ARENA) return sc_scope_encloses(scope, dst->arena_scope);
        if (dst->kind == SC_REGION_LOCAL) {
            return sc_scope_encloses(scope, check->fn->locals[dst->local].scope);
        }
    }
    if (src->kind == SC_REGION_ARENA) {
        if (dst->kind == SC_REGION_ARENA) return sc_arena_encloses(src->arena, dst->arena);
        if (dst->kind == SC_REGION_LOCAL) {
            return sc_arena_encloses(src->arena, check->fn->locals[dst->local].arena_region);
        }
    }
    if (src->kind == SC_REGION_PARAM) {
        if (dst->kind == SC_REGION_LOCAL || dst->kind == SC_REGION_ARENA) return true;
        if (dst->kind == SC_REGION_PARAM) {
            const ScType *in = check->fn->locals[src->local].type;
            const ScType *out = check->fn->locals[dst->local].type;
            return in->kind == SC_TY_PTR && in->ptr.lifetime != SC_SYM_NONE &&
                   out->kind == SC_TY_PTR && out->ptr.inner->kind == SC_TY_PTR &&
                   in->ptr.lifetime == out->ptr.inner->ptr.lifetime;
        }
    }
    return false;
}

static void sc_region_escape(const ScRegionCheck *check, ScDiagEngine *diag, ScSpan span,
                             uint32_t id, bool is_return) {
    const ScRegionOrigin *origin = &check->origins[id];
    ScDiagLabel label = {};
    if (origin->kind == SC_REGION_ARENA) {
        label = (ScDiagLabel){ .span = origin->arena->span, .message = "backing arena declared here" };
    } else {
        label = (ScDiagLabel){ .span = check->fn->locals[origin->local].span,
                               .message = origin->kind == SC_REGION_PARAM
                                   ? "reference originates from this parameter"
                                   : "backing local declared here" };
    }
    const char *code = origin->kind == SC_REGION_ARENA ? "SC0403" : is_return ? "SC0402" : "SC0405";
    const char *message = is_return
        ? (origin->kind == SC_REGION_ARENA ? "cannot return a reference to a local arena"
                                          : "cannot return a reference to stack storage")
        : "cannot store a reference in storage that can outlive its backing region";
    sc_diag_emit(diag, SC_DIAG_ERROR, code, span, message, &label, 1, nullptr, nullptr);
}

static bool sc_region_whole_local(const ScRegionCheck *check, ScMirPlace place) {
    return place.local < check->fn->local_count && !place.has_index && place.field_depth == 0 &&
           sc_type_is_reference(check->fn->locals[place.local].type);
}

static void sc_region_load(const ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt) {
    ScMirPlace src = stmt->src;
    ScBitSet *dst = &state[stmt->dst.local];
    sc_bitset_clear_all(dst);
    if (!src.has_deref) {
        if (sc_region_whole_local(check, src)) {
            sc_region_copy(dst, &state[src.local]);
        } else {
            uint32_t storage = sc_region_storage(check, src);
            sc_bitset_set(dst, storage == SC_REGION_STATIC ? SC_REGION_STATIC : SC_REGION_UNKNOWN);
        }
        return;
    }
    const ScBitSet *address = sc_region_value(check, state, src.local);
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (!sc_bitset_test(address, id)) continue;
        ScRegionOrigin origin = check->origins[id];
        if (origin.kind == SC_REGION_LOCAL && !src.has_index && src.field_depth == 0 &&
            sc_type_is_reference(check->fn->locals[origin.local].type)) {
            (void)sc_bitset_union_with(dst, &state[origin.local]);
        } else if (origin.kind == SC_REGION_PARAM || origin.kind == SC_REGION_STATIC) {
            sc_bitset_set(dst, id);
        } else {
            sc_bitset_set(dst, SC_REGION_UNKNOWN);
        }
    }
}

/* An empty target set is the dataflow bottom (no incoming reference fact).
 * Once a target is known, write strongly to a single whole local and weakly
 * to each possible local when the address can denote several slots. */
static bool sc_region_store(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt, ScDiagEngine *diag) {
    ScMirPlace dst = stmt->dst;
    const ScBitSet *value = sc_region_value(check, state, stmt->src.local);
    ScBitSet *targets = &check->targets;
    if (dst.has_deref) {
        sc_region_copy(targets, sc_region_value(check, state, dst.local));
        if (sc_bitset_count(targets) == 0) return false;
    } else {
        sc_bitset_clear_all(targets);
        sc_bitset_set(targets, sc_region_storage(check, dst));
    }
    if (diag != nullptr) {
        for (uint32_t src = 0; src < check->origin_count; ++src) {
            if (!sc_bitset_test(value, src)) continue;
            for (uint32_t target = 0; target < check->origin_count; ++target) {
                /* M12b resolves field contents such as the next pointer in an
                 * arena-linked tree. Check projected stores with known storage now. */
                if (target == SC_REGION_UNKNOWN && dst.field_depth != 0) continue;
                if (sc_bitset_test(targets, target) && !sc_region_outlives(check, src, target)) {
                    sc_region_escape(check, diag, stmt->span, src, false);
                    goto update;
                }
            }
        }
    }
update:
    if (!dst.has_deref) {
        if (sc_region_whole_local(check, dst)) sc_region_copy(&state[dst.local], value);
    } else if (!dst.has_index && dst.field_depth == 0) {
        bool strong = sc_bitset_count(targets) == 1;
        for (uint32_t id = 0; id < check->origin_count; ++id) {
            ScRegionOrigin origin = check->origins[id];
            if (origin.kind != SC_REGION_LOCAL || !sc_bitset_test(targets, id) ||
                !sc_type_is_reference(check->fn->locals[origin.local].type)) continue;
            if (strong) {
                sc_region_copy(&state[origin.local], value);
            } else {
                (void)sc_bitset_union_with(&state[origin.local], value);
            }
        }
    }
    return true;
}

static bool sc_region_transfer(ScRegionCheck *check, const ScMirBlock *block,
                               ScBitSet *state, ScDiagEngine *diag) {
    for (size_t i = 0; i < block->stmt_count; ++i) {
        const ScMirStmt *stmt = &block->stmts[i];
        uint32_t dst = stmt->dst.local;
        switch (stmt->kind) {
            case SC_MIR_INIT:
            case SC_MIR_CALL:
            case SC_MIR_BORROW:
                if (dst >= check->fn->local_count || state[dst].num_bits == 0) break;
                sc_bitset_clear_all(&state[dst]);
                if (stmt->kind == SC_MIR_CALL) {
                    sc_bitset_set(&state[dst], sc_region_is_static(check->fn->locals[dst].type)
                                              ? SC_REGION_STATIC : SC_REGION_UNKNOWN);
                } else if (stmt->kind == SC_MIR_BORROW && stmt->arena_region != nullptr) {
                    sc_bitset_set(&state[dst], sc_region_arena(check, stmt->arena_region));
                } else if (check->fn->locals[dst].is_param) {
                    sc_bitset_set(&state[dst], check->params[dst]);
                } else {
                    sc_bitset_set(&state[dst], SC_REGION_UNKNOWN);
                }
                break;
            case SC_MIR_REF:
                switch (stmt->ref_kind) {
                    case SC_REF_COPY:
                        sc_region_copy(&state[dst], sc_region_value(check, state, stmt->src.local));
                        break;
                    case SC_REF_ADDRESS:
                        if (stmt->src.has_deref) {
                            sc_region_copy(&state[dst], sc_region_value(check, state, stmt->src.local));
                        } else {
                            sc_bitset_clear_all(&state[dst]);
                            sc_bitset_set(&state[dst], sc_region_storage(check, stmt->src));
                        }
                        break;
                    case SC_REF_LOAD:
                        sc_region_load(check, state, stmt);
                        break;
                    case SC_REF_STORE:
                        if (!sc_region_store(check, state, stmt, diag)) return false;
                        break;
                }
                break;
            case SC_MIR_RETURN_VAL:
                if (diag != nullptr && sc_type_is_reference(check->fn->ret_type)) {
                    const ScBitSet *value = sc_region_value(check, state, stmt->src.local);
                    for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) {
                        ScRegionKind kind = check->origins[id].kind;
                        if ((kind == SC_REGION_LOCAL || kind == SC_REGION_ARENA) && sc_bitset_test(value, id)) {
                            sc_region_escape(check, diag, stmt->span, id, true);
                            break;
                        }
                    }
                }
                break;
            default:
                break;
        }
    }
    return true;
}

static bool sc_region_join_preds(const ScRegionCheck *check, const ScMirBlock *block,
                                 ScBitSet *state, const ScBitSet *outputs, const bool *reachable) {
    uint32_t width = check->fn->local_count;
    for (uint32_t l = 0; l < width; ++l) sc_bitset_clear_all(&state[l]);
    bool has_path = block->id == 0;
    for (size_t p = 0; p < block->pred_count; ++p) {
        uint32_t pred = block->preds[p];
        if (!reachable[pred]) continue;
        has_path = true;
        const ScBitSet *from = &outputs[(size_t)pred * width];
        for (uint32_t l = 0; l < width; ++l) (void)sc_bitset_union_with(&state[l], &from[l]);
    }
    return has_path;
}

static void sc_check_regions_func(ScDiagEngine *diag, const ScMirFunc *fn) {
    if (fn->local_count == 0 || fn->block_count == 0) return;
    ScArena arena;
    sc_arena_init(&arena, 4096);
    ScRegionCheck check = { .fn = fn };
    sc_region_collect(&arena, &check);
    ScBitSet *outputs = sc_arena_alloc_array(&arena, ScBitSet, (size_t)fn->block_count * fn->local_count);
    ScBitSet *state = sc_arena_alloc_array(&arena, ScBitSet, fn->local_count);
    bool *reachable = sc_arena_alloc_array(&arena, bool, fn->block_count);
    for (uint32_t l = 0; l < fn->local_count; ++l) {
        if (!sc_region_tracked(&fn->locals[l])) continue;
        state[l] = sc_bitset_new(&arena, check.origin_count);
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            outputs[(size_t)b * fn->local_count + l] = sc_bitset_new(&arena, check.origin_count);
        }
    }
    bool changed;
    do {
        changed = false;
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            if (!sc_region_join_preds(&check, &fn->blocks[b], state, outputs, reachable) ||
                !sc_region_transfer(&check, &fn->blocks[b], state, nullptr)) continue;
            if (!reachable[b]) {
                reachable[b] = true;
                changed = true;
            }
            ScBitSet *out = &outputs[(size_t)b * fn->local_count];
            for (uint32_t l = 0; l < fn->local_count; ++l) {
                changed = sc_bitset_union_with(&out[l], &state[l]) || changed;
            }
        }
    } while (changed);

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        if (sc_region_join_preds(&check, &fn->blocks[b], state, outputs, reachable)) {
            (void)sc_region_transfer(&check, &fn->blocks[b], state, diag);
        }
    }
    sc_arena_destroy(&arena);
}

bool sc_check_regions(ScDiagEngine *diag, const ScMirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) sc_check_regions_func(diag, &prog->funcs[i]);
    return !sc_diag_has_errors(diag);
}
