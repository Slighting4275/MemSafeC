#include "check/check.h"

#include <string.h>

/*
 * Interval & Symbolic Value Range Propagation (VRP) Bounds-Check Eliminator
 *
 * Proves 0 <= idx < len statically for:
 *   1. Constant array indices: `arr[k]` where `0 <= k < N` -> elides check;
 *      `k >= N` -> compile-time error SC0601!
 *   2. Symbolic loop/branch upper bounds:
 *      - `for (size_t i = 0; i < s.len; ++i)` -> `i` bounded by `s.len`
 *      - `for (size_t i = 0; i < N; ++i)`     -> `i` bounded by constant `N`
 *      - `if (i < s.len)` / `if (i < N)`      -> `i` bounded in `then` branch
 *   Marks proven safe `SC_EXPR_INDEX` nodes with `bounds_elided = true` so
 *   codegen emits zero-overhead direct indexing with no runtime trap.
 */

typedef struct ScVrpFact {
    ScSymId var;
    bool is_const_upper;
    uint64_t const_upper; /* var < const_upper */
    ScSymId slice_var;    /* var < slice_var.len */
} ScVrpFact;

typedef struct ScVrpCtx {
    ScDiagEngine *diag;
    ScVrpFact facts[64];
    size_t fact_count;
} ScVrpCtx;

static void sc_vrp_push(ScVrpCtx *v, ScVrpFact f) {
    if (v->fact_count < 64) {
        v->facts[v->fact_count++] = f;
    }
}

/* Match `var < N` or `var < slice.len` */
static bool sc_vrp_match_lt_bound(const ScExpr *cond, ScVrpFact *out) {
    if (cond == nullptr || cond->kind != SC_EXPR_BINARY || cond->binary.op != SC_TOK_LT) {
        return false;
    }
    const ScExpr *lhs = cond->binary.lhs;
    const ScExpr *rhs = cond->binary.rhs;
    if (lhs->kind != SC_EXPR_IDENT) {
        return false;
    }
    if (rhs->kind == SC_EXPR_INT) {
        *out = (ScVrpFact){
            .var = lhs->ident,
            .is_const_upper = true,
            .const_upper = rhs->int_lit.val,
        };
        return true;
    }
    if (rhs->kind == SC_EXPR_MEMBER && !rhs->member.is_arrow &&
        rhs->member.base->kind == SC_EXPR_IDENT &&
        rhs->member.base->ty != nullptr &&
        rhs->member.base->ty->kind == SC_TY_SLICE) {
        *out = (ScVrpFact){
            .var = lhs->ident,
            .is_const_upper = false,
            .slice_var = rhs->member.base->ident,
        };
        return true;
    }
    return false;
}

static bool sc_vrp_proven_in_bounds(const ScVrpCtx *v, const ScExpr *base, const ScExpr *idx) {
    if (base == nullptr || idx == nullptr || base->ty == nullptr) {
        return false;
    }
    /* Case 1: Constant index on fixed-size array */
    if (base->ty->kind == SC_TY_ARRAY && idx->kind == SC_EXPR_INT) {
        return idx->int_lit.val < base->ty->array.len;
    }
    /* Case 2: Symbolic upper-bound fact on variable `idx` */
    if (idx->kind == SC_EXPR_IDENT) {
        for (size_t i = v->fact_count; i > 0; --i) {
            const ScVrpFact *f = &v->facts[i - 1];
            if (f->var != idx->ident) continue;
            if (f->is_const_upper && base->ty->kind == SC_TY_ARRAY &&
                f->const_upper <= base->ty->array.len) {
                return true;
            }
            if (!f->is_const_upper && base->ty->kind == SC_TY_SLICE &&
                base->kind == SC_EXPR_IDENT && base->ident == f->slice_var) {
                return true;
            }
        }
    }
    return false;
}

static void sc_vrp_expr(ScVrpCtx *v, ScExpr *e) {
    if (e == nullptr) return;
    switch (e->kind) {
        case SC_EXPR_UNARY:
            sc_vrp_expr(v, e->unary.operand);
            break;
        case SC_EXPR_BINARY:
            sc_vrp_expr(v, e->binary.lhs);
            sc_vrp_expr(v, e->binary.rhs);
            break;
        case SC_EXPR_CALL:
            sc_vrp_expr(v, e->call.callee);
            for (size_t i = 0; i < e->call.arg_count; ++i) {
                sc_vrp_expr(v, e->call.args[i]);
            }
            break;
        case SC_EXPR_MEMBER:
            sc_vrp_expr(v, e->member.base);
            break;
        case SC_EXPR_INDEX:
            sc_vrp_expr(v, e->index.base);
            sc_vrp_expr(v, e->index.index);
            if (e->index.base->ty != nullptr && e->index.base->ty->kind == SC_TY_ARRAY &&
                e->index.index->kind == SC_EXPR_INT &&
                e->index.index->int_lit.val >= e->index.base->ty->array.len) {
                sc_diag_error(v->diag, "SC0601", e->span,
                              "array index is statically out of bounds");
            } else if (sc_vrp_proven_in_bounds(v, e->index.base, e->index.index)) {
                e->index.bounds_elided = true;
            }
            break;
        case SC_EXPR_SUBSLICE:
            sc_vrp_expr(v, e->subslice.base);
            sc_vrp_expr(v, e->subslice.lo);
            sc_vrp_expr(v, e->subslice.hi);
            if (e->subslice.base->ty != nullptr && e->subslice.base->ty->kind == SC_TY_ARRAY &&
                e->subslice.lo->kind == SC_EXPR_INT && e->subslice.hi->kind == SC_EXPR_INT) {
                uint64_t lo = e->subslice.lo->int_lit.val;
                uint64_t hi = e->subslice.hi->int_lit.val;
                if (lo > hi || hi > e->subslice.base->ty->array.len) {
                    sc_diag_error(v->diag, "SC0601", e->span,
                                  "sub-slice range is statically out of bounds");
                }
            }
            break;
        case SC_EXPR_TAKE:
            sc_vrp_expr(v, e->take.place);
            break;
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST:
            sc_vrp_expr(v, e->cast.expr);
            break;
        case SC_EXPR_INIT_LIST:
            for (size_t i = 0; i < e->init_list.count; ++i) {
                sc_vrp_expr(v, e->init_list.items[i].value);
            }
            break;
        default:
            break;
    }
}

static void sc_vrp_stmt(ScVrpCtx *v, ScStmt *s) {
    if (s == nullptr) return;
    switch (s->kind) {
        case SC_STMT_BLOCK:
            for (size_t i = 0; i < s->block.count; ++i) {
                sc_vrp_stmt(v, s->block.stmts[i]);
            }
            break;
        case SC_STMT_VAR:
            sc_vrp_expr(v, s->var.init);
            break;
        case SC_STMT_EXPR:
            sc_vrp_expr(v, s->expr.expr);
            break;
        case SC_STMT_IF: {
            sc_vrp_expr(v, s->if_s.cond);
            size_t saved = v->fact_count;
            ScVrpFact f = {};
            if (sc_vrp_match_lt_bound(s->if_s.cond, &f)) {
                sc_vrp_push(v, f);
            }
            sc_vrp_stmt(v, s->if_s.then_br);
            v->fact_count = saved;
            sc_vrp_stmt(v, s->if_s.else_br);
            break;
        }
        case SC_STMT_DO_WHILE:
            sc_vrp_stmt(v, s->while_s.body);
            sc_vrp_expr(v, s->while_s.cond);
            break;
        case SC_STMT_WHILE: {
            sc_vrp_expr(v, s->while_s.cond);
            size_t saved = v->fact_count;
            ScVrpFact f = {};
            if (sc_vrp_match_lt_bound(s->while_s.cond, &f)) {
                sc_vrp_push(v, f);
            }
            sc_vrp_stmt(v, s->while_s.body);
            v->fact_count = saved;
            break;
        }
        case SC_STMT_FOR: {
            sc_vrp_stmt(v, s->for_s.init);
            sc_vrp_expr(v, s->for_s.cond);
            sc_vrp_expr(v, s->for_s.step);
            size_t saved = v->fact_count;
            ScVrpFact f = {};
            if (sc_vrp_match_lt_bound(s->for_s.cond, &f)) {
                sc_vrp_push(v, f);
            }
            sc_vrp_stmt(v, s->for_s.body);
            v->fact_count = saved;
            break;
        }
        case SC_STMT_RETURN:
            sc_vrp_expr(v, s->ret.expr);
            break;
        case SC_STMT_LABEL:
            sc_vrp_stmt(v, s->label_s.stmt);
            break;
        case SC_STMT_DEFER:
            sc_vrp_stmt(v, s->defer_s.body);
            break;
        case SC_STMT_ARENA:
            sc_vrp_stmt(v, s->arena_s.body);
            break;
        case SC_STMT_SWITCH:
            sc_vrp_expr(v, s->switch_s.cond);
            for (size_t ci = 0; ci < s->switch_s.case_count; ++ci) {
                for (size_t si = 0; si < s->switch_s.cases[ci].stmt_count; ++si) {
                    sc_vrp_stmt(v, s->switch_s.cases[ci].stmts[si]);
                }
            }
            break;
        default:
            break;
    }
}

bool sc_run_vrp(ScDiagEngine *diag, ScTranslationUnit *tu) {
    ScVrpCtx v = { .diag = diag };
    for (size_t i = 0; i < tu->decl_count; ++i) {
        ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_FUNC && d->func.body != nullptr) {
            v.fact_count = 0;
            sc_vrp_stmt(&v, d->func.body);
        }
    }
    return !sc_diag_has_errors(diag);
}
