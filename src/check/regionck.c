#include "check/check.h"
#include "common/bitset.h"

#include <stdlib.h>
#include <string.h>

typedef enum ScRegionKind : uint8_t {
    SC_REGION_UNKNOWN,
    SC_REGION_STATIC,
    SC_REGION_NULL,
    SC_REGION_LOCAL,
    SC_REGION_PARAM,
    SC_REGION_ARENA,
    SC_REGION_RESET,
    SC_REGION_FREED,
} ScRegionKind;

/* A layout packs only reference-bearing leaves into the dataflow state. Each
 * tracked subobject also has an address identity so aliases retain projections. */
typedef struct ScRegionLayout ScRegionLayout;
typedef struct ScRegionField {
    const ScRegionLayout *layout;
    uint32_t slot;
    uint32_t origin;
} ScRegionField;

struct ScRegionLayout {
    const ScType *type;
    const ScRegionLayout *next;
    ScRegionField *fields;
    uint32_t field_count;
    uint32_t slots;
    uint32_t origins;
    bool array_view;
    bool coarse;
};

typedef struct ScRegionView {
    const ScRegionLayout *layout;
    uint32_t slot;
    uint32_t origin;
    bool weak;
} ScRegionView;

typedef struct ScRegionArena {
    const ScStmt *stmt;
    const ScMirScope *scope;
    uint32_t reset;
    uint32_t freed;
    struct ScRegionArena *next;
} ScRegionArena;

typedef struct ScRegionOrigin {
    ScRegionKind kind;
    uint32_t local;
    const ScRegionArena *arena;
    ScRegionView view;
} ScRegionOrigin;

typedef struct ScRegionLocal {
    ScRegionView view;
    uint32_t parameter;
} ScRegionLocal;

typedef struct ScRegionAllocation {
    const ScRegionArena *arena;
    ScRegionView recent;
    ScRegionView older;
} ScRegionAllocation;

typedef struct ScRegionCheck {
    const ScMirFunc *fn;
    ScArena *scratch;
    const ScRegionLayout *layouts;
    ScRegionArena *arenas;
    ScRegionOrigin *origins;
    uint32_t origin_count;
    uint32_t origin_cap;
    uint32_t slot_count;
    ScRegionLocal *locals;
    ScRegionAllocation *allocations; /* Indexed by the allocation result local. */
    ScBitSet unknown;
    ScBitSet static_value;
    ScBitSet null_value;
    ScBitSet targets;
    ScBitSet combined;
} ScRegionCheck;

static constexpr uint32_t SC_CLOSED_ARENAS_SLOT = 0;

static const ScRegionLayout *sc_region_layout(ScRegionCheck *check, const ScType *type, bool array_view) {
    for (const ScRegionLayout *layout = check->layouts; layout != nullptr; layout = layout->next) {
        if (layout->type == type && layout->array_view == array_view) return layout;
    }
    ScRegionLayout *layout = sc_arena_alloc(check->scratch, ScRegionLayout);
    *layout = (ScRegionLayout){ .type = type, .origins = 1, .array_view = array_view };
    if (sc_type_is_reference(type) || array_view) {
        layout->slots = 1;
    } else if (type->kind == SC_TY_STRUCT || type->kind == SC_TY_ARRAY) {
        bool array = type->kind == SC_TY_ARRAY;
        layout->field_count = array ? 1 : (uint32_t)type->record->field_count;
        layout->fields = sc_arena_alloc_array(check->scratch, ScRegionField, layout->field_count);
        for (uint32_t i = 0; i < layout->field_count; ++i) {
            const ScType *member = array ? type->array.elem : type->record->fields[i].type;
            const ScRegionLayout *child = sc_region_layout(check, member, false);
            layout->fields[i] = (ScRegionField){ .layout = child, .slot = layout->slots };
            if (child->slots == 0) continue;
            layout->fields[i].origin = layout->origins;
            layout->slots += child->slots;
            layout->origins += child->origins;
            /* Bound state even for exponentially large by-value record trees. */
            if (layout->slots > 4096 || layout->origins > 8192) {
                layout->slots = 1;
                layout->origins = 1;
                layout->coarse = true;
                break;
            }
        }
    }
    layout->next = check->layouts;
    check->layouts = layout;
    return layout;
}

static ScRegionView sc_region_child(ScRegionView view, uint32_t field) {
    if (view.layout == nullptr) return view;
    if (view.layout->coarse) {
        view.weak = true;
        return view;
    }
    bool element = field == SC_FIELD_ELEMENT;
    if (element && view.layout->type->kind != SC_TY_ARRAY) {
        /* Indexing a slice can start from the address of its first element. */
        view.weak = true;
        return view;
    }
    if (element) field = 0;
    if (field >= view.layout->field_count) return (ScRegionView){};
    ScRegionField child = view.layout->fields[field];
    return (ScRegionView){
        .layout = child.layout,
        .slot = view.slot + child.slot,
        .origin = view.origin + child.origin,
        .weak = view.weak || element || (view.layout->type->kind == SC_TY_STRUCT && view.layout->type->record->is_union),
    };
}

static ScRegionView sc_region_project(ScRegionView view, const ScMirFieldPath *path) {
    if (path == nullptr) return view;
    return sc_region_child(sc_region_project(view, path->parent), path->field);
}

static uint32_t sc_region_add_origin(ScRegionCheck *check, ScRegionOrigin origin) {
    if (check->origin_count == check->origin_cap) {
        uint32_t capacity = check->origin_cap == 0 ? 32 : check->origin_cap * 2;
        ScRegionOrigin *items = realloc(check->origins, (size_t)capacity * sizeof(*items));
        if (items == nullptr) abort();
        check->origins = items;
        check->origin_cap = capacity;
    }
    uint32_t id = check->origin_count++;
    check->origins[id] = origin;
    return id;
}

static void sc_region_address_object(ScRegionCheck *check, ScRegionView view, ScRegionOrigin backing) {
    backing.view = view;
    (void)sc_region_add_origin(check, backing);
    const ScRegionLayout *layout = view.layout;
    if (layout->coarse) return;
    for (uint32_t i = 0; i < layout->field_count; ++i) {
        if (layout->fields[i].origin == 0) continue;
        uint32_t field = layout->type->kind == SC_TY_ARRAY ? SC_FIELD_ELEMENT : i;
        sc_region_address_object(check, sc_region_child(view, field), backing);
    }
}

static const ScRegionArena *sc_region_arena(const ScRegionCheck *check, const ScStmt *stmt) {
    for (const ScRegionArena *arena = check->arenas; arena != nullptr; arena = arena->next) {
        if (arena->stmt == stmt) return arena;
    }
    return nullptr;
}

static void sc_region_collect(ScRegionCheck *check) {
    const ScMirFunc *fn = check->fn;
    check->slot_count = 1; /* The first slot holds closed arena bindings. */
    for (uint32_t id = SC_REGION_UNKNOWN; id <= SC_REGION_NULL; ++id) {
        (void)sc_region_add_origin(check, (ScRegionOrigin){ .kind = (ScRegionKind)id });
    }
    check->locals = sc_arena_alloc_array(check->scratch, ScRegionLocal, fn->local_count);
    check->allocations = sc_arena_alloc_array(check->scratch, ScRegionAllocation, fn->local_count);
    for (uint32_t l = 0; l < fn->local_count; ++l) {
        const ScMirLocal *local = &fn->locals[l];
        bool array_view = local->type->kind == SC_TY_ARRAY && (local->is_param || local->is_array_view);
        const ScRegionLayout *layout = sc_region_layout(check, local->type, array_view);
        ScRegionLocal *entry = &check->locals[l];
        entry->view = (ScRegionView){ .layout = layout, .slot = check->slot_count };
        check->slot_count += layout->slots;
        if (local->is_param && layout->slots != 0) {
            entry->parameter = sc_region_add_origin(check, (ScRegionOrigin){ .kind = SC_REGION_PARAM, .local = l });
        }
    }
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScMirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->stmt_count; ++i) {
            const ScMirStmt *stmt = &block->stmts[i];
            if (stmt->kind != SC_MIR_ARENA_ENTER || sc_region_arena(check, stmt->arena_region) != nullptr) continue;
            ScRegionArena *arena = sc_arena_alloc(check->scratch, ScRegionArena);
            *arena = (ScRegionArena){ .stmt = stmt->arena_region, .scope = stmt->arena_scope, .next = check->arenas };
            arena->reset = sc_region_add_origin(check, (ScRegionOrigin){ .kind = SC_REGION_RESET, .arena = arena });
            arena->freed = sc_region_add_origin(check, (ScRegionOrigin){ .kind = SC_REGION_FREED, .arena = arena });
            check->arenas = arena;
        }
    }
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScMirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->stmt_count; ++i) {
            const ScMirStmt *stmt = &block->stmts[i];
            if (stmt->kind == SC_MIR_BORROW && stmt->arena_region != nullptr) {
                uint32_t local = stmt->dst.local;
                const ScRegionArena *arena = sc_region_arena(check, stmt->arena_region);
                if (arena == nullptr) continue;
                const ScRegionLayout *layout = sc_region_layout(check, fn->locals[local].type->ptr.inner, false);
                ScRegionView recent = { .layout = layout, .slot = check->slot_count, .origin = check->origin_count };
                ScRegionOrigin origin = { .kind = SC_REGION_ARENA, .arena = arena };
                check->slot_count += layout->slots;
                sc_region_address_object(check, recent, origin);
                ScRegionView older = { .layout = layout, .slot = check->slot_count,
                                       .origin = check->origin_count, .weak = true };
                check->slot_count += layout->slots;
                sc_region_address_object(check, older, origin);
                check->allocations[local] = (ScRegionAllocation){ .arena = arena, .recent = recent, .older = older };
            }
            if (stmt->kind != SC_MIR_REF) continue;
            ScMirPlace place;
            if (stmt->ref_kind == SC_REF_ADDRESS) place = stmt->src;
            else if (stmt->ref_kind == SC_REF_STORE) place = stmt->dst;
            else continue;
            if (place.has_deref || place.local >= fn->local_count) continue;
            ScRegionView *view = &check->locals[place.local].view;
            if (view->origin != SC_REGION_UNKNOWN) continue;
            if (fn->locals[place.local].is_static) {
                view->origin = SC_REGION_STATIC;
            } else {
                view->origin = check->origin_count;
                sc_region_address_object(check, *view, (ScRegionOrigin){ .kind = SC_REGION_LOCAL, .local = place.local });
            }
        }
    }
    check->unknown = sc_bitset_new(check->scratch, check->origin_count);
    check->static_value = sc_bitset_new(check->scratch, check->origin_count);
    check->null_value = sc_bitset_new(check->scratch, check->origin_count);
    check->targets = sc_bitset_new(check->scratch, check->origin_count);
    check->combined = sc_bitset_new(check->scratch, check->origin_count);
    sc_bitset_set(&check->unknown, SC_REGION_UNKNOWN);
    sc_bitset_set(&check->static_value, SC_REGION_STATIC);
    sc_bitset_set(&check->null_value, SC_REGION_NULL);
}

static bool sc_region_is_static(const ScType *type) {
    return type->kind == SC_TY_PTR && type->ptr.is_static_lt;
}

static ScRegionView sc_region_local_view(const ScRegionCheck *check, ScMirPlace place) {
    if (place.local >= check->fn->local_count) return (ScRegionView){};
    return sc_region_project(check->locals[place.local].view, place.ref_path);
}

static ScRegionView sc_region_target_view(const ScRegionCheck *check, uint32_t id, ScMirPlace place) {
    return sc_region_project(check->origins[id].view, place.ref_path);
}

static uint32_t sc_region_width(ScRegionView view) {
    return view.layout == nullptr ? 0 : view.layout->slots;
}

static uint32_t sc_region_storage(const ScRegionCheck *check, ScMirPlace place) {
    if (place.local == SC_LOCAL_NONE) return SC_REGION_STATIC;
    if (place.local >= check->fn->local_count) return SC_REGION_UNKNOWN;
    uint32_t root = check->locals[place.local].view.origin;
    if (root <= SC_REGION_NULL) return root;
    ScRegionView view = sc_region_local_view(check, place);
    return view.layout == nullptr ? root : view.origin;
}

static const ScBitSet *sc_region_untracked(const ScRegionCheck *check, uint32_t local) {
    if (local == SC_LOCAL_NONE) return &check->static_value;
    if (local < check->fn->local_count && check->fn->locals[local].type->kind == SC_TY_NULLPTR) return &check->null_value;
    return &check->unknown;
}

static const ScBitSet *sc_region_pointer(const ScRegionCheck *check, const ScBitSet *state, uint32_t local) {
    if (local < check->fn->local_count) {
        ScRegionView view = check->locals[local].view;
        if (sc_region_width(view) != 0) return &state[view.slot];
    }
    return sc_region_untracked(check, local);
}

static void sc_region_copy(ScBitSet *dst, const ScBitSet *src) {
    if (dst != src) memcpy(dst->words, src->words, dst->num_words * sizeof(*dst->words));
}

static void sc_region_fill(ScBitSet *state, ScRegionView view, uint32_t origin) {
    for (uint32_t i = 0; i < sc_region_width(view); ++i) {
        ScBitSet *value = &state[view.slot + i];
        sc_bitset_clear_all(value);
        sc_bitset_set(value, origin);
    }
}

static void sc_region_fill_parameter(ScBitSet *state, ScRegionView view, uint32_t origin) {
    if (sc_region_width(view) == 0) return;
    if (view.layout->field_count == 0 || view.layout->coarse) {
        sc_region_fill(state, view, sc_region_is_static(view.layout->type) ? SC_REGION_STATIC : origin);
        return;
    }
    bool array = view.layout->type->kind == SC_TY_ARRAY;
    for (uint32_t i = 0; i < view.layout->field_count; ++i) {
        sc_region_fill_parameter(state, sc_region_child(view, array ? SC_FIELD_ELEMENT : i), origin);
    }
}

/* Corresponding leaves preserve their separate facts. The rare collapsed or
 * differently shaped subtree uses a union so it cannot hide an escape. */
static void sc_region_write_values(ScRegionCheck *check, ScBitSet *state, ScRegionView dst,
                                   ScRegionView src, const ScBitSet *fallback, bool weak) {
    uint32_t width = sc_region_width(dst);
    uint32_t source_width = sc_region_width(src);
    if (width == 0) return;
    if (source_width != 0 && source_width != width) {
        sc_bitset_clear_all(&check->combined);
        for (uint32_t i = 0; i < source_width; ++i) {
            (void)sc_bitset_union_with(&check->combined, &state[src.slot + i]);
        }
        fallback = &check->combined;
        source_width = 0;
    }
    for (uint32_t i = 0; i < width; ++i) {
        const ScBitSet *value = source_width != 0 ? &state[src.slot + i] : fallback;
        if (weak || dst.weak) (void)sc_bitset_union_with(&state[dst.slot + i], value);
        else sc_region_copy(&state[dst.slot + i], value);
    }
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
        src->kind == SC_REGION_UNKNOWN || src->kind == SC_REGION_RESET || src->kind == SC_REGION_FREED ||
        dst->kind == SC_REGION_NULL || dst->kind == SC_REGION_RESET || dst->kind == SC_REGION_FREED) return true;
    if (src->kind == SC_REGION_LOCAL) {
        const ScMirScope *scope = check->fn->locals[src->local].scope;
        if (dst->kind == SC_REGION_ARENA) return sc_scope_encloses(scope, dst->arena->scope);
        if (dst->kind == SC_REGION_LOCAL) {
            return sc_scope_encloses(scope, check->fn->locals[dst->local].scope);
        }
    }
    if (src->kind == SC_REGION_ARENA) {
        if (dst->kind == SC_REGION_ARENA) return sc_arena_encloses(src->arena->stmt, dst->arena->stmt);
        if (dst->kind == SC_REGION_LOCAL) {
            return sc_arena_encloses(src->arena->stmt, check->fn->locals[dst->local].arena_region);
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
    ScDiagLabel label;
    if (origin->kind == SC_REGION_ARENA) {
        label = (ScDiagLabel){ .span = origin->arena->stmt->span, .message = "backing arena declared here" };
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

static void sc_region_read(const ScRegionCheck *check, const ScBitSet *state, ScRegionView view,
                           ScDiagEngine *diag, ScSpan span) {
    if (diag == nullptr) return;
    for (uint32_t i = 0; i < sc_region_width(view); ++i) {
        const ScBitSet *value = &state[view.slot + i];
        for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) {
            const ScRegionOrigin *origin = &check->origins[id];
            if ((origin->kind != SC_REGION_RESET && origin->kind != SC_REGION_FREED) || !sc_bitset_test(value, id)) continue;
            ScDiagLabel label = { .span = origin->arena->stmt->span, .message = "backing arena declared here" };
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0406", span,
                         origin->kind == SC_REGION_RESET ? "reference was invalidated by an arena reset"
                                                         : "reference was invalidated by an arena free",
                         &label, 1, nullptr, nullptr);
            return;
        }
    }
}

static void sc_region_load(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt) {
    ScMirPlace src = stmt->src;
    ScRegionView dst = sc_region_local_view(check, stmt->dst);
    if (!src.has_deref) {
        const ScBitSet *fallback = src.local == SC_LOCAL_NONE ? &check->static_value : &check->unknown;
        sc_region_write_values(check, state, dst, sc_region_local_view(check, src), fallback, false);
        return;
    }
    for (uint32_t i = 0; i < sc_region_width(dst); ++i) sc_bitset_clear_all(&state[dst.slot + i]);
    const ScBitSet *address = sc_region_pointer(check, state, src.local);
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (id == SC_REGION_NULL || !sc_bitset_test(address, id)) continue;
        const ScRegionOrigin *origin = &check->origins[id];
        ScRegionView backing = sc_region_target_view(check, id, src);
        if (sc_region_width(backing) != 0) {
            sc_region_write_values(check, state, dst, backing, &check->unknown, true);
        } else {
            bool known = origin->kind == SC_REGION_PARAM || origin->kind == SC_REGION_STATIC;
            for (uint32_t i = 0; i < sc_region_width(dst); ++i) {
                sc_bitset_set(&state[dst.slot + i], known ? id : SC_REGION_UNKNOWN);
            }
        }
    }
}

static void sc_region_address(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt) {
    ScRegionView dst = sc_region_local_view(check, stmt->dst);
    if (!stmt->src.has_deref) {
        sc_region_fill(state, dst, sc_region_storage(check, stmt->src));
        return;
    }
    const ScBitSet *address = sc_region_pointer(check, state, stmt->src.local);
    ScBitSet *value = &state[dst.slot];
    sc_bitset_clear_all(value);
    for (uint32_t id = 0; id < check->origin_count; ++id) {
        if (!sc_bitset_test(address, id)) continue;
        ScRegionView projected = sc_region_target_view(check, id, stmt->src);
        sc_bitset_set(value, projected.layout != nullptr ? projected.origin : id);
    }
}

static void sc_region_check_store(const ScRegionCheck *check, const ScBitSet *state,
                                  ScRegionView source, const ScBitSet *targets, ScDiagEngine *diag, ScSpan span) {
    for (uint32_t i = 0; i < sc_region_width(source); ++i) {
        const ScBitSet *value = &state[source.slot + i];
        for (uint32_t src = SC_REGION_NULL + 1; src < check->origin_count; ++src) {
            if (!sc_bitset_test(value, src)) continue;
            for (uint32_t dst = 0; dst < check->origin_count; ++dst) {
                if (sc_bitset_test(targets, dst) && !sc_region_outlives(check, src, dst)) {
                    sc_region_escape(check, diag, span, src, false);
                    return;
                }
            }
        }
    }
}

static bool sc_region_store(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt, ScDiagEngine *diag) {
    ScMirPlace dst = stmt->dst;
    ScRegionView source = sc_region_local_view(check, stmt->src);
    const ScBitSet *fallback = sc_region_untracked(check, stmt->src.local);
    ScBitSet *targets = &check->targets;
    if (dst.has_deref) {
        sc_region_copy(targets, sc_region_pointer(check, state, dst.local));
        sc_bitset_clear(targets, SC_REGION_NULL);
        /* No fact yet at this point in the fixed-point iteration. */
        if (sc_bitset_count(targets) == 0) return false;
    } else {
        sc_bitset_clear_all(targets);
        sc_bitset_set(targets, sc_region_storage(check, dst));
    }
    if (diag != nullptr) sc_region_check_store(check, state, source, targets, diag, stmt->span);
    if (!dst.has_deref) {
        sc_region_write_values(check, state, sc_region_local_view(check, dst), source, fallback, false);
    } else {
        bool weak = sc_bitset_count(targets) != 1;
        for (uint32_t id = 0; id < check->origin_count; ++id) {
            if (!sc_bitset_test(targets, id)) continue;
            sc_region_write_values(check, state, sc_region_target_view(check, id, dst), source, fallback, weak);
        }
    }
    return true;
}

static void sc_region_check_return(const ScRegionCheck *check, const ScBitSet *state,
                                   const ScMirStmt *stmt, ScDiagEngine *diag) {
    ScRegionView view = sc_region_local_view(check, stmt->src);
    for (uint32_t i = 0; i < sc_region_width(view); ++i) {
        for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) {
            ScRegionKind kind = check->origins[id].kind;
            if ((kind == SC_REGION_LOCAL || kind == SC_REGION_ARENA) && sc_bitset_test(&state[view.slot + i], id)) {
                sc_region_escape(check, diag, stmt->span, id, true);
                return;
            }
        }
    }
}

static void sc_region_invalidate(ScRegionCheck *check, ScBitSet *state, const ScRegionArena *arena, uint32_t stale) {
    for (uint32_t l = 0; l < check->fn->local_count; ++l) {
        const ScRegionAllocation *allocation = &check->allocations[l];
        if (allocation->arena != arena) continue;
        sc_region_fill(state, allocation->recent, SC_REGION_NULL);
        sc_region_fill(state, allocation->older, SC_REGION_NULL);
    }
    for (uint32_t slot = 1; slot < check->slot_count; ++slot) {
        ScBitSet *value = &state[slot];
        bool replaced = false;
        for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) {
            if (check->origins[id].kind != SC_REGION_ARENA || check->origins[id].arena != arena ||
                !sc_bitset_test(value, id)) continue;
            sc_bitset_clear(value, id);
            replaced = true;
        }
        if (replaced) sc_bitset_set(value, stale);
    }
}

static void sc_region_check_open(const ScBitSet *state, const ScRegionArena *arena, ScDiagEngine *diag, ScSpan span) {
    if (diag != nullptr && sc_bitset_test(&state[SC_CLOSED_ARENAS_SLOT], arena->freed)) {
        sc_diag_error(diag, "SC0407", span, "arena operation can reach an already freed arena");
    }
}

static void sc_region_lifetime(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt, ScDiagEngine *diag) {
    const ScRegionArena *arena = sc_region_arena(check, stmt->arena_region);
    if (arena == nullptr) return;
    if (stmt->kind == SC_MIR_ARENA_ENTER) {
        sc_bitset_clear(&state[SC_CLOSED_ARENAS_SLOT], arena->freed);
        return;
    }
    if (stmt->kind != SC_MIR_ARENA_EXIT) sc_region_check_open(state, arena, diag, stmt->span);
    bool reset = stmt->kind == SC_MIR_ARENA_RESET;
    sc_region_invalidate(check, state, arena, reset ? arena->reset : arena->freed);
    if (!reset) sc_bitset_set(&state[SC_CLOSED_ARENAS_SLOT], arena->freed);
}

static void sc_region_allocate(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *stmt, ScDiagEngine *diag) {
    const ScRegionAllocation *allocation = &check->allocations[stmt->dst.local];
    if (allocation->arena == nullptr) return;
    sc_region_check_open(state, allocation->arena, diag, stmt->span);
    ScRegionView recent = allocation->recent;
    ScRegionView older = allocation->older;
    /* At a repeated allocation site, old aliases move to a summary object.
     * Fields of the fresh object can then be replaced without erasing aliases. */
    for (uint32_t slot = 1; slot < check->slot_count; ++slot) {
        for (uint32_t i = 0; i < recent.layout->origins; ++i) {
            if (!sc_bitset_test(&state[slot], recent.origin + i)) continue;
            sc_bitset_clear(&state[slot], recent.origin + i);
            sc_bitset_set(&state[slot], older.origin + i);
        }
    }
    sc_region_write_values(check, state, older, recent, &check->unknown, true);
    sc_region_fill(state, recent, SC_REGION_NULL);
    sc_region_fill(state, check->locals[stmt->dst.local].view, recent.origin);
}

static bool sc_region_transfer(ScRegionCheck *check, const ScMirBlock *block,
                               ScBitSet *state, ScDiagEngine *diag) {
    for (size_t i = 0; i < block->stmt_count; ++i) {
        const ScMirStmt *stmt = &block->stmts[i];
        ScRegionView dst = sc_region_local_view(check, stmt->dst);
        switch (stmt->kind) {
            case SC_MIR_INIT:
            case SC_MIR_CALL:
            case SC_MIR_BORROW:
                if (stmt->kind == SC_MIR_BORROW && stmt->arena_region != nullptr) {
                    sc_region_allocate(check, state, stmt, diag);
                } else if (sc_region_width(dst) != 0) {
                    sc_region_fill_parameter(state, dst, stmt->kind == SC_MIR_INIT
                                              ? check->locals[stmt->dst.local].parameter : SC_REGION_UNKNOWN);
                }
                break;
            case SC_MIR_MOVE:
                sc_region_write_values(check, state, dst, sc_region_local_view(check, stmt->src), &check->unknown, false);
                break;
            case SC_MIR_ASSUME_NONNULL:
            case SC_MIR_ASSUME_NULL: {
                ScRegionView pointer = sc_region_local_view(check, stmt->src);
                if (sc_region_width(pointer) == 0) break;
                if (stmt->kind == SC_MIR_ASSUME_NULL) sc_region_fill(state, pointer, SC_REGION_NULL);
                else sc_bitset_clear(&state[pointer.slot], SC_REGION_NULL);
                break;
            }
            case SC_MIR_ARENA_ENTER:
            case SC_MIR_ARENA_EXIT:
            case SC_MIR_ARENA_RESET:
            case SC_MIR_ARENA_FREE:
                sc_region_lifetime(check, state, stmt, diag);
                break;
            case SC_MIR_REF:
                switch (stmt->ref_kind) {
                    case SC_REF_COPY:
                        sc_region_write_values(check, state, dst, sc_region_local_view(check, stmt->src),
                                               sc_region_untracked(check, stmt->src.local), false);
                        break;
                    case SC_REF_ADDRESS:
                        sc_region_address(check, state, stmt);
                        break;
                    case SC_REF_LOAD:
                        sc_region_load(check, state, stmt);
                        break;
                    case SC_REF_STORE:
                        if (!sc_region_store(check, state, stmt, diag)) return false;
                        break;
                    case SC_REF_USE:
                        sc_region_read(check, state, sc_region_local_view(check, stmt->src), diag, stmt->span);
                        break;
                    case SC_REF_ZERO:
                        sc_region_fill(state, dst, SC_REGION_NULL);
                        break;
                }
                break;
            case SC_MIR_RETURN_VAL:
                if (diag != nullptr && sc_type_contains_reference(check->fn->ret_type)) {
                    sc_region_check_return(check, state, stmt, diag);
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
    uint32_t width = check->slot_count;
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
    if (fn->block_count == 0) return;
    ScArena arena;
    sc_arena_init(&arena, 4096);
    ScRegionCheck check = { .fn = fn, .scratch = &arena };
    sc_region_collect(&check);
    uint32_t width = check.slot_count;
    ScBitSet *outputs = sc_arena_alloc_array(&arena, ScBitSet, (size_t)fn->block_count * width);
    ScBitSet *state = sc_arena_alloc_array(&arena, ScBitSet, width);
    bool *reachable = sc_arena_alloc_array(&arena, bool, fn->block_count);
    for (uint32_t l = 0; l < width; ++l) {
        state[l] = sc_bitset_new(&arena, check.origin_count);
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            outputs[(size_t)b * width + l] = sc_bitset_new(&arena, check.origin_count);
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
            ScBitSet *out = &outputs[(size_t)b * width];
            for (uint32_t l = 0; l < width; ++l) {
                changed = sc_bitset_union_with(&out[l], &state[l]) || changed;
            }
        }
    } while (changed);

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        if (sc_region_join_preds(&check, &fn->blocks[b], state, outputs, reachable)) {
            (void)sc_region_transfer(&check, &fn->blocks[b], state, diag);
        }
    }
    free(check.origins);
    sc_arena_destroy(&arena);
}

bool sc_check_regions(ScDiagEngine *diag, const ScMirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) sc_check_regions_func(diag, &prog->funcs[i]);
    return !sc_diag_has_errors(diag);
}
