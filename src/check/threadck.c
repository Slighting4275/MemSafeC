#include "check/check.h"

/*
 * Concurrency Safety Checker (Q14: Send, Sync, and [[sc::guarded_by]])
 *
 * - Structurally auto-derives Send and Sync:
 *     - Primitives & enums: Send + Sync
 *     - [[sc::cell]] (interior-mutable) structs: Send (if fields Send), NEVER Sync
 * - Requires all `const` globals to be Sync (prevents `static const Cell` data races)
 * - Enforces `[[sc::guarded_by(mtx)]]` on globals: accessing a guarded global outside
 *   `__unsafe` requires an enclosing `[[sc::requires_lock(mtx)]]` function.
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
        case SC_TY_ENUM:
        case SC_TY_NULLPTR:
            return true;
        case SC_TY_STRUCT: {
            if (ty->record->is_interior_mutable) {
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
            return sc_type_is_sync(diag, span, ty->slice.elem, records);
        case SC_TY_PTR:
            return sc_type_is_sync(diag, span, ty->ptr.inner, records);
        default:
            return true;
    }
}

static bool sc_type_is_sync(ScDiagEngine *diag, ScSpan span, const ScType *ty,
                            const ScSyncRecord *records) {
    if (ty == nullptr) return true;
    if (!sc_recursion_enter(diag, span)) return false;
    bool result = sc_type_is_sync_impl(diag, span, ty, records);
    sc_recursion_leave(diag);
    return result;
}

typedef struct ScGuardedGlobal {
    ScSymId var_name;
    ScSymId mutex_name;
} ScGuardedGlobal;

typedef struct ScThreadCtx {
    ScDiagEngine *diag;
    ScGuardedGlobal guarded[64];
    size_t guarded_count;
    ScSymId held_lock;
    bool in_unsafe;
} ScThreadCtx;

static void sc_thread_expr(ScThreadCtx *tc, const ScExpr *e) {
    if (e == nullptr) return;
    switch (e->kind) {
        case SC_EXPR_IDENT:
            if (!tc->in_unsafe) {
                for (size_t i = 0; i < tc->guarded_count; ++i) {
                    if (tc->guarded[i].var_name == e->ident &&
                        tc->guarded[i].mutex_name != tc->held_lock) {
                        sc_diag_emit(tc->diag, SC_DIAG_ERROR, "SC0703", e->span,
                                     "access to [[sc::guarded_by]] variable requires holding its mutex",
                                     nullptr, 0,
                                     "variable is protected by a mutex that is not held in this function",
                                     "annotate the function with [[sc::requires_lock(...)]] or acquire the lock");
                    }
                }
            }
            break;
        case SC_EXPR_UNARY: sc_thread_expr(tc, e->unary.operand); break;
        case SC_EXPR_BINARY:
            sc_thread_expr(tc, e->binary.lhs);
            sc_thread_expr(tc, e->binary.rhs);
            break;
        case SC_EXPR_CALL:
            sc_thread_expr(tc, e->call.callee);
            for (size_t i = 0; i < e->call.arg_count; ++i) sc_thread_expr(tc, e->call.args[i]);
            break;
        case SC_EXPR_MEMBER: sc_thread_expr(tc, e->member.base); break;
        case SC_EXPR_INDEX:
            sc_thread_expr(tc, e->index.base);
            sc_thread_expr(tc, e->index.index);
            break;
        case SC_EXPR_SUBSLICE:
            sc_thread_expr(tc, e->subslice.base);
            sc_thread_expr(tc, e->subslice.lo);
            sc_thread_expr(tc, e->subslice.hi);
            break;
        case SC_EXPR_TAKE: sc_thread_expr(tc, e->take.place); break;
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST: sc_thread_expr(tc, e->cast.expr); break;
        case SC_EXPR_INIT_LIST:
            for (size_t i = 0; i < e->init_list.count; ++i) sc_thread_expr(tc, e->init_list.items[i].value);
            break;
        default: break;
    }
}

static void sc_thread_stmt(ScThreadCtx *tc, const ScStmt *s) {
    if (s == nullptr) return;
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            bool prev = tc->in_unsafe;
            if (s->block.is_unsafe) tc->in_unsafe = true;
            for (size_t i = 0; i < s->block.count; ++i) sc_thread_stmt(tc, s->block.stmts[i]);
            tc->in_unsafe = prev;
            break;
        }
        case SC_STMT_VAR: sc_thread_expr(tc, s->var.init); break;
        case SC_STMT_EXPR: sc_thread_expr(tc, s->expr.expr); break;
        case SC_STMT_IF:
            sc_thread_expr(tc, s->if_s.cond);
            sc_thread_stmt(tc, s->if_s.then_br);
            sc_thread_stmt(tc, s->if_s.else_br);
            break;
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE:
            sc_thread_expr(tc, s->while_s.cond);
            sc_thread_stmt(tc, s->while_s.body);
            break;
        case SC_STMT_FOR:
            sc_thread_stmt(tc, s->for_s.init);
            sc_thread_expr(tc, s->for_s.cond);
            sc_thread_expr(tc, s->for_s.step);
            sc_thread_stmt(tc, s->for_s.body);
            break;
        case SC_STMT_RETURN: sc_thread_expr(tc, s->ret.expr); break;
        case SC_STMT_LABEL: sc_thread_stmt(tc, s->label_s.stmt); break;
        case SC_STMT_DEFER: sc_thread_stmt(tc, s->defer_s.body); break;
        case SC_STMT_ARENA: sc_thread_stmt(tc, s->arena_s.body); break;
        case SC_STMT_SWITCH:
            sc_thread_expr(tc, s->switch_s.cond);
            for (size_t ci = 0; ci < s->switch_s.case_count; ++ci) {
                for (size_t si = 0; si < s->switch_s.cases[ci].stmt_count; ++si) {
                    sc_thread_stmt(tc, s->switch_s.cases[ci].stmts[si]);
                }
            }
            break;
        default: break;
    }
}

bool sc_check_threads(ScDiagEngine *diag, const ScSemaContext *sema, const ScTranslationUnit *tu) {
    (void)sema;
    ScThreadCtx tc = { .diag = diag };

    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_GLOBAL) continue;

        /* Q14: All const globals must be Sync (prevents static const Cell<T> data races) */
        if (d->global.is_const && !sc_type_is_sync(diag, d->span, d->global.resolved_type, nullptr)) {
            if (diag->recursion_limit_exceeded) return false;
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0702", d->span,
                         "const global variable must have a Sync type",
                         nullptr, 0,
                         "interior-mutable [[sc::cell]] types are not Sync and cannot be shared globally",
                         "use _Atomic or [[sc::guarded_by(mutex)]] for shared mutable state");
        }

        if (d->global.guarded_by != SC_SYM_NONE && tc.guarded_count < 64) {
            tc.guarded[tc.guarded_count++] = (ScGuardedGlobal){
                .var_name = d->name,
                .mutex_name = d->global.guarded_by,
            };
        }
    }

    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_FUNC && d->func.body != nullptr) {
            tc.held_lock = d->func.requires_lock;
            tc.in_unsafe = d->func.is_unsafe;
            sc_thread_stmt(&tc, d->func.body);
        }
    }

    return !sc_diag_has_errors(diag);
}
