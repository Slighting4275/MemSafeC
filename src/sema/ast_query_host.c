/*
 * The C API of sema/ast_query.h over the Safe C23 AST-query engine in
 * ast_query.sc. This host owns ScExpr/ScStmt/ScType pointer marshaling,
 * switch-case count buffering (stack buffer with heap fallback), and the
 * --storage/call_rules.h-verified sc_call_target, while delegating built-in
 * call classification, evaluated-operand counts/slots, and statement-part
 * cursor stepping to ast_query.sc.
 *
 * build/safec23 links this file with selfhost/ast_query_sc.o. Stage 0 links
 * ast_query.c.
 */

#include "sema/ast_query.h"

#include "sema/type.h"
#include "ast_query_sc.h" /* Generated from ast_query.sc by the bootstrap. */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static_assert((int)AQ_EXPR_INT == SC_EXPR_INT);
static_assert((int)AQ_EXPR_FLOAT == SC_EXPR_FLOAT);
static_assert((int)AQ_EXPR_BOOL == SC_EXPR_BOOL);
static_assert((int)AQ_EXPR_CHAR == SC_EXPR_CHAR);
static_assert((int)AQ_EXPR_STR == SC_EXPR_STR);
static_assert((int)AQ_EXPR_NULLPTR == SC_EXPR_NULLPTR);
static_assert((int)AQ_EXPR_IDENT == SC_EXPR_IDENT);
static_assert((int)AQ_EXPR_UNARY == SC_EXPR_UNARY);
static_assert((int)AQ_EXPR_BINARY == SC_EXPR_BINARY);
static_assert((int)AQ_EXPR_TERNARY == SC_EXPR_TERNARY);
static_assert((int)AQ_EXPR_CALL == SC_EXPR_CALL);
static_assert((int)AQ_EXPR_MEMBER == SC_EXPR_MEMBER);
static_assert((int)AQ_EXPR_INDEX == SC_EXPR_INDEX);
static_assert((int)AQ_EXPR_SUBSLICE == SC_EXPR_SUBSLICE);
static_assert((int)AQ_EXPR_TAKE == SC_EXPR_TAKE);
static_assert((int)AQ_EXPR_BIT_CAST == SC_EXPR_BIT_CAST);
static_assert((int)AQ_EXPR_CAST == SC_EXPR_CAST);
static_assert((int)AQ_EXPR_TYPE_QUERY == SC_EXPR_TYPE_QUERY);
static_assert((int)AQ_EXPR_SIZEOF_EXPR == SC_EXPR_SIZEOF_EXPR);
static_assert((int)AQ_EXPR_INIT_LIST == SC_EXPR_INIT_LIST);
static_assert((int)AQ_EXPR_ARENA_ALLOC == SC_EXPR_ARENA_ALLOC);
static_assert((int)AQ_EXPR_DROP_FREE == SC_EXPR_DROP_FREE);
static_assert((int)AQ_EXPR_GENERIC == SC_EXPR_GENERIC);

static_assert((int)AQ_STMT_BLOCK == SC_STMT_BLOCK);
static_assert((int)AQ_STMT_VAR == SC_STMT_VAR);
static_assert((int)AQ_STMT_EXPR == SC_STMT_EXPR);
static_assert((int)AQ_STMT_IF == SC_STMT_IF);
static_assert((int)AQ_STMT_WHILE == SC_STMT_WHILE);
static_assert((int)AQ_STMT_DO_WHILE == SC_STMT_DO_WHILE);
static_assert((int)AQ_STMT_FOR == SC_STMT_FOR);
static_assert((int)AQ_STMT_RETURN == SC_STMT_RETURN);
static_assert((int)AQ_STMT_BREAK == SC_STMT_BREAK);
static_assert((int)AQ_STMT_CONTINUE == SC_STMT_CONTINUE);
static_assert((int)AQ_STMT_GOTO == SC_STMT_GOTO);
static_assert((int)AQ_STMT_LABEL == SC_STMT_LABEL);
static_assert((int)AQ_STMT_SWITCH == SC_STMT_SWITCH);
static_assert((int)AQ_STMT_DEFER == SC_STMT_DEFER);
static_assert((int)AQ_STMT_ARENA == SC_STMT_ARENA);
static_assert((int)AQ_STMT_ARENA_RESET == SC_STMT_ARENA_RESET);
static_assert((int)AQ_STMT_ARENA_FREE == SC_STMT_ARENA_FREE);
static_assert((int)AQ_STMT_STATIC_ASSERT == SC_STMT_STATIC_ASSERT);

static_assert((int)AQ_TY_ERROR == SC_TY_ERROR);
static_assert((int)AQ_TY_PRIM == SC_TY_PRIM);
static_assert((int)AQ_TY_STRUCT == SC_TY_STRUCT);
static_assert((int)AQ_TY_ENUM == SC_TY_ENUM);
static_assert((int)AQ_TY_PTR == SC_TY_PTR);
static_assert((int)AQ_TY_ARRAY == SC_TY_ARRAY);
static_assert((int)AQ_TY_SLICE == SC_TY_SLICE);
static_assert((int)AQ_TY_BITINT == SC_TY_BITINT);
static_assert((int)AQ_TY_NULLPTR == SC_TY_NULLPTR);
static_assert((int)AQ_TY_FUNC == SC_TY_FUNC);

static_assert(SC_SYM_NONE == 0U);
static_assert(sizeof(ScSymId) == sizeof(uint32_t));
static_assert((uint8_t)SC_BI_NONE == 58U);
static_assert(sizeof(ScBuiltinId) == sizeof(uint8_t));

static constexpr uint32_t AQ_HOST_NONE = 4294967295U;
static constexpr size_t AQ_STACK_CASES = 64U;

[[noreturn]] static void sc_ast_query_oom(void) {
    fputs("safec23: fatal: out of memory in ast_query engine\n", stderr);
    abort();
}

ScSymId sc_call_target(const ScExpr *call) {
    const ScExpr *callee = call->call.callee;
    if (callee->kind != SC_EXPR_IDENT || callee->ty == nullptr || callee->ty->kind != SC_TY_FUNC) return SC_SYM_NONE;
    return callee->ident;
}

ScBuiltinId sc_call_builtin(const ScExpr *call) {
    struct AqCallDesc desc = {};
    if (call != nullptr) {
        desc.has_call = true;
        desc.call_kind = (enum AqExprKind)call->kind;
        if (call->kind == SC_EXPR_CALL && call->call.callee != nullptr) {
            const ScExpr *callee = call->call.callee;
            desc.has_callee = true;
            desc.callee_kind = (enum AqExprKind)callee->kind;
            if (callee->kind == SC_EXPR_IDENT) desc.callee_ident = callee->ident;
            if (callee->ty != nullptr) {
                desc.has_callee_type = true;
                desc.callee_type_kind = (enum AqTypeKind)callee->ty->kind;
                if (callee->ty->kind == SC_TY_FUNC && callee->ty->func.builtin != nullptr) {
                    desc.has_builtin = true;
                    desc.builtin_id = (uint8_t)callee->ty->func.builtin->id;
                }
            }
        }
    }
    return (ScBuiltinId)aq_call_builtin_id(desc);
}

static struct AqExprDesc aq_expr_desc(const ScExpr *e) {
    struct AqExprDesc desc = {};
    if (e == nullptr) return desc;
    desc.kind = (enum AqExprKind)e->kind;
    desc.present = true;
    switch (e->kind) {
        case SC_EXPR_INT:
        case SC_EXPR_FLOAT:
        case SC_EXPR_BOOL:
        case SC_EXPR_CHAR:
        case SC_EXPR_STR:
        case SC_EXPR_NULLPTR:
        case SC_EXPR_IDENT:
        case SC_EXPR_TYPE_QUERY:
        case SC_EXPR_SIZEOF_EXPR:
        case SC_EXPR_ARENA_ALLOC:
            break;
        case SC_EXPR_GENERIC:
            desc.count = e->generic.count;
            break;
        case SC_EXPR_UNARY:
            desc.has_op0 = e->unary.operand != nullptr;
            break;
        case SC_EXPR_MEMBER:
            desc.has_op0 = e->member.base != nullptr;
            break;
        case SC_EXPR_TAKE:
            desc.has_op0 = e->take.place != nullptr;
            break;
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST:
            desc.has_op0 = e->cast.expr != nullptr;
            break;
        case SC_EXPR_DROP_FREE:
            desc.has_op0 = e->drop_free.place != nullptr;
            break;
        case SC_EXPR_BINARY:
            desc.has_op0 = e->binary.lhs != nullptr;
            desc.has_op1 = e->binary.rhs != nullptr;
            break;
        case SC_EXPR_INDEX:
            desc.has_op0 = e->index.base != nullptr;
            desc.has_op1 = e->index.index != nullptr;
            break;
        case SC_EXPR_TERNARY:
            desc.has_op0 = e->ternary.cond != nullptr;
            desc.has_op1 = e->ternary.then_expr != nullptr;
            desc.has_op2 = e->ternary.else_expr != nullptr;
            break;
        case SC_EXPR_SUBSLICE:
            desc.has_op0 = e->subslice.base != nullptr;
            desc.has_op1 = e->subslice.lo != nullptr;
            desc.has_op2 = e->subslice.hi != nullptr;
            break;
        case SC_EXPR_CALL:
            desc.has_op0 = e->call.callee != nullptr;
            desc.count = e->call.arg_count;
            break;
        case SC_EXPR_INIT_LIST:
            desc.count = e->init_list.count;
            break;
    }
    return desc;
}

size_t sc_operand_count(const ScExpr *e) {
    return aq_operand_count(aq_expr_desc(e));
}

ScExpr *sc_operand(const ScExpr *e, size_t i) {
    if (e == nullptr) return nullptr;
    switch (aq_operand_slot(aq_expr_desc(e), i)) {
        case AQ_OP_NONE:
            return nullptr;
        case AQ_OP_UNARY_OPERAND:
            return e->unary.operand;
        case AQ_OP_MEMBER_BASE:
            return e->member.base;
        case AQ_OP_TAKE_PLACE:
            return e->take.place;
        case AQ_OP_CAST_EXPR:
            return e->cast.expr;
        case AQ_OP_DROP_FREE_PLACE:
            return e->drop_free.place;
        case AQ_OP_BINARY_LHS:
            return e->binary.lhs;
        case AQ_OP_BINARY_RHS:
            return e->binary.rhs;
        case AQ_OP_INDEX_BASE:
            return e->index.base;
        case AQ_OP_INDEX_INDEX:
            return e->index.index;
        case AQ_OP_TERNARY_COND:
            return e->ternary.cond;
        case AQ_OP_TERNARY_THEN:
            return e->ternary.then_expr;
        case AQ_OP_TERNARY_ELSE:
            return e->ternary.else_expr;
        case AQ_OP_SUBSLICE_BASE:
            return e->subslice.base;
        case AQ_OP_SUBSLICE_LO:
            return e->subslice.lo;
        case AQ_OP_SUBSLICE_HI:
            return e->subslice.hi;
        case AQ_OP_CALL_CALLEE:
            return e->call.callee;
        case AQ_OP_CALL_ARG:
            return (e->call.args != nullptr && i > 0U && i - 1U < e->call.arg_count) ? e->call.args[i - 1U] : nullptr;
        case AQ_OP_INIT_ITEM:
            return (e->init_list.items != nullptr && i < e->init_list.count) ? e->init_list.items[i].value : nullptr;
    }
    return nullptr;
}

static struct AqStmtDesc aq_stmt_desc(const ScStmt *s) {
    struct AqStmtDesc desc = {};
    if (s == nullptr) return desc;
    desc.kind = (enum AqStmtKind)s->kind;
    desc.present = true;
    switch (s->kind) {
        case SC_STMT_BREAK:
        case SC_STMT_CONTINUE:
        case SC_STMT_GOTO:
        case SC_STMT_ARENA_RESET:
        case SC_STMT_ARENA_FREE:
        case SC_STMT_STATIC_ASSERT:
            break;
        case SC_STMT_BLOCK:
            desc.count = s->block.count;
            break;
        case SC_STMT_VAR:
            desc.has_expr0 = s->var.init != nullptr;
            break;
        case SC_STMT_EXPR:
            desc.has_expr0 = s->expr.expr != nullptr;
            break;
        case SC_STMT_RETURN:
            desc.has_expr0 = s->ret.expr != nullptr;
            break;
        case SC_STMT_LABEL:
            desc.has_stmt0 = s->label_s.stmt != nullptr;
            break;
        case SC_STMT_DEFER:
            desc.has_stmt0 = s->defer_s.body != nullptr;
            break;
        case SC_STMT_ARENA:
            desc.has_stmt0 = s->arena_s.body != nullptr;
            break;
        case SC_STMT_IF:
            desc.has_expr0 = s->if_s.cond != nullptr;
            desc.has_stmt0 = s->if_s.then_br != nullptr;
            desc.has_stmt1 = s->if_s.else_br != nullptr;
            break;
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE:
            desc.has_expr0 = s->while_s.cond != nullptr;
            desc.has_stmt0 = s->while_s.body != nullptr;
            break;
        case SC_STMT_FOR:
            desc.has_stmt0 = s->for_s.init != nullptr;
            desc.has_expr0 = s->for_s.cond != nullptr;
            desc.has_expr1 = s->for_s.step != nullptr;
            desc.has_stmt1 = s->for_s.body != nullptr;
            break;
        case SC_STMT_SWITCH:
            desc.has_expr0 = s->switch_s.cond != nullptr;
            desc.count = s->switch_s.cases != nullptr ? s->switch_s.case_count : 0U;
            break;
    }
    return desc;
}

bool sc_next_part(ScStmtParts *parts, ScStmtPart *part) {
    if (parts == nullptr || part == nullptr) return false;
    *part = (ScStmtPart){};
    const ScStmt *s = parts->stmt;
    if (s == nullptr) return false;

    const struct AqStmtDesc desc = aq_stmt_desc(s);
    const struct AqPartCursor cur = { .next = parts->next, .next_case = parts->next_case };

    uint32_t stack_counts[AQ_STACK_CASES];
    uint32_t *heap_counts = nullptr;
    const uint32_t *counts_ptr = stack_counts;
    size_t counts_len = 0U;

    if (s->kind == SC_STMT_SWITCH && desc.count > 0U) {
        counts_len = desc.count;
        if (counts_len >= (size_t)AQ_HOST_NONE) sc_ast_query_oom();
        uint32_t *dst = stack_counts;
        if (counts_len > AQ_STACK_CASES) {
            if (counts_len > ((size_t)0U - (size_t)1U) / sizeof(uint32_t)) sc_ast_query_oom();
            heap_counts = malloc(counts_len * sizeof(uint32_t));
            if (heap_counts == nullptr) sc_ast_query_oom();
            dst = heap_counts;
        }
        for (size_t c = 0U; c < counts_len; ++c) {
            const size_t n = s->switch_s.cases[c].stmt_count;
            if (n > (size_t)AQ_HOST_NONE) {
                free(heap_counts);
                sc_ast_query_oom();
            }
            dst[c] = (uint32_t)n;
        }
        counts_ptr = dst;
    }

    const sc_slice_c_uint32_t case_counts = { .ptr = counts_ptr, .len = counts_len };
    const struct AqPartStep step = aq_next_part(desc, case_counts, cur);
    free(heap_counts);

    parts->next = step.next_cursor.next;
    parts->next_case = step.next_cursor.next_case;
    if (!step.has_part) return false;

    switch (step.slot) {
        case AQ_PART_NONE:
            break;
        case AQ_PART_BLOCK_STMT:
            if (s->block.stmts != nullptr && step.stmt_idx < s->block.count) {
                part->stmt = s->block.stmts[step.stmt_idx];
            }
            break;
        case AQ_PART_VAR_INIT:
            part->expr = s->var.init;
            break;
        case AQ_PART_EXPR_EXPR:
            part->expr = s->expr.expr;
            break;
        case AQ_PART_RETURN_EXPR:
            part->expr = s->ret.expr;
            break;
        case AQ_PART_LABEL_STMT:
            part->stmt = s->label_s.stmt;
            break;
        case AQ_PART_DEFER_BODY:
            part->stmt = s->defer_s.body;
            break;
        case AQ_PART_ARENA_BODY:
            part->stmt = s->arena_s.body;
            break;
        case AQ_PART_IF_COND:
            part->expr = s->if_s.cond;
            break;
        case AQ_PART_IF_THEN:
            part->stmt = s->if_s.then_br;
            break;
        case AQ_PART_IF_ELSE:
            part->stmt = s->if_s.else_br;
            break;
        case AQ_PART_WHILE_COND:
            part->expr = s->while_s.cond;
            break;
        case AQ_PART_WHILE_BODY:
            part->stmt = s->while_s.body;
            break;
        case AQ_PART_FOR_INIT:
            part->stmt = s->for_s.init;
            break;
        case AQ_PART_FOR_COND:
            part->expr = s->for_s.cond;
            break;
        case AQ_PART_FOR_STEP:
            part->expr = s->for_s.step;
            break;
        case AQ_PART_FOR_BODY:
            part->stmt = s->for_s.body;
            break;
        case AQ_PART_SWITCH_COND:
            part->expr = s->switch_s.cond;
            break;
        case AQ_PART_SWITCH_CASE_STMT:
            if (s->switch_s.cases != nullptr && step.case_idx < s->switch_s.case_count) {
                const ScSwitchCase *sc = &s->switch_s.cases[step.case_idx];
                if (sc->stmts != nullptr && step.stmt_idx < sc->stmt_count) {
                    part->stmt = sc->stmts[step.stmt_idx];
                }
            }
            break;
    }
    return true;
}
