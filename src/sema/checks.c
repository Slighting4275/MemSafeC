#include "sema/checks.h"

#include "sema/type.h"

ScIndexCheck sc_index_check(const ScExpr *e, bool retain_bounds_checks) {
    if (e->index.cstr_bytes) return SC_INDEX_CSTR;
    if (!retain_bounds_checks && e->index.bounds_elided) return SC_INDEX_NONE;
    if (e->index.crt_argc != nullptr) return SC_INDEX_ARGV;
    const ScType *base = e->index.base->ty;
    if (base != nullptr && base->kind == SC_TY_ARRAY) return SC_INDEX_ARRAY;
    if (base != nullptr && base->kind == SC_TY_SLICE) return SC_INDEX_SLICE;
    return SC_INDEX_NONE;
}

static const ScExpr *sc_byte_slice_subscript(const ScExpr *buffer) {
    if (buffer->kind != SC_EXPR_UNARY || buffer->unary.op != SC_TOK_AMP) return nullptr;
    const ScExpr *index = buffer->unary.operand;
    if (index->kind != SC_EXPR_INDEX) return nullptr;
    const ScType *type = index->index.base->ty;
    if (type == nullptr || type->kind != SC_TY_SLICE) return nullptr;
    const ScType *element = type->slice.elem;
    return element->kind == SC_TY_PRIM && (element->prim == SC_PRIM_CHAR || element->prim == SC_PRIM_U8)
               ? index : nullptr;
}

bool sc_byte_slice_subscripts(const ScExpr *call, const ScExpr *subscripts[SC_BUILTIN_MAX_PARAMS]) {
    const ScExtentCheck *check = call->call.extent_check;
    if (check == nullptr || !check->guard_byte_slice || call->call.arg_count > SC_BUILTIN_MAX_PARAMS) return false;
    bool guarded = false;
    for (size_t p = 0; p < sizeof check->pointer_args / sizeof check->pointer_args[0]; ++p) {
        int arg = check->pointer_args[p];
        if (arg < 0 || (size_t)arg >= call->call.arg_count) continue;
        subscripts[arg] = sc_byte_slice_subscript(call->call.args[arg]);
        guarded |= subscripts[arg] != nullptr;
    }
    return guarded;
}

ScArithCheck sc_arith_check(ScTokKind op) {
    switch (op) {
        case SC_TOK_SLASH: case SC_TOK_PERCENT: case SC_TOK_SLASH_EQ: case SC_TOK_PERCENT_EQ:
            return SC_ARITH_DIVISOR;
        case SC_TOK_LSHIFT: case SC_TOK_RSHIFT: case SC_TOK_LSHIFT_EQ: case SC_TOK_RSHIFT_EQ:
            return SC_ARITH_SHIFT;
        default:
            return SC_ARITH_NONE;
    }
}

ScTokKind sc_arith_base_op(ScTokKind op) {
    switch (op) {
        case SC_TOK_PLUS_EQ: case SC_TOK_PLUSPLUS:    return SC_TOK_PLUS;
        case SC_TOK_MINUS_EQ: case SC_TOK_MINUSMINUS: return SC_TOK_MINUS;
        case SC_TOK_STAR_EQ:    return SC_TOK_STAR;
        case SC_TOK_SLASH_EQ:   return SC_TOK_SLASH;
        case SC_TOK_PERCENT_EQ: return SC_TOK_PERCENT;
        case SC_TOK_AMP_EQ:     return SC_TOK_AMP;
        case SC_TOK_PIPE_EQ:    return SC_TOK_PIPE;
        case SC_TOK_CARET_EQ:   return SC_TOK_CARET;
        case SC_TOK_LSHIFT_EQ:  return SC_TOK_LSHIFT;
        case SC_TOK_RSHIFT_EQ:  return SC_TOK_RSHIFT;
        default:                return op;
    }
}

bool sc_arith_traps(ScCType type, bool trap_overflow) {
    return trap_overflow && sc_ctype_is_int(type) && !type.is_u && !type.bit_precise;
}

ScArithPlan sc_arith_plan(ScTokKind op, ScCType lhs, ScCType rhs, bool trap_overflow) {
    ScTokKind base = sc_arith_base_op(op);
    bool is_f = lhs.kind == SC_C_FLOAT || rhs.kind == SC_C_FLOAT;
    ScArithPlan plan = { .check = is_f ? SC_ARITH_NONE : sc_arith_check(base) };
    if (!sc_ctype_is_int(lhs) || !sc_ctype_is_int(rhs)) return plan;
    bool is_shift = base == SC_TOK_LSHIFT || base == SC_TOK_RSHIFT;
    bool add_sub_mul = base == SC_TOK_PLUS || base == SC_TOK_MINUS || base == SC_TOK_STAR;
    plan.type = is_shift ? sc_ctype_promote(lhs) : sc_ctype_common(lhs, rhs);
    plan.trap_overflow = add_sub_mul && sc_arith_traps(plan.type, trap_overflow);
    plan.wraps = add_sub_mul || base == SC_TOK_LSHIFT;
    return plan;
}

ScArithPlan sc_arith_plan_incdec(ScTokKind op, ScCType operand, bool trap_overflow) {
    static constexpr ScCType c_int = { SC_C_INT, 32, false, false };
    return sc_arith_plan(op, operand, c_int, trap_overflow);
}

ScArithPlan sc_arith_plan_negate(ScCType operand, bool trap_overflow) {
    ScCType p = sc_ctype_promote(operand);
    return sc_arith_plan(SC_TOK_MINUS, p, p, trap_overflow);
}
