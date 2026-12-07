#include "check/check.h"

#include <string.h>

/*
 * Elide bounds checks for constant array indices and canonical size_t loops.
 * A loop proof uses declaration identity. The only write to the index must
 * be the loop step, and the slice must be unmodified. Taking either address
 * anywhere in the function blocks the proof.
 */

typedef struct ScVrpFact {
    const ScVrpBinding *index;
    const ScVrpBinding *slice; /* nullptr for a constant upper bound */
    uint64_t const_upper;
} ScVrpFact;

typedef struct ScVrpCtx {
    ScDiagEngine *diag;
    const ScInterner *intern;
    ScVrpFact facts[64];
    size_t fact_count;
    bool allow_loop_facts;
} ScVrpCtx;

static bool sc_vrp_loop_bound(const ScVrpCtx *v, const ScStmt *loop, ScVrpFact *out) {
    const ScStmt *init = loop->for_s.init;
    const ScExpr *cond = loop->for_s.cond;
    const ScExpr *step = loop->for_s.step;
    if (init == nullptr || init->kind != SC_STMT_VAR || cond == nullptr || step == nullptr) return false;

    const ScType *ty = init->var.resolved_type;
    const ScExpr *zero = init->var.init;
    const ScVrpBinding *index = init->var.vrp_binding;
    if (index == nullptr || index->address_taken || index->writes != 1 ||
        ty == nullptr || ty->kind != SC_TY_PRIM || ty->prim != SC_PRIM_USIZE ||
        zero == nullptr || zero->kind != SC_EXPR_INT || zero->int_lit.val != 0) {
        return false;
    }

    if (step->kind != SC_EXPR_UNARY || step->unary.op != SC_TOK_PLUSPLUS ||
        step->unary.operand->vrp_binding != index ||
        cond->kind != SC_EXPR_BINARY || cond->binary.op != SC_TOK_LT ||
        cond->binary.lhs->vrp_binding != index) {
        return false;
    }

    const ScExpr *bound = cond->binary.rhs;
    if (bound->kind == SC_EXPR_INT) {
        *out = (ScVrpFact){ .index = index, .const_upper = bound->int_lit.val };
        return true;
    }
    if (bound->kind != SC_EXPR_MEMBER || bound->member.is_arrow ||
        strcmp(sc_intern_str(v->intern, bound->member.field), "len") != 0) {
        return false;
    }
    const ScExpr *base = bound->member.base;
    const ScVrpBinding *slice = base->vrp_binding;
    if (base->ty == nullptr || base->ty->kind != SC_TY_SLICE ||
        slice == nullptr || slice->address_taken || slice->writes != 0) {
        return false;
    }
    *out = (ScVrpFact){ .index = index, .slice = slice };
    return true;
}

static bool sc_vrp_proven_in_bounds(const ScVrpCtx *v, const ScExpr *base, const ScExpr *idx) {
    if (base == nullptr || idx == nullptr || base->ty == nullptr) {
        return false;
    }
    /* Case 1: Constant index on fixed-size array */
    if (base->ty->kind == SC_TY_ARRAY && idx->kind == SC_EXPR_INT) {
        return idx->int_lit.val < base->ty->array.len;
    }
    if (v->allow_loop_facts && idx->vrp_binding != nullptr) {
        for (size_t i = v->fact_count; i > 0; --i) {
            const ScVrpFact *fact = &v->facts[i - 1];
            if (fact->index != idx->vrp_binding) continue;
            if (fact->slice == nullptr && base->ty->kind == SC_TY_ARRAY &&
                fact->const_upper <= base->ty->array.len) {
                return true;
            }
            if (fact->slice != nullptr && base->ty->kind == SC_TY_SLICE &&
                base->vrp_binding == fact->slice) {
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
        case SC_STMT_IF:
            sc_vrp_expr(v, s->if_s.cond);
            sc_vrp_stmt(v, s->if_s.then_br);
            sc_vrp_stmt(v, s->if_s.else_br);
            break;
        case SC_STMT_DO_WHILE:
            sc_vrp_stmt(v, s->while_s.body);
            sc_vrp_expr(v, s->while_s.cond);
            break;
        case SC_STMT_WHILE:
            sc_vrp_expr(v, s->while_s.cond);
            sc_vrp_stmt(v, s->while_s.body);
            break;
        case SC_STMT_FOR: {
            sc_vrp_stmt(v, s->for_s.init);
            sc_vrp_expr(v, s->for_s.cond);
            sc_vrp_expr(v, s->for_s.step);
            size_t saved = v->fact_count;
            ScVrpFact f = {};
            if (v->allow_loop_facts && saved < sizeof v->facts / sizeof v->facts[0] &&
                sc_vrp_loop_bound(v, s, &f)) {
                v->facts[v->fact_count++] = f;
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
        case SC_STMT_DEFER: {
            bool saved = v->allow_loop_facts;
            v->allow_loop_facts = false;
            sc_vrp_stmt(v, s->defer_s.body);
            v->allow_loop_facts = saved;
            break;
        }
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

bool sc_run_vrp(ScDiagEngine *diag, const ScInterner *intern, ScTranslationUnit *tu) {
    ScVrpCtx v = { .diag = diag, .intern = intern };
    for (size_t i = 0; i < tu->decl_count; ++i) {
        ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_FUNC && d->func.body != nullptr) {
            v.fact_count = 0;
            /* An unstructured edge can enter a loop without its condition. */
            v.allow_loop_facts = !d->func.has_goto;
            sc_vrp_stmt(&v, d->func.body);
        }
    }
    return !sc_diag_has_errors(diag);
}
