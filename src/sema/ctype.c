#include "sema/ctype.h"

#include "sema/layout.h"

bool sc_ctype_is_unsigned(const ScTargetInfo *target, const ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->kind == SC_TY_BITINT) return ty->bitint.is_unsigned;
    if (ty->kind == SC_TY_ENUM) {
        if (ty->enum_info == nullptr) return false;
        ScType base = { .kind = SC_TY_PRIM, .prim = ty->enum_info->underlying };
        return sc_ctype_is_unsigned(target, &base);
    }
    if (ty->kind != SC_TY_PRIM) return false;
    switch (ty->prim) {
        case SC_PRIM_BOOL:
        case SC_PRIM_U8:
        case SC_PRIM_U16:
        case SC_PRIM_U32:
        case SC_PRIM_ULONG:
        case SC_PRIM_ULLONG:
        case SC_PRIM_U64:
        case SC_PRIM_USIZE:
            return true;
        case SC_PRIM_CHAR:
            return target != nullptr && !target->char_is_signed;
        default:
            return false;
    }
}

/* An integer of a fixed storage width; enums are their underlying integer. */
static bool sc_ctype_is_int_like(const ScType *ty) {
    if (ty->kind == SC_TY_ENUM || ty->kind == SC_TY_BITINT) return true;
    return ty->kind == SC_TY_PRIM && ty->prim != SC_PRIM_F32 && ty->prim != SC_PRIM_F64 &&
           ty->prim != SC_PRIM_VOID;
}

/* A register-sized scalar's width in bytes; anything else counts as 8. */
static uint32_t sc_ctype_scalar_size(const ScTargetInfo *target, const ScType *ty) {
    ScLayout l = sc_layout_of(target, (ScType *)ty);
    return (l.size == 1 || l.size == 2 || l.size == 4 || l.size == 8) ? (uint32_t)l.size : 8;
}

ScCType sc_ctype_of_type(const ScTargetInfo *target, const ScType *ty) {
    if (ty == nullptr) return (ScCType){ SC_C_OTHER, 64, false, false };
    if (ty->kind == SC_TY_PRIM && (ty->prim == SC_PRIM_F32 || ty->prim == SC_PRIM_F64)) {
        return (ScCType){ SC_C_FLOAT, ty->prim == SC_PRIM_F32 ? 32 : 64, false, false };
    }
    if (ty->kind == SC_TY_PRIM && ty->prim == SC_PRIM_BOOL) return (ScCType){ SC_C_BOOL, 8, true, false };
    if (ty->kind == SC_TY_BITINT) return (ScCType){ SC_C_INT, ty->bitint.bits, ty->bitint.is_unsigned, true };
    if (sc_ctype_is_int_like(ty)) {
        return (ScCType){ SC_C_INT, sc_ctype_scalar_size(target, ty) * 8u, sc_ctype_is_unsigned(target, ty), false };
    }
    return (ScCType){ SC_C_OTHER, 64, ty->kind == SC_TY_PTR || sc_ctype_is_unsigned(target, ty), false };
}

ScCType sc_ctype_promote(ScCType t) {
    if (!sc_ctype_is_int(t)) return t;
    if (t.bits < 32 && !t.bit_precise) return (ScCType){ SC_C_INT, 32, false, false };
    t.kind = SC_C_INT;
    return t;
}

ScCType sc_ctype_common(ScCType a, ScCType b) {
    if (!sc_ctype_is_int(a) || !sc_ctype_is_int(b) || a.bits == 0 || b.bits == 0) return (ScCType){};
    a = sc_ctype_promote(a);
    b = sc_ctype_promote(b);
    if (a.bits == b.bits) {
        return (ScCType){ SC_C_INT, a.bits, a.is_u || b.is_u, a.bit_precise && b.bit_precise };
    }
    return a.bits > b.bits ? a : b;
}

const ScStructField *sc_expr_bitfield(const ScExpr *e) {
    if (e == nullptr || e->kind != SC_EXPR_MEMBER) return nullptr;
    const ScType *bt = e->member.base->ty;
    if (bt != nullptr && e->member.is_arrow && bt->kind == SC_TY_PTR) bt = bt->ptr.inner;
    if (bt == nullptr || bt->kind != SC_TY_STRUCT) return nullptr;
    for (size_t i = 0; i < bt->record->field_count; ++i) {
        if (bt->record->fields[i].name == e->member.field) {
            return bt->record->fields[i].is_bitfield ? &bt->record->fields[i] : nullptr;
        }
    }
    return nullptr;
}

static ScCType sc_ctype_of_expr_impl(const ScTargetInfo *t, ScDiagEngine *diag, const ScExpr *e);

ScCType sc_ctype_of_expr(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *e) {
    if (e == nullptr || !sc_recursion_enter(diag, e->span)) return (ScCType){ SC_C_OTHER, 64, false, false };
    ScCType result = sc_ctype_of_expr_impl(target, diag, e);
    sc_recursion_leave(diag);
    return result;
}

static ScCType sc_ctype_of_place(const ScTargetInfo *target, const ScExpr *expr, const ScType *type) {
    ScCType declared = sc_ctype_of_type(target, type);
    const ScStructField *field = sc_expr_bitfield(expr);
    /* Narrow fields of a type no wider than int promote as values of their
     * field width. Wider declared types keep their declared integer type. */
    if (field != nullptr && declared.kind == SC_C_INT && declared.bits <= 32 &&
        field->bit_width < declared.bits) {
        return (ScCType){ SC_C_INT, field->bit_width, declared.is_u, false };
    }
    return declared;
}

static ScCType sc_ctype_of_expr_impl(const ScTargetInfo *t, ScDiagEngine *diag, const ScExpr *e) {
    static constexpr ScCType c_int = { SC_C_INT, 32, false, false };
    static constexpr ScCType c_double = { SC_C_FLOAT, 64, false, false };
    if (e->kind == SC_EXPR_BINARY) {
        ScTokKind op = e->binary.op;
        switch (op) {
            case SC_TOK_EQEQ: case SC_TOK_BANG_EQ: case SC_TOK_LT: case SC_TOK_LT_EQ:
            case SC_TOK_GT: case SC_TOK_GT_EQ: case SC_TOK_AMPAMP: case SC_TOK_PIPEPIPE:
                return c_int;
            case SC_TOK_PLUS: case SC_TOK_MINUS: case SC_TOK_STAR: case SC_TOK_SLASH:
            case SC_TOK_PERCENT: case SC_TOK_AMP: case SC_TOK_PIPE: case SC_TOK_CARET: {
                ScCType a = sc_ctype_of_expr(t, diag, e->binary.lhs);
                ScCType b = sc_ctype_of_expr(t, diag, e->binary.rhs);
                /* float op float stays float for + - * /; anything else with a float is double */
                bool f32_op = op == SC_TOK_PLUS || op == SC_TOK_MINUS || op == SC_TOK_STAR || op == SC_TOK_SLASH;
                if (f32_op && a.kind == SC_C_FLOAT && a.bits == 32 && b.kind == SC_C_FLOAT && b.bits == 32) return a;
                if (a.kind == SC_C_FLOAT || b.kind == SC_C_FLOAT) return c_double;
                if (sc_ctype_is_int(a) && sc_ctype_is_int(b)) return sc_ctype_common(a, b);
                break;
            }
            case SC_TOK_LSHIFT: case SC_TOK_RSHIFT: {
                ScCType a = sc_ctype_of_expr(t, diag, e->binary.lhs);
                if (sc_ctype_is_int(a)) return sc_ctype_promote(a);
                break;
            }
            default:
                break; /* assignments have the left operand's type */
        }
        return sc_ctype_of_type(t, e->ty);
    }
    if (e->kind == SC_EXPR_UNARY) {
        switch (e->unary.op) {
            case SC_TOK_BANG:
                return c_int;
            case SC_TOK_MINUS: case SC_TOK_PLUS: case SC_TOK_TILDE: {
                ScCType a = sc_ctype_of_expr(t, diag, e->unary.operand);
                if (sc_ctype_is_int(a)) return sc_ctype_promote(a);
                if (a.kind == SC_C_FLOAT) return a;
                break;
            }
            default:
                break;
        }
        return sc_ctype_of_type(t, e->ty);
    }
    if (e->kind == SC_EXPR_TERNARY) {
        ScCType a = sc_ctype_of_expr(t, diag, e->ternary.then_expr);
        ScCType b = sc_ctype_of_expr(t, diag, e->ternary.else_expr);
        if ((a.kind == SC_C_FLOAT && (b.kind == SC_C_FLOAT || sc_ctype_is_int(b))) ||
            (b.kind == SC_C_FLOAT && sc_ctype_is_int(a))) {
            return c_double;
        }
        if (sc_ctype_is_int(a) && sc_ctype_is_int(b)) return sc_ctype_common(a, b);
        return sc_ctype_of_type(t, e->ty);
    }
    return sc_ctype_of_place(t, e, e->ty);
}

/* Fixed-width spellings describe target typedefs. Equal widths alone do
 * not make C types compatible, such as long and long long on LP64. */
static ScPrimKind sc_generic_primitive(const ScTargetInfo *target, ScPrimKind prim) {
    switch (prim) {
        case SC_PRIM_I64: return target->os == SC_OS_LINUX ? SC_PRIM_LONG : SC_PRIM_LLONG;
        case SC_PRIM_U64: return target->os == SC_OS_LINUX ? SC_PRIM_ULONG : SC_PRIM_ULLONG;
        case SC_PRIM_ISIZE: return target->long_size == target->ptr_size ? SC_PRIM_LONG : SC_PRIM_LLONG;
        case SC_PRIM_USIZE: return target->long_size == target->ptr_size ? SC_PRIM_ULONG : SC_PRIM_ULLONG;
        default: return prim;
    }
}

bool sc_ctype_generic_compatible(const ScTargetInfo *target, const ScType *a, const ScType *b) {
    if (a == b) return true;
    if (a == nullptr || b == nullptr) return false;
    if (a->kind == SC_TY_ARRAY && b->kind == SC_TY_ARRAY) {
        if (a->array.len != b->array.len) return false;
        ScType left = *a->array.elem, right = *b->array.elem;
        /* An array typedef can carry qualifiers at the wrapper while a
         * direct declaration carries them on its elements. */
        left.is_const |= a->is_const;
        left.is_volatile |= a->is_volatile;
        right.is_const |= b->is_const;
        right.is_volatile |= b->is_volatile;
        return sc_ctype_generic_compatible(target, &left, &right);
    }
    if (a->is_const != b->is_const || a->is_volatile != b->is_volatile ||
        a->is_restrict != b->is_restrict) return false;
    if (a->kind != b->kind) {
        if (a->kind == SC_TY_ENUM && b->kind == SC_TY_PRIM) {
            return sc_generic_primitive(target, a->enum_info->underlying) == sc_generic_primitive(target, b->prim);
        }
        if (b->kind == SC_TY_ENUM && a->kind == SC_TY_PRIM) return sc_ctype_generic_compatible(target, b, a);
        return false;
    }
    switch (a->kind) {
        case SC_TY_PRIM:
            return sc_generic_primitive(target, a->prim) == sc_generic_primitive(target, b->prim);
        case SC_TY_ENUM:
            return a->enum_info == b->enum_info;
        case SC_TY_STRUCT:
            return a->record == b->record;
        case SC_TY_BITINT:
            return a->bitint.bits == b->bitint.bits && a->bitint.is_unsigned == b->bitint.is_unsigned;
        case SC_TY_PTR:
            return a->ptr.is_owned == b->ptr.is_owned && a->ptr.is_nullable == b->ptr.is_nullable &&
                   sc_ctype_generic_compatible(target, a->ptr.inner, b->ptr.inner);
        case SC_TY_SLICE:
            return a->slice.is_owned == b->slice.is_owned && a->slice.is_const_elem == b->slice.is_const_elem &&
                   sc_ctype_generic_compatible(target, a->slice.elem, b->slice.elem);
        case SC_TY_FUNC:
            if (a->func.is_variadic != b->func.is_variadic || a->func.param_count != b->func.param_count ||
                !sc_ctype_generic_compatible(target, a->func.ret, b->func.ret)) return false;
            for (size_t i = 0; i < a->func.param_count; ++i) {
                const ScType *ap = a->func.params[i], *bp = b->func.params[i];
                if (ap == nullptr || bp == nullptr) return false;
                ScType unqualified_a = *ap, unqualified_b = *bp;
                unqualified_a.is_const = unqualified_b.is_const = false;
                unqualified_a.is_volatile = unqualified_b.is_volatile = false;
                unqualified_a.is_restrict = unqualified_b.is_restrict = false;
                if (!sc_ctype_generic_compatible(target, &unqualified_a, &unqualified_b)) return false;
            }
            return true;
        case SC_TY_NULLPTR:
            return true;
        default:
            return false;
    }
}

static ScType sc_generic_promoted_type(const ScTargetInfo *target, const ScExpr *expr) {
    ScType type = sc_ctype_value_type(target, expr);
    if (type.kind == SC_TY_ENUM) {
        type = (ScType){ .kind = SC_TY_PRIM, .prim = type.enum_info->underlying };
    }
    ScCType ctype = sc_ctype_of_place(target, expr, &type);
    if (sc_ctype_is_int(ctype) && !ctype.bit_precise && ctype.bits < 32) {
        return (ScType){ .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
    }
    return type;
}

static uint64_t sc_generic_integer_rank(const ScTargetInfo *target, const ScType *type, ScCType ctype) {
    uint64_t rank = (uint64_t)ctype.bits * 4U;
    if (type->kind == SC_TY_BITINT) return rank;
    switch (sc_generic_primitive(target, type->prim)) {
        case SC_PRIM_LONG: case SC_PRIM_ULONG: return rank + 2U;
        case SC_PRIM_LLONG: case SC_PRIM_ULLONG: return rank + 3U;
        default: return rank + 1U;
    }
}

static ScType sc_generic_common_arithmetic(const ScTargetInfo *target, const ScExpr *a, const ScExpr *b, ScType fallback) {
    ScType lhs = sc_generic_promoted_type(target, a);
    ScType rhs = sc_generic_promoted_type(target, b);
    ScCType l = sc_ctype_of_type(target, &lhs), r = sc_ctype_of_type(target, &rhs);
    if (l.kind == SC_C_OTHER || r.kind == SC_C_OTHER) return fallback;
    if (l.kind == SC_C_FLOAT || r.kind == SC_C_FLOAT) {
        bool wide = (l.kind == SC_C_FLOAT && l.bits == 64) || (r.kind == SC_C_FLOAT && r.bits == 64);
        return (ScType){ .kind = SC_TY_PRIM, .prim = wide ? SC_PRIM_F64 : SC_PRIM_F32 };
    }
    bool right_higher = sc_generic_integer_rank(target, &rhs, r) > sc_generic_integer_rank(target, &lhs, l);
    ScType higher = right_higher ? rhs : lhs;
    ScCType high = right_higher ? r : l, low = right_higher ? l : r;
    if (high.is_u == low.is_u || high.is_u || high.bits > low.bits) return higher;

    if (higher.kind == SC_TY_BITINT) higher.bitint.is_unsigned = true;
    else {
        switch (sc_generic_primitive(target, higher.prim)) {
            case SC_PRIM_LONG: higher.prim = SC_PRIM_ULONG; break;
            case SC_PRIM_LLONG: higher.prim = SC_PRIM_ULLONG; break;
            default: higher.prim = SC_PRIM_U32; break;
        }
    }
    return higher;
}

/* The checker's operand types model safety properties. For example the
 * boolean result of a comparison still participates in C type selection
 * as int, and binary arithmetic needs its usual arithmetic conversions. */
ScType sc_ctype_value_type(const ScTargetInfo *target, const ScExpr *expr) {
    if (expr->ty == nullptr) return (ScType){ .kind = SC_TY_ERROR };
    ScType type = *expr->ty;
    if (expr->kind == SC_EXPR_BINARY) {
        switch (expr->binary.op) {
            case SC_TOK_EQEQ: case SC_TOK_BANG_EQ: case SC_TOK_LT: case SC_TOK_LT_EQ:
            case SC_TOK_GT: case SC_TOK_GT_EQ: case SC_TOK_AMPAMP: case SC_TOK_PIPEPIPE:
                return (ScType){ .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
            case SC_TOK_PLUS: case SC_TOK_MINUS: case SC_TOK_STAR: case SC_TOK_SLASH:
            case SC_TOK_PERCENT: case SC_TOK_AMP: case SC_TOK_PIPE: case SC_TOK_CARET:
                return sc_generic_common_arithmetic(target, expr->binary.lhs, expr->binary.rhs, type);
            case SC_TOK_LSHIFT: case SC_TOK_RSHIFT:
                return sc_generic_promoted_type(target, expr->binary.lhs);
            default: break;
        }
    } else if (expr->kind == SC_EXPR_UNARY) {
        switch (expr->unary.op) {
            case SC_TOK_BANG:
                return (ScType){ .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
            case SC_TOK_PLUS: case SC_TOK_MINUS: case SC_TOK_TILDE:
                return sc_generic_promoted_type(target, expr->unary.operand);
            default: break;
        }
    } else if (expr->kind == SC_EXPR_TERNARY) {
        return sc_generic_common_arithmetic(target, expr->ternary.then_expr, expr->ternary.else_expr, type);
    }
    return type;
}
