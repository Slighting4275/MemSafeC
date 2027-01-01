/*
 * Pure safety-check, evaluation-order, call-plan, byte-extent-plan, and
 * C23 arithmetic lowering-plan engine.
 *
 * The bootstrap emits this unit with `emit-c --lib`; checks_host.c owns
 * ScExpr/ScType/ScExtentCheck pointer marshaling, stack/heap flattening buffers,
 * the verbatim --expressions/expression_rules.h-verified sc_subslice_capture_first,
 * and the C API in sema/checks.h.
 *
 * Stage 0 links src/sema/checks.c instead, which build/safec23 does not link.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t CK_NONE = 4294967295U;
static constexpr size_t CK_BUILTIN_MAX_PARAMS = 3U;

/* Same values as ScExprKind in front/ast.h; checks_host.c checks that. */
enum CkExprKind : uint8_t {
    CK_EXPR_INT = 0,
    CK_EXPR_FLOAT = 1,
    CK_EXPR_BOOL = 2,
    CK_EXPR_CHAR = 3,
    CK_EXPR_STR = 4,
    CK_EXPR_NULLPTR = 5,
    CK_EXPR_IDENT = 6,
    CK_EXPR_UNARY = 7,
    CK_EXPR_BINARY = 8,
    CK_EXPR_TERNARY = 9,
    CK_EXPR_CALL = 10,
    CK_EXPR_MEMBER = 11,
    CK_EXPR_INDEX = 12,
    CK_EXPR_SUBSLICE = 13,
    CK_EXPR_TAKE = 14,
    CK_EXPR_BIT_CAST = 15,
    CK_EXPR_CAST = 16,
    CK_EXPR_TYPE_QUERY = 17,
    CK_EXPR_SIZEOF_EXPR = 18,
    CK_EXPR_INIT_LIST = 19,
    CK_EXPR_ARENA_ALLOC = 20,
    CK_EXPR_DROP_FREE = 21,
    CK_EXPR_GENERIC = 22,
};

/* Same values as ScTypeKind in sema/type.h; checks_host.c checks that. */
enum CkTypeKind : uint8_t {
    CK_TY_ERROR = 0,
    CK_TY_PRIM = 1,
    CK_TY_STRUCT = 2,
    CK_TY_ENUM = 3,
    CK_TY_PTR = 4,
    CK_TY_ARRAY = 5,
    CK_TY_SLICE = 6,
    CK_TY_BITINT = 7,
    CK_TY_NULLPTR = 8,
    CK_TY_FUNC = 9,
};

/* Same values as ScPrimKind in front/ast.h; checks_host.c checks that. */
enum CkPrimKind : uint8_t {
    CK_PRIM_VOID = 0,
    CK_PRIM_BOOL = 1,
    CK_PRIM_CHAR = 2,
    CK_PRIM_I8 = 3,
    CK_PRIM_U8 = 4,
    CK_PRIM_I16 = 5,
    CK_PRIM_U16 = 6,
    CK_PRIM_I32 = 7,
    CK_PRIM_U32 = 8,
    CK_PRIM_LONG = 9,
    CK_PRIM_ULONG = 10,
    CK_PRIM_LLONG = 11,
    CK_PRIM_ULLONG = 12,
    CK_PRIM_I64 = 13,
    CK_PRIM_U64 = 14,
    CK_PRIM_ISIZE = 15,
    CK_PRIM_USIZE = 16,
    CK_PRIM_F32 = 17,
    CK_PRIM_F64 = 18,
};

/* Exact ScTokKind numeric values from front/token.h; checks_host.c checks that. */
enum CkTokKind : uint16_t {
    CK_TOK_EOF = 0,
    CK_TOK_PLUS = 85,
    CK_TOK_PLUSPLUS = 86,
    CK_TOK_PLUS_EQ = 87,
    CK_TOK_MINUS = 88,
    CK_TOK_MINUSMINUS = 89,
    CK_TOK_MINUS_EQ = 90,
    CK_TOK_STAR = 91,
    CK_TOK_STAR_EQ = 92,
    CK_TOK_SLASH = 93,
    CK_TOK_SLASH_EQ = 94,
    CK_TOK_PERCENT = 95,
    CK_TOK_PERCENT_EQ = 96,
    CK_TOK_AMP = 97,
    CK_TOK_AMPAMP = 98,
    CK_TOK_AMP_EQ = 99,
    CK_TOK_PIPE = 100,
    CK_TOK_PIPEPIPE = 101,
    CK_TOK_PIPE_EQ = 102,
    CK_TOK_CARET = 103,
    CK_TOK_CARET_EQ = 104,
    CK_TOK_TILDE = 105,
    CK_TOK_BANG = 106,
    CK_TOK_BANG_EQ = 107,
    CK_TOK_EQ = 108,
    CK_TOK_EQEQ = 109,
    CK_TOK_LT = 110,
    CK_TOK_LT_EQ = 111,
    CK_TOK_LSHIFT = 112,
    CK_TOK_LSHIFT_EQ = 113,
    CK_TOK_GT = 114,
    CK_TOK_GT_EQ = 115,
    CK_TOK_RSHIFT = 116,
    CK_TOK_RSHIFT_EQ = 117,
};

/* Same values as ScIndexKind in sema/checks.h; checks_host.c checks that. */
enum CkIndexKind : uint8_t {
    CK_INDEX_RAW = 0,
    CK_INDEX_CSTR = 1,
    CK_INDEX_ARGV = 2,
    CK_INDEX_ARRAY = 3,
    CK_INDEX_SLICE = 4,
};

/* Same values as ScArithCheck in sema/checks.h; checks_host.c checks that. */
enum CkArithCheck : uint8_t {
    CK_ARITH_NONE = 0,
    CK_ARITH_DIVISOR = 1,
    CK_ARITH_SHIFT = 2,
};

/* Same values as ScCKind in sema/ctype.h; checks_host.c checks that. */
enum CkScalarKind : uint8_t {
    CK_C_OTHER = 0,
    CK_C_INT = 1,
    CK_C_BOOL = 2,
    CK_C_FLOAT = 3,
};

struct CkIndexCheckDesc {
    bool cstr_bytes;
    bool bounds_elided;
    bool has_crt_argc;
    bool has_base_type;
    enum CkTypeKind base_type_kind;
};

struct CkPlaceStep {
    enum CkExprKind kind;
    bool is_array_param;
    bool is_arrow;
    bool index_is_int;
    struct CkIndexCheckDesc index_desc;
};

struct CkIndexDesc {
    struct CkIndexCheckDesc check;
    bool base_has_effects;
    bool index_has_effects;
    bool index_is_int;
};

struct CkIndexPlan {
    enum CkIndexKind kind;
    bool check_bounds;
    bool has_argv_count;
    bool base_first;
};

struct CkEffectNode {
    enum CkExprKind kind;
    enum CkTokKind op;
};

struct CkCallDesc {
    bool has_callee_type;
    enum CkTypeKind callee_type_kind;
    bool has_inner_type;
    enum CkTypeKind inner_type_kind;
};

struct CkCallPlan {
    bool has_signature;
    bool through_pointer;
};

struct CkExtentArgDesc {
    enum CkExprKind expr_kind;
    enum CkTokKind unary_op;
    bool has_operand;
    enum CkExprKind operand_kind;
    bool has_base_type;
    enum CkTypeKind base_type_kind;
    bool has_elem_type;
    enum CkTypeKind elem_type_kind;
    enum CkPrimKind elem_prim;
};

struct CkExtentBufferPlan {
    size_t arg;
    bool has_byte_index;
};

struct CkExtentPlan {
    int8_t length_arg;
    struct CkExtentBufferPlan buffers[2];
    uint8_t buffer_count;
};

struct CkByteCallStep {
    size_t arg;
    uint32_t index_buf;
    bool check_extent;
};

struct CkByteCallPlan {
    uint32_t index_bufs[3];
    struct CkByteCallStep steps[5];
    size_t step_count;
    size_t length_arg;
};

struct CkScalar {
    enum CkScalarKind kind;
    uint32_t bits;
    bool is_u;
    bool bit_precise;
};

struct CkArithPlan {
    struct CkScalar type;
    enum CkArithCheck check;
    bool trap_overflow;
    bool wraps;
};

static bool ck_is_assign_tok(enum CkTokKind op) {
    switch (op) {
        case CK_TOK_EQ:
        case CK_TOK_PLUS_EQ:
        case CK_TOK_MINUS_EQ:
        case CK_TOK_STAR_EQ:
        case CK_TOK_SLASH_EQ:
        case CK_TOK_PERCENT_EQ:
        case CK_TOK_AMP_EQ:
        case CK_TOK_PIPE_EQ:
        case CK_TOK_CARET_EQ:
        case CK_TOK_LSHIFT_EQ:
        case CK_TOK_RSHIFT_EQ:
            return true;
        default:
            return false;
    }
}

static bool ck_node_has_effect(struct CkEffectNode n) {
    if (n.kind == CK_EXPR_CALL || n.kind == CK_EXPR_TAKE ||
        n.kind == CK_EXPR_ARENA_ALLOC || n.kind == CK_EXPR_DROP_FREE) {
        return true;
    }
    if (n.kind == CK_EXPR_UNARY &&
        (n.op == CK_TOK_PLUSPLUS || n.op == CK_TOK_MINUSMINUS)) {
        return true;
    }
    if (n.kind == CK_EXPR_BINARY && ck_is_assign_tok(n.op)) {
        return true;
    }
    return false;
}

static struct CkIndexPlan ck_index_check(struct CkIndexCheckDesc d, bool retain_bounds_checks) {
    if (d.cstr_bytes) {
        return (struct CkIndexPlan){
            .kind = CK_INDEX_CSTR,
            .check_bounds = true,
            .has_argv_count = false,
            .base_first = false,
        };
    }
    const bool check = retain_bounds_checks || !d.bounds_elided;
    if (d.has_crt_argc) {
        return (struct CkIndexPlan){
            .kind = CK_INDEX_ARGV,
            .check_bounds = check,
            .has_argv_count = true,
            .base_first = false,
        };
    }
    if (d.has_base_type && d.base_type_kind == CK_TY_ARRAY) {
        return (struct CkIndexPlan){
            .kind = CK_INDEX_ARRAY,
            .check_bounds = check,
            .has_argv_count = false,
            .base_first = false,
        };
    }
    if (d.has_base_type && d.base_type_kind == CK_TY_SLICE) {
        return (struct CkIndexPlan){
            .kind = CK_INDEX_SLICE,
            .check_bounds = check,
            .has_argv_count = false,
            .base_first = false,
        };
    }
    return (struct CkIndexPlan){
        .kind = CK_INDEX_RAW,
        .check_bounds = false,
        .has_argv_count = false,
        .base_first = false,
    };
}

static bool ck_is_byte_slice_subscript(struct CkExtentArgDesc d) {
    if (d.expr_kind != CK_EXPR_UNARY || d.unary_op != CK_TOK_AMP) return false;
    if (!d.has_operand || d.operand_kind != CK_EXPR_INDEX) return false;
    if (!d.has_base_type || d.base_type_kind != CK_TY_SLICE) return false;
    if (!d.has_elem_type || d.elem_type_kind != CK_TY_PRIM) return false;
    return d.elem_prim == CK_PRIM_CHAR || d.elem_prim == CK_PRIM_U8;
}

static bool ck_scalar_is_int(struct CkScalar c) {
    return c.kind == CK_C_INT || c.kind == CK_C_BOOL;
}

bool ck_has_effects(const struct CkEffectNode[_Slice] nodes, size_t node_count) {
    for (size_t i = 0U; i < node_count; ++i) {
        if (ck_node_has_effect(nodes[i])) return true;
    }
    return false;
}

bool ck_is_fixed_place(const struct CkPlaceStep[_Slice] steps, size_t step_count) {
    if (step_count == 0U) return false;
    for (size_t i = 0U; i < step_count; ++i) {
        const struct CkPlaceStep st = steps[i];
        if (st.kind == CK_EXPR_IDENT) return !st.is_array_param;
        if (st.kind == CK_EXPR_MEMBER && !st.is_arrow) {
            continue;
        }
        if (st.kind == CK_EXPR_INDEX && st.index_is_int &&
            ck_index_check(st.index_desc, false).kind == CK_INDEX_ARRAY) {
            continue;
        }
        return false;
    }
    return false;
}

struct CkIndexPlan ck_index_plan(struct CkIndexDesc desc,
                                 const struct CkPlaceStep[_Slice] base_place,
                                 size_t base_place_count,
                                 bool retain_bounds_checks) {
    struct CkIndexPlan plan = ck_index_check(desc.check, retain_bounds_checks);
    if (desc.base_has_effects) {
        plan.base_first = !desc.index_is_int;
    } else if (!desc.index_has_effects) {
        plan.base_first = false;
    } else {
        plan.base_first = plan.kind != CK_INDEX_ARRAY || !ck_is_fixed_place(base_place, base_place_count);
    }
    return plan;
}

bool ck_assign_target_first(bool has_overwrite, bool lhs_address_calls, bool lhs_has_effects) {
    return has_overwrite ? lhs_address_calls : lhs_has_effects;
}

bool ck_assign_value_first(bool lhs_has_effects, bool rhs_has_effects,
                           const struct CkPlaceStep[_Slice] lhs_place,
                           size_t lhs_place_count) {
    if (lhs_has_effects || !rhs_has_effects) return false;
    return !ck_is_fixed_place(lhs_place, lhs_place_count);
}

struct CkCallPlan ck_call_plan(struct CkCallDesc desc) {
    const bool through_pointer = desc.has_callee_type && desc.callee_type_kind == CK_TY_PTR;
    bool has_sig = false;
    if (through_pointer) {
        has_sig = desc.has_inner_type && desc.inner_type_kind == CK_TY_FUNC;
    } else {
        has_sig = desc.has_callee_type && desc.callee_type_kind == CK_TY_FUNC;
    }
    return (struct CkCallPlan){
        .has_signature = has_sig,
        .through_pointer = through_pointer,
    };
}

bool ck_call_param(struct CkCallDesc desc, size_t param_count, size_t i) {
    const struct CkCallPlan plan = ck_call_plan(desc);
    return plan.has_signature && i < param_count;
}

bool ck_call_holds_arg(enum CkTypeKind arg_type_kind, size_t arg_index, size_t arg_count,
                       const uint8_t[_Slice] arg_has_effects) {
    if (arg_type_kind != CK_TY_STRUCT && arg_type_kind != CK_TY_SLICE) return false;
    if (arg_index >= arg_count) return false;
    size_t idx = arg_index + 1U;
    while (idx < arg_count) {
        if (arg_has_effects[idx] != 0U) return true;
        ++idx;
    }
    return false;
}

struct CkExtentPlan ck_extent_check(int8_t ptr_arg0, int8_t ptr_arg1, int8_t len_arg,
                                    size_t arg_count,
                                    const struct CkExtentArgDesc[_Slice] args) {
    struct CkExtentPlan plan = { .length_arg = len_arg, .buffer_count = 0U };
    const bool guard = len_arg >= 0;
    const int8_t ptr_args[2] = { ptr_arg0, ptr_arg1 };
    for (size_t p = 0U; p < 2U; ++p) {
        const int8_t arg = ptr_args[p];
        if (arg < 0) continue;
        const size_t uarg = (size_t)arg;
        if (uarg >= arg_count) continue;
        plan.buffers[plan.buffer_count] = (struct CkExtentBufferPlan){
            .arg = uarg,
            .has_byte_index = guard ? ck_is_byte_slice_subscript(args[uarg]) : false,
        };
        ++plan.buffer_count;
    }
    return plan;
}

struct CkByteCallPlan ck_byte_call_plan(bool has_extent_check, int8_t length_arg,
                                        size_t arg_count, size_t buffer_count,
                                        const struct CkExtentBufferPlan[_Slice] buffers) {
    struct CkByteCallPlan plan = {
        .index_bufs = { CK_NONE, CK_NONE, CK_NONE },
        .step_count = 0U,
        .length_arg = 0U,
    };
    if (!has_extent_check || arg_count > CK_BUILTIN_MAX_PARAMS) return plan;
    bool guarded = false;
    for (size_t p = 0U; p < buffer_count; ++p) {
        const struct CkExtentBufferPlan buffer = buffers[p];
        if (buffer.arg < CK_BUILTIN_MAX_PARAMS) {
            plan.index_bufs[buffer.arg] = buffer.has_byte_index ? (uint32_t)p : CK_NONE;
        }
        if (buffer.has_byte_index) guarded = true;
    }
    if (!guarded) return plan;
    plan.length_arg = (size_t)length_arg;
    for (size_t i = 0U; i < arg_count; ++i) {
        plan.steps[plan.step_count] = (struct CkByteCallStep){
            .arg = i,
            .index_buf = plan.index_bufs[i],
            .check_extent = false,
        };
        ++plan.step_count;
    }
    for (size_t i = 0U; i < arg_count; ++i) {
        if (plan.index_bufs[i] != CK_NONE) {
            plan.steps[plan.step_count] = (struct CkByteCallStep){
                .arg = i,
                .index_buf = CK_NONE,
                .check_extent = true,
            };
            ++plan.step_count;
        }
    }
    return plan;
}

enum CkArithCheck ck_arith_check(enum CkTokKind op) {
    switch (op) {
        case CK_TOK_SLASH:
        case CK_TOK_PERCENT:
        case CK_TOK_SLASH_EQ:
        case CK_TOK_PERCENT_EQ:
            return CK_ARITH_DIVISOR;
        case CK_TOK_LSHIFT:
        case CK_TOK_RSHIFT:
        case CK_TOK_LSHIFT_EQ:
        case CK_TOK_RSHIFT_EQ:
            return CK_ARITH_SHIFT;
        default:
            return CK_ARITH_NONE;
    }
}

enum CkTokKind ck_arith_base_op(enum CkTokKind op) {
    switch (op) {
        case CK_TOK_PLUS_EQ:
        case CK_TOK_PLUSPLUS:
            return CK_TOK_PLUS;
        case CK_TOK_MINUS_EQ:
        case CK_TOK_MINUSMINUS:
            return CK_TOK_MINUS;
        case CK_TOK_STAR_EQ:
            return CK_TOK_STAR;
        case CK_TOK_SLASH_EQ:
            return CK_TOK_SLASH;
        case CK_TOK_PERCENT_EQ:
            return CK_TOK_PERCENT;
        case CK_TOK_AMP_EQ:
            return CK_TOK_AMP;
        case CK_TOK_PIPE_EQ:
            return CK_TOK_PIPE;
        case CK_TOK_CARET_EQ:
            return CK_TOK_CARET;
        case CK_TOK_LSHIFT_EQ:
            return CK_TOK_LSHIFT;
        case CK_TOK_RSHIFT_EQ:
            return CK_TOK_RSHIFT;
        default:
            return op;
    }
}

bool ck_arith_traps(struct CkScalar type, bool trap_overflow) {
    return trap_overflow && ck_scalar_is_int(type) && !type.is_u && !type.bit_precise;
}

struct CkArithPlan ck_arith_plan(enum CkTokKind op, struct CkScalar lhs, struct CkScalar rhs,
                                 struct CkScalar promoted_lhs, struct CkScalar common_type,
                                 bool trap_overflow) {
    const enum CkTokKind base = ck_arith_base_op(op);
    const bool is_f = lhs.kind == CK_C_FLOAT || rhs.kind == CK_C_FLOAT;
    struct CkArithPlan plan = {
        .type = { .kind = CK_C_OTHER, .bits = 0U, .is_u = false, .bit_precise = false },
        .check = is_f ? CK_ARITH_NONE : ck_arith_check(base),
        .trap_overflow = false,
        .wraps = false,
    };
    if (!ck_scalar_is_int(lhs) || !ck_scalar_is_int(rhs)) return plan;
    const bool is_shift = base == CK_TOK_LSHIFT || base == CK_TOK_RSHIFT;
    const bool add_sub_mul = base == CK_TOK_PLUS || base == CK_TOK_MINUS || base == CK_TOK_STAR;
    plan.type = is_shift ? promoted_lhs : common_type;
    plan.trap_overflow = add_sub_mul && ck_arith_traps(plan.type, trap_overflow);
    plan.wraps = add_sub_mul || base == CK_TOK_LSHIFT;
    return plan;
}

struct CkArithPlan ck_arith_plan_incdec(enum CkTokKind op, struct CkScalar operand,
                                        struct CkScalar promoted_operand,
                                        struct CkScalar common_with_int,
                                        bool trap_overflow) {
    const struct CkScalar c_int = { .kind = CK_C_INT, .bits = 32U, .is_u = false, .bit_precise = false };
    return ck_arith_plan(op, operand, c_int, promoted_operand, common_with_int, trap_overflow);
}

struct CkArithPlan ck_arith_plan_negate(struct CkScalar promoted_operand,
                                        struct CkScalar common_self,
                                        bool trap_overflow) {
    return ck_arith_plan(CK_TOK_MINUS, promoted_operand, promoted_operand,
                         promoted_operand, common_self, trap_overflow);
}
