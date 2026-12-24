#include "check/check.h"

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
 *     - Global and static-local initializers are checked with no locks held.
 *     - Direct accesses to [[sc::guarded_by]] variables and calls to
 *       [[sc::requires_lock]] functions require holding every required mutex
 *       (with no unsafe exemption).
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

typedef struct ScSyncRecord {
    const ScStructInfo *record;
    const struct ScSyncRecord *parent;
} ScSyncRecord;

static bool sc_type_is_sync(ScDiagEngine *diag, ScSpan span, const ScType *ty,
                            const ScSyncRecord *records);

static bool sc_type_is_sync_impl(ScDiagEngine *diag, ScSpan span, const ScType *ty,
                                 const ScSyncRecord *records) {
    switch (ty->kind) {
        case SC_TY_PRIM:
            return ty->prim != SC_PRIM_VOID;
        case SC_TY_ENUM:
        case SC_TY_NULLPTR:
        case SC_TY_BITINT:
            return true;
        case SC_TY_STRUCT: {
            if (ty->record == nullptr || ty->record->is_interior_mutable) {
                return false; /* Q14: Cell<T> is never Sync */
            }
            /* A back edge through a pointer adds no new fields to check. */
            for (const ScSyncRecord *r = records; r != nullptr; r = r->parent) {
                if (r->record == ty->record) return true;
            }
            ScSyncRecord current = { .record = ty->record, .parent = records };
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
            if (ty->slice.is_owned || !ty->slice.is_const_elem) return false;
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
                            const ScSyncRecord *records) {
    if (ty == nullptr) return false; /* Fail closed */
    if (!sc_recursion_enter(diag, span)) return false;
    bool result = sc_type_is_sync_impl(diag, span, ty, records);
    sc_recursion_leave(diag);
    return result;
}

/* Sentinel representing a borrow that may alias more than one mutable global. */
static constexpr ScSymId SC_SYM_MULTIPLE = UINT32_MAX;

typedef struct ScGlobalInfo {
    ScSymId name;
    ScSpan span;
    bool is_const;
    bool is_atomic;
    bool is_thread_local;
    ScSymId guarded_by;
    bool accessed_by_addr_taken;
    bool written_by_addr_taken;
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
    ScSymId mut_global; /* SC_SYM_NONE, a global's ScSymId, or SC_SYM_MULTIPLE */
    bool mut_is_write;
    bool mut_has_field;
    ScSymId mut_field;
} ScRefOrigin;

typedef struct ScThreadLocalVar {
    ScSymId name;
    const ScType *type;
    bool is_param;
    bool is_static;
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

    const ScSymId *held_locks;
    uint8_t held_lock_count;
    bool emit_diags;
    bool taint_changed;

    ScThreadLocalVar *locals;
    size_t local_count;
    size_t local_cap;
} ScThreadCtx;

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
    ScThreadLocalVar *v = &tc->locals[tc->local_count++];
    *v = (ScThreadLocalVar){
        .name = name,
        .type = type,
        .is_param = is_param,
        .is_static = is_static,
    };
    if (is_param && sc_type_contains_reference(type)) {
        v->origin.from_param = true;
    }
    return v;
}

static bool sc_lock_held(const ScThreadCtx *tc, ScSymId mtx) {
    for (uint8_t i = 0; i < tc->held_lock_count; ++i) {
        if (tc->held_locks[i] == mtx) return true;
    }
    return false;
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
    return a.from_tls == b.from_tls &&
           a.from_guarded == b.from_guarded &&
           a.from_param == b.from_param &&
           a.mut_global == b.mut_global &&
           a.mut_is_write == b.mut_is_write &&
           a.mut_has_field == b.mut_has_field &&
           a.mut_field == b.mut_field;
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
            if (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) {
                sc_summary_mark_lvalue_write(tc, fs, e->unary.operand);
            } else if (e->unary.op == SC_TOK_AMP && e->ty != nullptr &&
                       e->ty->kind == SC_TY_PTR && !e->ty->ptr.inner->is_const) {
                sc_summary_mark_lvalue_write(tc, fs, e->unary.operand);
            }
            sc_summary_expr(tc, fs, e->unary.operand);
            break;
        case SC_EXPR_BINARY:
            if (e->binary.op == SC_TOK_EQ || e->binary.op == SC_TOK_PLUS_EQ ||
                e->binary.op == SC_TOK_MINUS_EQ || e->binary.op == SC_TOK_STAR_EQ ||
                e->binary.op == SC_TOK_SLASH_EQ || e->binary.op == SC_TOK_PERCENT_EQ ||
                e->binary.op == SC_TOK_AMP_EQ || e->binary.op == SC_TOK_PIPE_EQ ||
                e->binary.op == SC_TOK_CARET_EQ || e->binary.op == SC_TOK_LSHIFT_EQ ||
                e->binary.op == SC_TOK_RSHIFT_EQ) {
                sc_summary_mark_lvalue_write(tc, fs, e->binary.lhs);
            }
            sc_summary_expr(tc, fs, e->binary.lhs);
            sc_summary_expr(tc, fs, e->binary.rhs);
            break;
        case SC_EXPR_TERNARY:
            sc_summary_expr(tc, fs, e->ternary.cond);
            sc_summary_expr(tc, fs, e->ternary.then_expr);
            sc_summary_expr(tc, fs, e->ternary.else_expr);
            break;
        case SC_EXPR_CALL:
            if (e->call.callee->kind == SC_EXPR_IDENT &&
                sc_find_local(tc, e->call.callee->ident) == SIZE_MAX) {
                size_t fi = sc_find_func(tc, e->call.callee->ident);
                if (fi != SIZE_MAX) sc_summary_add_callee(fs, fi);
            } else {
                fs->has_indirect_call = true;
            }
            sc_summary_expr(tc, fs, e->call.callee);
            for (size_t i = 0; i < e->call.arg_count; ++i) {
                sc_summary_expr(tc, fs, e->call.args[i]);
            }
            break;
        case SC_EXPR_MEMBER:
            sc_summary_expr(tc, fs, e->member.base);
            break;
        case SC_EXPR_INDEX:
            sc_summary_expr(tc, fs, e->index.base);
            sc_summary_expr(tc, fs, e->index.index);
            break;
        case SC_EXPR_SUBSLICE:
            if (e->ty != nullptr && e->ty->kind == SC_TY_SLICE && !e->ty->slice.is_const_elem) {
                sc_summary_mark_lvalue_write(tc, fs, e->subslice.base);
            }
            sc_summary_expr(tc, fs, e->subslice.base);
            sc_summary_expr(tc, fs, e->subslice.lo);
            sc_summary_expr(tc, fs, e->subslice.hi);
            break;
        case SC_EXPR_TAKE:
            sc_summary_mark_lvalue_write(tc, fs, e->take.place);
            sc_summary_expr(tc, fs, e->take.place);
            break;
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST:
            sc_summary_expr(tc, fs, e->cast.expr);
            break;
        case SC_EXPR_INIT_LIST:
            for (size_t i = 0; i < e->init_list.count; ++i) {
                sc_summary_expr(tc, fs, e->init_list.items[i].value);
            }
            break;
        default:
            break;
    }
}

static void sc_summary_stmt(ScThreadCtx *tc, ScFuncSummary *fs, const ScStmt *s) {
    if (s == nullptr) return;
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            size_t saved = tc->local_count;
            for (size_t i = 0; i < s->block.count; ++i) sc_summary_stmt(tc, fs, s->block.stmts[i]);
            tc->local_count = saved;
            break;
        }
        case SC_STMT_VAR:
            sc_summary_expr(tc, fs, s->var.init);
            (void)sc_push_local(tc, s->var.name, s->var.resolved_type, false, s->var.is_static);
            break;
        case SC_STMT_EXPR:
            sc_summary_expr(tc, fs, s->expr.expr);
            break;
        case SC_STMT_IF:
            sc_summary_expr(tc, fs, s->if_s.cond);
            sc_summary_stmt(tc, fs, s->if_s.then_br);
            sc_summary_stmt(tc, fs, s->if_s.else_br);
            break;
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE:
            sc_summary_expr(tc, fs, s->while_s.cond);
            sc_summary_stmt(tc, fs, s->while_s.body);
            break;
        case SC_STMT_FOR: {
            size_t saved = tc->local_count;
            sc_summary_stmt(tc, fs, s->for_s.init);
            sc_summary_expr(tc, fs, s->for_s.cond);
            sc_summary_expr(tc, fs, s->for_s.step);
            sc_summary_stmt(tc, fs, s->for_s.body);
            tc->local_count = saved;
            break;
        }
        case SC_STMT_RETURN:
            sc_summary_expr(tc, fs, s->ret.expr);
            break;
        case SC_STMT_LABEL:
            sc_summary_stmt(tc, fs, s->label_s.stmt);
            break;
        case SC_STMT_DEFER:
            sc_summary_stmt(tc, fs, s->defer_s.body);
            break;
        case SC_STMT_ARENA:
            sc_summary_stmt(tc, fs, s->arena_s.body);
            break;
        case SC_STMT_SWITCH:
            sc_summary_expr(tc, fs, s->switch_s.cond);
            for (size_t ci = 0; ci < s->switch_s.case_count; ++ci) {
                for (size_t si = 0; si < s->switch_s.cases[ci].stmt_count; ++si) {
                    sc_summary_stmt(tc, fs, s->switch_s.cases[ci].stmts[si]);
                }
            }
            break;
        default:
            break;
    }
}

/* ---- Main Checking Pass: Locks, Escapes, and Global Borrow Aliasing ---- */

static bool sc_is_assign_op(ScTokKind op) {
    switch (op) {
        case SC_TOK_EQ:
        case SC_TOK_PLUS_EQ:
        case SC_TOK_MINUS_EQ:
        case SC_TOK_STAR_EQ:
        case SC_TOK_SLASH_EQ:
        case SC_TOK_PERCENT_EQ:
        case SC_TOK_AMP_EQ:
        case SC_TOK_PIPE_EQ:
        case SC_TOK_CARET_EQ:
        case SC_TOK_LSHIFT_EQ:
        case SC_TOK_RSHIFT_EQ:
            return true;
        default:
            return false;
    }
}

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
        if (tc->emit_diags && e->required_guard != SC_SYM_NONE && !sc_lock_held(tc, e->required_guard)) {
            sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", e->span,
                         "access to [[sc::guarded_by]] variable requires holding its mutex",
                         nullptr, 0,
                         "variable is protected by a mutex that is not held in this function",
                         "annotate the function with [[sc::requires_lock(...)]]");
        }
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
            if (tc->emit_diags && e->required_guard != SC_SYM_NONE && !sc_lock_held(tc, e->required_guard)) {
                sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", e->span,
                             "access to [[sc::guarded_by]] variable requires holding its mutex",
                             nullptr, 0,
                             "variable is protected by a mutex that is not held in this function",
                             "annotate the function with [[sc::requires_lock(...)]]");
            }
            size_t lid = sc_find_local(tc, e->ident);
            if (lid != SIZE_MAX) {
                if (sc_type_contains_reference(e->ty)) {
                    return tc->locals[lid].origin;
                }
                return empty;
            }
            size_t gi = sc_find_global(tc, e->ident);
            if (gi != SIZE_MAX && !tc->globals[gi].is_const) {
                /* Direct read of a mutable global conflicts with any live mutable borrow of it. */
                sc_invalidate_global_borrows(tc, tc->globals[gi].name, false, false, SC_SYM_NONE,
                                             init_local_skip, e->span);
            }
            return empty;
        }
        case SC_EXPR_UNARY: {
            if (e->unary.op == SC_TOK_AMP) {
                const ScExpr *op = e->unary.operand;
                ScPlaceRoot root = sc_classify_place(tc, op);
                bool is_mut = (e->ty != nullptr && e->ty->kind == SC_TY_PTR && !e->ty->ptr.inner->is_const);
                if (root.is_global) {
                    sc_thread_place_subexprs(tc, op);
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
                if (root.deref_ptr != nullptr) {
                    sc_check_deref_target(tc, root.deref_ptr, e->span);
                    (void)sc_thread_expr(tc, op, init_local_skip);
                    ScRefOrigin ptr_o = sc_peek_origin(tc, root.deref_ptr);
                    if (is_mut && ptr_o.mut_global != SC_SYM_NONE) {
                        ptr_o.mut_is_write = true;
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
                } else {
                    (void)sc_thread_expr(tc, e->unary.operand, SIZE_MAX);
                }
                return empty;
            }
            (void)sc_thread_expr(tc, e->unary.operand, SIZE_MAX);
            return empty;
        }
        case SC_EXPR_BINARY: {
            if (sc_is_assign_op(e->binary.op)) {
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
                    (void)sc_thread_expr(tc, e->binary.lhs, skip);
                    ScThreadLocalVar *lv = &tc->locals[dst_root.index];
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

            /* 1. Interprocedural [[sc::requires_lock]] check at call site */
            const ScType *cty = e->call.callee->ty;
            const ScType *fty = (cty != nullptr && cty->kind == SC_TY_PTR) ? cty->ptr.inner : cty;
            if (tc->emit_diags && fty != nullptr && fty->kind == SC_TY_FUNC) {
                for (uint8_t li = 0; li < fty->func.requires_lock_count; ++li) {
                    if (!sc_lock_held(tc, fty->func.requires_locks[li])) {
                        sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", e->span,
                                     "calling [[sc::requires_lock]] function requires holding its mutex",
                                     nullptr, 0,
                                     "callee requires a mutex that is not held in the caller's lock contract",
                                     "annotate the caller with [[sc::requires_lock(...)]]");
                        break;
                    }
                }
            }

            /* 2. Evaluate arguments and collect reference origins */
            size_t nargs = e->call.arg_count;
            ScRefOrigin stack_args[16];
            ScRefOrigin *arg_origins = nargs <= 16 ? stack_args : calloc(nargs, sizeof(ScRefOrigin));
            if (arg_origins == nullptr) abort();

            for (size_t i = 0; i < nargs; ++i) {
                const ScExpr *arg = e->call.args[i];
                if (arg->kind == SC_EXPR_IDENT) {
                    size_t lid = sc_find_local(tc, arg->ident);
                    if (lid != SIZE_MAX) sc_check_local_borrow_valid(tc, lid, arg->span);
                }
                arg_origins[i] = sc_thread_expr(tc, arg, SIZE_MAX);

                /* Passing TLS / guarded reference into a _Static parameter is forbidden */
                if (fty != nullptr && fty->kind == SC_TY_FUNC && i < fty->func.param_count &&
                    sc_type_is_static_ptr(fty->func.params[i])) {
                    sc_emit_escape_error(tc, arg_origins[i], arg->span, false, "a _Static parameter");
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
            bool is_direct = (e->call.callee->kind == SC_EXPR_IDENT &&
                              sc_find_local(tc, e->call.callee->ident) == SIZE_MAX);
            size_t fi = is_direct ? sc_find_func(tc, e->call.callee->ident) : SIZE_MAX;
            const ScFuncSummary *callee_sum = fi != SIZE_MAX ? &tc->funcs[fi] : nullptr;

            for (size_t i = 0; i < nargs; ++i) {
                ScRefOrigin ao = arg_origins[i];
                if (ao.mut_global == SC_SYM_NONE) continue;
                bool conflict = false;
                if (callee_sum != nullptr) {
                    if (ao.mut_global == SC_SYM_MULTIPLE) {
                        for (size_t gi = 0; gi < tc->global_count; ++gi) {
                            if (tc->globals[gi].is_const) continue;
                            if ((ao.mut_is_write && callee_sum->reads[gi]) || callee_sum->writes[gi]) {
                                conflict = true;
                                break;
                            }
                        }
                    } else {
                        size_t gi = sc_find_global(tc, ao.mut_global);
                        if (gi != SIZE_MAX) {
                            if ((ao.mut_is_write && callee_sum->reads[gi]) || callee_sum->writes[gi]) {
                                conflict = true;
                            }
                            if (callee_sum->has_indirect_call &&
                                ((ao.mut_is_write && tc->globals[gi].accessed_by_addr_taken) ||
                                 tc->globals[gi].written_by_addr_taken)) {
                                conflict = true;
                            }
                        }
                    }
                } else if (!is_direct) {
                    /* Indirect call through function pointer */
                    if (ao.mut_global == SC_SYM_MULTIPLE) {
                        for (size_t gi = 0; gi < tc->global_count; ++gi) {
                            if (!tc->globals[gi].is_const &&
                                ((ao.mut_is_write && tc->globals[gi].accessed_by_addr_taken) ||
                                 tc->globals[gi].written_by_addr_taken)) {
                                conflict = true;
                                break;
                            }
                        }
                    } else {
                        size_t gi = sc_find_global(tc, ao.mut_global);
                        if (gi != SIZE_MAX &&
                            ((ao.mut_is_write && tc->globals[gi].accessed_by_addr_taken) ||
                             tc->globals[gi].written_by_addr_taken)) {
                            conflict = true;
                        }
                    }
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
            if (callee_sum != nullptr) {
                for (size_t gi = 0; gi < tc->global_count; ++gi) {
                    if (tc->globals[gi].is_const) continue;
                    if (callee_sum->writes[gi]) {
                        sc_invalidate_global_borrows(tc, tc->globals[gi].name, true,
                                                     false, SC_SYM_NONE, SIZE_MAX, e->span);
                    } else if (callee_sum->reads[gi]) {
                        sc_invalidate_global_borrows(tc, tc->globals[gi].name, false,
                                                     false, SC_SYM_NONE, SIZE_MAX, e->span);
                    }
                }
            }

            /* 5. Conservative escape / taint propagation through out-param arguments */
            ScRefOrigin escaping_args = {};
            for (size_t i = 0; i < nargs; ++i) {
                bool noescape = (fty != nullptr && fty->kind == SC_TY_FUNC && i < fty->func.param_count &&
                                 fty->func.params[i]->kind == SC_TY_PTR && fty->func.params[i]->ptr.is_noescape);
                if (!noescape) {
                    escaping_args = sc_origin_merge(escaping_args, arg_origins[i]);
                }
            }
            if (escaping_args.from_tls || escaping_args.from_guarded) {
                for (size_t k = 0; k < nargs; ++k) {
                    const ScType *pt = (fty != nullptr && fty->kind == SC_TY_FUNC && k < fty->func.param_count)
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
            return sc_type_contains_reference(e->ty) ? escaping_args : empty;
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
            bool is_mut = (e->ty != nullptr && e->ty->kind == SC_TY_SLICE && !e->ty->slice.is_const_elem);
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
            if (base->ty != nullptr && base->ty->kind == SC_TY_SLICE) {
                sc_check_deref_target(tc, base, e->span);
            }
            ScRefOrigin bo = sc_thread_expr(tc, base, init_local_skip);
            (void)sc_thread_expr(tc, e->subslice.lo, SIZE_MAX);
            (void)sc_thread_expr(tc, e->subslice.hi, SIZE_MAX);
            if (root.deref_ptr != nullptr) {
                ScRefOrigin ptr_o = sc_peek_origin(tc, root.deref_ptr);
                if (is_mut && ptr_o.mut_global != SC_SYM_NONE) ptr_o.mut_is_write = true;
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
                ScRefOrigin io = sc_thread_expr(tc, e->init_list.items[i].value, init_local_skip);
                acc = sc_origin_merge(acc, io);
            }
            return sc_type_contains_reference(e->ty) ? acc : empty;
        }
        default:
            return empty;
    }
}

static void sc_thread_stmt(ScThreadCtx *tc, const ScStmt *s) {
    if (s == nullptr) return;
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            size_t saved = tc->local_count;
            for (size_t i = 0; i < s->block.count; ++i) {
                sc_thread_stmt(tc, s->block.stmts[i]);
            }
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
            ScRefOrigin init_o = {};
            if (s->var.init != nullptr) {
                if (s->var.is_static) {
                    /* Static-local initializers run with no locks held. */
                    const ScSymId *saved_locks = tc->held_locks;
                    uint8_t saved_count = tc->held_lock_count;
                    tc->held_locks = nullptr;
                    tc->held_lock_count = 0;
                    init_o = sc_thread_expr(tc, s->var.init, SIZE_MAX);
                    tc->held_locks = saved_locks;
                    tc->held_lock_count = saved_count;
                    sc_emit_escape_error(tc, init_o, s->span, false, "a static variable initializer");
                } else {
                    init_o = sc_thread_expr(tc, s->var.init, SIZE_MAX);
                    if (sc_type_is_static_ptr(s->var.resolved_type)) {
                        sc_emit_escape_error(tc, init_o, s->span, false, "a _Static reference");
                    }
                }
            }
            ScThreadLocalVar *lv = sc_push_local(tc, s->var.name, s->var.resolved_type, false, s->var.is_static);
            if (!s->var.is_static && sc_type_contains_reference(s->var.resolved_type)) {
                lv->origin = init_o;
            }
            break;
        }
        case SC_STMT_EXPR:
            (void)sc_thread_expr(tc, s->expr.expr, SIZE_MAX);
            break;
        case SC_STMT_IF: {
            (void)sc_thread_expr(tc, s->if_s.cond, SIZE_MAX);
            size_t n = tc->local_count;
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
            for (size_t i = 0; i < n; ++i) {
                then_inv[i] = tc->locals[i].borrow_invalidated;
                then_span[i] = tc->locals[i].invalid_span;
                tc->locals[i].borrow_invalidated = pre_inv[i];
                tc->locals[i].invalid_span = pre_span[i];
            }
            sc_thread_stmt(tc, s->if_s.else_br);
            for (size_t i = 0; i < n; ++i) {
                if (then_inv[i] && !tc->locals[i].borrow_invalidated) {
                    tc->locals[i].borrow_invalidated = true;
                    tc->locals[i].invalid_span = then_span[i];
                }
            }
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
                (void)sc_thread_expr(tc, s->while_s.cond, SIZE_MAX);
                sc_thread_stmt(tc, s->while_s.body);
                if (!tc->taint_changed) break;
            }
            tc->emit_diags = prev_emit;
            (void)sc_thread_expr(tc, s->while_s.cond, SIZE_MAX);
            sc_thread_stmt(tc, s->while_s.body);
            break;
        }
        case SC_STMT_FOR: {
            size_t saved = tc->local_count;
            sc_thread_stmt(tc, s->for_s.init);
            bool prev_emit = tc->emit_diags;
            tc->emit_diags = false;
            for (int iter = 0; iter < 4; ++iter) {
                tc->taint_changed = false;
                (void)sc_thread_expr(tc, s->for_s.cond, SIZE_MAX);
                sc_thread_stmt(tc, s->for_s.body);
                (void)sc_thread_expr(tc, s->for_s.step, SIZE_MAX);
                if (!tc->taint_changed) break;
            }
            tc->emit_diags = prev_emit;
            (void)sc_thread_expr(tc, s->for_s.cond, SIZE_MAX);
            sc_thread_stmt(tc, s->for_s.body);
            (void)sc_thread_expr(tc, s->for_s.step, SIZE_MAX);
            tc->local_count = saved;
            break;
        }
        case SC_STMT_RETURN:
            if (s->ret.expr != nullptr) {
                if (s->ret.expr->kind == SC_EXPR_IDENT) {
                    size_t lid = sc_find_local(tc, s->ret.expr->ident);
                    if (lid != SIZE_MAX) sc_check_local_borrow_valid(tc, lid, s->ret.expr->span);
                }
                ScRefOrigin ro = sc_thread_expr(tc, s->ret.expr, SIZE_MAX);
                sc_emit_escape_error(tc, ro, s->span, true, "return value");
            }
            break;
        case SC_STMT_LABEL:
            sc_thread_stmt(tc, s->label_s.stmt);
            break;
        case SC_STMT_DEFER:
            sc_thread_stmt(tc, s->defer_s.body);
            break;
        case SC_STMT_ARENA:
            sc_thread_stmt(tc, s->arena_s.body);
            break;
        case SC_STMT_SWITCH:
            (void)sc_thread_expr(tc, s->switch_s.cond, SIZE_MAX);
            for (size_t ci = 0; ci < s->switch_s.case_count; ++ci) {
                size_t saved = tc->local_count;
                for (size_t si = 0; si < s->switch_s.cases[ci].stmt_count; ++si) {
                    sc_thread_stmt(tc, s->switch_s.cases[ci].stmts[si]);
                }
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
    size_t gcap = 0, fcap = 0;
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_GLOBAL) {
            if (tc.global_count >= gcap) {
                gcap = gcap == 0 ? 16 : gcap * 2;
                ScGlobalInfo *ng = realloc(tc.globals, gcap * sizeof(ScGlobalInfo));
                if (ng == nullptr) abort();
                tc.globals = ng;
            }
            tc.globals[tc.global_count++] = (ScGlobalInfo){
                .name = d->name,
                .span = d->span,
                .is_const = d->global.is_const,
                .is_atomic = d->global.is_atomic,
                .is_thread_local = d->global.is_thread_local,
                .guarded_by = d->global.guarded_by,
            };
        } else if (d->kind == SC_DECL_FUNC && d->func.body != nullptr) {
            if (tc.func_count >= fcap) {
                fcap = fcap == 0 ? 16 : fcap * 2;
                ScFuncSummary *nf = realloc(tc.funcs, fcap * sizeof(ScFuncSummary));
                if (nf == nullptr) abort();
                tc.funcs = nf;
            }
            tc.funcs[tc.func_count++] = (ScFuncSummary){
                .name = d->name,
                .decl = d,
                .address_taken = d->func.resolved_signature != nullptr &&
                                 d->func.resolved_signature->func.address_taken,
            };
        }
    }

    /* Pass 2: Validate globals (Sync, declared mutex, global initializers with no locks held) */
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_GLOBAL) continue;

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
            if (d->global.guarded_by == d->name) {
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

        /* Walk global initializer with NO locks held */
        if (d->global.init != nullptr) {
            tc.held_locks = nullptr;
            tc.held_lock_count = 0;
            tc.local_count = 0;
            ScRefOrigin init_o = sc_thread_expr(&tc, d->global.init, SIZE_MAX);
            sc_emit_escape_error(&tc, init_o, d->span, false, "a global initializer");
        }
    }

    /* Pass 3: Validate function lock contracts (main(), declared mutexes) */
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_FUNC) continue;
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
                    for (size_t gi = 0; gi < tc.global_count; ++gi) {
                        if (callee->reads[gi] && !caller->reads[gi]) {
                            caller->reads[gi] = 1;
                            changed = true;
                        }
                        if (callee->writes[gi] && !caller->writes[gi]) {
                            caller->writes[gi] = 1;
                            changed = true;
                        }
                    }
                }
            }
        }

        /* Aggregate globals accessed by address-taken functions for indirect calls */
        for (size_t fi = 0; fi < tc.func_count; ++fi) {
            if (!tc.funcs[fi].address_taken) continue;
            for (size_t gi = 0; gi < tc.global_count; ++gi) {
                if (tc.funcs[fi].reads[gi]) tc.globals[gi].accessed_by_addr_taken = true;
                if (tc.funcs[fi].writes[gi]) tc.globals[gi].written_by_addr_taken = true;
            }
        }
    }

    /* Pass 5: Check all function bodies */
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_FUNC || d->func.body == nullptr) continue;

        tc.held_locks = d->func.requires_locks;
        tc.held_lock_count = d->func.requires_lock_count;
        tc.local_count = 0;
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
    free(tc.funcs);
    free(tc.globals);
    free(tc.locals);
    return !sc_diag_has_errors(diag);
}
