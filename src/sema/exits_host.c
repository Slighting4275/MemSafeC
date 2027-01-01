/*
 * C23 host adapter for `src/sema/exits.h` backed by the checked Safe C23 core
 * in `src/sema/exits.sc` (`exits_sc.{c,h}`).
 *
 * `build/safec23` links this file and `exits_sc.o`. Stage 0 links `exits.c`,
 * which remains unchanged as bootstrap twin, negative-control subject, and
 * differential oracle.
 */

#include "sema/exits.h"
#include "sema/type.h"
#include "exits_sc.h"

#include <stdlib.h>
#include <string.h>

static_assert((unsigned)SC_EXIT_DEFER == (unsigned)EX_DEFER);
static_assert((unsigned)SC_EXIT_DROP == (unsigned)EX_DROP);
static_assert((unsigned)SC_EXIT_ARENA == (unsigned)EX_ARENA);

static_assert((unsigned)SC_OWNS_UNKNOWN == (unsigned)EX_OWNS_UNKNOWN);
static_assert((unsigned)SC_OWNS_YES == (unsigned)EX_OWNS_YES);
static_assert((unsigned)SC_OWNS_NO == (unsigned)EX_OWNS_NO);
static_assert((unsigned)SC_OWNS_MAYBE == (unsigned)EX_OWNS_MAYBE);

static_assert((unsigned)SC_DROP_SKIP == (unsigned)EX_GUARD_SKIP);
static_assert((unsigned)SC_DROP_ALWAYS == (unsigned)EX_GUARD_ALWAYS);
static_assert((unsigned)SC_DROP_SCOPE_FLAG == (unsigned)EX_GUARD_SCOPE_FLAG);
static_assert((unsigned)SC_DROP_SAVED_FLAG == (unsigned)EX_GUARD_SAVED_FLAG);

static_assert((unsigned)SC_SHORT_DROP_NONE == (unsigned)EX_SHORT_NONE);
static_assert((unsigned)SC_SHORT_DROP_HANDLE == (unsigned)EX_SHORT_HANDLE);
static_assert((unsigned)SC_SHORT_DROP_POINTER_VALUE == (unsigned)EX_SHORT_PTR_VALUE);
static_assert((unsigned)SC_SHORT_DROP_POINTER_FREE == (unsigned)EX_SHORT_PTR_FREE);
static_assert((unsigned)SC_SHORT_DROP_POINTER_SIZED == (unsigned)EX_SHORT_PTR_SIZED);
static_assert((unsigned)SC_SHORT_DROP_SLICE == (unsigned)EX_SHORT_SLICE);
static_assert((unsigned)SC_SHORT_DROP_RECORD_VALUE == (unsigned)EX_SHORT_RECORD_VALUE);

static_assert(sizeof(size_t) == 8U);

static enum ExTypeKind ex_type_kind(const ScType *type) {
    if (type == nullptr) return EX_TY_OTHER;
    if (type->kind == SC_TY_PTR) return EX_TY_PTR;
    if (type->kind == SC_TY_SLICE) return EX_TY_SLICE;
    if (type->kind == SC_TY_STRUCT) return EX_TY_STRUCT;
    if (type->kind == SC_TY_PRIM && type->prim == SC_PRIM_VOID) return EX_TY_PRIM_VOID;
    return EX_TY_OTHER;
}

ScSymId sc_drop_flag_name(ScInterner *intern, ScSymId name) {
    const char *base = sc_intern_str(intern, name);
    size_t base_len = sc_intern_len(intern, name);
    struct ExLenPlan lp = ex_drop_flag_len(base_len);
    if (!lp.ok) abort();
    uint8_t *text = malloc(lp.len);
    if (text == nullptr) abort();
    size_t written = ex_format_drop_flag(
        (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)base, .len = base_len },
        (sc_slice_uint8_t){ .ptr = text, .len = lp.len });
    ScSymId flag = sc_intern_n(intern, (const char *)text, written);
    free(text);
    return flag;
}

ScDropPlan sc_exit_drop_plan(const ScExitAction *action) {
    const ScType *type = action->type;
    const ScType *inner = (type != nullptr && type->kind == SC_TY_PTR) ? type->ptr.inner : nullptr;
    struct ExDropIn in = {
        .returned = action->returned,
        .owns = (enum ExOwns)action->owns,
        .overwrite = action->overwrite,
        .has_full_body = action->drop != nullptr,
        .has_native_call = action->glue != nullptr,
        .ty_kind = ex_type_kind(type),
        .ty_owned = type != nullptr && ((type->kind == SC_TY_PTR && type->ptr.is_owned) ||
                                        (type->kind == SC_TY_SLICE && type->slice.is_owned)),
        .has_drop_fn = type != nullptr && type->kind == SC_TY_STRUCT && type->record != nullptr &&
                       type->record->drop_fn != SC_SYM_NONE,
        .inner_kind = ex_type_kind(inner),
        .inner_has_drop_ptr_fn = inner != nullptr && inner->kind == SC_TY_STRUCT &&
                                 inner->record != nullptr && inner->record->drop_ptr_fn != SC_SYM_NONE,
        .inner_has_drop_fn = inner != nullptr && inner->kind == SC_TY_STRUCT &&
                             inner->record != nullptr && inner->record->drop_fn != SC_SYM_NONE,
    };
    struct ExDropOut out = ex_drop_plan(in);
    if (out.guard == EX_GUARD_SKIP) return (ScDropPlan){ .guard = SC_DROP_SKIP };
    ScDropPlan plan = {
        .guard = (ScDropGuard)out.guard,
        .flag = out.guard == EX_GUARD_ALWAYS ? SC_SYM_NONE
                                             : (out.use_overwrite_guard ? action->overwrite_guard : action->name),
        .full_body = action->drop,
        .short_drop = (ScShortDrop)out.short_drop,
        .destructor = out.use_inner_drop_ptr ? inner->record->drop_ptr_fn
                    : out.use_inner_drop ? inner->record->drop_fn
                    : out.use_record_drop ? type->record->drop_fn
                    : SC_SYM_NONE,
        .native_body = action->drop_destructors,
        .native_call = action->glue,
        .native_nonnull = out.want_native_nonnull ? action->glue->call.args[0] : nullptr,
    };
    return plan;
}

void sc_exits_push(ScExitStack *st, ScExitAction action) {
    if (st->count >= st->cap) {
        struct ExGrowPlan g = ex_plan_grow(st->count, st->cap, sizeof *st->entries);
        if (!g.ok) abort();
        ScExitAction *ne = realloc(st->entries, g.bytes);
        if (ne == nullptr) abort();
        st->entries = ne;
        st->cap = g.new_cap;
    }
    st->entries[st->count++] = action;
}

void sc_exits_pop(ScExitStack *st, uint32_t depth) {
    struct ExEntry win[64];
    while (st->count > 0U) {
        size_t chunk = st->count < 64U ? st->count : 64U;
        size_t base = st->count - chunk;
        for (size_t i = 0U; i < chunk; ++i) {
            win[i] = (struct ExEntry){
                .kind = (enum ExKind)st->entries[base + i].kind,
                .depth = st->entries[base + i].depth,
            };
        }
        size_t keep = ex_pop_count((sc_slice_c_struct_ExEntry){ .ptr = win, .len = chunk }, depth);
        st->count = base + keep;
        if (keep > 0U) break;
    }
}

ScExitStack sc_exits_snapshot(const ScExitStack *st, ScArena *arena) {
    ScExitStack copy = { .count = st->count, .cap = st->count };
    if (st->count > 0U) {
        copy.entries = sc_arena_alloc_array(arena, ScExitAction, st->count);
        memcpy(copy.entries, st->entries, st->count * sizeof *copy.entries);
    }
    return copy;
}

ScExitPlan sc_exits_plan(const ScExitStack *st, ScArena *arena, uint32_t target_depth, bool with_arenas) {
    size_t first = st->count;
    struct ExEntry win[64];
    while (first > 0U) {
        size_t chunk = first < 64U ? first : 64U;
        size_t base = first - chunk;
        for (size_t i = 0U; i < chunk; ++i) {
            win[i] = (struct ExEntry){
                .kind = (enum ExKind)st->entries[base + i].kind,
                .depth = st->entries[base + i].depth,
            };
        }
        size_t cut = ex_plan_first((sc_slice_c_struct_ExEntry){ .ptr = win, .len = chunk }, target_depth);
        first = base + cut;
        if (cut > 0U) break;
    }
    ScExitPlan plan = {};
    if (first == st->count) return plan;
    size_t n = st->count - first;
    if (n > (size_t)4294967295U) abort();
    plan.actions = sc_arena_alloc_array(arena, ScExitAction, n);
    struct ExEntry stack_entries[64];
    uint32_t stack_indices[64];
    struct ExEntry *entries = stack_entries;
    uint32_t *indices = stack_indices;
    if (n > 64U) {
        entries = malloc(n * sizeof *entries);
        indices = malloc(n * sizeof *indices);
        if (entries == nullptr || indices == nullptr) abort();
    }
    for (size_t i = 0U; i < n; ++i) {
        entries[i] = (struct ExEntry){
            .kind = (enum ExKind)st->entries[first + i].kind,
            .depth = st->entries[first + i].depth,
        };
    }
    uint32_t emitted = ex_plan_order((sc_slice_c_struct_ExEntry){ .ptr = entries, .len = n }, 0U, with_arenas,
                                     (sc_slice_uint32_t){ .ptr = indices, .len = n });
    for (uint32_t k = 0U; k < emitted; ++k) {
        plan.actions[k] = st->entries[first + indices[k]];
    }
    plan.count = emitted;
    if (n > 64U) {
        free(entries);
        free(indices);
    }
    return plan;
}

void sc_exits_free(ScExitStack *st) {
    free(st->entries);
    *st = (ScExitStack){};
}
