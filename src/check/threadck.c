#include "check/check.h"
#include "sema/ast_query.h"
#include "sema/checks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Concurrency Safety Checker (Q14: Send, Sync, _Atomic, thread_local,
 * [[sc::guarded_by]], [[sc::requires_lock]], and Global Borrow Aliasing)
 *
 * - Fail-closed structural Sync check (`SC0702`):
 *     - Primitives (except void), enums, nullptr_t, _BitInt: Sync
 *     - [[sc::cell]] (interior-mutable) structs: NEVER Sync
 *     - Non-const pointers (`T *`), owned pointers, `void *` / `const void *`: NOT Sync
 *     - Mutable slices (`T[_Slice]`), owned slices: NOT Sync
 *     - nullptr / unknown type kinds: NOT Sync (fail-closed)
 *   Checked on all `const` globals AND function-local `static const` variables.
 * - Lock contracts (`SC0703`):
 *     - Every mutex named in [[sc::guarded_by]] / [[sc::requires_lock]] must be a
 *       declared global variable (and a global cannot guard itself).
 *     - `main()` cannot carry [[sc::requires_lock]].
 *     - Global and static-local initializers run with no locks held.
 *     - What function bodies do with locks is checked on the MIR (check/lockck.c).
 * - Escape checks (`SC0402`/`SC0405` for thread_local, `SC0703` for guarded_by):
 *     - References/subslices derived from `thread_local` or `[[sc::guarded_by]]`
 *       storage cannot escape via return, out-parameter, global/static store,
 *       or `_Static` lifetime slots.
 * - Global borrow aliasing (`SC0401`):
 *     - Rejects simultaneous aliased mutable borrows of the same global
 *       (`two_mut(&g, &g)`), passing `&g` to a callee that accesses `g` directly
 *       or transitively (`alias_global(&g)`), and using a global borrow after a
 *       conflicting mutation or reborrow.
 */

typedef struct ScTraitRecord {
    const ScStructInfo *record;
    bool checking_sync;
    const struct ScTraitRecord *parent;
} ScTraitRecord;

static bool sc_type_is_sync(ScDiagEngine *diag, ScSpan span, const ScType *ty,
                            const ScTraitRecord *records);
static bool sc_type_is_send(ScDiagEngine *diag, ScSpan span, const ScType *ty,
                            const ScTraitRecord *records);

static bool sc_type_is_sync_impl(ScDiagEngine *diag, ScSpan span, const ScType *ty,
                                 const ScTraitRecord *records) {
    switch (ty->kind) {
        case SC_TY_PRIM:
            return ty->prim != SC_PRIM_VOID;
        case SC_TY_ENUM:
        case SC_TY_NULLPTR:
        case SC_TY_BITINT:
            return true;
        case SC_TY_STRUCT: {
            if (ty->record == nullptr) return false;
            if (ty->record->is_mutex) return true;
            if (ty->record->is_lock_guard || ty->record->is_join_handle || ty->record->is_thread_scope) return false;
            if (ty->record->is_interior_mutable || ty->record->value_nesting_depth == 0) {
                return false; /* Q14: Cell<T> and opaque records are never Sync */
            }
            /* A back edge through a pointer adds no new fields to check. */
            for (const ScTraitRecord *r = records; r != nullptr; r = r->parent) {
                if (r->record == ty->record && r->checking_sync) return true;
            }
            ScTraitRecord current = { .record = ty->record, .checking_sync = true, .parent = records };
            for (size_t i = 0; i < ty->record->field_count; ++i) {
                if (!sc_type_is_sync(diag, span, ty->record->fields[i].type, &current)) {
                    return false;
                }
            }
            return true;
        }
        case SC_TY_ARRAY:
            return sc_type_is_sync(diag, span, ty->array.elem, records);
        case SC_TY_SLICE:
            if (ty->slice.elem == nullptr || ty->slice.is_owned || !ty->slice.is_const_elem) return false;
            return sc_type_is_sync(diag, span, ty->slice.elem, records);
        case SC_TY_PTR:
            if (ty->ptr.inner == nullptr || ty->ptr.is_owned) return false;
            if (ty->ptr.inner->kind == SC_TY_PRIM && ty->ptr.inner->prim == SC_PRIM_VOID) {
                return false; /* void * / const void * can erase Cell provenance */
            }
            if (!ty->ptr.inner->is_const) return false;
            return sc_type_is_sync(diag, span, ty->ptr.inner, records);
        default:
            return false; /* Fail closed */
    }
}

static bool sc_type_is_sync(ScDiagEngine *diag, ScSpan span, const ScType *ty,
                            const ScTraitRecord *records) {
    if (ty == nullptr) return false; /* Fail closed */
    if (!sc_recursion_enter(diag, span)) return false;
    bool result = sc_type_is_sync_impl(diag, span, ty, records);
    sc_recursion_leave(diag);
    return result;
}

static bool sc_type_is_send_impl(ScDiagEngine *diag, ScSpan span, const ScType *ty,
                                 const ScTraitRecord *records) {
    switch (ty->kind) {
        case SC_TY_PRIM:
            return ty->prim != SC_PRIM_VOID;
        case SC_TY_ENUM:
        case SC_TY_NULLPTR:
        case SC_TY_BITINT:
            return true;
        case SC_TY_STRUCT: {
            if (ty->record == nullptr) return false;
            if (ty->record->is_mutex || ty->record->is_join_handle) return true;
            if (ty->record->is_lock_guard || ty->record->is_thread_scope) return false; /* POSIX lock guard & lexical thread scope are !Send */
            if (ty->record->value_nesting_depth == 0) return false; /* Opaque forward record: fail closed */
            /* [[sc::cell]] structs are Send iff all fields are Send (and remain !Sync). */
            for (const ScTraitRecord *r = records; r != nullptr; r = r->parent) {
                if (r->record == ty->record && !r->checking_sync) return true;
            }
            ScTraitRecord current = { .record = ty->record, .checking_sync = false, .parent = records };
            for (size_t i = 0; i < ty->record->field_count; ++i) {
                if (!sc_type_is_send(diag, span, ty->record->fields[i].type, &current)) {
                    return false;
                }
            }
            return true;
        }
        case SC_TY_ARRAY:
            return sc_type_is_send(diag, span, ty->array.elem, records);
        case SC_TY_SLICE:
            if (ty->slice.elem == nullptr) return false;
            if (!ty->slice.is_owned && ty->slice.is_const_elem) {
                return sc_type_is_sync(diag, span, ty->slice.elem, records);
            }
            return sc_type_is_send(diag, span, ty->slice.elem, records);
        case SC_TY_PTR:
            if (ty->ptr.inner == nullptr) return false;
            if (ty->ptr.inner->kind == SC_TY_PRIM && ty->ptr.inner->prim == SC_PRIM_VOID) {
                return false; /* void * / const void * / void *_Owned: !Send */
            }
            if (!ty->ptr.is_owned && ty->ptr.inner->is_const) {
                return sc_type_is_sync(diag, span, ty->ptr.inner, records);
            }
            return sc_type_is_send(diag, span, ty->ptr.inner, records);
        default:
            return false; /* SC_TY_ERROR / SC_TY_FUNC / unknown: fail closed */
    }
}

static bool sc_type_is_send(ScDiagEngine *diag, ScSpan span, const ScType *ty,
                            const ScTraitRecord *records) {
    if (ty == nullptr) return false; /* Fail closed */
    if (!sc_recursion_enter(diag, span)) return false;
    bool result = sc_type_is_send_impl(diag, span, ty, records);
    sc_recursion_leave(diag);
    return result;
}

static bool sc_type_is_thread_scope_ty(const ScType *ty) {
    return ty != nullptr && ty->kind == SC_TY_STRUCT &&
           ty->record != nullptr && ty->record->is_thread_scope;
}

static bool sc_type_contains_thread_scope_impl(const ScType *ty, const ScTraitRecord *records) {
    if (ty == nullptr) return false;
    switch (ty->kind) {
        case SC_TY_STRUCT: {
            if (ty->record == nullptr) return false;
            if (ty->record->is_thread_scope) return true;
            for (const ScTraitRecord *r = records; r != nullptr; r = r->parent) {
                if (r->record == ty->record) return false;
            }
            ScTraitRecord cur = { .record = ty->record, .parent = records };
            for (size_t i = 0; i < ty->record->field_count; ++i) {
                if (sc_type_contains_thread_scope_impl(ty->record->fields[i].type, &cur)) return true;
            }
            return false;
        }
        case SC_TY_ARRAY:
            return sc_type_contains_thread_scope_impl(ty->array.elem, records);
        case SC_TY_SLICE:
            return sc_type_contains_thread_scope_impl(ty->slice.elem, records);
        case SC_TY_PTR:
            return sc_type_contains_thread_scope_impl(ty->ptr.inner, records);
        default:
            return false;
    }
}

static bool sc_type_has_nonstatic_ref_impl(const ScType *ty, const ScTraitRecord *records) {
    if (ty == nullptr) return false;
    switch (ty->kind) {
        case SC_TY_PTR:
            if (!ty->ptr.is_owned) return !ty->ptr.is_static_lt;
            return sc_type_has_nonstatic_ref_impl(ty->ptr.inner, records);
        case SC_TY_SLICE:
            if (!ty->slice.is_owned) return true;
            return sc_type_has_nonstatic_ref_impl(ty->slice.elem, records);
        case SC_TY_ARRAY:
            return sc_type_has_nonstatic_ref_impl(ty->array.elem, records);
        case SC_TY_STRUCT: {
            if (ty->record == nullptr) return false;
            if (ty->record->is_runtime_builtin) return false;
            for (const ScTraitRecord *r = records; r != nullptr; r = r->parent) {
                if (r->record == ty->record) return false;
            }
            ScTraitRecord cur = { .record = ty->record, .parent = records };
            for (size_t i = 0; i < ty->record->field_count; ++i) {
                if (sc_type_has_nonstatic_ref_impl(ty->record->fields[i].type, &cur)) return true;
            }
            return false;
        }
        default:
            return false;
    }
}

/* True if an owned pointer/slice or struct containing an owned pointer/slice
 * hides a non-'static reference behind heap indirection. */
static bool sc_type_owned_contains_nonstatic_ref_impl(const ScType *ty, const ScTraitRecord *records) {
    if (ty == nullptr) return false;
    switch (ty->kind) {
        case SC_TY_PTR:
            return ty->ptr.is_owned && sc_type_has_nonstatic_ref_impl(ty->ptr.inner, records);
        case SC_TY_SLICE:
            return ty->slice.is_owned && sc_type_has_nonstatic_ref_impl(ty->slice.elem, records);
        case SC_TY_ARRAY:
            return sc_type_owned_contains_nonstatic_ref_impl(ty->array.elem, records);
        case SC_TY_STRUCT: {
            if (ty->record == nullptr || ty->record->is_runtime_builtin) return false;
            for (const ScTraitRecord *r = records; r != nullptr; r = r->parent) {
                if (r->record == ty->record) return false;
            }
            ScTraitRecord cur = { .record = ty->record, .parent = records };
            for (size_t i = 0; i < ty->record->field_count; ++i) {
                if (sc_type_owned_contains_nonstatic_ref_impl(ty->record->fields[i].type, &cur)) return true;
            }
            return false;
        }
        default:
            return false;
    }
}

static bool sc_type_has_mut_ref_impl(const ScType *ty, const ScTraitRecord *records) {
    if (ty == nullptr) return false;
    switch (ty->kind) {
        case SC_TY_PTR:
            return !ty->ptr.is_owned && ty->ptr.inner != nullptr && !ty->ptr.inner->is_const &&
                   !sc_type_is_mutex(ty->ptr.inner);
        case SC_TY_SLICE:
            return !ty->slice.is_owned && !ty->slice.is_const_elem;
        case SC_TY_ARRAY:
            return sc_type_has_mut_ref_impl(ty->array.elem, records);
        case SC_TY_STRUCT: {
            if (ty->record == nullptr || ty->record->is_runtime_builtin) return false;
            for (const ScTraitRecord *r = records; r != nullptr; r = r->parent) {
                if (r->record == ty->record) return false;
            }
            ScTraitRecord cur = { .record = ty->record, .parent = records };
            for (size_t i = 0; i < ty->record->field_count; ++i) {
                if (sc_type_has_mut_ref_impl(ty->record->fields[i].type, &cur)) return true;
            }
            return false;
        }
        default:
            return false;
    }
}

/* Sentinel representing a borrow that may alias more than one mutable global. */
static constexpr ScSymId SC_SYM_MULTIPLE = UINT32_MAX;
static constexpr uint8_t SC_ORIGIN_MAX_LOCALS = 8;
static constexpr uint8_t SC_ORIGIN_MAX_ARENAS = 4;

typedef struct ScLocalBorrow {
    uint32_t local_uid;
    uint32_t block_id;
    bool is_mut;
    bool has_field;
    ScSymId field;
} ScLocalBorrow;

typedef struct ScThreadBlock {
    uint32_t parent;
    const ScStmt *enclosing_arena;
} ScThreadBlock;

typedef struct ScScopeBorrow {
    uint32_t scope_uid;
    uint32_t scope_block_id;
    uint32_t local_uid;
    bool is_mut;
    bool has_field;
    ScSymId field;
    const ScStmt *arena;
    ScSpan span;
} ScScopeBorrow;

typedef struct ScGlobalInfo {
    ScSymId name;
    ScSpan span;
    bool is_const;
    bool is_atomic;
    bool is_thread_local;
    bool is_mutex;
    ScSymId guarded_by;
} ScGlobalInfo;

typedef struct ScFuncSummary {
    ScSymId name;
    const ScDecl *decl;
    bool address_taken;
    bool has_indirect_call;
    /* Bitsets indexed by global index (0..global_count-1) */
    uint8_t *reads;
    uint8_t *writes;
    /* Direct callees (indices into funcs array) */
    size_t *callees;
    size_t callee_count;
    size_t callee_cap;
} ScFuncSummary;

typedef struct ScRefOrigin {
    bool from_tls;
    bool from_guarded;
    bool from_param;
    bool from_param_nonstatic;
    bool from_unknown;
    bool local_overflow;
    bool arena_overflow;
    uint8_t local_count;
    ScLocalBorrow locals[SC_ORIGIN_MAX_LOCALS];
    uint8_t arena_count;
    const ScStmt *arenas[SC_ORIGIN_MAX_ARENAS];
    ScSymId mut_global; /* SC_SYM_NONE, a global's ScSymId, or SC_SYM_MULTIPLE */
    bool mut_is_write;
    bool mut_has_field;
    ScSymId mut_field;
} ScRefOrigin;

typedef struct ScThreadLocalVar {
    ScSymId name;
    const ScType *type;
    uint32_t uid;
    uint32_t block_id;
    const ScStmt *enclosing_arena;
    bool is_param;
    bool is_static;
    bool is_thread_scope;
    ScRefOrigin origin;
    bool borrow_invalidated;
    ScSpan invalid_span;
} ScThreadLocalVar;

typedef struct ScThreadCtx {
    ScDiagEngine *diag;
    const ScSemaContext *sema;
    ScGlobalInfo *globals;
    size_t global_count;
    ScFuncSummary *funcs;
    size_t func_count;
    size_t func_cap;
    ScFuncSummary through_pointer; /* What the functions whose address is taken access. */

    bool in_static_init; /* it runs with no locks held */
    bool emit_diags;
    bool taint_changed;
    bool treat_borrow_shared;

    ScThreadLocalVar *locals;
    size_t local_count;
    size_t local_cap;
    uint32_t next_local_uid;

    ScThreadBlock *blocks;
    uint32_t block_count;
    uint32_t block_cap;
    uint32_t cur_block;
    const ScStmt *cur_arena;

    ScScopeBorrow *scope_borrows;
    size_t scope_borrow_count;
    size_t scope_borrow_cap;
} ScThreadCtx;

static uint32_t sc_tctx_push_block(ScThreadCtx *tc, const ScStmt *arena) {
    if (tc->block_count >= tc->block_cap) {
        uint32_t nc = tc->block_cap == 0 ? 16 : tc->block_cap * 2;
        ScThreadBlock *nb = realloc(tc->blocks, nc * sizeof(ScThreadBlock));
        if (nb == nullptr) abort();
        tc->blocks = nb;
        tc->block_cap = nc;
    }
    uint32_t id = tc->block_count++;
    tc->blocks[id] = (ScThreadBlock){
        .parent = tc->cur_block,
        .enclosing_arena = arena != nullptr ? arena : tc->cur_arena,
    };
    tc->cur_block = id;
    if (arena != nullptr) tc->cur_arena = arena;
    return id;
}

static bool sc_tctx_block_encloses(const ScThreadCtx *tc, uint32_t outer, uint32_t inner) {
    uint32_t cur = inner;
    while (cur != UINT32_MAX && cur < tc->block_count) {
        if (cur == outer) return true;
        cur = tc->blocks[cur].parent;
    }
    return false;
}

static bool sc_tctx_arena_encloses(const ScStmt *outer, const ScStmt *inner) {
    for (const ScStmt *cur = inner; cur != nullptr; cur = cur->arena_s.parent_arena) {
        if (cur == outer) return true;
    }
    return false;
}

static void sc_origin_add_local(ScRefOrigin *o, ScLocalBorrow b) {
    for (uint8_t i = 0; i < o->local_count; ++i) {
        ScLocalBorrow *e = &o->locals[i];
        if (e->local_uid == b.local_uid) {
            e->is_mut |= b.is_mut;
            if (!e->has_field || !b.has_field || e->field != b.field) {
                e->has_field = false;
                e->field = SC_SYM_NONE;
            }
            return;
        }
    }
    if (o->local_count < SC_ORIGIN_MAX_LOCALS) {
        o->locals[o->local_count++] = b;
    } else {
        o->local_overflow = true;
    }
}

static void sc_origin_add_arena(ScRefOrigin *o, const ScStmt *arena) {
    if (arena == nullptr) return;
    for (uint8_t i = 0; i < o->arena_count; ++i) {
        if (o->arenas[i] == arena) return;
    }
    if (o->arena_count < SC_ORIGIN_MAX_ARENAS) {
        o->arenas[o->arena_count++] = arena;
    } else {
        o->arena_overflow = true;
    }
}

static void sc_tctx_add_scope_borrow(ScThreadCtx *tc, ScScopeBorrow b) {
    for (size_t i = 0; i < tc->scope_borrow_count; ++i) {
        ScScopeBorrow *e = &tc->scope_borrows[i];
        if (e->scope_uid == b.scope_uid && e->local_uid == b.local_uid &&
            e->arena == b.arena && e->has_field == b.has_field &&
            (!e->has_field || e->field == b.field) && e->is_mut == b.is_mut) {
            return;
        }
    }
    if (tc->scope_borrow_count >= tc->scope_borrow_cap) {
        size_t nc = tc->scope_borrow_cap == 0 ? 16 : tc->scope_borrow_cap * 2;
        ScScopeBorrow *nb = realloc(tc->scope_borrows, nc * sizeof(ScScopeBorrow));
        if (nb == nullptr) abort();
        tc->scope_borrows = nb;
        tc->scope_borrow_cap = nc;
    }
    tc->scope_borrows[tc->scope_borrow_count++] = b;
}

static void sc_tctx_pop_scope_borrows(ScThreadCtx *tc, uint32_t block_id) {
    size_t dst = 0;
    for (size_t i = 0; i < tc->scope_borrow_count; ++i) {
        if (tc->scope_borrows[i].scope_block_id != block_id) {
            tc->scope_borrows[dst++] = tc->scope_borrows[i];
        }
    }
    tc->scope_borrow_count = dst;
}

static void sc_tctx_check_scope_local_access(const ScThreadCtx *tc, uint32_t local_uid,
                                             bool is_write, bool has_field, ScSymId field,
                                             ScSpan span, const char *msg) {
    if (!tc->emit_diags) return;
    for (size_t i = 0; i < tc->scope_borrow_count; ++i) {
        const ScScopeBorrow *sb = &tc->scope_borrows[i];
        if (sb->local_uid == UINT32_MAX || sb->local_uid != local_uid) continue;
        if (!is_write && !sb->is_mut) continue;
        if (has_field && sb->has_field && field != sb->field) continue;
        ScDiagLabel label = {
            .span = sb->span,
            .message = "scoped thread borrow started here",
            .is_primary = false,
        };
        sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0401", span, msg,
                     sb->span.file_id != SC_FILE_NONE ? &label : nullptr,
                     sb->span.file_id != SC_FILE_NONE ? 1 : 0,
                     "Safe C23 enforces Aliasing XOR Mutability across concurrent threads in ScThreadScope",
                     "wait for ScThreadScope to exit and join child threads, or borrow disjoint storage/fields");
        return;
    }
}

static void sc_tctx_check_scope_arena_invalidation(const ScThreadCtx *tc, const ScStmt *arena,
                                                   ScSpan span, bool is_reset) {
    if (!tc->emit_diags || arena == nullptr) return;
    for (size_t i = 0; i < tc->scope_borrow_count; ++i) {
        const ScScopeBorrow *sb = &tc->scope_borrows[i];
        if (sb->arena == nullptr) continue;
        if (sc_tctx_arena_encloses(arena, sb->arena)) {
            ScDiagLabel label = {
                .span = sb->span,
                .message = "scoped thread borrowing from this arena spawned here",
                .is_primary = false,
            };
            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0406", span,
                         is_reset ? "cannot reset arena while a live ScThreadScope thread borrows from it"
                                  : "cannot free arena while a live ScThreadScope thread borrows from it",
                         sb->span.file_id != SC_FILE_NONE ? &label : nullptr,
                         sb->span.file_id != SC_FILE_NONE ? 1 : 0,
                         "a running scoped thread may still read or write memory in this arena until the scope exits",
                         "let the ScThreadScope exit and join all child threads before resetting or freeing the arena");
            return;
        }
    }
}

static size_t sc_find_global(const ScThreadCtx *tc, ScSymId name) {
    if (name == SC_SYM_NONE) return SIZE_MAX;
    for (size_t i = 0; i < tc->global_count; ++i) {
        if (tc->globals[i].name == name) return i;
    }
    return SIZE_MAX;
}

static size_t sc_find_func(const ScThreadCtx *tc, ScSymId name) {
    if (name == SC_SYM_NONE) return SIZE_MAX;
    for (size_t i = 0; i < tc->func_count; ++i) {
        if (tc->funcs[i].name == name) return i;
    }
    return SIZE_MAX;
}

static size_t sc_find_local(const ScThreadCtx *tc, ScSymId name) {
    if (name == SC_SYM_NONE) return SIZE_MAX;
    for (size_t i = tc->local_count; i > 0; --i) {
        if (tc->locals[i - 1].name == name) return i - 1;
    }
    return SIZE_MAX;
}

static ScThreadLocalVar *sc_push_local(ScThreadCtx *tc, ScSymId name, const ScType *type,
                                       bool is_param, bool is_static) {
    if (tc->local_count >= tc->local_cap) {
        size_t nc = tc->local_cap == 0 ? 32 : tc->local_cap * 2;
        ScThreadLocalVar *nl = realloc(tc->locals, nc * sizeof(ScThreadLocalVar));
        if (nl == nullptr) abort();
        tc->locals = nl;
        tc->local_cap = nc;
    }
    uint32_t uid = tc->next_local_uid++;
    ScThreadLocalVar *v = &tc->locals[tc->local_count++];
    *v = (ScThreadLocalVar){
        .name = name,
        .type = type,
        .uid = uid,
        .block_id = is_param ? 0u : tc->cur_block,
        .enclosing_arena = is_param ? nullptr : tc->cur_arena,
        .is_param = is_param,
        .is_static = is_static,
        .is_thread_scope = sc_type_is_thread_scope_ty(type),
    };
    if (is_param && sc_type_contains_reference(type)) {
        v->origin.from_param = true;
        if (sc_type_has_nonstatic_ref_impl(type, nullptr)) {
            v->origin.from_param_nonstatic = true;
        }
        sc_origin_add_local(&v->origin, (ScLocalBorrow){
            .local_uid = uid,
            .block_id = 0u,
            .is_mut = sc_type_has_mut_ref_impl(type, nullptr),
        });
    }
    return v;
}

/* No lock is held in a static initializer, so guarded data is out of reach there. */
static void sc_check_static_access(ScThreadCtx *tc, const ScExpr *e) {
    if (!tc->emit_diags || !tc->in_static_init || e->required_guard == SC_SYM_NONE) return;
    sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", e->span,
                 "access to [[sc::guarded_by]] variable requires holding its mutex",
                 nullptr, 0,
                 "a static initializer runs with no mutex held",
                 "set the variable in a function that holds the mutex");
}

static bool sc_type_is_static_ptr(const ScType *ty) {
    return ty != nullptr && ty->kind == SC_TY_PTR && ty->ptr.is_static_lt;
}

static bool sc_type_is_out_param_ref(const ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->kind == SC_TY_PTR && !ty->ptr.is_owned && !ty->ptr.inner->is_const) {
        return sc_type_contains_reference(ty->ptr.inner);
    }
    if (ty->kind == SC_TY_SLICE && !ty->slice.is_owned && !ty->slice.is_const_elem) {
        return sc_type_contains_reference(ty->slice.elem);
    }
    return false;
}

static ScRefOrigin sc_origin_merge(ScRefOrigin a, ScRefOrigin b) {
    ScRefOrigin out = a;
    out.from_tls |= b.from_tls;
    out.from_guarded |= b.from_guarded;
    out.from_param |= b.from_param;
    out.from_param_nonstatic |= b.from_param_nonstatic;
    out.from_unknown |= b.from_unknown;
    out.local_overflow |= b.local_overflow;
    out.arena_overflow |= b.arena_overflow;
    for (uint8_t i = 0; i < b.local_count; ++i) {
        sc_origin_add_local(&out, b.locals[i]);
    }
    for (uint8_t i = 0; i < b.arena_count; ++i) {
        sc_origin_add_arena(&out, b.arenas[i]);
    }
    if (b.mut_global != SC_SYM_NONE) {
        if (out.mut_global == SC_SYM_NONE) {
            out.mut_global = b.mut_global;
            out.mut_is_write = b.mut_is_write;
            out.mut_has_field = b.mut_has_field;
            out.mut_field = b.mut_field;
        } else if (out.mut_global == b.mut_global && out.mut_global != SC_SYM_MULTIPLE) {
            out.mut_is_write |= b.mut_is_write;
            if (!out.mut_has_field || !b.mut_has_field || out.mut_field != b.mut_field) {
                out.mut_has_field = false;
                out.mut_field = SC_SYM_NONE;
            }
        } else {
            out.mut_global = SC_SYM_MULTIPLE;
            out.mut_is_write |= b.mut_is_write;
            out.mut_has_field = false;
            out.mut_field = SC_SYM_NONE;
        }
    }
    return out;
}

static bool sc_origin_equals(ScRefOrigin a, ScRefOrigin b) {
    if (a.from_tls != b.from_tls ||
        a.from_guarded != b.from_guarded ||
        a.from_param != b.from_param ||
        a.from_param_nonstatic != b.from_param_nonstatic ||
        a.from_unknown != b.from_unknown ||
        a.local_overflow != b.local_overflow ||
        a.arena_overflow != b.arena_overflow ||
        a.local_count != b.local_count ||
        a.arena_count != b.arena_count ||
        a.mut_global != b.mut_global ||
        a.mut_is_write != b.mut_is_write ||
        a.mut_has_field != b.mut_has_field ||
        a.mut_field != b.mut_field) {
        return false;
    }
    for (uint8_t i = 0; i < a.local_count; ++i) {
        if (a.locals[i].local_uid != b.locals[i].local_uid ||
            a.locals[i].block_id != b.locals[i].block_id ||
            a.locals[i].is_mut != b.locals[i].is_mut ||
            a.locals[i].has_field != b.locals[i].has_field ||
            a.locals[i].field != b.locals[i].field) {
            return false;
        }
    }
    for (uint8_t i = 0; i < a.arena_count; ++i) {
        if (a.arenas[i] != b.arenas[i]) return false;
    }
    return true;
}

static bool sc_borrow_overlaps(ScRefOrigin a, ScRefOrigin b) {
    if (a.mut_global == SC_SYM_NONE || b.mut_global == SC_SYM_NONE) return false;
    if (!a.mut_is_write && !b.mut_is_write) return false;
    if (a.mut_global == SC_SYM_MULTIPLE || b.mut_global == SC_SYM_MULTIPLE) return true;
    if (a.mut_global != b.mut_global) return false;
    if (a.mut_has_field && b.mut_has_field && a.mut_field != b.mut_field) return false;
    return true;
}

static bool sc_origin_matches_global(ScRefOrigin o, ScSymId gname, bool has_field, ScSymId field) {
    if (o.mut_global == SC_SYM_NONE) return false;
    if (o.mut_global == SC_SYM_MULTIPLE) return true;
    if (o.mut_global != gname) return false;
    if (o.mut_has_field && has_field && o.mut_field != field) return false;
    return true;
}

static void sc_emit_escape_error(ScThreadCtx *tc, ScRefOrigin origin, ScSpan span, bool is_return,
                                 const char *where) {
    if (!tc->emit_diags) return;
    if (origin.from_tls) {
        if (is_return) {
            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0402", span,
                         "cannot return a reference to thread_local storage",
                         nullptr, 0,
                         "thread_local addresses are only valid on the owning thread and do not have 'static lifetime",
                         "return a value copy instead of a reference to thread_local storage");
        } else {
            char msg[192];
            snprintf(msg, sizeof msg, "cannot store a reference to thread_local storage into %s", where);
            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0405", span, msg,
                         nullptr, 0,
                         "thread_local addresses cannot escape across thread boundaries or acquire 'static lifetime",
                         "keep references to thread_local storage local to the current thread");
        }
    }
    if (origin.from_guarded) {
        char msg[192];
        snprintf(msg, sizeof msg,
                 is_return ? "cannot return a reference derived from [[sc::guarded_by]] storage"
                           : "reference derived from [[sc::guarded_by]] storage cannot escape into %s",
                 where);
        sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", span, msg,
                     nullptr, 0,
                     "a reference to guarded storage could be dereferenced after the protecting mutex is released",
                     "copy the guarded value while holding the mutex instead of letting its address escape");
    }
}

static void sc_invalidate_global_borrows(ScThreadCtx *tc, ScSymId gname, bool is_write,
                                         bool has_field, ScSymId field, size_t skip_local, ScSpan span) {
    for (size_t i = 0; i < tc->local_count; ++i) {
        if (i == skip_local) continue;
        ScThreadLocalVar *v = &tc->locals[i];
        if (!sc_origin_matches_global(v->origin, gname, has_field, field)) continue;
        if (is_write || v->origin.mut_is_write) {
            if (!v->borrow_invalidated) {
                v->borrow_invalidated = true;
                v->invalid_span = span;
                tc->taint_changed = true;
            }
        }
    }
}

static void sc_check_local_borrow_valid(ScThreadCtx *tc, size_t lid, ScSpan span) {
    if (!tc->emit_diags || lid >= tc->local_count) return;
    const ScThreadLocalVar *v = &tc->locals[lid];
    if (!v->borrow_invalidated) return;
    ScDiagLabel label = {
        .span = v->invalid_span,
        .message = "conflicting global access or reborrow occurs here",
        .is_primary = false,
    };
    sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0401", span,
                 "cannot use borrow of global variable after a conflicting access",
                 v->invalid_span.file_id != SC_FILE_NONE ? &label : nullptr,
                 v->invalid_span.file_id != SC_FILE_NONE ? 1 : 0,
                 "Safe C23 enforces Aliasing XOR Mutability for global borrows",
                 "finish using the borrow before mutating or reborrowing the global variable");
}

/* ---- Pass 0: Collect per-function direct global accesses for alias_global(&g) ---- */

static void sc_add_func(ScThreadCtx *tc, const ScDecl *d) {
    if (tc->func_count >= tc->func_cap) {
        size_t cap = tc->func_cap == 0 ? 16 : tc->func_cap * 2;
        ScFuncSummary *grown = realloc(tc->funcs, cap * sizeof(ScFuncSummary));
        if (grown == nullptr) abort();
        tc->funcs = grown;
        tc->func_cap = cap;
    }
    const ScType *signature = d->func.resolved_signature;
    tc->funcs[tc->func_count++] = (ScFuncSummary){
        .name = sc_decl_emitted_name(d),
        .decl = d,
        .address_taken = signature != nullptr && signature->func.address_taken,
    };
}

static void sc_summary_add_callee(ScFuncSummary *fs, size_t callee_idx) {
    for (size_t i = 0; i < fs->callee_count; ++i) {
        if (fs->callees[i] == callee_idx) return;
    }
    if (fs->callee_count >= fs->callee_cap) {
        size_t nc = fs->callee_cap == 0 ? 8 : fs->callee_cap * 2;
        size_t *grown = realloc(fs->callees, nc * sizeof(size_t));
        if (grown == nullptr) abort();
        fs->callees = grown;
        fs->callee_cap = nc;
    }
    fs->callees[fs->callee_count++] = callee_idx;
}

/* Adds what `from` accesses to `into`; true if that is anything new. */
static bool sc_summary_merge(ScFuncSummary *into, const ScFuncSummary *from, size_t global_count) {
    bool changed = false;
    for (size_t gi = 0; gi < global_count; ++gi) {
        changed |= (from->reads[gi] && !into->reads[gi]) || (from->writes[gi] && !into->writes[gi]);
        into->reads[gi] |= from->reads[gi];
        into->writes[gi] |= from->writes[gi];
    }
    return changed;
}

/* The globals a call may access, or nullptr if the callee has no body here
 * or summaries are not computed yet. */
static const ScFuncSummary *sc_callee_summary(const ScThreadCtx *tc, const ScExpr *call) {
    ScSymId target = sc_call_target(call);
    const ScFuncSummary *summary = &tc->through_pointer;
    if (target != SC_SYM_NONE) {
        size_t fi = sc_find_func(tc, target);
        if (fi == SIZE_MAX) return nullptr;
        summary = &tc->funcs[fi];
    }
    return summary->reads != nullptr ? summary : nullptr;
}

static void sc_summary_mark_lvalue_write(ScThreadCtx *tc, ScFuncSummary *fs, const ScExpr *lhs) {
    while (lhs != nullptr) {
        if (lhs->kind == SC_EXPR_MEMBER && !lhs->member.is_arrow) {
            lhs = lhs->member.base;
        } else if (lhs->kind == SC_EXPR_INDEX && lhs->index.base->ty != nullptr &&
                   lhs->index.base->ty->kind == SC_TY_ARRAY) {
            lhs = lhs->index.base;
        } else {
            break;
        }
    }
    if (lhs != nullptr && lhs->kind == SC_EXPR_IDENT && sc_find_local(tc, lhs->ident) == SIZE_MAX) {
        size_t gi = sc_find_global(tc, lhs->ident);
        if (gi != SIZE_MAX) {
            fs->writes[gi] = 1;
            fs->reads[gi] = 1;
        }
    }
}

static void sc_summary_stmt(ScThreadCtx *tc, ScFuncSummary *fs, const ScStmt *s);
static void sc_summary_expr(ScThreadCtx *tc, ScFuncSummary *fs, const ScExpr *e);

/* The calls the compiler adds to drop a value. The check runs before the move
 * checker, so a value that may have moved away counts as dropped. */
static void sc_summary_drop(ScThreadCtx *tc, ScFuncSummary *fs, const ScExitAction *action) {
    if (action->kind != SC_EXIT_DROP || action->returned) return;
    if (action->drop != nullptr) sc_summary_stmt(tc, fs, action->drop);
    else sc_summary_expr(tc, fs, action->glue);
}

static void sc_summary_exit(ScThreadCtx *tc, ScFuncSummary *fs, const ScExitPlan *plan) {
    for (uint32_t i = 0; i < plan->count; ++i) sc_summary_drop(tc, fs, &plan->actions[i]);
}

static void sc_summary_temporaries(ScThreadCtx *tc, ScFuncSummary *fs, const ScExpr *e) {
    for (const ScTemporaryDrop *t = e->temporary_drops; t != nullptr; t = t->next) sc_summary_stmt(tc, fs, t->drop);
}

static void sc_summary_expr(ScThreadCtx *tc, ScFuncSummary *fs, const ScExpr *e) {
    if (e == nullptr) return;
    switch (e->kind) {
        case SC_EXPR_IDENT:
            if (sc_find_local(tc, e->ident) == SIZE_MAX) {
                size_t gi = sc_find_global(tc, e->ident);
                if (gi != SIZE_MAX) fs->reads[gi] = 1;
            }
            break;
        case SC_EXPR_UNARY:
            if (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS ||
                (e->unary.op == SC_TOK_AMP && e->ty != nullptr && e->ty->kind == SC_TY_PTR && !e->ty->ptr.inner->is_const)) {
                sc_summary_mark_lvalue_write(tc, fs, e->unary.operand);
            }
            break;
        case SC_EXPR_BINARY:
            if (sc_is_assign_tok(e->binary.op)) sc_summary_mark_lvalue_write(tc, fs, e->binary.lhs);
            if (e->binary.overwrite != nullptr) sc_summary_drop(tc, fs, e->binary.overwrite);
            break;
        case SC_EXPR_SUBSLICE:
            if (e->ty != nullptr && e->ty->kind == SC_TY_SLICE && !e->ty->slice.is_const_elem) {
                sc_summary_mark_lvalue_write(tc, fs, e->subslice.base);
            }
            break;
        case SC_EXPR_TAKE:
            sc_summary_mark_lvalue_write(tc, fs, e->take.place);
            break;
        case SC_EXPR_CALL: {
            ScSymId target = sc_call_target(e);
            size_t fi = target != SC_SYM_NONE ? sc_find_func(tc, target) : SIZE_MAX;
            if (target == SC_SYM_NONE) fs->has_indirect_call = true;
            if (fi != SIZE_MAX) sc_summary_add_callee(fs, fi);
            break;
        }
        default:
            break;
    }
    for (size_t i = 0; i < sc_operand_count(e); ++i) sc_summary_expr(tc, fs, sc_operand(e, i));
    sc_summary_temporaries(tc, fs, e);
}

static void sc_summary_stmt(ScThreadCtx *tc, ScFuncSummary *fs, const ScStmt *s) {
    if (s == nullptr) return;
    size_t outer = tc->local_count;
    ScStmtParts parts = { .stmt = s };
    for (ScStmtPart part; sc_next_part(&parts, &part);) {
        sc_summary_expr(tc, fs, part.expr);
        sc_summary_stmt(tc, fs, part.stmt);
    }
    sc_summary_exit(tc, fs, &s->exit);
    /* A declaration, labelled or not, is seen until the statement around it ends. */
    if (s->kind == SC_STMT_VAR) (void)sc_push_local(tc, s->var.name, s->var.resolved_type, false, s->var.is_static);
    else if (s->kind != SC_STMT_LABEL) tc->local_count = outer;
}

/* Invalidate the live local borrows of globals that a call touches. */
static void sc_invalidate_for_call(ScThreadCtx *tc, const ScFuncSummary *callee, ScSpan span) {
    for (size_t gi = 0; gi < tc->global_count; ++gi) {
        if (tc->globals[gi].is_const || !(callee->reads[gi] || callee->writes[gi])) continue;
        sc_invalidate_global_borrows(tc, tc->globals[gi].name, callee->writes[gi] != 0, false, SC_SYM_NONE,
                                     SIZE_MAX, span);
    }
}

/* The same for the calls the compiler adds here: the drops of an exit, or of
 * the value an assignment replaces, or of the temporaries of `full`. */
static void sc_invalidate_for_drops(ScThreadCtx *tc, const ScExitPlan *plan, const ScExpr *full, ScSpan span) {
    bool any = full != nullptr && full->temporary_drops != nullptr;
    for (uint32_t i = 0; plan != nullptr && i < plan->count; ++i) any |= plan->actions[i].kind == SC_EXIT_DROP;
    if (!any || tc->through_pointer.reads == nullptr) return;
    ScFuncSummary drops = {
        .reads = calloc(tc->global_count, sizeof(uint8_t)),
        .writes = calloc(tc->global_count, sizeof(uint8_t)),
    };
    if (drops.reads == nullptr || drops.writes == nullptr) abort();
    size_t locals = tc->local_count;
    if (plan != nullptr) sc_summary_exit(tc, &drops, plan);
    if (full != nullptr) sc_summary_temporaries(tc, &drops, full);
    tc->local_count = locals;
    for (size_t i = 0; i < drops.callee_count; ++i) {
        (void)sc_summary_merge(&drops, &tc->funcs[drops.callees[i]], tc->global_count);
    }
    sc_invalidate_for_call(tc, &drops, span);
    free(drops.reads);
    free(drops.writes);
    free(drops.callees);
}

/* ---- Main Checking Pass: Locks, Escapes, and Global Borrow Aliasing ---- */

/* Classify the storage root of an lvalue expression (without evaluating subexpressions). */
typedef struct ScPlaceRoot {
    bool is_global;
    bool is_param_deref;
    bool is_local_direct;
    size_t index; /* global index if is_global, local index if is_local_direct */
    bool has_field;
    ScSymId field;
    const ScExpr *deref_ptr; /* non-null if root is behind `*p`, `p->f`, or slice index */
} ScPlaceRoot;

static ScPlaceRoot sc_classify_place(const ScThreadCtx *tc, const ScExpr *e) {
    ScPlaceRoot r = {};
    const ScExpr *cur = e;
    bool saw_index = false;
    ScSymId top_field = SC_SYM_NONE;
    bool has_top_field = false;
    while (cur != nullptr) {
        if (cur->kind == SC_EXPR_MEMBER) {
            if (cur->member.is_arrow) {
                r.deref_ptr = cur->member.base;
                return r;
            }
            top_field = cur->member.field;
            has_top_field = true;
            cur = cur->member.base;
        } else if (cur->kind == SC_EXPR_INDEX) {
            if (cur->index.base->ty != nullptr && cur->index.base->ty->kind == SC_TY_SLICE) {
                r.deref_ptr = cur->index.base;
                return r;
            }
            saw_index = true;
            cur = cur->index.base;
        } else if (cur->kind == SC_EXPR_UNARY && cur->unary.op == SC_TOK_STAR) {
            r.deref_ptr = cur->unary.operand;
            return r;
        } else {
            break;
        }
    }
    if (cur != nullptr && cur->kind == SC_EXPR_IDENT) {
        size_t lid = sc_find_local(tc, cur->ident);
        if (lid != SIZE_MAX) {
            r.is_local_direct = true;
            r.index = lid;
            if (has_top_field && !saw_index) {
                r.has_field = true;
                r.field = top_field;
            }
            return r;
        }
        size_t gi = sc_find_global(tc, cur->ident);
        if (gi != SIZE_MAX) {
            r.is_global = true;
            r.index = gi;
            if (has_top_field && !saw_index) {
                r.has_field = true;
                r.field = top_field;
            }
            return r;
        }
    }
    return r;
}

static ScRefOrigin sc_thread_expr(ScThreadCtx *tc, const ScExpr *e, size_t init_local_skip);

/* Check locks and subexpressions (like array indices) along a direct place path
 * without triggering whole-global read invalidation on the root identifier. */
static void sc_thread_place_subexprs(ScThreadCtx *tc, const ScExpr *e) {
    if (e == nullptr) return;
    if (e->kind == SC_EXPR_IDENT) {
        sc_check_static_access(tc, e);
        return;
    }
    if (e->kind == SC_EXPR_MEMBER && !e->member.is_arrow) {
        sc_thread_place_subexprs(tc, e->member.base);
        return;
    }
    if (e->kind == SC_EXPR_INDEX && e->index.base->ty != nullptr && e->index.base->ty->kind == SC_TY_ARRAY) {
        sc_thread_place_subexprs(tc, e->index.base);
        (void)sc_thread_expr(tc, e->index.index, SIZE_MAX);
        return;
    }
    (void)sc_thread_expr(tc, e, SIZE_MAX);
}

static void sc_check_deref_target(ScThreadCtx *tc, const ScExpr *ptr_expr, ScSpan span) {
    if (ptr_expr == nullptr) return;
    if (ptr_expr->kind == SC_EXPR_IDENT) {
        size_t lid = sc_find_local(tc, ptr_expr->ident);
        if (lid != SIZE_MAX) {
            sc_check_local_borrow_valid(tc, lid, span);
        }
    }
}

/* Compute the origin of a place's dereference base without re-emitting diagnostics. */
static ScRefOrigin sc_peek_origin(const ScThreadCtx *tc, const ScExpr *e) {
    ScRefOrigin empty = {};
    if (e == nullptr) return empty;
    if (e->kind == SC_EXPR_IDENT) {
        size_t lid = sc_find_local(tc, e->ident);
        if (lid != SIZE_MAX) return tc->locals[lid].origin;
        size_t gi = sc_find_global(tc, e->ident);
        if (gi != SIZE_MAX) {
            const ScGlobalInfo *g = &tc->globals[gi];
            ScRefOrigin out = {};
            out.from_tls = g->is_thread_local;
            out.from_guarded = (g->guarded_by != SC_SYM_NONE);
            if (!g->is_const) out.mut_global = g->name;
            return out;
        }
        return empty;
    }
    if (e->kind == SC_EXPR_MEMBER) return sc_peek_origin(tc, e->member.base);
    if (e->kind == SC_EXPR_INDEX) return sc_peek_origin(tc, e->index.base);
    if (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_STAR) return sc_peek_origin(tc, e->unary.operand);
    if (e->kind == SC_EXPR_CAST || e->kind == SC_EXPR_BIT_CAST) return sc_peek_origin(tc, e->cast.expr);
    if (e->kind == SC_EXPR_TERNARY) {
        return sc_origin_merge(sc_peek_origin(tc, e->ternary.then_expr),
                               sc_peek_origin(tc, e->ternary.else_expr));
    }
    return empty;
}

static ScRefOrigin sc_thread_expr(ScThreadCtx *tc, const ScExpr *e, size_t init_local_skip) {
    ScRefOrigin empty = {};
    if (e == nullptr) return empty;
    switch (e->kind) {
        case SC_EXPR_IDENT: {
            sc_check_static_access(tc, e);
            size_t lid = sc_find_local(tc, e->ident);
            if (lid != SIZE_MAX) {
                const ScThreadLocalVar *lv = &tc->locals[lid];
                sc_tctx_check_scope_local_access(tc, lv->uid, false, false, SC_SYM_NONE, e->span,
                                                 "cannot read variable while a live ScThreadScope thread holds a mutable borrow of it");
                if (lv->type != nullptr && lv->type->kind == SC_TY_ARRAY && !lv->is_static) {
                    ScRefOrigin arr_o = {};
                    sc_origin_add_local(&arr_o, (ScLocalBorrow){
                        .local_uid = lv->uid,
                        .block_id = lv->block_id,
                        .is_mut = !tc->treat_borrow_shared && !lv->type->array.elem->is_const,
                    });
                    return arr_o;
                }
                if (sc_type_contains_reference(e->ty)) {
                    return lv->origin;
                }
                return empty;
            }
            size_t gi = sc_find_global(tc, e->ident);
            if (gi != SIZE_MAX && !tc->globals[gi].is_const && !tc->globals[gi].is_mutex) {
                /* Direct read of a mutable global conflicts with any live mutable borrow of it. */
                sc_invalidate_global_borrows(tc, tc->globals[gi].name, false, false, SC_SYM_NONE,
                                             init_local_skip, e->span);
            }
            return empty;
        }
        case SC_EXPR_ARENA_ALLOC: {
            ScRefOrigin out = {};
            sc_origin_add_arena(&out, e->arena_alloc.region);
            return out;
        }
        case SC_EXPR_UNARY: {
            if (e->unary.op == SC_TOK_AMP) {
                const ScExpr *op = e->unary.operand;
                ScPlaceRoot root = sc_classify_place(tc, op);
                bool is_mut = !tc->treat_borrow_shared &&
                              (e->ty != nullptr && e->ty->kind == SC_TY_PTR && !e->ty->ptr.inner->is_const);
                if (root.is_global) {
                    sc_thread_place_subexprs(tc, op);
                    const ScGlobalInfo *g = &tc->globals[root.index];
                    ScRefOrigin out = {};
                    out.from_tls = g->is_thread_local;
                    out.from_guarded = (g->guarded_by != SC_SYM_NONE);
                    if (!g->is_const && !g->is_mutex) {
                        out.mut_global = g->name;
                        out.mut_is_write = is_mut;
                        out.mut_has_field = root.has_field;
                        out.mut_field = root.field;
                        sc_invalidate_global_borrows(tc, g->name, is_mut, root.has_field, root.field,
                                                     init_local_skip, e->span);
                    }
                    return out;
                }
                if (root.is_local_direct) {
                    const ScThreadLocalVar *lv = &tc->locals[root.index];
                    if (tc->emit_diags && lv->is_thread_scope) {
                        sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", e->span,
                                     "cannot take the address of ScThreadScope outside sc_thread_scope_spawn",
                                     nullptr, 0,
                                     "ScThreadScope is strictly lexical and cannot escape its declaring block",
                                     "pass &scope directly as the first argument to sc_thread_scope_spawn");
                    }
                    sc_thread_place_subexprs(tc, op);
                    sc_tctx_check_scope_local_access(tc, lv->uid, is_mut, root.has_field, root.field, e->span,
                                                     is_mut
                                                         ? "cannot mutably borrow variable while a live ScThreadScope thread borrows it"
                                                         : "cannot borrow variable while a live ScThreadScope thread holds a mutable borrow of it");
                    if (lv->is_static) return empty;
                    ScRefOrigin out = {};
                    sc_origin_add_local(&out, (ScLocalBorrow){
                        .local_uid = lv->uid,
                        .block_id = lv->block_id,
                        .is_mut = is_mut,
                        .has_field = root.has_field,
                        .field = root.field,
                    });
                    return out;
                }
                if (root.deref_ptr != nullptr) {
                    sc_check_deref_target(tc, root.deref_ptr, e->span);
                    (void)sc_thread_expr(tc, op, init_local_skip);
                    ScRefOrigin ptr_o = sc_peek_origin(tc, root.deref_ptr);
                    if (is_mut && ptr_o.mut_global != SC_SYM_NONE) {
                        ptr_o.mut_is_write = true;
                    }
                    if (is_mut) {
                        for (uint8_t li = 0; li < ptr_o.local_count; ++li) ptr_o.locals[li].is_mut = true;
                    }
                    /* Borrowing through an _Owned local pointer ties lifetime to that owner. */
                    if (root.deref_ptr->kind == SC_EXPR_IDENT) {
                        size_t plid = sc_find_local(tc, root.deref_ptr->ident);
                        if (plid != SIZE_MAX && !tc->locals[plid].is_static &&
                            sc_type_is_owned(tc->locals[plid].type)) {
                            sc_origin_add_local(&ptr_o, (ScLocalBorrow){
                                .local_uid = tc->locals[plid].uid,
                                .block_id = tc->locals[plid].block_id,
                                .is_mut = is_mut,
                            });
                        }
                    }
                    return ptr_o;
                }
                return sc_thread_expr(tc, op, init_local_skip);
            }
            if (e->unary.op == SC_TOK_STAR) {
                sc_check_deref_target(tc, e->unary.operand, e->span);
                ScRefOrigin inner = sc_thread_expr(tc, e->unary.operand, init_local_skip);
                return sc_type_contains_reference(e->ty) ? inner : empty;
            }
            if (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) {
                ScPlaceRoot root = sc_classify_place(tc, e->unary.operand);
                if (root.deref_ptr != nullptr) sc_check_deref_target(tc, root.deref_ptr, e->span);
                if (root.is_global) {
                    sc_thread_place_subexprs(tc, e->unary.operand);
                    if (!tc->globals[root.index].is_const) {
                        sc_invalidate_global_borrows(tc, tc->globals[root.index].name, true,
                                                     root.has_field, root.field, SIZE_MAX, e->span);
                    }
                } else if (root.is_local_direct) {
                    const ScThreadLocalVar *lv = &tc->locals[root.index];
                    sc_tctx_check_scope_local_access(tc, lv->uid, true, root.has_field, root.field, e->span,
                                                     "cannot mutate variable while a live ScThreadScope thread borrows it");
                    sc_thread_place_subexprs(tc, e->unary.operand);
                } else {
                    (void)sc_thread_expr(tc, e->unary.operand, SIZE_MAX);
                }
                return empty;
            }
            (void)sc_thread_expr(tc, e->unary.operand, SIZE_MAX);
            return empty;
        }
        case SC_EXPR_BINARY: {
            if (sc_is_assign_tok(e->binary.op)) {
                ScPlaceRoot dst_root = sc_classify_place(tc, e->binary.lhs);
                size_t skip = (dst_root.is_local_direct && e->binary.op == SC_TOK_EQ) ? dst_root.index : SIZE_MAX;
                ScRefOrigin rhs_o = sc_thread_expr(tc, e->binary.rhs, skip);
                if (dst_root.is_global) {
                    sc_thread_place_subexprs(tc, e->binary.lhs);
                    if (!tc->globals[dst_root.index].is_const) {
                        sc_invalidate_global_borrows(tc, tc->globals[dst_root.index].name, true,
                                                     dst_root.has_field, dst_root.field, SIZE_MAX, e->span);
                    }
                    sc_emit_escape_error(tc, rhs_o, e->span, false, "a global variable");
                } else if (dst_root.deref_ptr != nullptr) {
                    sc_check_deref_target(tc, dst_root.deref_ptr, e->binary.lhs->span);
                    (void)sc_thread_expr(tc, e->binary.lhs, skip);
                    ScRefOrigin lhs_ptr_o = sc_peek_origin(tc, dst_root.deref_ptr);
                    if (lhs_ptr_o.from_param) {
                        sc_emit_escape_error(tc, rhs_o, e->span, false, "an out-parameter");
                    } else if (lhs_ptr_o.mut_global != SC_SYM_NONE) {
                        sc_emit_escape_error(tc, rhs_o, e->span, false, "global storage");
                    }
                } else if (dst_root.is_local_direct) {
                    ScThreadLocalVar *lv = &tc->locals[dst_root.index];
                    if (tc->emit_diags && (lv->is_thread_scope || sc_type_contains_thread_scope_impl(e->binary.lhs->ty, nullptr) ||
                                           sc_type_contains_thread_scope_impl(e->binary.rhs->ty, nullptr))) {
                        sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", e->span,
                                     "ScThreadScope cannot be reassigned or moved out of its declaring binding",
                                     nullptr, 0,
                                     "ScThreadScope is strictly lexical and must remain pinned to its declaring block",
                                     "declare ScThreadScope with `ScThreadScope scope = sc_thread_scope();`");
                    }
                    sc_tctx_check_scope_local_access(tc, lv->uid, true, dst_root.has_field, dst_root.field, e->span,
                                                     "cannot mutate variable while a live ScThreadScope thread borrows it");
                    sc_thread_place_subexprs(tc, e->binary.lhs);
                    if (lv->is_static) {
                        sc_emit_escape_error(tc, rhs_o, e->span, false, "static storage");
                    } else if (sc_type_is_static_ptr(e->binary.lhs->ty)) {
                        sc_emit_escape_error(tc, rhs_o, e->span, false, "a _Static reference");
                    }
                    if (sc_type_contains_reference(lv->type)) {
                        ScRefOrigin merged = sc_origin_merge(lv->origin, rhs_o);
                        if (!sc_origin_equals(lv->origin, merged)) {
                            lv->origin = merged;
                            tc->taint_changed = true;
                        }
                        if (e->binary.op == SC_TOK_EQ && !dst_root.has_field) {
                            lv->borrow_invalidated = false;
                        }
                    }
                } else {
                    (void)sc_thread_expr(tc, e->binary.lhs, skip);
                }
                if (e->binary.overwrite != nullptr) {
                    ScExitPlan replaced = { .actions = e->binary.overwrite, .count = 1 };
                    sc_invalidate_for_drops(tc, &replaced, nullptr, e->span);
                }
                return sc_type_contains_reference(e->ty) ? rhs_o : empty;
            }
            (void)sc_thread_expr(tc, e->binary.lhs, SIZE_MAX);
            (void)sc_thread_expr(tc, e->binary.rhs, SIZE_MAX);
            return empty;
        }
        case SC_EXPR_TERNARY: {
            (void)sc_thread_expr(tc, e->ternary.cond, SIZE_MAX);
            ScRefOrigin t = sc_thread_expr(tc, e->ternary.then_expr, init_local_skip);
            ScRefOrigin f = sc_thread_expr(tc, e->ternary.else_expr, init_local_skip);
            return sc_type_contains_reference(e->ty) ? sc_origin_merge(t, f) : empty;
        }
        case SC_EXPR_CALL: {
            (void)sc_thread_expr(tc, e->call.callee, SIZE_MAX);

            ScBuiltinId builtin = sc_call_builtin(e);
            bool is_thread_spawn = builtin == SC_BI_THREAD_SPAWN;
            bool is_thread_scope_spawn = builtin == SC_BI_THREAD_SCOPE_SPAWN;

            /* 1. [[sc::requires_lock]] in an initializer; check/lockck.c checks function bodies */
            const ScType *fty = sc_call_plan(e).signature;
            if (tc->emit_diags && tc->in_static_init && fty != nullptr && fty->func.requires_lock_count > 0) {
                sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", e->span,
                             "calling [[sc::requires_lock]] function requires holding its mutex",
                             nullptr, 0,
                             "a static initializer runs with no mutex held",
                             "call it in a function that holds the mutex");
            }

            /* 2. Evaluate arguments and collect reference origins */
            size_t nargs = e->call.arg_count;
            ScRefOrigin stack_args[16];
            ScRefOrigin *arg_origins = nargs <= 16 ? stack_args : calloc(nargs, sizeof(ScRefOrigin));
            if (arg_origins == nullptr) abort();

            size_t scope_lid = SIZE_MAX;
            for (size_t i = 0; i < nargs; ++i) {
                const ScExpr *arg = e->call.args[i];
                if (is_thread_scope_spawn && i == 0) {
                    if (arg->kind == SC_EXPR_UNARY && arg->unary.op == SC_TOK_AMP &&
                        arg->unary.operand->kind == SC_EXPR_IDENT) {
                        size_t slid = sc_find_local(tc, arg->unary.operand->ident);
                        if (slid != SIZE_MAX && tc->locals[slid].is_thread_scope && !tc->locals[slid].is_param) {
                            scope_lid = slid;
                            continue;
                        }
                    }
                    if (tc->emit_diags) {
                        sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", arg->span,
                                     "sc_thread_scope_spawn requires &scope referring directly to a local ScThreadScope variable",
                                     nullptr, 0,
                                     "scoped thread lifetimes are checked against the declaring lexical block of ScThreadScope",
                                     "pass &scope where scope was declared with `ScThreadScope scope = sc_thread_scope();`");
                    }
                    continue;
                }
                if (arg->kind == SC_EXPR_IDENT) {
                    size_t lid = sc_find_local(tc, arg->ident);
                    if (lid != SIZE_MAX) sc_check_local_borrow_valid(tc, lid, arg->span);
                }
                const ScType *param_ty = (fty != nullptr && i < fty->func.param_count)
                                             ? fty->func.params[i]
                                             : nullptr;
                bool prev_shared = tc->treat_borrow_shared;
                if (param_ty != nullptr && sc_type_is_shared_borrow(param_ty)) {
                    tc->treat_borrow_shared = true;
                }
                arg_origins[i] = sc_thread_expr(tc, arg, SIZE_MAX);
                tc->treat_borrow_shared = prev_shared;

                /* Passing TLS / guarded reference into a _Static parameter is forbidden */
                if (param_ty != nullptr && sc_type_is_static_ptr(param_ty)) {
                    sc_emit_escape_error(tc, arg_origins[i], arg->span, false, "a _Static parameter");
                }
            }

            /* 2b. Checked thread spawning soundness (MSC-019): sc_thread_spawn & sc_thread_scope_spawn */
            if (is_thread_spawn || is_thread_scope_spawn) {
                size_t fn_idx = is_thread_spawn ? 0 : 1;
                size_t arg_idx = is_thread_spawn ? 1 : 2;
                const ScExpr *fn_arg = e->call.args[fn_idx];
                const ScExpr *val_arg = e->call.args[arg_idx];
                const ScType *fn_ty = fn_arg->ty;
                const ScType *fn_fty = (fn_ty != nullptr && fn_ty->kind == SC_TY_PTR) ? fn_ty->ptr.inner : fn_ty;
                const ScType *param_ty = (fn_fty != nullptr && fn_fty->kind == SC_TY_FUNC && fn_fty->func.param_count == 1)
                                             ? fn_fty->func.params[0]
                                             : val_arg->ty;

                if (tc->emit_diags &&
                    (!sc_type_is_send(tc->diag, val_arg->span, param_ty, nullptr) ||
                     !sc_type_is_send(tc->diag, val_arg->span, val_arg->ty, nullptr))) {
                    if (!tc->diag->recursion_limit_exceeded) {
                        sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0701", val_arg->span,
                                     is_thread_spawn
                                         ? "argument passed to sc_thread_spawn must have a Send type"
                                         : "argument passed to sc_thread_scope_spawn must have a Send type",
                                     nullptr, 0,
                                     "shared borrows (const T *, const T[_Slice]) require T: Sync; void *, ScLockGuard, ScThreadScope, and const Cell * are !Send",
                                     "transfer a Send value (owned data, Copy values, Sync shared references, or exclusive mutable borrows)");
                    }
                }

                ScRefOrigin ao = arg_origins[arg_idx];
                if (is_thread_spawn) {
                    if (tc->emit_diags) {
                        if (ao.from_guarded) {
                            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", val_arg->span,
                                         "cannot pass a reference to [[sc::guarded_by]] storage to sc_thread_spawn",
                                         nullptr, 0,
                                         "a spawned thread does not hold the caller's mutex",
                                         "copy the value while holding the mutex or pass &mutex and lock inside the thread");
                        } else if (ao.from_tls) {
                            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0405", val_arg->span,
                                         "cannot pass a reference to thread_local storage to sc_thread_spawn",
                                         nullptr, 0,
                                         "thread_local addresses belong to the spawning thread and are not 'static",
                                         "pass a value copy or owned allocation instead");
                        } else if (ao.arena_count > 0 || ao.arena_overflow) {
                            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0403", val_arg->span,
                                         "cannot pass a lexical arena reference to sc_thread_spawn",
                                         nullptr, 0,
                                         "a detached/handle-owned thread may outlive a lexical arena",
                                         "use sc_thread_scope_spawn with a ScThreadScope inside the arena, or pass owned data");
                        } else if (ao.local_count > 0 || ao.local_overflow || ao.from_param_nonstatic) {
                            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0402", val_arg->span,
                                         "cannot pass a non-'static stack reference to sc_thread_spawn",
                                         nullptr, 0,
                                         "a thread spawned with sc_thread_spawn may outlive the current stack frame",
                                         "move owned/Copy data into sc_thread_spawn or use lexical sc_thread_scope_spawn");
                        } else if ((ao.from_unknown && (sc_type_has_nonstatic_ref_impl(param_ty, nullptr) ||
                                                        sc_type_has_nonstatic_ref_impl(val_arg->ty, nullptr))) ||
                                   sc_type_owned_contains_nonstatic_ref_impl(param_ty, nullptr) ||
                                   sc_type_owned_contains_nonstatic_ref_impl(val_arg->ty, nullptr)) {
                            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0405", val_arg->span,
                                         "argument to sc_thread_spawn cannot contain non-'static references",
                                         nullptr, 0,
                                         "sc_thread_spawn requires all borrowed references in the argument to have 'static lifetime",
                                         "use owned/Copy values or lexical sc_thread_scope_spawn");
                        }
                    }
                } else if (scope_lid != SIZE_MAX) {
                    const ScThreadLocalVar *sv = &tc->locals[scope_lid];
                    if (tc->emit_diags) {
                        if (ao.from_guarded) {
                            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", val_arg->span,
                                         "cannot pass a reference to [[sc::guarded_by]] storage to sc_thread_scope_spawn",
                                         nullptr, 0,
                                         "a scoped thread does not hold the caller's mutex",
                                         "pass &mutex and lock inside the scoped thread");
                        } else if (ao.from_tls) {
                            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0405", val_arg->span,
                                         "cannot pass a reference to thread_local storage to sc_thread_scope_spawn",
                                         nullptr, 0,
                                         "thread_local addresses belong to the spawning thread and cannot be accessed from another thread",
                                         "pass a stack variable declared before ScThreadScope or owned/Copy data");
                        } else if (ao.arena_overflow || ao.local_overflow ||
                                   (ao.from_unknown && (sc_type_has_nonstatic_ref_impl(param_ty, nullptr) ||
                                                        sc_type_has_nonstatic_ref_impl(val_arg->ty, nullptr))) ||
                                   sc_type_owned_contains_nonstatic_ref_impl(param_ty, nullptr) ||
                                   sc_type_owned_contains_nonstatic_ref_impl(val_arg->ty, nullptr)) {
                            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0405", val_arg->span,
                                         "cannot prove borrowed storage outlives ScThreadScope",
                                         nullptr, 0,
                                         "every reference passed to sc_thread_scope_spawn must borrow storage that strictly outlives the scope",
                                         "borrow variables or arenas declared before ScThreadScope");
                        }
                        for (uint8_t ai = 0; ai < ao.arena_count; ++ai) {
                            if (!sc_tctx_arena_encloses(ao.arenas[ai], sv->enclosing_arena)) {
                                sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0403", val_arg->span,
                                             "borrowed arena does not outlive ScThreadScope",
                                             nullptr, 0,
                                             "ScThreadScope joins child threads when its declaring block exits, after any inner arena is freed",
                                             "declare ScThreadScope inside the arena it borrows from");
                                break;
                            }
                        }
                        for (uint8_t li = 0; li < ao.local_count; ++li) {
                            const ScLocalBorrow *lb = &ao.locals[li];
                            bool outlives = sc_tctx_block_encloses(tc, lb->block_id, sv->block_id) &&
                                            lb->local_uid < sv->uid;
                            if (!outlives) {
                                sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0405", val_arg->span,
                                             "borrowed variable does not outlive ScThreadScope",
                                             nullptr, 0,
                                             "variables declared after ScThreadScope (or in an inner block) are destroyed before ScThreadScope joins its child threads",
                                             "declare the borrowed variable before ScThreadScope in the same or an enclosing block");
                                break;
                            }
                        }
                    }

                    /* Refine mutability from callee parameter type and enforce cross-thread Aliasing XOR Mutability */
                    bool param_all_shared = param_ty != nullptr && !sc_type_has_mut_ref_impl(param_ty, nullptr);
                    bool param_is_mut = param_ty != nullptr && sc_type_is_mut_borrow(param_ty);
                    for (uint8_t li = 0; li < ao.local_count; ++li) {
                        ScLocalBorrow lb = ao.locals[li];
                        if (param_all_shared) lb.is_mut = false;
                        else if (param_is_mut) lb.is_mut = true;
                        sc_tctx_check_scope_local_access(tc, lb.local_uid, lb.is_mut, lb.has_field, lb.field,
                                                         val_arg->span,
                                                         "cannot spawn conflicting concurrent borrow into ScThreadScope");
                        sc_tctx_add_scope_borrow(tc, (ScScopeBorrow){
                            .scope_uid = sv->uid,
                            .scope_block_id = sv->block_id,
                            .local_uid = lb.local_uid,
                            .is_mut = lb.is_mut,
                            .has_field = lb.has_field,
                            .field = lb.field,
                            .arena = nullptr,
                            .span = val_arg->span,
                        });
                    }
                    for (uint8_t ai = 0; ai < ao.arena_count; ++ai) {
                        sc_tctx_add_scope_borrow(tc, (ScScopeBorrow){
                            .scope_uid = sv->uid,
                            .scope_block_id = sv->block_id,
                            .local_uid = UINT32_MAX,
                            .is_mut = !param_all_shared,
                            .arena = ao.arenas[ai],
                            .span = val_arg->span,
                        });
                    }
                }
            }

            /* 3. Same-call aliased global borrow check (e.g. two_mut(&g, &g)) */
            if (tc->emit_diags) {
                for (size_t i = 0; i < nargs; ++i) {
                    for (size_t j = i + 1; j < nargs; ++j) {
                        if (sc_borrow_overlaps(arg_origins[i], arg_origins[j])) {
                            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0401", e->span,
                                         "cannot pass aliased mutable borrows of the same global variable",
                                         nullptr, 0,
                                         "passing overlapping mutable references to the same global violates Aliasing XOR Mutability and C restrict",
                                         "pass disjoint fields or avoid aliasing the same global across arguments");
                        }
                    }
                }
            }

            /* 4. Callee direct-access aliasing check (e.g. alias_global(&g)) and
             *    invalidation of other live global borrows across the call. */
            const ScFuncSummary *callee_sum = sc_callee_summary(tc, e);

            for (size_t i = 0; i < nargs && callee_sum != nullptr; ++i) {
                ScRefOrigin ao = arg_origins[i];
                if (ao.mut_global == SC_SYM_NONE) continue;
                bool conflict = false;
                size_t only = ao.mut_global == SC_SYM_MULTIPLE ? SIZE_MAX : sc_find_global(tc, ao.mut_global);
                if (ao.mut_global != SC_SYM_MULTIPLE && only == SIZE_MAX) continue;
                for (size_t gi = 0; gi < tc->global_count && !conflict; ++gi) {
                    if (only == SIZE_MAX ? tc->globals[gi].is_const : gi != only) continue;
                    conflict = (ao.mut_is_write && callee_sum->reads[gi]) || callee_sum->writes[gi];
                }
                if (conflict && tc->emit_diags) {
                    sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0401", e->call.args[i]->span,
                                 "cannot pass borrow of global variable to a function that also accesses it",
                                 nullptr, 0,
                                 "the callee accesses the same global variable directly, creating an aliased restrict borrow",
                                 "avoid passing a pointer to a global that the callee already accesses");
                }
            }

            /* Invalidate any live local borrows of globals touched by callee */
            if (callee_sum != nullptr) sc_invalidate_for_call(tc, callee_sum, e->span);

            /* 5. Conservative escape / taint propagation through out-param arguments */
            ScRefOrigin escaping_args = {};
            for (size_t i = 0; i < nargs; ++i) {
                bool noescape = (fty != nullptr && i < fty->func.param_count &&
                                 fty->func.params[i]->kind == SC_TY_PTR && fty->func.params[i]->ptr.is_noescape);
                if (!noescape) {
                    escaping_args = sc_origin_merge(escaping_args, arg_origins[i]);
                }
            }
            if (escaping_args.from_tls || escaping_args.from_guarded) {
                for (size_t k = 0; k < nargs; ++k) {
                    const ScType *pt = (fty != nullptr && k < fty->func.param_count)
                                           ? fty->func.params[k]
                                           : e->call.args[k]->ty;
                    if (!sc_type_is_out_param_ref(pt)) continue;
                    if (arg_origins[k].from_param) {
                        sc_emit_escape_error(tc, escaping_args, e->span, false, "an out-parameter");
                    } else if (arg_origins[k].mut_global != SC_SYM_NONE) {
                        sc_emit_escape_error(tc, escaping_args, e->span, false, "global storage");
                    } else if (e->call.args[k]->kind == SC_EXPR_UNARY &&
                               e->call.args[k]->unary.op == SC_TOK_AMP) {
                        ScPlaceRoot pr = sc_classify_place(tc, e->call.args[k]->unary.operand);
                        if (pr.is_local_direct) {
                            ScThreadLocalVar *lv = &tc->locals[pr.index];
                            ScRefOrigin merged = sc_origin_merge(lv->origin, escaping_args);
                            if (!sc_origin_equals(lv->origin, merged)) {
                                lv->origin = merged;
                                tc->taint_changed = true;
                            }
                        }
                    }
                }
            }

            if (arg_origins != stack_args) free(arg_origins);
            if (sc_type_contains_reference(e->ty)) {
                if (!sc_type_is_static_ptr(e->ty) && escaping_args.local_count == 0 &&
                    escaping_args.arena_count == 0 && !escaping_args.from_param) {
                    escaping_args.from_unknown = true;
                }
                return escaping_args;
            }
            return empty;
        }
        case SC_EXPR_MEMBER: {
            if (e->member.is_arrow) {
                sc_check_deref_target(tc, e->member.base, e->span);
            }
            ScRefOrigin bo = sc_thread_expr(tc, e->member.base, init_local_skip);
            return sc_type_contains_reference(e->ty) ? bo : empty;
        }
        case SC_EXPR_INDEX: {
            if (e->index.base->ty != nullptr && e->index.base->ty->kind == SC_TY_SLICE) {
                sc_check_deref_target(tc, e->index.base, e->span);
            }
            ScRefOrigin bo = sc_thread_expr(tc, e->index.base, init_local_skip);
            (void)sc_thread_expr(tc, e->index.index, SIZE_MAX);
            return sc_type_contains_reference(e->ty) ? bo : empty;
        }
        case SC_EXPR_SUBSLICE: {
            const ScExpr *base = e->subslice.base;
            ScPlaceRoot root = sc_classify_place(tc, base);
            bool is_mut = !tc->treat_borrow_shared &&
                          (e->ty != nullptr && e->ty->kind == SC_TY_SLICE && !e->ty->slice.is_const_elem);
            if (root.is_global) {
                sc_thread_place_subexprs(tc, base);
                (void)sc_thread_expr(tc, e->subslice.lo, SIZE_MAX);
                (void)sc_thread_expr(tc, e->subslice.hi, SIZE_MAX);
                const ScGlobalInfo *g = &tc->globals[root.index];
                ScRefOrigin out = {};
                out.from_tls = g->is_thread_local;
                out.from_guarded = (g->guarded_by != SC_SYM_NONE);
                if (!g->is_const) {
                    out.mut_global = g->name;
                    out.mut_is_write = is_mut;
                    out.mut_has_field = root.has_field;
                    out.mut_field = root.field;
                    sc_invalidate_global_borrows(tc, g->name, is_mut, root.has_field, root.field,
                                                 init_local_skip, e->span);
                }
                return out;
            }
            if (root.is_local_direct) {
                const ScThreadLocalVar *lv = &tc->locals[root.index];
                sc_thread_place_subexprs(tc, base);
                (void)sc_thread_expr(tc, e->subslice.lo, SIZE_MAX);
                (void)sc_thread_expr(tc, e->subslice.hi, SIZE_MAX);
                sc_tctx_check_scope_local_access(tc, lv->uid, is_mut, root.has_field, root.field, e->span,
                                                 is_mut
                                                     ? "cannot mutably borrow slice while a live ScThreadScope thread borrows it"
                                                     : "cannot borrow slice while a live ScThreadScope thread holds a mutable borrow of it");
                if (lv->is_static) return empty;
                if (lv->type != nullptr && lv->type->kind == SC_TY_SLICE && !lv->type->slice.is_owned) {
                    ScRefOrigin so = lv->origin;
                    if (is_mut) {
                        for (uint8_t li = 0; li < so.local_count; ++li) so.locals[li].is_mut = true;
                    }
                    return so;
                }
                ScRefOrigin out = {};
                sc_origin_add_local(&out, (ScLocalBorrow){
                    .local_uid = lv->uid,
                    .block_id = lv->block_id,
                    .is_mut = is_mut,
                    .has_field = root.has_field,
                    .field = root.field,
                });
                return out;
            }
            if (base->ty != nullptr && base->ty->kind == SC_TY_SLICE) {
                sc_check_deref_target(tc, base, e->span);
            }
            ScRefOrigin bo = sc_thread_expr(tc, base, init_local_skip);
            (void)sc_thread_expr(tc, e->subslice.lo, SIZE_MAX);
            (void)sc_thread_expr(tc, e->subslice.hi, SIZE_MAX);
            if (root.deref_ptr != nullptr) {
                ScRefOrigin ptr_o = sc_peek_origin(tc, root.deref_ptr);
                if (is_mut && ptr_o.mut_global != SC_SYM_NONE) ptr_o.mut_is_write = true;
                if (is_mut) {
                    for (uint8_t li = 0; li < ptr_o.local_count; ++li) ptr_o.locals[li].is_mut = true;
                }
                if (root.deref_ptr->kind == SC_EXPR_IDENT) {
                    size_t plid = sc_find_local(tc, root.deref_ptr->ident);
                    if (plid != SIZE_MAX && !tc->locals[plid].is_static &&
                        sc_type_is_owned(tc->locals[plid].type)) {
                        sc_origin_add_local(&ptr_o, (ScLocalBorrow){
                            .local_uid = tc->locals[plid].uid,
                            .block_id = tc->locals[plid].block_id,
                            .is_mut = is_mut,
                        });
                    }
                }
                return ptr_o;
            }
            return bo;
        }
        case SC_EXPR_TAKE:
            (void)sc_thread_expr(tc, e->take.place, SIZE_MAX);
            return empty;
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST: {
            ScRefOrigin inner = sc_thread_expr(tc, e->cast.expr, init_local_skip);
            return sc_type_contains_reference(e->ty) ? inner : empty;
        }
        case SC_EXPR_INIT_LIST: {
            ScRefOrigin acc = {};
            for (size_t i = 0; i < e->init_list.count; ++i) {
                const ScType *dst_ty = e->init_list.items[i].destination_type;
                bool prev_shared = tc->treat_borrow_shared;
                if (dst_ty != nullptr && sc_type_is_shared_borrow(dst_ty)) {
                    tc->treat_borrow_shared = true;
                }
                ScRefOrigin io = sc_thread_expr(tc, e->init_list.items[i].value, init_local_skip);
                tc->treat_borrow_shared = prev_shared;
                acc = sc_origin_merge(acc, io);
            }
            return sc_type_contains_reference(e->ty) ? acc : empty;
        }
        default:
            return empty;
    }
}

/* An expression that a statement evaluates itself, and the drops of its temporaries. */
static void sc_thread_full_expr(ScThreadCtx *tc, const ScExpr *e) {
    if (e == nullptr) return;
    (void)sc_thread_expr(tc, e, SIZE_MAX);
    sc_invalidate_for_drops(tc, nullptr, e, e->span);
}

/* Whether control never gets past the last statement of a block. */
static bool sc_block_jumps_away(const ScStmt *s) {
    if (s->block.count == 0) return false;
    ScStmtKind last = s->block.stmts[s->block.count - 1]->kind;
    return last == SC_STMT_RETURN || last == SC_STMT_BREAK || last == SC_STMT_CONTINUE || last == SC_STMT_GOTO;
}

static void sc_thread_stmt(ScThreadCtx *tc, const ScStmt *s) {
    if (s == nullptr) return;
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            size_t saved = tc->local_count;
            uint32_t prev_block = tc->cur_block;
            uint32_t blk_id = sc_tctx_push_block(tc, nullptr);
            for (size_t i = 0; i < s->block.count; ++i) {
                sc_thread_stmt(tc, s->block.stmts[i]);
            }
            if (!sc_block_jumps_away(s)) sc_invalidate_for_drops(tc, &s->exit, nullptr, s->span);
            sc_tctx_pop_scope_borrows(tc, blk_id);
            tc->cur_block = prev_block;
            tc->local_count = saved;
            break;
        }
        case SC_STMT_VAR: {
            if (tc->emit_diags && s->var.is_static && s->var.is_const &&
                !sc_type_is_sync(tc->diag, s->span, s->var.resolved_type, nullptr)) {
                if (tc->diag->recursion_limit_exceeded) return;
                sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0702", s->span,
                             "static const variable must have a Sync type",
                             nullptr, 0,
                             "non-Sync types ([[sc::cell]], mutable pointers/slices, owned values, or void *) cannot be shared globally",
                             "use _Atomic or [[sc::guarded_by(mutex)]] for shared mutable state");
            }
            if (tc->emit_diags && sc_type_contains_thread_scope_impl(s->var.resolved_type, nullptr)) {
                if (s->var.is_static) {
                    sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", s->span,
                                 "ScThreadScope cannot be declared static",
                                 nullptr, 0,
                                 "ScThreadScope is strictly lexical and must be destroyed on block exit",
                                 "declare ScThreadScope as a local automatic variable");
                } else if (!sc_type_is_thread_scope_ty(s->var.resolved_type)) {
                    sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", s->span,
                                 "ScThreadScope cannot be stored inside pointers, slices, arrays, or structs",
                                 nullptr, 0,
                                 "ScThreadScope is strictly lexical and cannot escape its declaring block",
                                 "declare a plain local `ScThreadScope scope = sc_thread_scope();`");
                } else {
                    bool ok_init = s->var.init != nullptr &&
                                   s->var.init->kind == SC_EXPR_CALL &&
                                   sc_call_builtin(s->var.init) == SC_BI_THREAD_SCOPE;
                    if (!ok_init) {
                        sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", s->span,
                                     "ScThreadScope must be initialized directly by sc_thread_scope()",
                                     nullptr, 0,
                                     "ScThreadScope cannot be moved, copied, or forged from another expression",
                                     "initialize with `ScThreadScope scope = sc_thread_scope();`");
                    }
                }
            }
            ScRefOrigin init_o = {};
            if (s->var.init != nullptr) {
                if (s->var.is_static) {
                    tc->in_static_init = true;
                    init_o = sc_thread_expr(tc, s->var.init, SIZE_MAX);
                    tc->in_static_init = false;
                    sc_emit_escape_error(tc, init_o, s->span, false, "a static variable initializer");
                } else {
                    bool prev_shared = tc->treat_borrow_shared;
                    if (sc_type_is_shared_borrow(s->var.resolved_type)) {
                        tc->treat_borrow_shared = true;
                    }
                    init_o = sc_thread_expr(tc, s->var.init, SIZE_MAX);
                    tc->treat_borrow_shared = prev_shared;
                    if (sc_type_is_static_ptr(s->var.resolved_type)) {
                        sc_emit_escape_error(tc, init_o, s->span, false, "a _Static reference");
                    }
                }
            }
            ScThreadLocalVar *lv = sc_push_local(tc, s->var.name, s->var.resolved_type, false, s->var.is_static);
            if (!s->var.is_static && sc_type_contains_reference(s->var.resolved_type)) {
                lv->origin = init_o;
            }
            if (s->var.init != nullptr) sc_invalidate_for_drops(tc, nullptr, s->var.init, s->span);
            break;
        }
        case SC_STMT_EXPR:
            sc_thread_full_expr(tc, s->expr.expr);
            break;
        case SC_STMT_IF: {
            sc_thread_full_expr(tc, s->if_s.cond);
            size_t n = tc->local_count;
            size_t pre_sb = tc->scope_borrow_count;
            bool *pre_inv = n > 0 ? malloc(n * sizeof(bool)) : nullptr;
            ScSpan *pre_span = n > 0 ? malloc(n * sizeof(ScSpan)) : nullptr;
            bool *then_inv = n > 0 ? malloc(n * sizeof(bool)) : nullptr;
            ScSpan *then_span = n > 0 ? malloc(n * sizeof(ScSpan)) : nullptr;
            if (n > 0 && (pre_inv == nullptr || pre_span == nullptr || then_inv == nullptr || then_span == nullptr)) {
                abort();
            }
            for (size_t i = 0; i < n; ++i) {
                pre_inv[i] = tc->locals[i].borrow_invalidated;
                pre_span[i] = tc->locals[i].invalid_span;
            }
            sc_thread_stmt(tc, s->if_s.then_br);
            size_t then_added = tc->scope_borrow_count > pre_sb ? tc->scope_borrow_count - pre_sb : 0;
            ScScopeBorrow *then_sbs = then_added > 0 ? malloc(then_added * sizeof(ScScopeBorrow)) : nullptr;
            if (then_added > 0 && then_sbs == nullptr) abort();
            if (then_added > 0) {
                memcpy(then_sbs, &tc->scope_borrows[pre_sb], then_added * sizeof(ScScopeBorrow));
            }
            tc->scope_borrow_count = pre_sb;
            for (size_t i = 0; i < n; ++i) {
                then_inv[i] = tc->locals[i].borrow_invalidated;
                then_span[i] = tc->locals[i].invalid_span;
                tc->locals[i].borrow_invalidated = pre_inv[i];
                tc->locals[i].invalid_span = pre_span[i];
            }
            sc_thread_stmt(tc, s->if_s.else_br);
            for (size_t i = 0; i < then_added; ++i) {
                sc_tctx_add_scope_borrow(tc, then_sbs[i]);
            }
            for (size_t i = 0; i < n; ++i) {
                if (then_inv[i] && !tc->locals[i].borrow_invalidated) {
                    tc->locals[i].borrow_invalidated = true;
                    tc->locals[i].invalid_span = then_span[i];
                }
            }
            free(then_sbs);
            free(pre_inv);
            free(pre_span);
            free(then_inv);
            free(then_span);
            break;
        }
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE: {
            /* Propagate loop-carried taint silently before checking with diagnostics. */
            bool prev_emit = tc->emit_diags;
            tc->emit_diags = false;
            for (int iter = 0; iter < 4; ++iter) {
                tc->taint_changed = false;
                sc_thread_full_expr(tc, s->while_s.cond);
                sc_thread_stmt(tc, s->while_s.body);
                if (!tc->taint_changed) break;
            }
            tc->emit_diags = prev_emit;
            sc_thread_full_expr(tc, s->while_s.cond);
            sc_thread_stmt(tc, s->while_s.body);
            break;
        }
        case SC_STMT_FOR: {
            size_t saved = tc->local_count;
            uint32_t prev_block = tc->cur_block;
            uint32_t blk_id = sc_tctx_push_block(tc, nullptr);
            sc_thread_stmt(tc, s->for_s.init);
            bool prev_emit = tc->emit_diags;
            tc->emit_diags = false;
            for (int iter = 0; iter < 4; ++iter) {
                tc->taint_changed = false;
                sc_thread_full_expr(tc, s->for_s.cond);
                sc_thread_stmt(tc, s->for_s.body);
                sc_thread_full_expr(tc, s->for_s.step);
                if (!tc->taint_changed) break;
            }
            tc->emit_diags = prev_emit;
            sc_thread_full_expr(tc, s->for_s.cond);
            sc_thread_stmt(tc, s->for_s.body);
            sc_thread_full_expr(tc, s->for_s.step);
            sc_invalidate_for_drops(tc, &s->exit, nullptr, s->span);
            sc_tctx_pop_scope_borrows(tc, blk_id);
            tc->cur_block = prev_block;
            tc->local_count = saved;
            break;
        }
        case SC_STMT_RETURN:
            if (s->ret.expr != nullptr) {
                if (tc->emit_diags && sc_type_contains_thread_scope_impl(s->ret.expr->ty, nullptr)) {
                    sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", s->span,
                                 "cannot return ScThreadScope from a function",
                                 nullptr, 0,
                                 "ScThreadScope is strictly lexical and must join its child threads before leaving its declaring block",
                                 "keep ScThreadScope local to the spawning function");
                }
                if (s->ret.expr->kind == SC_EXPR_IDENT) {
                    size_t lid = sc_find_local(tc, s->ret.expr->ident);
                    if (lid != SIZE_MAX) sc_check_local_borrow_valid(tc, lid, s->ret.expr->span);
                }
                ScRefOrigin ro = sc_thread_expr(tc, s->ret.expr, SIZE_MAX);
                sc_emit_escape_error(tc, ro, s->span, true, "return value");
            }
            break;
        case SC_STMT_BREAK:
        case SC_STMT_CONTINUE:
        case SC_STMT_GOTO:
            sc_invalidate_for_drops(tc, &s->exit, nullptr, s->span);
            break;
        case SC_STMT_LABEL:
            sc_thread_stmt(tc, s->label_s.stmt);
            break;
        case SC_STMT_DEFER:
            sc_thread_stmt(tc, s->defer_s.body);
            break;
        case SC_STMT_ARENA: {
            uint32_t prev_block = tc->cur_block;
            const ScStmt *prev_arena = tc->cur_arena;
            uint32_t blk_id = sc_tctx_push_block(tc, s);
            sc_thread_stmt(tc, s->arena_s.body);
            sc_tctx_pop_scope_borrows(tc, blk_id);
            tc->cur_block = prev_block;
            tc->cur_arena = prev_arena;
            break;
        }
        case SC_STMT_ARENA_RESET:
            sc_tctx_check_scope_arena_invalidation(tc, s->arena_op.region, s->span, true);
            break;
        case SC_STMT_ARENA_FREE:
            sc_tctx_check_scope_arena_invalidation(tc, s->arena_op.region, s->span, false);
            break;
        case SC_STMT_SWITCH:
            sc_thread_full_expr(tc, s->switch_s.cond);
            for (size_t ci = 0; ci < s->switch_s.case_count; ++ci) {
                size_t saved = tc->local_count;
                uint32_t prev_block = tc->cur_block;
                uint32_t blk_id = sc_tctx_push_block(tc, nullptr);
                for (size_t si = 0; si < s->switch_s.cases[ci].stmt_count; ++si) {
                    sc_thread_stmt(tc, s->switch_s.cases[ci].stmts[si]);
                }
                sc_tctx_pop_scope_borrows(tc, blk_id);
                tc->cur_block = prev_block;
                tc->local_count = saved;
            }
            break;
        default:
            break;
    }
}

bool sc_check_threads(ScDiagEngine *diag, const ScSemaContext *sema, const ScTranslationUnit *tu) {
    ScThreadCtx tc = {
        .diag = diag,
        .sema = sema,
        .emit_diags = true,
    };

    /* Pass 1: Collect globals and functions in the translation unit */
    size_t gcap = 0;
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_GLOBAL) {
            if (tc.global_count >= gcap) {
                gcap = gcap == 0 ? 16 : gcap * 2;
                ScGlobalInfo *ng = realloc(tc.globals, gcap * sizeof(ScGlobalInfo));
                if (ng == nullptr) abort();
                tc.globals = ng;
            }
            const ScType *gty = d->global.resolved_type;
            bool is_mtx = (gty != nullptr && gty->kind == SC_TY_STRUCT &&
                           gty->record != nullptr && gty->record->is_mutex);
            tc.globals[tc.global_count++] = (ScGlobalInfo){
                .name = sc_decl_emitted_name(d),
                .span = d->span,
                .is_const = d->global.is_const,
                .is_atomic = d->global.is_atomic,
                .is_thread_local = d->global.is_thread_local,
                .is_mutex = is_mtx,
                .guarded_by = d->global.guarded_by,
            };
        } else if (d->kind == SC_DECL_FUNC && d->func.body != nullptr) {
            sc_add_func(&tc, d);
        }
    }

    /* Drop glue is a function the compiler writes: known here for what it calls. */
    for (size_t i = 0; sema != nullptr && i < sema->glue_count; ++i) sc_add_func(&tc, sema->glue[i].with_frees);

    /* Pass 2: Validate globals (Sync, Send, declared mutex, ScThreadScope confinement, global initializers with no locks held) */
    if (sema != nullptr) {
        for (size_t i = 0; i < sema->struct_count; ++i) {
            const ScStructInfo *si = sema->structs[i];
            if (si == nullptr || si->is_runtime_builtin) continue;
            for (size_t f = 0; f < si->field_count; ++f) {
                if (sc_type_contains_thread_scope_impl(si->fields[f].type, nullptr)) {
                    sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", si->decl_span,
                                 "ScThreadScope cannot be stored inside a struct field",
                                 nullptr, 0,
                                 "ScThreadScope is strictly lexical and cannot escape its declaring block",
                                 "keep ScThreadScope as a direct local variable in the spawning block");
                    break;
                }
            }
        }
    }
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_GLOBAL) continue;

        if (sc_type_contains_thread_scope_impl(d->global.resolved_type, nullptr)) {
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", d->span,
                         "ScThreadScope is strictly lexical and cannot be declared at global scope",
                         nullptr, 0,
                         "ScThreadScope must live on the stack of its declaring function block",
                         "declare ScThreadScope locally with `ScThreadScope scope = sc_thread_scope();`");
        }

        /* Q14: All const globals must be Sync (fail-closed) */
        if (d->global.is_const && !sc_type_is_sync(diag, d->span, d->global.resolved_type, nullptr)) {
            if (diag->recursion_limit_exceeded) goto cleanup;
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0702", d->span,
                         "const global variable must have a Sync type",
                         nullptr, 0,
                         "non-Sync types ([[sc::cell]], mutable pointers/slices, owned values, or void *) cannot be shared globally",
                         "use _Atomic or [[sc::guarded_by(mutex)]] for shared mutable state");
        }

        if (d->global.guarded_by != SC_SYM_NONE) {
            /* Q14 (MSC-019): [[sc::guarded_by]] globals must be Send (fail-closed). */
            if (!sc_type_is_send(diag, d->span, d->global.resolved_type, nullptr)) {
                if (diag->recursion_limit_exceeded) goto cleanup;
                sc_diag_emit(diag, SC_DIAG_ERROR, "SC0701", d->span,
                             "[[sc::guarded_by]] global variable must have a Send type",
                             nullptr, 0,
                             "non-Send types (such as const Cell *, void *, or ScLockGuard) cannot be shared across threads even behind a mutex",
                             "store a Send type (such as a [[sc::cell]] struct by value or a Sync shared reference) inside [[sc::guarded_by]]");
            }
            if (d->global.guarded_by == sc_decl_emitted_name(d)) {
                sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", d->span,
                             "[[sc::guarded_by]] variable cannot be guarded by itself",
                             nullptr, 0,
                             "a mutex must be a distinct declared global variable",
                             "declare a separate mutex variable and reference it in [[sc::guarded_by(...)]]");
            } else if (sc_find_global(&tc, d->global.guarded_by) == SIZE_MAX) {
                sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", d->span,
                             "mutex named in [[sc::guarded_by]] is not a declared global variable",
                             nullptr, 0,
                             "lock contracts must reference a declared global mutex symbol",
                             "declare the mutex at file scope before referencing it");
            }
        }

        if (d->global.init != nullptr) {
            tc.in_static_init = true;
            tc.local_count = 0;
            ScRefOrigin init_o = sc_thread_expr(&tc, d->global.init, SIZE_MAX);
            sc_emit_escape_error(&tc, init_o, d->span, false, "a global initializer");
        }
    }

    /* Pass 3: Validate function lock contracts (main(), declared mutexes) and ScThreadScope confinement */
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_FUNC) continue;
        if (sc_type_contains_thread_scope_impl(d->func.resolved_ret_type, nullptr)) {
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", d->span,
                         "ScThreadScope cannot be returned from a function",
                         nullptr, 0,
                         "ScThreadScope is strictly lexical and cannot escape its declaring block",
                         "create and use ScThreadScope within the function that owns the borrowed stack data");
        }
        for (size_t p = 0; p < d->func.param_count; ++p) {
            if (sc_type_contains_thread_scope_impl(d->func.params[p].resolved_type, nullptr)) {
                sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", d->func.params[p].span,
                             "ScThreadScope cannot be passed as a function parameter",
                             nullptr, 0,
                             "ScThreadScope is strictly lexical and cannot escape its declaring block",
                             "spawn scoped threads directly in the block where ScThreadScope is declared");
            }
        }
        if (d->func.requires_lock_count > 0 && sema != nullptr && sema->intern != nullptr &&
            strcmp(sc_intern_str(sema->intern, d->name), "main") == 0) {
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", d->span,
                         "`main` cannot be annotated with [[sc::requires_lock]]",
                         nullptr, 0,
                         "program entry holds no mutexes",
                         "remove [[sc::requires_lock]] from `main`");
        }
        for (uint8_t li = 0; li < d->func.requires_lock_count; ++li) {
            if (sc_find_global(&tc, d->func.requires_locks[li]) == SIZE_MAX) {
                sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", d->span,
                             "mutex named in [[sc::requires_lock]] is not a declared global variable",
                             nullptr, 0,
                             "lock contracts must reference a declared global mutex symbol",
                             "declare the mutex at file scope before referencing it");
            }
        }
    }

    /* Pass 4: Compute transitive global read/write summaries per function */
    if (tc.global_count > 0 && tc.func_count > 0) {
        for (size_t fi = 0; fi < tc.func_count; ++fi) {
            tc.funcs[fi].reads = calloc(tc.global_count, sizeof(uint8_t));
            tc.funcs[fi].writes = calloc(tc.global_count, sizeof(uint8_t));
            if (tc.funcs[fi].reads == nullptr || tc.funcs[fi].writes == nullptr) abort();

            const ScDecl *d = tc.funcs[fi].decl;
            tc.local_count = 0;
            for (size_t p = 0; p < d->func.param_count; ++p) {
                (void)sc_push_local(&tc, d->func.params[p].name, d->func.params[p].resolved_type, true, false);
            }
            sc_summary_stmt(&tc, &tc.funcs[fi], d->func.body);
        }

        /* Transitive closure over direct call graph */
        bool changed = true;
        while (changed) {
            changed = false;
            for (size_t fi = 0; fi < tc.func_count; ++fi) {
                ScFuncSummary *caller = &tc.funcs[fi];
                for (size_t ci = 0; ci < caller->callee_count; ++ci) {
                    const ScFuncSummary *callee = &tc.funcs[caller->callees[ci]];
                    if (callee->has_indirect_call && !caller->has_indirect_call) {
                        caller->has_indirect_call = true;
                        changed = true;
                    }
                    if (sc_summary_merge(caller, callee, tc.global_count)) changed = true;
                }
            }
        }
        /* A call through a pointer may reach any function whose address is taken. */
        tc.through_pointer.reads = calloc(tc.global_count, sizeof(uint8_t));
        tc.through_pointer.writes = calloc(tc.global_count, sizeof(uint8_t));
        if (tc.through_pointer.reads == nullptr || tc.through_pointer.writes == nullptr) abort();
        for (size_t fi = 0; fi < tc.func_count; ++fi) {
            if (tc.funcs[fi].address_taken) sc_summary_merge(&tc.through_pointer, &tc.funcs[fi], tc.global_count);
        }
        for (size_t fi = 0; fi < tc.func_count; ++fi) {
            if (tc.funcs[fi].has_indirect_call) sc_summary_merge(&tc.funcs[fi], &tc.through_pointer, tc.global_count);
        }
    }

    /* Pass 5: Check all function bodies (escapes and aliasing; check/lockck.c checks the locks) */
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_FUNC || d->func.body == nullptr) continue;

        tc.in_static_init = false;
        tc.local_count = 0;
        tc.next_local_uid = 0;
        tc.block_count = 0;
        tc.cur_block = UINT32_MAX;
        tc.cur_arena = nullptr;
        tc.scope_borrow_count = 0;
        (void)sc_tctx_push_block(&tc, nullptr);
        tc.emit_diags = true;
        for (size_t p = 0; p < d->func.param_count; ++p) {
            (void)sc_push_local(&tc, d->func.params[p].name, d->func.params[p].resolved_type, true, false);
        }
        sc_thread_stmt(&tc, d->func.body);
    }

cleanup:
    for (size_t fi = 0; fi < tc.func_count; ++fi) {
        free(tc.funcs[fi].reads);
        free(tc.funcs[fi].writes);
        free(tc.funcs[fi].callees);
    }
    free(tc.through_pointer.reads);
    free(tc.through_pointer.writes);
    free(tc.funcs);
    free(tc.globals);
    free(tc.locals);
    free(tc.blocks);
    free(tc.scope_borrows);
    return !sc_diag_has_errors(diag);
}
