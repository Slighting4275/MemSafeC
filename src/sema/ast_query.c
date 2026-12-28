#include "sema/ast_query.h"

#include "sema/type.h"

ScSymId sc_call_target(const ScExpr *call) {
    const ScExpr *callee = call->call.callee;
    if (callee->kind != SC_EXPR_IDENT || callee->ty == nullptr || callee->ty->kind != SC_TY_FUNC) return SC_SYM_NONE;
    return callee->ident;
}

ScBuiltinId sc_call_builtin(const ScExpr *call) {
    if (sc_call_target(call) == SC_SYM_NONE) return SC_BI_NONE;
    const ScBuiltin *row = call->call.callee->ty->func.builtin;
    return row != nullptr ? row->id : SC_BI_NONE;
}

size_t sc_operand_count(const ScExpr *e) {
    switch (e->kind) {
        case SC_EXPR_INT: case SC_EXPR_FLOAT: case SC_EXPR_BOOL: case SC_EXPR_CHAR: case SC_EXPR_STR:
        case SC_EXPR_NULLPTR: case SC_EXPR_IDENT: case SC_EXPR_TYPE_QUERY: case SC_EXPR_SIZEOF_EXPR:
        case SC_EXPR_ARENA_ALLOC: case SC_EXPR_GENERIC:
            return 0;
        case SC_EXPR_UNARY: case SC_EXPR_MEMBER: case SC_EXPR_TAKE: case SC_EXPR_CAST: case SC_EXPR_BIT_CAST:
        case SC_EXPR_DROP_FREE:
            return 1;
        case SC_EXPR_BINARY: case SC_EXPR_INDEX: return 2;
        case SC_EXPR_TERNARY: case SC_EXPR_SUBSLICE: return 3;
        case SC_EXPR_CALL: return 1 + e->call.arg_count;
        case SC_EXPR_INIT_LIST: return e->init_list.count;
    }
    return 0;
}

ScExpr *sc_operand(const ScExpr *e, size_t i) {
    switch (e->kind) {
        case SC_EXPR_INT: case SC_EXPR_FLOAT: case SC_EXPR_BOOL: case SC_EXPR_CHAR: case SC_EXPR_STR:
        case SC_EXPR_NULLPTR: case SC_EXPR_IDENT: case SC_EXPR_TYPE_QUERY: case SC_EXPR_SIZEOF_EXPR:
        case SC_EXPR_ARENA_ALLOC: case SC_EXPR_GENERIC:
            return nullptr;
        case SC_EXPR_UNARY: return e->unary.operand;
        case SC_EXPR_MEMBER: return e->member.base;
        case SC_EXPR_TAKE: return e->take.place;
        case SC_EXPR_CAST: case SC_EXPR_BIT_CAST: return e->cast.expr;
        case SC_EXPR_DROP_FREE: return e->drop_free.place;
        case SC_EXPR_BINARY: return i == 0 ? e->binary.lhs : e->binary.rhs;
        case SC_EXPR_INDEX: return i == 0 ? e->index.base : e->index.index;
        case SC_EXPR_TERNARY: return i == 0 ? e->ternary.cond : i == 1 ? e->ternary.then_expr : e->ternary.else_expr;
        case SC_EXPR_SUBSLICE: return i == 0 ? e->subslice.base : i == 1 ? e->subslice.lo : e->subslice.hi;
        case SC_EXPR_CALL: return i == 0 ? e->call.callee : e->call.args[i - 1];
        case SC_EXPR_INIT_LIST: return e->init_list.items[i].value;
    }
    return nullptr;
}

bool sc_next_part(ScStmtParts *parts, ScStmtPart *part) {
    const ScStmt *s = parts->stmt;
    size_t i = parts->next++;
    *part = (ScStmtPart){};
    switch (s->kind) {
        case SC_STMT_BREAK: case SC_STMT_CONTINUE: case SC_STMT_GOTO: case SC_STMT_ARENA_RESET:
        case SC_STMT_ARENA_FREE: case SC_STMT_STATIC_ASSERT:
            return false;
        case SC_STMT_BLOCK:
            if (i < s->block.count) part->stmt = s->block.stmts[i];
            return i < s->block.count;
        case SC_STMT_VAR: part->expr = s->var.init; return i < 1;
        case SC_STMT_EXPR: part->expr = s->expr.expr; return i < 1;
        case SC_STMT_RETURN: part->expr = s->ret.expr; return i < 1;
        case SC_STMT_LABEL: part->stmt = s->label_s.stmt; return i < 1;
        case SC_STMT_DEFER: part->stmt = s->defer_s.body; return i < 1;
        case SC_STMT_ARENA: part->stmt = s->arena_s.body; return i < 1;
        case SC_STMT_IF:
            if (i == 0) part->expr = s->if_s.cond;
            else part->stmt = i == 1 ? s->if_s.then_br : s->if_s.else_br;
            return i < 3;
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE:
            if (i == 0) part->expr = s->while_s.cond;
            else part->stmt = s->while_s.body;
            return i < 2;
        case SC_STMT_FOR:
            if (i == 0) part->stmt = s->for_s.init;
            else if (i == 3) part->stmt = s->for_s.body;
            else part->expr = i == 1 ? s->for_s.cond : s->for_s.step;
            return i < 4;
        case SC_STMT_SWITCH:
            if (i == 0) {
                part->expr = s->switch_s.cond;
                return true;
            }
            for (; parts->next_case < s->switch_s.case_count; ++parts->next_case) {
                const ScSwitchCase *c = &s->switch_s.cases[parts->next_case];
                if (i - 1 < c->stmt_count) {
                    part->stmt = c->stmts[i - 1];
                    return true;
                }
                i = 1; /* the first statement of the next case */
                parts->next = 2;
            }
            return false;
    }
    return false;
}
