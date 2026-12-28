#include "sema/ctype.h"

#include "sema/layout.h"

/* Checked expression trees are depth limited. Inspect only the address
 * computation, including calls below arithmetic and conditional indices. */
bool sc_address_calls(const ScExpr *e) {
    while (e) {
        switch (e->kind) {
            case SC_EXPR_CALL: return true;
            case SC_EXPR_TAKE: e = e->take.place; break;
            case SC_EXPR_INIT_LIST:
                for (size_t i = 0; i < e->init_list.count; ++i) {
                    if (sc_address_calls(e->init_list.items[i].value)) return true;
                }
                return false;
            case SC_EXPR_BIT_CAST:
            case SC_EXPR_CAST: e = e->cast.expr; break;
            case SC_EXPR_UNARY: e = e->unary.operand; break;
            case SC_EXPR_MEMBER: e = e->member.base; break;
            case SC_EXPR_SUBSLICE:
                if (sc_address_calls(e->subslice.base) || sc_address_calls(e->subslice.lo)) return true;
                e = e->subslice.hi;
                break;
            case SC_EXPR_INDEX:
                if (sc_address_calls(e->index.index)) return true;
                e = e->index.base;
                break;
            case SC_EXPR_BINARY:
                if (sc_address_calls(e->binary.lhs)) return true;
                e = e->binary.rhs;
                break;
            case SC_EXPR_TERNARY:
                if (sc_address_calls(e->ternary.cond) ||
                    sc_address_calls(e->ternary.then_expr)) return true;
                e = e->ternary.else_expr;
                break;
            case SC_EXPR_INT: case SC_EXPR_FLOAT: case SC_EXPR_BOOL:
            case SC_EXPR_CHAR: case SC_EXPR_STR: case SC_EXPR_NULLPTR:
            case SC_EXPR_IDENT: case SC_EXPR_TYPE_QUERY: case SC_EXPR_SIZEOF_EXPR:
            case SC_EXPR_ARENA_ALLOC: case SC_EXPR_DROP_FREE: case SC_EXPR_GENERIC:
                return false;
        }
    }
    return false;
}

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

ScCType sc_ctype_common_float(ScCType a, ScCType b) {
    bool af = a.kind == SC_C_FLOAT, bf = b.kind == SC_C_FLOAT;
    if ((af && (bf || sc_ctype_is_int(b))) || (bf && sc_ctype_is_int(a))) {
        bool wide = (af && a.bits == 64) || (bf && b.bits == 64);
        return (ScCType){ .kind = SC_C_FLOAT, .bits = wide ? 64 : 32 };
    }
    return (ScCType){};
}

static const ScStructInfo *sc_member_record(const ScExpr *e) {
    if (e == nullptr || e->kind != SC_EXPR_MEMBER) return nullptr;
    const ScType *bt = e->member.base->ty;
    if (bt != nullptr && e->member.is_arrow && bt->kind == SC_TY_PTR) bt = bt->ptr.inner;
    return bt != nullptr && bt->kind == SC_TY_STRUCT ? bt->record : nullptr;
}

bool sc_expr_packed_member(const ScExpr *e) {
    const ScStructInfo *record = sc_member_record(e);
    return record != nullptr && record->is_packed;
}

const ScStructField *sc_expr_bitfield(const ScExpr *e) {
    const ScStructInfo *record = sc_member_record(e);
    if (record == nullptr) return nullptr;
    for (size_t i = 0; i < record->field_count; ++i) {
        if (record->fields[i].name == e->member.field) {
            return record->fields[i].is_bitfield ? &record->fields[i] : nullptr;
        }
    }
    return nullptr;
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

/* Fixed-width spellings describe target typedefs. Equal widths alone do
 * not make C types compatible, such as long and long long on LP64. */
static ScPrimKind sc_generic_primitive(const ScTargetInfo *target, ScPrimKind prim) {
    switch (prim) {
        case SC_PRIM_I64: return sc_target_int64_is_long(target) ? SC_PRIM_LONG : SC_PRIM_LLONG;
        case SC_PRIM_U64: return sc_target_int64_is_long(target) ? SC_PRIM_ULONG : SC_PRIM_ULLONG;
        case SC_PRIM_ISIZE: return sc_target_size_is_long(target) ? SC_PRIM_LONG : SC_PRIM_LLONG;
        case SC_PRIM_USIZE: return sc_target_size_is_long(target) ? SC_PRIM_ULONG : SC_PRIM_ULLONG;
        default: return prim;
    }
}

/* What a comparison of two types may overlook. Everything else must match. */
typedef struct ScTypeRules {
    const ScTargetInfo *target; /* Compare integer names as C does, or nullptr for exact kinds. */
    bool return_quals;          /* Qualifiers of a returned value itself count. */
    bool param_quals;           /* Qualifiers of a parameter variable itself count. */
} ScTypeRules;

static bool sc_types_match(ScTypeRules rules, const ScType *a, const ScType *b);

/* The same type for an object two views share: neither may see a qualifier
 * the other does not, since either view can store into it. */
static bool sc_objects_match(ScTypeRules rules, const ScType *a, const ScType *b) {
    if (a == b) return true;
    if (a == nullptr || b == nullptr) return false;
    if (a->kind == SC_TY_ERROR || b->kind == SC_TY_ERROR) return true;
    return sc_quals_equal(sc_type_quals(a), sc_type_quals(b)) && sc_types_match(rules, a, b);
}

/* A parameter or returned value is a copy, so its own qualifiers can differ.
 * An array parameter is a view of the caller's elements and theirs cannot. */
static bool sc_values_match(ScTypeRules rules, bool quals, const ScType *a, const ScType *b) {
    if (quals || (a != nullptr && a->kind == SC_TY_ARRAY)) return sc_objects_match(rules, a, b);
    return sc_types_match(rules, a, b);
}

bool sc_func_locks_equal(const ScSymId *a, uint8_t ac, const ScSymId *b, uint8_t bc) {
    if (ac != bc) return false;
    for (uint8_t i = 0; i < ac; ++i) {
        bool found = false;
        for (uint8_t j = 0; j < bc; ++j) {
            if (a[i] == b[j]) { found = true; break; }
        }
        if (!found) return false;
    }
    return true;
}

/*
 * Every type comparison ends here. The outermost qualifiers are the caller's
 * to check; every kind and qualifier below them counts. Lifetime names are the
 * exception: they are local to a declaration, and region checking treats a
 * call through a pointer as if any input could reach any output.
 */
static bool sc_types_match(ScTypeRules rules, const ScType *a, const ScType *b) {
    if (a == b) return true;
    if (a == nullptr || b == nullptr) return false;
    if (a->kind == SC_TY_ERROR || b->kind == SC_TY_ERROR) return true;
    if (a->kind != b->kind) {
        if (rules.target == nullptr) return false;
        if (b->kind == SC_TY_ENUM) {
            const ScType *swap = a;
            a = b;
            b = swap;
        }
        return a->kind == SC_TY_ENUM && b->kind == SC_TY_PRIM &&
               sc_generic_primitive(rules.target, a->enum_info->underlying) ==
                   sc_generic_primitive(rules.target, b->prim);
    }
    switch (a->kind) {
        case SC_TY_ERROR:
        case SC_TY_NULLPTR:
            return true;
        case SC_TY_PRIM:
            if (rules.target == nullptr) return a->prim == b->prim;
            return sc_generic_primitive(rules.target, a->prim) == sc_generic_primitive(rules.target, b->prim);
        case SC_TY_STRUCT:
            return a->record == b->record;
        case SC_TY_ENUM:
            return a->enum_info == b->enum_info;
        case SC_TY_BITINT:
            return a->bitint.bits == b->bitint.bits && a->bitint.is_unsigned == b->bitint.is_unsigned;
        case SC_TY_PTR:
            return a->ptr.is_owned == b->ptr.is_owned && a->ptr.is_nullable == b->ptr.is_nullable &&
                   a->ptr.is_static_lt == b->ptr.is_static_lt && a->ptr.is_noescape == b->ptr.is_noescape &&
                   sc_objects_match(rules, a->ptr.inner, b->ptr.inner);
        case SC_TY_ARRAY:
            return a->array.len == b->array.len && sc_types_match(rules, a->array.elem, b->array.elem);
        case SC_TY_SLICE:
            return a->slice.is_owned == b->slice.is_owned &&
                   sc_quals_equal(sc_slice_elem_quals(a), sc_slice_elem_quals(b)) &&
                   sc_types_match(rules, a->slice.elem, b->slice.elem);
        case SC_TY_FUNC:
            if (a->func.param_count != b->func.param_count || a->func.is_variadic != b->func.is_variadic ||
                a->func.is_unsafe != b->func.is_unsafe ||
                !sc_func_locks_equal(a->func.requires_locks, a->func.requires_lock_count,
                                     b->func.requires_locks, b->func.requires_lock_count) ||
                !sc_values_match(rules, rules.return_quals, a->func.ret, b->func.ret)) return false;
            for (size_t i = 0; i < a->func.param_count; ++i) {
                if (!sc_values_match(rules, rules.param_quals, a->func.params[i], b->func.params[i])) return false;
            }
            return true;
    }
    return false;
}

bool sc_types_equal(const ScType *a, const ScType *b) {
    return sc_types_match((ScTypeRules){}, a, b);
}

/* The records already searched. A larger graph counts as reaching the type. */
typedef struct ScTypeSearch {
    const ScStructInfo *seen[128];
    size_t count;
} ScTypeSearch;

static const ScType *sc_type_element(const ScType *t) {
    while (t != nullptr && t->kind == SC_TY_ARRAY) t = t->array.elem;
    return t;
}

static bool sc_type_part_is(ScTypeSearch *search, const ScType *part, const ScType *want) {
    part = sc_type_element(part);
    if (part == nullptr || sc_types_equal(part, want)) return true;
    if (sc_type_is_owned(part)) {
        const ScType *owned = part->kind == SC_TY_STRUCT ? nullptr : sc_type_pointee(part);
        if (owned != nullptr) return sc_type_part_is(search, owned, want);
    }
    if (part->kind == SC_TY_PRIM) return part->prim == SC_PRIM_VOID;
    if (part->kind != SC_TY_STRUCT) return false;
    const ScStructInfo *record = part->record;
    if (record->is_cell || (record->field_count == 0 && record->completion_order == SIZE_MAX)) return true;
    for (size_t i = 0; i < search->count; ++i) {
        if (search->seen[i] == record) return false;
    }
    if (search->count == sizeof search->seen / sizeof *search->seen) return true;
    search->seen[search->count++] = record;
    for (size_t i = 0; i < record->field_count; ++i) {
        if (sc_type_part_is(search, record->fields[i].type, want)) return true;
    }
    return false;
}

ScRefRelation sc_type_ref_relation(const ScType *from, const ScType *to) {
    from = sc_type_element(from);
    to = sc_type_element(to);
    if (from == nullptr || to == nullptr || (to->kind == SC_TY_PRIM && to->prim == SC_PRIM_VOID)) {
        return (ScRefRelation){ .copied = true, .derived = true };
    }
    ScTypeSearch search = {};
    if (!sc_types_equal(from, to)) return (ScRefRelation){ .derived = sc_type_part_is(&search, from, to) };
    ScRefRelation relation = { .copied = true };
    if (from->kind == SC_TY_STRUCT) {
        for (size_t i = 0; i < from->record->field_count && !relation.derived; ++i) {
            relation.derived = sc_type_part_is(&search, from->record->fields[i].type, to);
        }
    } else if (sc_type_is_owned(from)) {
        relation.derived = sc_type_part_is(&search, sc_type_pointee(from), to);
    }
    return relation;
}

bool sc_typedef_types_same(const ScType *a, const ScType *b) {
    return sc_objects_match((ScTypeRules){ .return_quals = true, .param_quals = true }, a, b);
}

bool sc_ctype_generic_compatible(const ScTargetInfo *target, const ScType *a, const ScType *b) {
    if (a == nullptr || b == nullptr) return a == b;
    /* _Static and _Noescape on the value itself describe where it came from,
     * so a string literal still selects `const char *`. */
    ScType left = *a, right = *b;
    if (left.kind == SC_TY_PTR) left.ptr.is_static_lt = left.ptr.is_noescape = false;
    if (right.kind == SC_TY_PTR) right.ptr.is_static_lt = right.ptr.is_noescape = false;
    return sc_objects_match((ScTypeRules){ .target = target, .return_quals = true }, &left, &right);
}

static ScType sc_promoted_operand(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *expr) {
    ScType type = sc_ctype_value_type(target, diag, expr);
    if (type.kind == SC_TY_ENUM) {
        type = (ScType){ .kind = SC_TY_PRIM, .prim = type.enum_info->underlying };
    }
    ScCType ctype = sc_ctype_of_place(target, expr, &type);
    if (sc_ctype_is_int(ctype) && !ctype.bit_precise && ctype.bits < 32) {
        return (ScType){ .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
    }
    return type;
}

static uint64_t sc_integer_rank(const ScTargetInfo *target, const ScType *type, ScCType ctype) {
    uint64_t rank = (uint64_t)ctype.bits * 4U;
    if (type->kind == SC_TY_BITINT) return rank;
    switch (sc_generic_primitive(target, type->prim)) {
        case SC_PRIM_LONG: case SC_PRIM_ULONG: return rank + 2U;
        case SC_PRIM_LLONG: case SC_PRIM_ULLONG: return rank + 3U;
        default: return rank + 1U;
    }
}

static ScType sc_common_arithmetic(const ScTargetInfo *target, ScDiagEngine *diag,
                                   const ScExpr *a, const ScExpr *b, ScType fallback, bool permits_float) {
    ScType lhs = sc_promoted_operand(target, diag, a);
    ScType rhs = sc_promoted_operand(target, diag, b);
    ScCType l = sc_ctype_of_type(target, &lhs), r = sc_ctype_of_type(target, &rhs);
    if (l.kind == SC_C_OTHER || r.kind == SC_C_OTHER) return fallback;
    ScCType floating = sc_ctype_common_float(l, r);
    if (floating.kind == SC_C_FLOAT) {
        return (ScType){ .kind = SC_TY_PRIM, .prim = permits_float && floating.bits == 32 ? SC_PRIM_F32 : SC_PRIM_F64 };
    }
    bool right_higher = sc_integer_rank(target, &rhs, r) > sc_integer_rank(target, &lhs, l);
    ScType higher = right_higher ? rhs : lhs;
    ScCType high = right_higher ? r : l;
    if (!sc_ctype_common(l, r).is_u || high.is_u) return higher;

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
static ScType sc_value_type(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *expr) {
    ScType type = *expr->ty;
    if (expr->kind == SC_EXPR_BINARY) {
        switch (expr->binary.op) {
            case SC_TOK_EQEQ: case SC_TOK_BANG_EQ: case SC_TOK_LT: case SC_TOK_LT_EQ:
            case SC_TOK_GT: case SC_TOK_GT_EQ: case SC_TOK_AMPAMP: case SC_TOK_PIPEPIPE:
                return (ScType){ .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
            case SC_TOK_PLUS: case SC_TOK_MINUS: case SC_TOK_STAR: case SC_TOK_SLASH:
                return sc_common_arithmetic(target, diag, expr->binary.lhs, expr->binary.rhs, type, true);
            case SC_TOK_PERCENT: case SC_TOK_AMP: case SC_TOK_PIPE: case SC_TOK_CARET:
                return sc_common_arithmetic(target, diag, expr->binary.lhs, expr->binary.rhs, type, false);
            case SC_TOK_LSHIFT: case SC_TOK_RSHIFT:
                return sc_promoted_operand(target, diag, expr->binary.lhs);
            default: break;
        }
    } else if (expr->kind == SC_EXPR_UNARY) {
        switch (expr->unary.op) {
            case SC_TOK_BANG:
                return (ScType){ .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
            case SC_TOK_PLUS: case SC_TOK_MINUS: case SC_TOK_TILDE:
                return sc_promoted_operand(target, diag, expr->unary.operand);
            default: break;
        }
    } else if (expr->kind == SC_EXPR_TERNARY) {
        return sc_common_arithmetic(target, diag, expr->ternary.then_expr, expr->ternary.else_expr, type, true);
    }
    return type;
}

ScType sc_ctype_value_type(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *expr) {
    if (expr == nullptr || expr->ty == nullptr || !sc_recursion_enter(diag, expr->span)) {
        return (ScType){ .kind = SC_TY_ERROR };
    }
    ScType result = sc_value_type(target, diag, expr);
    sc_recursion_leave(diag);
    return result;
}

ScCType sc_ctype_of_expr(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *expr) {
    ScType type = sc_ctype_value_type(target, diag, expr);
    return sc_ctype_of_place(target, expr, &type);
}
