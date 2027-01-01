/*
 * Pure syntax-tree query and statement-part cursor engine.
 *
 * The bootstrap emits this unit with `emit-c --lib`; ast_query_host.c owns
 * ScExpr/ScStmt/ScType pointer marshaling, switch-case buffer management, the
 * verbatim --storage/call_rules.h-verified sc_call_target, and the C API in
 * sema/ast_query.h.
 *
 * Stage 0 links src/sema/ast_query.c instead, which build/safec23 does not link.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t AQ_NONE = 4294967295U;
static constexpr uint32_t AQ_SYM_NONE = 0U;
static constexpr uint8_t AQ_BUILTIN_NONE = 58U;

/* Same values as ScExprKind in front/ast.h; ast_query_host.c checks that. */
enum AqExprKind : uint8_t {
    AQ_EXPR_INT = 0,
    AQ_EXPR_FLOAT = 1,
    AQ_EXPR_BOOL = 2,
    AQ_EXPR_CHAR = 3,
    AQ_EXPR_STR = 4,
    AQ_EXPR_NULLPTR = 5,
    AQ_EXPR_IDENT = 6,
    AQ_EXPR_UNARY = 7,
    AQ_EXPR_BINARY = 8,
    AQ_EXPR_TERNARY = 9,
    AQ_EXPR_CALL = 10,
    AQ_EXPR_MEMBER = 11,
    AQ_EXPR_INDEX = 12,
    AQ_EXPR_SUBSLICE = 13,
    AQ_EXPR_TAKE = 14,
    AQ_EXPR_BIT_CAST = 15,
    AQ_EXPR_CAST = 16,
    AQ_EXPR_TYPE_QUERY = 17,
    AQ_EXPR_SIZEOF_EXPR = 18,
    AQ_EXPR_INIT_LIST = 19,
    AQ_EXPR_ARENA_ALLOC = 20,
    AQ_EXPR_DROP_FREE = 21,
    AQ_EXPR_GENERIC = 22,
};

/* Same values as ScStmtKind in front/ast.h; ast_query_host.c checks that. */
enum AqStmtKind : uint8_t {
    AQ_STMT_BLOCK = 0,
    AQ_STMT_VAR = 1,
    AQ_STMT_EXPR = 2,
    AQ_STMT_IF = 3,
    AQ_STMT_WHILE = 4,
    AQ_STMT_DO_WHILE = 5,
    AQ_STMT_FOR = 6,
    AQ_STMT_RETURN = 7,
    AQ_STMT_BREAK = 8,
    AQ_STMT_CONTINUE = 9,
    AQ_STMT_GOTO = 10,
    AQ_STMT_LABEL = 11,
    AQ_STMT_SWITCH = 12,
    AQ_STMT_DEFER = 13,
    AQ_STMT_ARENA = 14,
    AQ_STMT_ARENA_RESET = 15,
    AQ_STMT_ARENA_FREE = 16,
    AQ_STMT_STATIC_ASSERT = 17,
};

/* Same values as ScTypeKind in sema/type.h; ast_query_host.c checks that. */
enum AqTypeKind : uint8_t {
    AQ_TY_ERROR = 0,
    AQ_TY_PRIM = 1,
    AQ_TY_STRUCT = 2,
    AQ_TY_ENUM = 3,
    AQ_TY_PTR = 4,
    AQ_TY_ARRAY = 5,
    AQ_TY_SLICE = 6,
    AQ_TY_BITINT = 7,
    AQ_TY_NULLPTR = 8,
    AQ_TY_FUNC = 9,
};

enum AqOperandSlot : uint8_t {
    AQ_OP_NONE = 0,
    AQ_OP_UNARY_OPERAND = 1,
    AQ_OP_MEMBER_BASE = 2,
    AQ_OP_TAKE_PLACE = 3,
    AQ_OP_CAST_EXPR = 4,
    AQ_OP_DROP_FREE_PLACE = 5,
    AQ_OP_BINARY_LHS = 6,
    AQ_OP_BINARY_RHS = 7,
    AQ_OP_INDEX_BASE = 8,
    AQ_OP_INDEX_INDEX = 9,
    AQ_OP_TERNARY_COND = 10,
    AQ_OP_TERNARY_THEN = 11,
    AQ_OP_TERNARY_ELSE = 12,
    AQ_OP_SUBSLICE_BASE = 13,
    AQ_OP_SUBSLICE_LO = 14,
    AQ_OP_SUBSLICE_HI = 15,
    AQ_OP_CALL_CALLEE = 16,
    AQ_OP_CALL_ARG = 17,
    AQ_OP_INIT_ITEM = 18,
};

enum AqPartSlot : uint8_t {
    AQ_PART_NONE = 0,
    AQ_PART_BLOCK_STMT = 1,
    AQ_PART_VAR_INIT = 2,
    AQ_PART_EXPR_EXPR = 3,
    AQ_PART_RETURN_EXPR = 4,
    AQ_PART_LABEL_STMT = 5,
    AQ_PART_DEFER_BODY = 6,
    AQ_PART_ARENA_BODY = 7,
    AQ_PART_IF_COND = 8,
    AQ_PART_IF_THEN = 9,
    AQ_PART_IF_ELSE = 10,
    AQ_PART_WHILE_COND = 11,
    AQ_PART_WHILE_BODY = 12,
    AQ_PART_FOR_INIT = 13,
    AQ_PART_FOR_COND = 14,
    AQ_PART_FOR_STEP = 15,
    AQ_PART_FOR_BODY = 16,
    AQ_PART_SWITCH_COND = 17,
    AQ_PART_SWITCH_CASE_STMT = 18,
};

struct AqCallDesc {
    bool has_call;
    enum AqExprKind call_kind;
    bool has_callee;
    enum AqExprKind callee_kind;
    bool has_callee_type;
    enum AqTypeKind callee_type_kind;
    uint32_t callee_ident;
    bool has_builtin;
    uint8_t builtin_id;
};

struct AqExprDesc {
    enum AqExprKind kind;
    bool present;
    bool has_op0;
    bool has_op1;
    bool has_op2;
    size_t count;
};

struct AqStmtDesc {
    enum AqStmtKind kind;
    bool present;
    bool has_expr0;
    bool has_expr1;
    bool has_stmt0;
    bool has_stmt1;
    size_t count;
};

struct AqSwitchCase {
    uint32_t stmt_count;
};

struct AqPartCursor {
    size_t next;
    size_t next_case;
};

struct AqPartStep {
    bool has_part;
    enum AqPartSlot slot;
    uint32_t case_idx;
    size_t stmt_idx;
    struct AqPartCursor next_cursor;
};

static bool aq_is_direct_call(struct AqCallDesc desc) {
    if (!desc.has_call || desc.call_kind != AQ_EXPR_CALL) return false;
    if (!desc.has_callee || desc.callee_kind != AQ_EXPR_IDENT) return false;
    if (!desc.has_callee_type || desc.callee_type_kind != AQ_TY_FUNC) return false;
    return desc.callee_ident != AQ_SYM_NONE;
}

uint32_t aq_call_target_sym(struct AqCallDesc desc) {
    if (!aq_is_direct_call(desc)) return AQ_SYM_NONE;
    return desc.callee_ident;
}

uint8_t aq_call_builtin_id(struct AqCallDesc desc) {
    if (!aq_is_direct_call(desc)) return AQ_BUILTIN_NONE;
    if (!desc.has_builtin || desc.builtin_id >= AQ_BUILTIN_NONE) return AQ_BUILTIN_NONE;
    return desc.builtin_id;
}

size_t aq_operand_count(struct AqExprDesc desc) {
    if (!desc.present) return 0U;
    switch (desc.kind) {
        case AQ_EXPR_INT:
        case AQ_EXPR_FLOAT:
        case AQ_EXPR_BOOL:
        case AQ_EXPR_CHAR:
        case AQ_EXPR_STR:
        case AQ_EXPR_NULLPTR:
        case AQ_EXPR_IDENT:
        case AQ_EXPR_TYPE_QUERY:
        case AQ_EXPR_SIZEOF_EXPR:
        case AQ_EXPR_ARENA_ALLOC:
        case AQ_EXPR_GENERIC:
            return 0U;
        case AQ_EXPR_UNARY:
        case AQ_EXPR_MEMBER:
        case AQ_EXPR_TAKE:
        case AQ_EXPR_CAST:
        case AQ_EXPR_BIT_CAST:
        case AQ_EXPR_DROP_FREE:
            return 1U;
        case AQ_EXPR_BINARY:
        case AQ_EXPR_INDEX:
            return 2U;
        case AQ_EXPR_TERNARY:
        case AQ_EXPR_SUBSLICE:
            return 3U;
        case AQ_EXPR_CALL: {
            const size_t max_size = (size_t)0U - (size_t)1U;
            return desc.count < max_size ? 1U + desc.count : max_size;
        }
        case AQ_EXPR_INIT_LIST:
            return desc.count;
    }
    return 0U;
}

enum AqOperandSlot aq_operand_slot(struct AqExprDesc desc, size_t idx) {
    if (!desc.present) return AQ_OP_NONE;
    if (idx >= aq_operand_count(desc)) return AQ_OP_NONE;
    switch (desc.kind) {
        case AQ_EXPR_INT:
        case AQ_EXPR_FLOAT:
        case AQ_EXPR_BOOL:
        case AQ_EXPR_CHAR:
        case AQ_EXPR_STR:
        case AQ_EXPR_NULLPTR:
        case AQ_EXPR_IDENT:
        case AQ_EXPR_TYPE_QUERY:
        case AQ_EXPR_SIZEOF_EXPR:
        case AQ_EXPR_ARENA_ALLOC:
        case AQ_EXPR_GENERIC:
            return AQ_OP_NONE;
        case AQ_EXPR_UNARY:
            return desc.has_op0 ? AQ_OP_UNARY_OPERAND : AQ_OP_NONE;
        case AQ_EXPR_MEMBER:
            return desc.has_op0 ? AQ_OP_MEMBER_BASE : AQ_OP_NONE;
        case AQ_EXPR_TAKE:
            return desc.has_op0 ? AQ_OP_TAKE_PLACE : AQ_OP_NONE;
        case AQ_EXPR_CAST:
        case AQ_EXPR_BIT_CAST:
            return desc.has_op0 ? AQ_OP_CAST_EXPR : AQ_OP_NONE;
        case AQ_EXPR_DROP_FREE:
            return desc.has_op0 ? AQ_OP_DROP_FREE_PLACE : AQ_OP_NONE;
        case AQ_EXPR_BINARY:
            if (idx == 0U) return desc.has_op0 ? AQ_OP_BINARY_LHS : AQ_OP_NONE;
            return desc.has_op1 ? AQ_OP_BINARY_RHS : AQ_OP_NONE;
        case AQ_EXPR_INDEX:
            if (idx == 0U) return desc.has_op0 ? AQ_OP_INDEX_BASE : AQ_OP_NONE;
            return desc.has_op1 ? AQ_OP_INDEX_INDEX : AQ_OP_NONE;
        case AQ_EXPR_TERNARY:
            if (idx == 0U) return desc.has_op0 ? AQ_OP_TERNARY_COND : AQ_OP_NONE;
            if (idx == 1U) return desc.has_op1 ? AQ_OP_TERNARY_THEN : AQ_OP_NONE;
            return desc.has_op2 ? AQ_OP_TERNARY_ELSE : AQ_OP_NONE;
        case AQ_EXPR_SUBSLICE:
            if (idx == 0U) return desc.has_op0 ? AQ_OP_SUBSLICE_BASE : AQ_OP_NONE;
            if (idx == 1U) return desc.has_op1 ? AQ_OP_SUBSLICE_LO : AQ_OP_NONE;
            return desc.has_op2 ? AQ_OP_SUBSLICE_HI : AQ_OP_NONE;
        case AQ_EXPR_CALL:
            if (idx == 0U) return desc.has_op0 ? AQ_OP_CALL_CALLEE : AQ_OP_NONE;
            return AQ_OP_CALL_ARG;
        case AQ_EXPR_INIT_LIST:
            return AQ_OP_INIT_ITEM;
    }
    return AQ_OP_NONE;
}

size_t aq_fill_operand_slots(struct AqExprDesc desc, enum AqOperandSlot[_Slice] out) {
    const size_t n = aq_operand_count(desc);
    for (size_t i = 0U; i < n; ++i) {
        out[i] = aq_operand_slot(desc, i);
    }
    return n;
}

struct AqPartStep aq_next_part(struct AqStmtDesc desc, const uint32_t[_Slice] switch_case_counts,
                               struct AqPartCursor cursor) {
    struct AqPartStep step = {
        .has_part = false,
        .slot = AQ_PART_NONE,
        .case_idx = AQ_NONE,
        .stmt_idx = 0U,
        .next_cursor = cursor,
    };
    if (!desc.present) return step;

    const size_t i = cursor.next;
    const size_t next_val = cursor.next + 1U;
    step.next_cursor.next = next_val;

    switch (desc.kind) {
        case AQ_STMT_BREAK:
        case AQ_STMT_CONTINUE:
        case AQ_STMT_GOTO:
        case AQ_STMT_ARENA_RESET:
        case AQ_STMT_ARENA_FREE:
        case AQ_STMT_STATIC_ASSERT:
            return step;
        case AQ_STMT_BLOCK:
            if (i < desc.count) {
                step.has_part = true;
                step.slot = AQ_PART_BLOCK_STMT;
                step.stmt_idx = i;
            }
            return step;
        case AQ_STMT_VAR:
            if (i < 1U) {
                step.has_part = true;
                step.slot = desc.has_expr0 ? AQ_PART_VAR_INIT : AQ_PART_NONE;
            }
            return step;
        case AQ_STMT_EXPR:
            if (i < 1U) {
                step.has_part = true;
                step.slot = desc.has_expr0 ? AQ_PART_EXPR_EXPR : AQ_PART_NONE;
            }
            return step;
        case AQ_STMT_RETURN:
            if (i < 1U) {
                step.has_part = true;
                step.slot = desc.has_expr0 ? AQ_PART_RETURN_EXPR : AQ_PART_NONE;
            }
            return step;
        case AQ_STMT_LABEL:
            if (i < 1U) {
                step.has_part = true;
                step.slot = desc.has_stmt0 ? AQ_PART_LABEL_STMT : AQ_PART_NONE;
            }
            return step;
        case AQ_STMT_DEFER:
            if (i < 1U) {
                step.has_part = true;
                step.slot = desc.has_stmt0 ? AQ_PART_DEFER_BODY : AQ_PART_NONE;
            }
            return step;
        case AQ_STMT_ARENA:
            if (i < 1U) {
                step.has_part = true;
                step.slot = desc.has_stmt0 ? AQ_PART_ARENA_BODY : AQ_PART_NONE;
            }
            return step;
        case AQ_STMT_IF:
            if (i == 0U) {
                step.has_part = true;
                step.slot = desc.has_expr0 ? AQ_PART_IF_COND : AQ_PART_NONE;
            } else if (i == 1U) {
                step.has_part = true;
                step.slot = desc.has_stmt0 ? AQ_PART_IF_THEN : AQ_PART_NONE;
            } else if (i == 2U) {
                step.has_part = true;
                step.slot = desc.has_stmt1 ? AQ_PART_IF_ELSE : AQ_PART_NONE;
            }
            return step;
        case AQ_STMT_WHILE:
        case AQ_STMT_DO_WHILE:
            if (i == 0U) {
                step.has_part = true;
                step.slot = desc.has_expr0 ? AQ_PART_WHILE_COND : AQ_PART_NONE;
            } else if (i == 1U) {
                step.has_part = true;
                step.slot = desc.has_stmt0 ? AQ_PART_WHILE_BODY : AQ_PART_NONE;
            }
            return step;
        case AQ_STMT_FOR:
            if (i == 0U) {
                step.has_part = true;
                step.slot = desc.has_stmt0 ? AQ_PART_FOR_INIT : AQ_PART_NONE;
            } else if (i == 1U) {
                step.has_part = true;
                step.slot = desc.has_expr0 ? AQ_PART_FOR_COND : AQ_PART_NONE;
            } else if (i == 2U) {
                step.has_part = true;
                step.slot = desc.has_expr1 ? AQ_PART_FOR_STEP : AQ_PART_NONE;
            } else if (i == 3U) {
                step.has_part = true;
                step.slot = desc.has_stmt1 ? AQ_PART_FOR_BODY : AQ_PART_NONE;
            }
            return step;
        case AQ_STMT_SWITCH: {
            if (i == 0U) {
                step.has_part = true;
                step.slot = desc.has_expr0 ? AQ_PART_SWITCH_COND : AQ_PART_NONE;
                return step;
            }
            size_t cur_i = i;
            size_t cur_next = next_val;
            size_t cur_case = cursor.next_case;
            while (cur_case < desc.count) {
                const uint32_t c_count = switch_case_counts[cur_case];
                if (cur_i - 1U < (size_t)c_count) {
                    step.has_part = true;
                    step.slot = AQ_PART_SWITCH_CASE_STMT;
                    step.case_idx = (uint32_t)cur_case;
                    step.stmt_idx = cur_i - 1U;
                    step.next_cursor.next = cur_next;
                    step.next_cursor.next_case = cur_case;
                    return step;
                }
                cur_i = 1U;
                cur_next = 2U;
                ++cur_case;
            }
            step.next_cursor.next = cur_next;
            step.next_cursor.next_case = cur_case;
            return step;
        }
    }
    return step;
}

uint32_t aq_switch_case_stmts(struct AqSwitchCase c) {
    return c.stmt_count;
}
