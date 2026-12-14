#include "sema/exits.h"
#include "sema/type.h"

#include <stdlib.h>
#include <string.h>

ScSymId sc_drop_flag_name(ScInterner *intern, ScSymId name) {
    static constexpr char prefix[] = "_sc_live_";
    const char *base = sc_intern_str(intern, name);
    size_t base_len = sc_intern_len(intern, name);
    size_t len = sizeof prefix - 1 + base_len;
    char *text = malloc(len);
    if (text == nullptr) abort();
    memcpy(text, prefix, sizeof prefix - 1);
    memcpy(text + sizeof prefix - 1, base, base_len);
    ScSymId flag = sc_intern_n(intern, text, len);
    free(text);
    return flag;
}

ScDropPlan sc_exit_drop_plan(const ScExitAction *action) {
    if (action->returned || action->owns == SC_OWNS_NO) return (ScDropPlan){ .guard = SC_DROP_SKIP };
    const ScType *type = action->type;
    ScDropPlan plan = {
        .guard = SC_DROP_ALWAYS,
        .full_body = action->drop,
        .native_body = action->drop_destructors,
        .native_call = action->glue,
    };
    if (action->owns == SC_OWNS_MAYBE) {
        plan.guard = action->overwrite ? SC_DROP_SAVED_FLAG : SC_DROP_SCOPE_FLAG;
        plan.flag = action->overwrite ? action->overwrite_guard : action->name;
    }
    if (plan.native_call != nullptr && type->kind == SC_TY_PTR) plan.native_nonnull = plan.native_call->call.args[0];
    if (plan.full_body != nullptr) return plan;

    if (type->kind == SC_TY_PTR && type->ptr.is_owned) {
        const ScType *inner = type->ptr.inner;
        if (inner->kind == SC_TY_STRUCT && inner->record->drop_ptr_fn != SC_SYM_NONE) {
            plan.short_drop = SC_SHORT_DROP_HANDLE;
            plan.destructor = inner->record->drop_ptr_fn;
        } else if (inner->kind == SC_TY_STRUCT && inner->record->drop_fn != SC_SYM_NONE) {
            plan.short_drop = SC_SHORT_DROP_POINTER_VALUE;
            plan.destructor = inner->record->drop_fn;
        } else if (inner->kind == SC_TY_PRIM && inner->prim == SC_PRIM_VOID) {
            plan.short_drop = SC_SHORT_DROP_POINTER_FREE;
        } else {
            plan.short_drop = SC_SHORT_DROP_POINTER_SIZED;
        }
    } else if (type->kind == SC_TY_SLICE && type->slice.is_owned) {
        plan.short_drop = SC_SHORT_DROP_SLICE;
    } else if (type->kind == SC_TY_STRUCT && type->record->drop_fn != SC_SYM_NONE) {
        plan.short_drop = SC_SHORT_DROP_RECORD_VALUE;
        plan.destructor = type->record->drop_fn;
    }
    return plan;
}

void sc_exits_push(ScExitStack *st, ScExitAction action) {
    if (st->count >= st->cap) {
        size_t nc = st->cap == 0 ? 16 : st->cap * 2;
        ScExitAction *ne = realloc(st->entries, nc * sizeof *ne);
        if (ne == nullptr) abort();
        st->entries = ne;
        st->cap = nc;
    }
    st->entries[st->count++] = action;
}

void sc_exits_pop(ScExitStack *st, uint32_t depth) {
    while (st->count > 0 && st->entries[st->count - 1].depth >= depth) st->count--;
}

ScExitStack sc_exits_snapshot(const ScExitStack *st, ScArena *arena) {
    ScExitStack copy = { .count = st->count, .cap = st->count };
    if (st->count > 0) {
        copy.entries = sc_arena_alloc_array(arena, ScExitAction, st->count);
        memcpy(copy.entries, st->entries, st->count * sizeof *copy.entries);
    }
    return copy;
}

ScExitPlan sc_exits_plan(const ScExitStack *st, ScArena *arena, uint32_t target_depth, bool with_arenas) {
    size_t first = st->count;
    while (first > 0 && st->entries[first - 1].depth > target_depth) first--;
    ScExitPlan plan = {};
    if (first == st->count) return plan;
    plan.actions = sc_arena_alloc_array(arena, ScExitAction, st->count - first);
    /* One scope at a time, innermost first. */
    size_t end = st->count;
    while (end > first) {
        size_t begin = end;
        uint32_t depth = st->entries[end - 1].depth;
        while (begin > first && st->entries[begin - 1].depth == depth) begin--;
        static constexpr ScExitKind order[3] = { SC_EXIT_DEFER, SC_EXIT_DROP, SC_EXIT_ARENA };
        for (size_t k = 0; k < 3; ++k) {
            if (order[k] == SC_EXIT_ARENA && !with_arenas) continue;
            for (size_t i = end; i > begin; --i) {
                if (st->entries[i - 1].kind == order[k]) plan.actions[plan.count++] = st->entries[i - 1];
            }
        }
        end = begin;
    }
    return plan;
}

void sc_exits_free(ScExitStack *st) {
    free(st->entries);
    *st = (ScExitStack){};
}
