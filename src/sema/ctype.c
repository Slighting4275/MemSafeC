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
    const ScStructField *bf = sc_expr_bitfield(e);
    if (bf != nullptr) {
        /* A bitfield declared with a type of at most 32 bits is an N-bit value,
         * so integer promotion turns `unsigned x : 5` into int (C23 6.3.1.1).
         * Wider declared types keep the declared type (as Clang does; Backend A
         * casts such reads so GCC's width-typed arithmetic matches). */
        ScCType d = sc_ctype_of_type(t, e->ty);
        if (d.kind == SC_C_INT && d.bits <= 32 && bf->bit_width < d.bits) {
            return (ScCType){ SC_C_INT, bf->bit_width, d.is_u, false };
        }
        return d;
    }
    return sc_ctype_of_type(t, e->ty);
}
