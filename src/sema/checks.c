#include "sema/checks.h"

#include "sema/type.h"

ScIndexPlan sc_index_plan(const ScExpr *e, bool retain_bounds_checks) {
    if (e->index.cstr_bytes) return (ScIndexPlan){ .kind = SC_INDEX_CSTR, .check_bounds = true };
    bool check = retain_bounds_checks || !e->index.bounds_elided;
    if (e->index.crt_argc != nullptr) {
        return (ScIndexPlan){ .kind = SC_INDEX_ARGV, .check_bounds = check, .argv_count = e->index.crt_argc };
    }
    const ScType *base = e->index.base->ty;
    if (base != nullptr && base->kind == SC_TY_ARRAY) return (ScIndexPlan){ SC_INDEX_ARRAY, check, nullptr };
    if (base != nullptr && base->kind == SC_TY_SLICE) return (ScIndexPlan){ SC_INDEX_SLICE, check, nullptr };
    return (ScIndexPlan){ .kind = SC_INDEX_RAW };
}

/* Checked expression trees are depth limited. */
bool sc_has_effects(const ScExpr *e) {
    if (e == nullptr) return false;
    switch (e->kind) {
        case SC_EXPR_CALL: case SC_EXPR_TAKE: case SC_EXPR_ARENA_ALLOC: case SC_EXPR_DROP_FREE:
            return true;
        case SC_EXPR_UNARY:
            return e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS ||
                   sc_has_effects(e->unary.operand);
        case SC_EXPR_BINARY:
            return sc_is_assign_tok(e->binary.op) || sc_has_effects(e->binary.lhs) || sc_has_effects(e->binary.rhs);
        case SC_EXPR_TERNARY:
            return sc_has_effects(e->ternary.cond) || sc_has_effects(e->ternary.then_expr) ||
                   sc_has_effects(e->ternary.else_expr);
        case SC_EXPR_MEMBER: return sc_has_effects(e->member.base);
        case SC_EXPR_INDEX: return sc_has_effects(e->index.base) || sc_has_effects(e->index.index);
        case SC_EXPR_SUBSLICE:
            return sc_has_effects(e->subslice.base) || sc_has_effects(e->subslice.lo) || sc_has_effects(e->subslice.hi);
        case SC_EXPR_BIT_CAST:
        case SC_EXPR_CAST: return sc_has_effects(e->cast.expr);
        case SC_EXPR_INIT_LIST:
            for (size_t i = 0; i < e->init_list.count; ++i) {
                if (sc_has_effects(e->init_list.items[i].value)) return true;
            }
            return false;
        case SC_EXPR_INT: case SC_EXPR_FLOAT: case SC_EXPR_BOOL: case SC_EXPR_CHAR: case SC_EXPR_STR:
        case SC_EXPR_NULLPTR: case SC_EXPR_IDENT: case SC_EXPR_TYPE_QUERY: case SC_EXPR_SIZEOF_EXPR:
        case SC_EXPR_GENERIC:
            return false;
    }
    return false;
}

/* No evaluation can change which object the expression names. */
static bool sc_is_fixed_place(const ScExpr *e) {
    while (true) {
        if (e->kind == SC_EXPR_IDENT) return !e->is_array_param;
        if (e->kind == SC_EXPR_MEMBER && !e->member.is_arrow) {
            e = e->member.base;
        } else if (e->kind == SC_EXPR_INDEX && e->index.index->kind == SC_EXPR_INT &&
                   sc_index_plan(e, false).kind == SC_INDEX_ARRAY) {
            e = e->index.base;
        } else {
            return false;
        }
    }
}

bool sc_index_base_first(const ScExpr *e) {
    const ScExpr *base = e->index.base, *index = e->index.index;
    if (sc_has_effects(base)) return index->kind != SC_EXPR_INT;
    if (!sc_has_effects(index)) return false;
    return sc_index_plan(e, false).kind != SC_INDEX_ARRAY || !sc_is_fixed_place(base);
}

bool sc_assign_target_first(const ScExpr *e) {
    const ScExpr *lhs = e->binary.lhs;
    return e->binary.overwrite != nullptr ? sc_address_calls(lhs) : sc_has_effects(lhs);
}

bool sc_assign_value_first(const ScExpr *e) {
    return !sc_has_effects(e->binary.lhs) && sc_has_effects(e->binary.rhs) && !sc_is_fixed_place(e->binary.lhs);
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

ScExtentCheck sc_extent_check(ScExpr *call, const ScBuiltin *builtin) {
    const ScBuiltinContract *contract = &builtin->contract;
    ScExtentCheck check = { .call = call, .length_arg = contract->len_arg };
    bool guard = contract->len_arg >= 0;
    for (size_t p = 0; p < sizeof contract->ptr_args / sizeof contract->ptr_args[0]; ++p) {
        int arg = contract->ptr_args[p];
        if (arg < 0 || (size_t)arg >= call->call.arg_count) continue;
        check.buffers[check.buffer_count++] = (ScExtentBuffer){
            .arg = (size_t)arg, .byte_index = guard ? sc_byte_slice_subscript(call->call.args[arg]) : nullptr,
        };
    }
    return check;
}

ScByteCallPlan sc_byte_call_plan(const ScExpr *call) {
    ScByteCallPlan plan = {};
    const ScExtentCheck *check = call->call.extent_check;
    if (check == nullptr || call->call.arg_count > SC_BUILTIN_MAX_PARAMS) return plan;
    bool guarded = false;
    for (size_t p = 0; p < check->buffer_count; ++p) {
        const ScExtentBuffer *buffer = &check->buffers[p];
        plan.indices[buffer->arg] = buffer->byte_index;
        guarded |= buffer->byte_index != nullptr;
    }
    if (!guarded) return plan;
    plan.length_arg = (size_t)check->length_arg;
    for (size_t i = 0; i < call->call.arg_count; ++i) {
        plan.steps[plan.step_count++] = (ScByteCallStep){ .arg = i, .byte_index = plan.indices[i] };
    }
    for (size_t i = 0; i < call->call.arg_count; ++i) {
        if (plan.indices[i] != nullptr) plan.steps[plan.step_count++] = (ScByteCallStep){ .arg = i, .check_extent = true };
    }
    return plan;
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

/* The address of a named fixed array cannot change. Otherwise keep the
 * compact bounds-first form only for side-effect-free named paths and
 * literals. Computed bases must run before either bound, even on a trap. */
bool sc_subslice_capture_first(const ScExpr *e) {
    const ScExpr *base = e->subslice.base;
    if (base->kind == SC_EXPR_IDENT && base->ty->kind == SC_TY_ARRAY) return false;
    const ScExpr *parts[] = {base, e->subslice.lo, e->subslice.hi};
    for (size_t i = 0; i < 3; ++i) {
        const ScExpr *p = parts[i];
        while (p->kind == SC_EXPR_MEMBER) {
            if (p->ty->is_volatile) return true;
            p = p->member.base;
        }
        if (p->ty->is_volatile) return true;
        if (p->kind != SC_EXPR_IDENT && p->kind != SC_EXPR_INT) return true;
    }
    return false;
}
