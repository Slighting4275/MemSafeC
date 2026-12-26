#include "check/check.h"
#include "sema/checks.h"
#include "sema/ctype.h"
#include "sema/layout.h"

#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Host arithmetic for interval endpoints spanning both signed and unsigned C types. */
typedef signed _BitInt(128) ScVrpInt;

typedef struct ScRange {
    ScVrpInt lo, hi;
} ScRange;

typedef struct ScIntType {
    uint8_t bits; /* 0 for unmodeled values, 1 for bool */
    bool is_unsigned;
} ScIntType;

/* An affine bound over one declaration. A slice declaration denotes its length. */
typedef struct ScBound {
    const ScVrpBinding *binding;
    int64_t scale;
    ScVrpInt offset;
    bool valid;
} ScBound;

typedef struct ScValue {
    ScIntType type;
    ScRange range;
    ScBound bound;
} ScValue;

typedef struct ScRelation {
    ScBound lhs, rhs;
    bool strict;
} ScRelation;

typedef struct ScWindow {
    ScBound increment, start, end;
    bool strict;
} ScWindow;

static constexpr size_t SC_VRP_MAX_RELATIONS = 24;
static constexpr size_t SC_VRP_MAX_WINDOWS = 8;

/* A remaining-length guard end - start >= minimum seen before start <= end
 * was proven: it becomes the relation start + minimum <= end once a checked
 * read bounds start (sc_sequenced_reads). */
typedef struct ScPending {
    ScBound start, end;
    ScIntType type;
    ScVrpInt minimum;
    bool strict;
} ScPending;

static constexpr size_t SC_VRP_MAX_PENDING = 8;
static constexpr size_t SC_VRP_EXIT = SIZE_MAX;

typedef struct ScVrpState {
    ScRange *ranges;
    ScRelation relations[SC_VRP_MAX_RELATIONS];
    size_t relation_count;
    ScWindow windows[SC_VRP_MAX_WINDOWS];
    size_t window_count;
    ScPending pending[SC_VRP_MAX_PENDING];
    size_t pending_count;
    bool reachable;
} ScVrpState;

typedef struct ScVrpBlock {
    ScExpr *expr;
    const ScVrpBinding *decl;
    size_t next, otherwise;
    bool branch;
    bool widen;
    bool entry;
} ScVrpBlock;

typedef struct ScVrpLabel {
    ScSymId name;
    size_t block;
    struct ScVrpLabel *next;
} ScVrpLabel;

typedef struct ScVrp {
    const ScSemaContext *sema;
    ScArena scratch;
    ScVrpBlock *blocks;
    size_t block_count, block_cap;
    ScVrpLabel *labels;
    const ScVrpBinding *bindings;
    size_t binding_count;
    bool has_defer;
    ScRelation cursor_limits[16];
    size_t cursor_limit_count;
} ScVrp;

static ScIntType sc_int_type(const ScVrp *v, const ScType *ty) {
    if (ty == nullptr) return (ScIntType){};
    if (ty->kind == SC_TY_PRIM && ty->prim == SC_PRIM_BOOL) return (ScIntType){ 1, true };
    if (ty->kind != SC_TY_PRIM || !sc_type_is_integer(ty)) return (ScIntType){};
    return (ScIntType){ (uint8_t)(8 * sc_layout_prim(v->sema->target, ty->prim).size),
                        sc_ctype_is_unsigned(v->sema->target, ty) };
}

static ScIntType sc_binding_type(const ScVrp *v, const ScVrpBinding *b) {
    return sc_int_type(v, b->type->kind == SC_TY_SLICE ? v->sema->ty_usize : b->type);
}

static ScRange sc_type_range(ScIntType t) {
    if (t.bits == 0) return (ScRange){ -(ScVrpInt)UINT64_MAX, UINT64_MAX };
    ScVrpInt half = (ScVrpInt)1 << (t.bits - 1);
    return t.is_unsigned ? (ScRange){ 0, 2 * half - 1 } : (ScRange){ -half, half - 1 };
}

static ScCType sc_cint(ScIntType t) { return (ScCType){ t.bits ? SC_C_INT : SC_C_OTHER, t.bits, t.is_unsigned, false }; }

static ScIntType sc_int_from(ScCType c) { return (ScIntType){ (uint8_t)c.bits, c.is_u }; }

/* Promotion and the usual arithmetic conversions are the shared C rules
 * (sema/ctype.c): native lowering emits arithmetic under the same rules. */
static ScIntType sc_promote(ScIntType t) { return sc_int_from(sc_ctype_promote(sc_cint(t))); }

static ScIntType sc_common_type(ScIntType a, ScIntType b) {
    return sc_int_from(sc_ctype_common(sc_cint(a), sc_cint(b)));
}

static ScBound sc_constant_bound(ScVrpInt n) {
    return (ScBound){ .offset = n, .valid = true };
}

static ScBound sc_binding_bound(const ScVrpBinding *b) {
    return (ScBound){ .binding = b, .scale = 1, .valid = true };
}

static ScValue sc_unknown_value(ScIntType t) {
    return (ScValue){ .type = t, .range = sc_type_range(t) };
}

static ScValue sc_constant_value(ScIntType t, ScVrpInt n) {
    return (ScValue){ .type = t, .range = { n, n }, .bound = sc_constant_bound(n) };
}

static bool sc_in_range(ScRange r, ScRange limit) {
    return r.lo >= limit.lo && r.hi <= limit.hi;
}

static ScValue sc_convert(ScValue x, ScIntType t) {
    if (x.type.bits == 0 || t.bits == 0) return sc_unknown_value(t);
    if (sc_in_range(x.range, sc_type_range(t))) {
        x.type = t;
        return x;
    }
    if (t.bits == 1) {
        if (x.range.lo > 0 || x.range.hi < 0) return sc_constant_value(t, 1);
    } else if (t.is_unsigned && x.range.lo == x.range.hi) {
        ScVrpInt n = x.range.lo & sc_type_range(t).hi;
        return sc_constant_value(t, n);
    }
    /* Signed out-of-range conversions and unsigned intervals spanning a wrap
     * get the destination's full range, with no relation to the input. */
    return sc_unknown_value(t);
}

static bool sc_tracks(const ScVrp *v, const ScVrpBinding *b) {
    return b != nullptr && b->type != nullptr && !b->type->is_volatile &&
           sc_binding_type(v, b).bits != 0 &&
           !b->written_in_defer && !(v->has_defer && b->address_taken);
}

static ScValue sc_binding_value(const ScVrp *v, const ScVrpState *s, const ScVrpBinding *b) {
    ScIntType t = sc_binding_type(v, b);
    if (s->ranges == nullptr || !sc_tracks(v, b)) return sc_unknown_value(t);
    return (ScValue){ .type = t, .range = s->ranges[b->id], .bound = sc_binding_bound(b) };
}

static bool sc_bound_equal(ScBound a, ScBound b) {
    return a.valid && b.valid && a.binding == b.binding && a.scale == b.scale && a.offset == b.offset;
}

static ScBound sc_bound_transform(ScBound b, ScVrpInt scale, ScVrpInt offset) {
    if (!b.valid || scale < -INT64_MAX || scale > INT64_MAX) return (ScBound){};
    ScVrpInt factor = scale * b.scale;
    ScVrpInt bias = scale * b.offset + offset;
    if (factor < -INT64_MAX || factor > INT64_MAX ||
        bias < -(ScVrpInt)UINT64_MAX || bias > (ScVrpInt)UINT64_MAX) return (ScBound){};
    if (factor == 0) return sc_constant_bound(bias);
    return (ScBound){ .binding = b.binding, .scale = (int64_t)factor, .offset = bias, .valid = true };
}

static ScValue sc_right_shift(ScValue a, ScValue b) {
    ScIntType t = sc_promote(a.type);
    a = sc_convert(a, t);
    if (t.bits == 0 || b.type.bits == 0 || b.range.lo != b.range.hi ||
        b.range.lo < 0 || b.range.lo >= t.bits || a.range.lo < 0) return sc_unknown_value(t);
    unsigned shift = (unsigned)b.range.lo;
    ScRange r = { a.range.lo >> shift, a.range.hi >> shift };
    if (r.lo == r.hi) return sc_constant_value(t, r.lo);
    return (ScValue){ .type = t, .range = r };
}

static ScValue sc_arithmetic(ScTokKind op, ScValue a, ScValue b) {
    if (op == SC_TOK_RSHIFT) return sc_right_shift(a, b);
    ScIntType t = sc_common_type(a.type, b.type);
    if (t.bits == 0) return sc_unknown_value(t);
    a = sc_convert(a, t);
    b = sc_convert(b, t);
    ScRange r;
    ScBound term = {};
    bool a_const = a.range.lo == a.range.hi;
    bool b_const = b.range.lo == b.range.hi;
    switch (op) {
        case SC_TOK_PLUS:
            r = (ScRange){ a.range.lo + b.range.lo, a.range.hi + b.range.hi };
            if (b_const) term = sc_bound_transform(a.bound, 1, b.range.lo);
            else if (a_const) term = sc_bound_transform(b.bound, 1, a.range.lo);
            break;
        case SC_TOK_MINUS:
            r = (ScRange){ a.range.lo - b.range.hi, a.range.hi - b.range.lo };
            if (b_const) term = sc_bound_transform(a.bound, 1, -b.range.lo);
            else if (a_const) term = sc_bound_transform(b.bound, -1, a.range.lo);
            break;
        case SC_TOK_STAR: {
            if (!a_const && !b_const) return sc_unknown_value(t);
            ScVrpInt k = a_const ? a.range.lo : b.range.lo;
            ScValue x = a_const ? b : a;
            if (k != 0) {
                ScVrpInt limit = (ScVrpInt)UINT64_MAX / (k < 0 ? -k : k);
                if (x.range.lo < -limit || x.range.hi > limit) return sc_unknown_value(t);
            }
            r = k >= 0 ? (ScRange){ x.range.lo * k, x.range.hi * k }
                       : (ScRange){ x.range.hi * k, x.range.lo * k };
            term = sc_bound_transform(x.bound, k, 0);
            break;
        }
        case SC_TOK_SLASH:
        case SC_TOK_PERCENT:
            if (!b_const || b.range.lo <= 0 || a.range.lo < 0) return sc_unknown_value(t);
            if (op == SC_TOK_SLASH) r = (ScRange){ a.range.lo / b.range.lo, a.range.hi / b.range.lo };
            else if (a_const) {
                ScVrpInt rem = a.range.lo % b.range.lo;
                r = (ScRange){ rem, rem };
            } else r = (ScRange){ 0, b.range.lo - 1 };
            break;
        case SC_TOK_AMP:
            if (a.range.lo < 0 && b.range.lo < 0) return sc_unknown_value(t);
            r = (ScRange){ 0, a.range.lo >= 0 && (b.range.lo < 0 || a.range.hi < b.range.hi)
                                  ? a.range.hi : b.range.hi };
            break;
        default:
            return sc_unknown_value(t);
    }
    if (!sc_in_range(r, sc_type_range(t))) return sc_unknown_value(t);
    if (r.lo == r.hi) term = sc_constant_bound(r.lo);
    return (ScValue){ .type = t, .range = r, .bound = term };
}

static ScValue sc_arithmetic_on_path(const ScVrp *v, const ScVrpState *s, ScTokKind op,
                                      ScValue a, ScValue b);

static bool sc_slice_len(const ScVrp *v, const ScExpr *e) {
    return e->kind == SC_EXPR_MEMBER && !e->member.is_arrow && e->member.base->ty != nullptr &&
           e->member.base->ty->kind == SC_TY_SLICE &&
           strcmp(sc_intern_str(v->sema->intern, e->member.field), "len") == 0;
}

static bool sc_is_array_param_place(const ScExpr *e) {
    switch (e->kind) {
        case SC_EXPR_IDENT: return e->is_array_param;
        case SC_EXPR_INDEX: return sc_is_array_param_place(e->index.base);
        case SC_EXPR_MEMBER: return sc_is_array_param_place(e->member.base);
        default: return false;
    }
}

/* A conditional expression over arrays decays to a pointer in C. Its
 * annotated type alone does not establish which object it designates. */
static bool sc_fixed_array(const ScExpr *e) {
    if (e->ty == nullptr || e->ty->kind != SC_TY_ARRAY) return false;
    switch (e->kind) {
        case SC_EXPR_IDENT: return !e->is_array_param;
        case SC_EXPR_MEMBER: return !sc_is_array_param_place(e);
        case SC_EXPR_INDEX:
            return e->index.base->ty != nullptr &&
                   (e->index.base->ty->kind == SC_TY_SLICE || sc_fixed_array(e->index.base));
        case SC_EXPR_INIT_LIST: return e->init_list.type != nullptr;
        default: return false;
    }
}

static ScValue sc_value_impl(const ScVrp *v, const ScVrpState *s, const ScExpr *e);

static ScValue sc_value(const ScVrp *v, const ScVrpState *s, const ScExpr *e) {
    ScDiagEngine *diag = v->sema->diag;
    if (e == nullptr || !sc_recursion_enter(diag, e->span)) return sc_unknown_value((ScIntType){});
    ScValue val = sc_value_impl(v, s, e);
    sc_recursion_leave(diag);
    return val;
}

static ScValue sc_value_impl(const ScVrp *v, const ScVrpState *s, const ScExpr *e) {
    ScIntType t = sc_int_type(v, e->ty);
    switch (e->kind) {
        case SC_EXPR_INT:
            return sc_constant_value(t, e->int_lit.val);
        case SC_EXPR_BOOL:
            return sc_constant_value(t, e->bool_val);
        case SC_EXPR_CHAR:
            return sc_convert(sc_constant_value((ScIntType){ 64, true }, e->char_val), t);
        case SC_EXPR_TYPE_QUERY:
            return sc_constant_value(t, e->type_query.value);
        case SC_EXPR_SIZEOF_EXPR: {
            if (sc_expr_is_open_end(e)) return sc_unknown_value(t);
            const ScExpr *operand = e->sizeof_expr.expr;
            if ((operand->kind == SC_EXPR_IDENT || operand->kind == SC_EXPR_INDEX ||
                 operand->kind == SC_EXPR_MEMBER || operand->kind == SC_EXPR_CAST) &&
                !sc_is_array_param_place(operand)) {
                return sc_constant_value(t, e->sizeof_expr.value);
            }
            return sc_unknown_value(t);
        }
        case SC_EXPR_IDENT:
            if (t.bits != 0 && e->vrp_binding != nullptr) return sc_binding_value(v, s, e->vrp_binding);
            return sc_unknown_value(t);
        case SC_EXPR_MEMBER:
            if (sc_slice_len(v, e) && e->member.base->vrp_binding != nullptr) {
                return sc_binding_value(v, s, e->member.base->vrp_binding);
            }
            /* Bitfield promotions also depend on field width. An ordinary
             * type's signedness alone cannot justify refining either edge. */
            if (sc_expr_bitfield(e) != nullptr) return sc_unknown_value((ScIntType){});
            return sc_unknown_value(t);
        case SC_EXPR_CAST:
            return sc_convert(sc_value(v, s, e->cast.expr), t);
        case SC_EXPR_UNARY:
            if (e->unary.op == SC_TOK_PLUS) {
                ScValue a = sc_value(v, s, e->unary.operand);
                return sc_convert(a, sc_promote(a.type));
            }
            if (e->unary.op == SC_TOK_MINUS) {
                ScValue a = sc_value(v, s, e->unary.operand);
                return sc_arithmetic(SC_TOK_MINUS, sc_constant_value(sc_promote(a.type), 0), a);
            }
            if (e->unary.op == SC_TOK_BANG) return sc_unknown_value((ScIntType){ 1, true });
            return sc_unknown_value((ScIntType){});
        case SC_EXPR_BINARY:
            switch (e->binary.op) {
                case SC_TOK_EQEQ: case SC_TOK_BANG_EQ: case SC_TOK_LT: case SC_TOK_LT_EQ:
                case SC_TOK_GT: case SC_TOK_GT_EQ: case SC_TOK_AMPAMP: case SC_TOK_PIPEPIPE:
                    return sc_unknown_value((ScIntType){ 1, true });
                default:
                    return sc_arithmetic_on_path(v, s, e->binary.op, sc_value(v, s, e->binary.lhs),
                                                 sc_value(v, s, e->binary.rhs));
            }
        case SC_EXPR_INDEX:
        case SC_EXPR_CALL:
        case SC_EXPR_INIT_LIST:
            return sc_unknown_value(t);
        default:
            return sc_unknown_value((ScIntType){});
    }
}

static void sc_invalidate(const ScVrp *v, ScVrpState *s, const ScVrpBinding *b) {
    if (b == nullptr || s->ranges == nullptr) return;
    s->ranges[b->id] = sc_type_range(sc_binding_type(v, b));
    size_t kept = 0;
    for (size_t i = 0; i < s->relation_count; ++i) {
        ScRelation r = s->relations[i];
        if (r.lhs.binding != b && r.rhs.binding != b) s->relations[kept++] = r;
    }
    s->relation_count = kept;
    kept = 0;
    for (size_t i = 0; i < s->window_count; ++i) {
        ScWindow w = s->windows[i];
        if (w.increment.binding != b && w.start.binding != b && w.end.binding != b) s->windows[kept++] = w;
    }
    s->window_count = kept;
    kept = 0;
    for (size_t i = 0; i < s->pending_count; ++i) {
        ScPending p = s->pending[i];
        if (p.start.binding != b && p.end.binding != b) s->pending[kept++] = p;
    }
    s->pending_count = kept;
}

static void sc_invalidate_aliases(const ScVrp *v, ScVrpState *s) {
    for (const ScVrpBinding *b = v->bindings; b != nullptr; b = b->next) {
        if (b->address_taken) sc_invalidate(v, s, b);
    }
}

static bool sc_relation_in(const ScVrpState *s, ScRelation r) {
    for (size_t i = 0; i < s->relation_count; ++i) {
        ScRelation other = s->relations[i];
        if ((!r.strict || other.strict) && sc_bound_equal(r.lhs, other.lhs) &&
            sc_bound_equal(r.rhs, other.rhs)) return true;
    }
    return false;
}

static void sc_add_relation(ScVrpState *s, ScBound a, ScBound b, bool strict) {
    if (!a.valid || !b.valid || (a.binding == nullptr && b.binding == nullptr) ||
        sc_bound_equal(a, b) || s->relation_count == SC_VRP_MAX_RELATIONS) return;
    ScRelation r = { .lhs = a, .rhs = b, .strict = strict };
    if (!sc_relation_in(s, r)) s->relations[s->relation_count++] = r;
}

static bool sc_window_in(const ScVrpState *s, ScWindow w) {
    for (size_t i = 0; i < s->window_count; ++i) {
        ScWindow other = s->windows[i];
        if ((!w.strict || other.strict) && sc_bound_equal(w.start, other.start) &&
            sc_bound_equal(w.increment, other.increment) && sc_bound_equal(w.end, other.end)) return true;
    }
    return false;
}

static bool sc_pending_in(const ScVrpState *s, ScPending p) {
    for (size_t i = 0; i < s->pending_count; ++i) {
        ScPending other = s->pending[i];
        if ((!p.strict || other.strict) && sc_bound_equal(p.start, other.start) &&
            sc_bound_equal(p.end, other.end) && p.type.bits == other.type.bits &&
            p.type.is_unsigned == other.type.is_unsigned && p.minimum == other.minimum) return true;
    }
    return false;
}

static ScRange sc_bound_range(const ScVrp *v, const ScVrpState *s, ScBound b) {
    if (b.binding == nullptr) return (ScRange){ b.offset, b.offset };
    ScRange x = sc_binding_value(v, s, b.binding).range;
    return b.scale > 0 ? (ScRange){ x.lo * b.scale + b.offset, x.hi * b.scale + b.offset }
                       : (ScRange){ x.hi * b.scale + b.offset, x.lo * b.scale + b.offset };
}

static ScValue sc_affine_value(const ScVrp *v, const ScVrpState *s, ScBound b, ScIntType type) {
    return (ScValue){ .type = type, .range = sc_bound_range(v, s, b), .bound = b };
}

/* Substitute a known integer upper bound into a monotone affine term.
 * A strict step contributes one unit before scaling: i < n implies
 * 2*i + 1 <= 2*n - 1. These are mathematical bounds, independent of the
 * source arithmetic, whose non-wrapping range is checked in sc_arithmetic. */
static ScBound sc_affine_upper(ScBound term, ScRelation relation) {
    ScBound from = relation.lhs;
    if (term.binding == nullptr || term.binding != from.binding || term.scale <= 0 ||
        from.scale <= 0 || term.scale % from.scale != 0) return (ScBound){};
    ScVrpInt scale = term.scale / from.scale;
    ScVrpInt offset = term.offset - scale * (from.offset + relation.strict);
    if (offset < -(ScVrpInt)UINT64_MAX || offset > (ScVrpInt)UINT64_MAX) return (ScBound){};
    return sc_bound_transform(relation.rhs, scale, offset);
}

static bool sc_affine_at_most(ScBound a, ScBound b, bool strict) {
    return a.valid && a.binding == b.binding && a.scale == b.scale &&
           (strict ? a.offset < b.offset : a.offset <= b.offset);
}

static bool sc_proves_affine(const ScVrp *v, const ScVrpState *s, ScBound term, ScBound limit, bool strict,
                             unsigned remaining, uint32_t used) {
    if (sc_affine_at_most(term, limit, strict)) return true;
    if (limit.binding == nullptr) {
        ScRange range = sc_bound_range(v, s, term);
        if (range.hi < limit.offset || (!strict && range.hi == limit.offset)) return true;
    }
    if (remaining == 0) return false;
    for (size_t i = 0; i < s->relation_count; ++i) {
        uint32_t bit = UINT32_C(1) << i;
        if (used & bit) continue;
        ScBound upper = sc_affine_upper(term, s->relations[i]);
        if (upper.valid && sc_proves_affine(v, s, upper, limit, strict, remaining - 1, used | bit)) return true;
    }
    return false;
}

static bool sc_proves_order(const ScVrp *v, const ScVrpState *s, ScValue a, ScValue b, bool strict) {
    if (a.type.bits == 0 || b.type.bits == 0) return false;
    if (a.range.hi < b.range.lo || (!strict && a.range.hi == b.range.lo)) return true;
    if (!a.bound.valid || !b.bound.valid) return false;
    if (!strict && sc_bound_equal(a.bound, b.bound)) return true;

    /* A stride can require the loop test, a preheader guard on the trip
     * count, and the relation from dividing the slice length. */
    if (a.bound.scale > 0 && (a.bound.scale > 1 || a.bound.offset != 0 || b.bound.offset != 0 ||
                              b.bound.binding == nullptr) &&
        sc_proves_affine(v, s, a.bound, b.bound, strict, 3, 0)) return true;
    if (a.bound.scale == 1) {
        for (size_t i = 0; i < s->relation_count; ++i) {
            ScBound upper = sc_affine_upper(a.bound, s->relations[i]);
            if (s->relations[i].lhs.offset != 0 && sc_affine_at_most(upper, b.bound, strict)) return true;
            if (upper.valid && upper.scale > 1 &&
                sc_proves_affine(v, s, upper, b.bound, strict, 3, UINT32_C(1) << i)) return true;
        }
    }

    /* Follow relational edges, keeping whether a strict step has occurred. */
    bool weak[SC_VRP_MAX_RELATIONS] = {};
    bool strong[SC_VRP_MAX_RELATIONS] = {};
    bool changed;
    do {
        changed = false;
        for (size_t j = 0; j < s->relation_count; ++j) {
            ScRelation r = s->relations[j];
            bool can_reach = sc_bound_equal(a.bound, r.lhs);
            bool via_strict = false;
            for (size_t i = 0; i < s->relation_count; ++i) {
                if (sc_bound_equal(s->relations[i].rhs, r.lhs)) {
                    can_reach |= weak[i];
                    via_strict |= strong[i];
                }
            }
            bool new_weak = can_reach || via_strict;
            bool new_strong = via_strict || (can_reach && r.strict);
            changed |= (new_weak && !weak[j]) || (new_strong && !strong[j]);
            weak[j] |= new_weak;
            strong[j] |= new_strong;
            if (weak[j]) {
                ScRange end = sc_bound_range(v, s, r.rhs);
                if (end.hi < b.range.lo ||
                    ((!strict || strong[j]) && (sc_bound_equal(r.rhs, b.bound) || end.hi == b.range.lo))) {
                    return true;
                }
            }
        }
    } while (changed);
    return false;
}

static ScValue sc_arithmetic_on_path(const ScVrp *v, const ScVrpState *s, ScTokKind op,
                                      ScValue a, ScValue b) {
    ScValue result = sc_arithmetic(op, a, b);
    if (result.bound.valid || result.type.bits == 0 || (op != SC_TOK_PLUS && op != SC_TOK_MINUS)) return result;
    ScIntType type = result.type;
    a = sc_convert(a, type);
    b = sc_convert(b, type);
    if (op == SC_TOK_PLUS && a.range.lo == a.range.hi) {
        ScValue swap = a;
        a = b;
        b = swap;
    }
    if (!a.bound.valid || b.range.lo != b.range.hi) return result;
    ScVrpInt offset = op == SC_TOK_PLUS ? b.range.lo : -b.range.lo;
    ScRange range = sc_type_range(type);
    if (offset > 0) {
        if (!sc_proves_order(v, s, a, sc_constant_value(type, range.hi - offset), false)) return result;
    } else if (!sc_proves_order(v, s, sc_constant_value(type, range.lo - offset), a, false)) {
        return result;
    }
    ScRange shifted = { a.range.lo + offset, a.range.hi + offset };
    if (shifted.lo > range.lo) range.lo = shifted.lo;
    if (shifted.hi < range.hi) range.hi = shifted.hi;
    return (ScValue){ .type = type, .range = range, .bound = sc_bound_transform(a.bound, 1, offset) };
}

/* A nonnegative sum bounded by an in-range slice length cannot wrap. Each
 * operand may use a smaller cursor, including an earlier match source. */
static bool sc_window_proves(const ScVrp *v, const ScVrpState *s, ScValue start,
                              ScValue increment, ScValue end, bool strict) {
    for (size_t i = 0; i < s->window_count; ++i) {
        ScWindow w = s->windows[i];
        if (!sc_proves_order(v, s, sc_affine_value(v, s, w.end, end.type), end, false)) continue;
        ScValue base = sc_affine_value(v, s, w.start, end.type);
        ScValue count = sc_affine_value(v, s, w.increment, end.type);
        if (sc_proves_order(v, s, start, base, false) &&
            sc_proves_order(v, s, increment, count, strict && !w.strict)) return true;
    }
    return false;
}

static bool sc_index_window_proves(const ScVrp *v, const ScVrpState *s, const ScExpr *index, ScValue end) {
    if (s->window_count == 0 || end.type.bits == 0 ||
        index->kind != SC_EXPR_BINARY || index->binary.op != SC_TOK_PLUS) return false;
    ScValue a = sc_value(v, s, index->binary.lhs);
    ScValue b = sc_value(v, s, index->binary.rhs);
    ScIntType t = sc_common_type(a.type, b.type);
    a = sc_convert(a, t);
    b = sc_convert(b, t);
    if (t.bits == 0 || a.range.lo < 0 || b.range.lo < 0 ||
        end.range.hi > sc_type_range(t).hi) return false;
    return sc_window_proves(v, s, a, b, end, true) || sc_window_proves(v, s, b, a, end, true);
}

static ScVrpState sc_clone_state(const ScVrp *v, const ScVrpState *s) {
    ScVrpState copy = *s;
    copy.ranges = nullptr;
    if (v->binding_count > 0) {
        copy.ranges = malloc(v->binding_count * sizeof(*copy.ranges));
        if (copy.ranges == nullptr) abort();
        memcpy(copy.ranges, s->ranges, v->binding_count * sizeof(*copy.ranges));
    }
    return copy;
}

static void sc_copy_state(const ScVrp *v, ScVrpState *to, const ScVrpState *from) {
    ScRange *ranges = to->ranges;
    *to = *from;
    to->ranges = ranges;
    if (v->binding_count > 0) memcpy(ranges, from->ranges, v->binding_count * sizeof(*ranges));
}

static bool sc_join(const ScVrp *v, ScVrpState *to, const ScVrpState *from, bool widen) {
    if (!from->reachable) return false;
    if (!to->reachable) {
        sc_copy_state(v, to, from);
        return true;
    }
    bool changed = false;
    for (const ScVrpBinding *b = v->bindings; b != nullptr; b = b->next) {
        ScRange *old = &to->ranges[b->id];
        ScRange in = from->ranges[b->id];
        ScRange max = sc_type_range(sc_binding_type(v, b));
        if (in.lo < old->lo) { old->lo = widen ? max.lo : in.lo; changed = true; }
        if (in.hi > old->hi) { old->hi = widen ? max.hi : in.hi; changed = true; }
    }
    size_t kept = 0;
    for (size_t i = 0; i < to->relation_count; ++i) {
        ScRelation r = to->relations[i];
        if (sc_relation_in(from, r)) to->relations[kept++] = r;
        else if (r.strict) {
            r.strict = false;
            if (sc_relation_in(from, r)) to->relations[kept++] = r;
            changed = true;
        } else changed = true;
    }
    to->relation_count = kept;
    kept = 0;
    for (size_t i = 0; i < to->window_count; ++i) {
        ScWindow w = to->windows[i];
        if (sc_window_in(from, w)) to->windows[kept++] = w;
        else {
            changed = true;
            w.strict = false;
            if (to->windows[i].strict && sc_window_in(from, w)) to->windows[kept++] = w;
        }
    }
    to->window_count = kept;
    kept = 0;
    for (size_t i = 0; i < to->pending_count; ++i) {
        ScPending p = to->pending[i];
        if (sc_pending_in(from, p)) to->pending[kept++] = p;
        else {
            changed = true;
            p.strict = false;
            if (to->pending[i].strict && sc_pending_in(from, p)) to->pending[kept++] = p;
        }
    }
    to->pending_count = kept;
    return changed;
}

static void sc_narrow_bound(ScVrpState *s, ScBound b, ScVrpInt limit, bool upper) {
    if (!b.valid || b.binding == nullptr || b.scale != 1 || b.offset != 0) return;
    ScRange *r = &s->ranges[b.binding->id];
    if (upper && limit < r->hi) r->hi = limit;
    if (!upper && limit > r->lo) r->lo = limit;
    if (r->lo > r->hi) s->reachable = false;
}

static void sc_assume_order(ScVrpState *s, ScValue a, ScValue b, bool strict) {
    if (a.type.bits == 0 || b.type.bits == 0) return;
    int gap = strict ? 1 : 0;
    if (a.range.lo + gap > b.range.hi) {
        s->reachable = false;
        return;
    }
    sc_narrow_bound(s, a.bound, b.range.hi - gap, true);
    sc_narrow_bound(s, b.bound, a.range.lo + gap, false);
    sc_add_relation(s, a.bound, b.bound, strict);
}

/* x != n removes n from x's range only where n is one of its ends, as 0 is for
 * a slice length. A range that holds nothing but n is left alone: the edge is
 * dead, and code on it keeps the facts it has. */
static void sc_assume_unequal(ScVrpState *s, ScValue a, ScValue b) {
    if (a.type.bits == 0 || b.type.bits == 0) return;
    if (a.range.lo == a.range.hi) {
        ScValue swap = a;
        a = b;
        b = swap;
    }
    if (b.range.lo != b.range.hi || a.range.lo == a.range.hi) return;
    ScVrpInt n = b.range.lo;
    if (a.range.lo == n) sc_narrow_bound(s, a.bound, n + 1, false);
    if (a.range.hi == n) sc_narrow_bound(s, a.bound, n - 1, true);
}

/* N <= end - start implies start + N <= end only when the subtraction
 * has already been shown to be non-wrapping on this edge. */
static void sc_assume_remaining(const ScVrp *v, ScVrpState *s, ScValue minimum,
                                const ScExpr *remaining, bool strict) {
    if (!s->reachable || minimum.range.lo < 0 ||
        remaining->kind != SC_EXPR_BINARY || remaining->binary.op != SC_TOK_MINUS) return;
    ScValue end = sc_value(v, s, remaining->binary.lhs);
    ScValue start = sc_value(v, s, remaining->binary.rhs);
    ScIntType t = sc_common_type(end.type, start.type);
    ScIntType comparison = sc_common_type(t, minimum.type);
    if (!t.is_unsigned || !comparison.is_unsigned || comparison.bits < t.bits) return;
    start = sc_convert(start, t);
    end = sc_convert(end, t);
    if (!sc_proves_order(v, s, start, end, false)) {
        ScPending p = { .start = start.bound, .end = end.bound, .type = t,
                        .minimum = minimum.range.lo, .strict = strict };
        if (minimum.range.lo == minimum.range.hi && start.bound.valid && end.bound.valid &&
            start.bound.binding != nullptr && end.bound.binding != nullptr &&
            !start.bound.binding->type->is_volatile && !end.bound.binding->type->is_volatile &&
            !start.bound.binding->address_taken &&
            !end.bound.binding->address_taken && s->pending_count < SC_VRP_MAX_PENDING && !sc_pending_in(s, p)) {
            s->pending[s->pending_count++] = p;
        }
        return;
    }
    if (minimum.range.lo == minimum.range.hi) {
        ScBound required = sc_bound_transform(start.bound, 1, minimum.range.lo);
        sc_add_relation(s, required, end.bound, strict);
    } else if (minimum.bound.valid && start.bound.valid && end.bound.valid) {
        ScWindow window = { .increment = minimum.bound, .start = start.bound, .end = end.bound, .strict = strict };
        if (s->window_count < SC_VRP_MAX_WINDOWS && !sc_window_in(s, window)) {
            s->windows[s->window_count++] = window;
        }
    }
}

/* Carries narrowed ranges across the recorded relations, so that a.len == b.len
 * and a.len != 0 give b.len != 0 in whichever order they were tested. The pass
 * limit covers the longest chain and stops a strict cycle. */
static void sc_spread_ranges(ScVrpState *s) {
    bool changed = true;
    for (size_t pass = 0; changed && pass < s->relation_count; ++pass) {
        changed = false;
        for (size_t i = 0; i < s->relation_count; ++i) {
            ScRelation r = s->relations[i];
            if (r.lhs.binding == nullptr || r.lhs.scale != 1 || r.lhs.offset != 0 ||
                r.rhs.binding == nullptr || r.rhs.scale != 1 || r.rhs.offset != 0) continue;
            ScRange low = s->ranges[r.lhs.binding->id], high = s->ranges[r.rhs.binding->id];
            /* A contradiction means a dead edge; code on it keeps the facts it has. */
            if (low.lo + r.strict > high.hi) continue;
            changed |= low.lo + r.strict > high.lo || high.hi - r.strict < low.hi;
            sc_narrow_bound(s, r.rhs, low.lo + r.strict, false);
            sc_narrow_bound(s, r.lhs, high.hi - r.strict, true);
        }
    }
}

/* Truth edges only refine expressions whose evaluation cannot change a
 * declaration. Compound boolean conditions model the short-circuit paths. */
static void sc_assume_impl(const ScVrp *v, ScVrpState *s, const ScExpr *e, bool truth);

static void sc_assume(const ScVrp *v, ScVrpState *s, const ScExpr *e, bool truth) {
    ScDiagEngine *diag = v->sema->diag;
    if (e == nullptr || !s->reachable || !sc_recursion_enter(diag, e->span)) return;
    sc_assume_impl(v, s, e, truth);
    sc_spread_ranges(s);
    sc_recursion_leave(diag);
}

static void sc_assume_impl(const ScVrp *v, ScVrpState *s, const ScExpr *e, bool truth) {
    if (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_BANG) {
        sc_assume(v, s, e->unary.operand, !truth);
        return;
    }
    if (e->kind != SC_EXPR_BINARY) {
        if (truth) {
            ScValue x = sc_value(v, s, e);
            sc_assume_unequal(s, x, sc_constant_value(x.type, 0));
        }
        return;
    }
    ScTokKind op = e->binary.op;
    const ScExpr *lhs = e->binary.lhs;
    const ScExpr *rhs = e->binary.rhs;
    if (op == SC_TOK_AMPAMP || op == SC_TOK_PIPEPIPE) {
        bool need_both = (op == SC_TOK_AMPAMP) == truth;
        if (need_both) {
            sc_assume(v, s, lhs, truth);
            sc_assume(v, s, rhs, truth);
        } else {
            ScVrpState other = sc_clone_state(v, s);
            sc_assume(v, s, lhs, truth);
            sc_assume(v, &other, lhs, !truth);
            sc_assume(v, &other, rhs, truth);
            (void)sc_join(v, s, &other, false);
            free(other.ranges);
        }
        return;
    }

    ScValue a = sc_value(v, s, lhs);
    ScValue b = sc_value(v, s, rhs);
    ScIntType common = sc_common_type(a.type, b.type);
    a = sc_convert(a, common);
    b = sc_convert(b, common);
    switch (op) {
        case SC_TOK_LT:
        case SC_TOK_LT_EQ:
        case SC_TOK_GT:
        case SC_TOK_GT_EQ: {
            bool forward = truth == (op == SC_TOK_LT || op == SC_TOK_LT_EQ);
            bool strict = truth == (op == SC_TOK_LT || op == SC_TOK_GT);
            sc_assume_order(s, forward ? a : b, forward ? b : a, strict);
            sc_assume_remaining(v, s, forward ? a : b, forward ? rhs : lhs, strict);
            break;
        }
        case SC_TOK_EQEQ:
        case SC_TOK_BANG_EQ:
            if ((op == SC_TOK_EQEQ) == truth) {
                sc_assume_order(s, a, b, false);
                sc_assume_order(s, b, a, false);
            } else sc_assume_unequal(s, a, b);
            break;
        default:
            break;
    }
}

static bool sc_is_assign(ScTokKind op) {
    switch (op) {
        case SC_TOK_EQ: case SC_TOK_PLUS_EQ: case SC_TOK_MINUS_EQ: case SC_TOK_STAR_EQ:
        case SC_TOK_SLASH_EQ: case SC_TOK_PERCENT_EQ: case SC_TOK_AMP_EQ: case SC_TOK_PIPE_EQ:
        case SC_TOK_CARET_EQ: case SC_TOK_LSHIFT_EQ: case SC_TOK_RSHIFT_EQ:
            return true;
        default:
            return false;
    }
}

static void sc_write_place(const ScVrp *v, ScVrpState *s, const ScExpr *place, bool taking_address) {
    if (place->kind == SC_EXPR_IDENT) {
        sc_invalidate(v, s, place->vrp_binding);
    } else if (place->kind == SC_EXPR_MEMBER && !place->member.is_arrow &&
               place->member.base->vrp_binding != nullptr) {
        sc_invalidate(v, s, place->member.base->vrp_binding);
    } else if (!taking_address) {
        sc_invalidate_aliases(v, s);
    }
}

/* Collect possible clobbers before consuming facts inside an expression.
 * In particular, neither an operand nor a call argument can use a proof
 * invalidated by an unsequenced sibling in emitted C. */
static bool sc_effects_impl(const ScVrp *v, ScVrpState *s, const ScExpr *e);

static bool sc_effects(const ScVrp *v, ScVrpState *s, const ScExpr *e) {
    ScDiagEngine *diag = v->sema->diag;
    if (e == nullptr) return false;
    if (!sc_recursion_enter(diag, e->span)) return true;
    bool wrote = sc_effects_impl(v, s, e);
    sc_recursion_leave(diag);
    return wrote;
}

static bool sc_effects_impl(const ScVrp *v, ScVrpState *s, const ScExpr *e) {
    switch (e->kind) {
        case SC_EXPR_UNARY: {
            bool effects = sc_effects(v, s, e->unary.operand);
            ScTokKind op = e->unary.op;
            if (op == SC_TOK_AMP || op == SC_TOK_PLUSPLUS || op == SC_TOK_MINUSMINUS) {
                sc_write_place(v, s, e->unary.operand, op == SC_TOK_AMP);
                return true;
            }
            return effects;
        }
        case SC_EXPR_BINARY: {
            bool lhs = sc_effects(v, s, e->binary.lhs);
            bool rhs = sc_effects(v, s, e->binary.rhs);
            if (sc_is_assign(e->binary.op)) {
                sc_write_place(v, s, e->binary.lhs, false);
                return true;
            }
            return lhs || rhs;
        }
        case SC_EXPR_TERNARY: {
            bool c = sc_effects(v, s, e->ternary.cond);
            bool a = sc_effects(v, s, e->ternary.then_expr);
            bool b = sc_effects(v, s, e->ternary.else_expr);
            return c || a || b;
        }
        case SC_EXPR_CALL:
            (void)sc_effects(v, s, e->call.callee);
            for (size_t i = 0; i < e->call.arg_count; ++i) (void)sc_effects(v, s, e->call.args[i]);
            sc_invalidate_aliases(v, s);
            return true;
        case SC_EXPR_MEMBER:
            return sc_effects(v, s, e->member.base);
        case SC_EXPR_INDEX: {
            bool base = sc_effects(v, s, e->index.base);
            return sc_effects(v, s, e->index.index) || base;
        }
        case SC_EXPR_SUBSLICE: {
            bool base = sc_effects(v, s, e->subslice.base);
            bool lo = sc_effects(v, s, e->subslice.lo);
            return sc_effects(v, s, e->subslice.hi) || base || lo;
        }
        case SC_EXPR_TAKE:
            (void)sc_effects(v, s, e->take.place);
            sc_write_place(v, s, e->take.place, false);
            return true;
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST:
            return sc_effects(v, s, e->cast.expr);
        case SC_EXPR_INIT_LIST: {
            bool changed = false;
            for (size_t i = 0; i < e->init_list.count; ++i) {
                changed |= sc_effects(v, s, e->init_list.items[i].value);
            }
            return changed;
        }
        default:
            return false;
    }
}

static bool sc_object_bytes(const ScVrp *v, ScType *ty, uint64_t *bytes) {
    uint64_t count = 1;
    while (ty != nullptr && ty->kind == SC_TY_ARRAY) {
        if (ckd_mul(&count, count, ty->array.len)) return false;
        ty = ty->array.elem;
    }
    if (ty == nullptr || ty->kind == SC_TY_FUNC) return false;
    uint64_t unit = sc_layout_of(v->sema->target, ty).size;
    return unit != 0 && !ckd_mul(bytes, count, unit);
}

/* Pointer provenance remains tied to an object named by the argument
 * expression. For &array[i], also model the remaining extent as an affine
 * bound so a guard on n <= sizeof(array) - i * sizeof(array[0]) is usable. */
static ScValue sc_extent(const ScVrp *v, const ScVrpState *s, const ScExpr *ptr) {
    ScIntType size_type = sc_int_type(v, v->sema->ty_usize);
    uint64_t bytes;
    if (sc_is_array_param_place(ptr)) return sc_unknown_value((ScIntType){});
    if (ptr->kind == SC_EXPR_STR) {
        return sc_constant_value(size_type, sc_intern_len(v->sema->intern, ptr->str_sym) + 1);
    }
    if (sc_fixed_array(ptr) && sc_object_bytes(v, ptr->ty, &bytes)) {
        return sc_constant_value(size_type, bytes);
    }
    if (ptr->kind == SC_EXPR_UNARY && ptr->unary.op == SC_TOK_AMP) {
        const ScExpr *place = ptr->unary.operand;
        if (sc_is_array_param_place(place)) return sc_unknown_value((ScIntType){});
        if (place->kind == SC_EXPR_INDEX) {
            ScType *array = place->index.base->ty;
            ScValue idx = sc_value(v, s, place->index.index);
            if (idx.type.bits == 0 || idx.range.lo < 0) return sc_unknown_value((ScIntType){});
            if (sc_fixed_array(place->index.base) && sc_object_bytes(v, array, &bytes) &&
                idx.range.hi < array->array.len && array->array.len != 0) {
                ScValue unit = sc_constant_value(size_type, bytes / array->array.len);
                ScValue offset = sc_arithmetic(SC_TOK_STAR, sc_convert(idx, size_type), unit);
                return sc_arithmetic(SC_TOK_MINUS, sc_constant_value(size_type, bytes), offset);
            }
            if (array != nullptr && array->kind == SC_TY_SLICE && place->index.base->vrp_binding != nullptr &&
                sc_object_bytes(v, array->slice.elem, &bytes)) {
                ScValue length = sc_binding_value(v, s, place->index.base->vrp_binding);
                idx = sc_convert(idx, size_type);
                if (sc_proves_order(v, s, idx, length, true)) {
                    ScValue remaining = sc_arithmetic(SC_TOK_MINUS, length, idx);
                    return sc_arithmetic(SC_TOK_STAR, remaining, sc_constant_value(size_type, bytes));
                }
            }
        } else if ((place->kind == SC_EXPR_IDENT || place->kind == SC_EXPR_MEMBER) &&
                   sc_object_bytes(v, place->ty, &bytes)) {
            return sc_constant_value(size_type, bytes);
        }
    }
    return sc_unknown_value((ScIntType){});
}

static bool sc_prove_extent(const ScVrp *v, const ScVrpState *s, const ScExtentCheck *check) {
    const ScExpr *call = check->call;
    const ScType *callee = call->call.callee->ty;
    if (callee == nullptr || callee->kind != SC_TY_FUNC || call->call.arg_count != callee->func.param_count ||
        (size_t)check->length_arg >= call->call.arg_count) return false;
    for (size_t i = 0; i < call->call.arg_count; ++i) {
        const ScType *ty = call->call.args[i]->ty;
        if (ty == nullptr || ty->kind == SC_TY_SLICE) return false;
    }
    ScValue len = sc_value(v, s, call->call.args[check->length_arg]);
    if (len.type.bits == 0) return false;
    len = sc_convert(len, sc_int_type(v, v->sema->ty_usize));
    for (size_t p = 0; p < check->buffer_count; ++p) {
        ScValue extent = sc_extent(v, s, call->call.args[check->buffers[p].arg]);
        if (!sc_proves_order(v, s, len, extent, false)) return false;
    }
    return true;
}

static void sc_visit(const ScVrp *v, const ScVrpState *s, ScExpr *e);

static void sc_visit_edge(const ScVrp *v, const ScVrpState *s, ScExpr *cond, bool truth, ScExpr *e) {
    ScVrpState edge = sc_clone_state(v, s);
    if (!sc_effects(v, &edge, cond)) sc_assume(v, &edge, cond, truth);
    (void)sc_effects(v, &edge, e);
    sc_visit(v, &edge, e);
    free(edge.ranges);
}

static void sc_visit_impl(const ScVrp *v, const ScVrpState *s, ScExpr *e);

static void sc_visit(const ScVrp *v, const ScVrpState *s, ScExpr *e) {
    ScDiagEngine *diag = v->sema->diag;
    if (e == nullptr || !sc_recursion_enter(diag, e->span)) return;
    sc_visit_impl(v, s, e);
    sc_recursion_leave(diag);
}

static void sc_visit_impl(const ScVrp *v, const ScVrpState *s, ScExpr *e) {
    switch (e->kind) {
        case SC_EXPR_UNARY:
            sc_visit(v, s, e->unary.operand);
            break;
        case SC_EXPR_BINARY:
            sc_visit(v, s, e->binary.lhs);
            if (e->binary.op == SC_TOK_AMPAMP || e->binary.op == SC_TOK_PIPEPIPE) {
                sc_visit_edge(v, s, e->binary.lhs, e->binary.op == SC_TOK_AMPAMP, e->binary.rhs);
            } else sc_visit(v, s, e->binary.rhs);
            break;
        case SC_EXPR_TERNARY:
            sc_visit(v, s, e->ternary.cond);
            sc_visit_edge(v, s, e->ternary.cond, true, e->ternary.then_expr);
            sc_visit_edge(v, s, e->ternary.cond, false, e->ternary.else_expr);
            break;
        case SC_EXPR_CALL: {
            sc_visit(v, s, e->call.callee);
            for (size_t i = 0; i < e->call.arg_count; ++i) sc_visit(v, s, e->call.args[i]);
            ScExtentCheck *check = e->call.extent_check;
            if (check != nullptr) {
                bool proven = sc_prove_extent(v, s, check);
                check->proven = proven && (!check->seen || check->proven);
                check->seen = true;
            }
            break;
        }
        case SC_EXPR_MEMBER:
            sc_visit(v, s, e->member.base);
            break;
        case SC_EXPR_INDEX: {
            ScExpr *base = e->index.base, *idx = e->index.index;
            sc_visit(v, s, base);
            sc_visit(v, s, idx);
            ScType *ty = base->ty;
            if (ty == nullptr) break;
            ScValue len = sc_unknown_value((ScIntType){});
            ScIntType size_type = sc_int_type(v, v->sema->ty_usize);
            ScIndexPlan plan = sc_index_plan(e, false);
            if (plan.kind == SC_INDEX_ARGV) {
                len = sc_value(v, s, plan.argv_count);
            } else if (plan.kind == SC_INDEX_ARRAY) {
                if (idx->kind == SC_EXPR_INT && idx->int_lit.val >= ty->array.len) {
                    sc_diag_error(v->sema->diag, "SC0601", e->span, "array index is statically out of bounds");
                    break;
                }
                if (!sc_fixed_array(base)) break;
                len = sc_constant_value(size_type, ty->array.len);
            } else if (plan.kind == SC_INDEX_SLICE && base->vrp_binding != nullptr) {
                len = sc_binding_value(v, s, base->vrp_binding);
            }
            ScValue i = sc_value(v, s, idx);
            e->index.bounds_elided = (i.range.lo >= 0 && sc_proves_order(v, s, i, len, true)) ||
                                     sc_index_window_proves(v, s, idx, len);
            break;
        }
        case SC_EXPR_SUBSLICE: {
            ScExpr *base = e->subslice.base, *lo = e->subslice.lo, *hi = e->subslice.hi;
            sc_visit(v, s, base);
            sc_visit(v, s, lo);
            sc_visit(v, s, hi);
            if (base->ty != nullptr && base->ty->kind == SC_TY_ARRAY &&
                lo->kind == SC_EXPR_INT && hi->kind == SC_EXPR_INT &&
                (lo->int_lit.val > hi->int_lit.val || hi->int_lit.val > base->ty->array.len)) {
                sc_diag_error(v->sema->diag, "SC0601", e->span, "sub-slice range is statically out of bounds");
            }
            break;
        }
        case SC_EXPR_TAKE:
            sc_visit(v, s, e->take.place);
            break;
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST:
            sc_visit(v, s, e->cast.expr);
            break;
        case SC_EXPR_INIT_LIST:
            for (size_t i = 0; i < e->init_list.count; ++i) sc_visit(v, s, e->init_list.items[i].value);
            break;
        default:
            break;
    }
}

static uint32_t sc_cursor_limits(const ScVrp *v, const ScVrpState *s, const ScVrpBinding *binding,
                                 ScValue value, ScValue increment) {
    uint32_t proven = 0;
    for (size_t i = 0; i < v->cursor_limit_count; ++i) {
        ScRelation limit = v->cursor_limits[i];
        if (limit.lhs.binding != binding || value.type.bits == 0 || value.range.lo < 0) continue;
        ScValue end = sc_binding_value(v, s, limit.rhs.binding);
        bool fits = increment.type.bits == 0 ? sc_proves_order(v, s, value, end, false) :
                    increment.range.lo >= 0 && sc_window_proves(v, s, value, increment, end, false);
        if (fits) proven |= UINT32_C(1) << i;
    }
    return proven;
}

static void sc_restore_cursor_limits(const ScVrp *v, ScVrpState *s, uint32_t proven) {
    for (size_t i = 0; i < v->cursor_limit_count; ++i) {
        if (proven & (UINT32_C(1) << i)) {
            ScRelation limit = v->cursor_limits[i];
            sc_add_relation(s, limit.lhs, limit.rhs, false);
        }
    }
}

static void sc_store(const ScVrp *v, ScVrpState *s, const ScVrpBinding *binding, ScValue val) {
    val = sc_convert(val, sc_binding_type(v, binding));
    uint32_t proven = sc_cursor_limits(v, s, binding, val, (ScValue){});
    sc_invalidate(v, s, binding);
    if (!sc_tracks(v, binding)) return;
    s->ranges[binding->id] = val.range;
    if (val.bound.binding != nullptr && val.bound.binding != binding) {
        ScBound dst = sc_binding_bound(binding);
        sc_add_relation(s, dst, val.bound, false);
        sc_add_relation(s, val.bound, dst, false);
    }
    sc_restore_cursor_limits(v, s, proven);
}

static void sc_advance_cursor(const ScVrp *v, ScVrpState *s, const ScVrpBinding *binding, ScValue delta) {
    ScValue start = sc_binding_value(v, s, binding);
    delta = sc_convert(delta, start.type);
    uint32_t proven = sc_cursor_limits(v, s, binding, start, delta);
    sc_store(v, s, binding, sc_arithmetic_on_path(v, s, SC_TOK_PLUS, start, delta));
    sc_restore_cursor_limits(v, s, proven);
}

/* The length of the slice `e` yields. An open sub-slice ends at its base's
 * length, so the caller must first rule out writes within `e` itself. */
static ScValue sc_slice_value(const ScVrp *v, const ScVrpState *s, const ScExpr *e) {
    ScIntType t = sc_int_type(v, v->sema->ty_usize);
    if (e != nullptr && e->kind == SC_EXPR_IDENT && e->vrp_binding != nullptr &&
        e->vrp_binding->type->kind == SC_TY_SLICE) return sc_binding_value(v, s, e->vrp_binding);
    if (e != nullptr && e->kind == SC_EXPR_SUBSLICE && sc_recursion_enter(v->sema->diag, e->span)) {
        const ScExpr *end = e->subslice.hi;
        ScValue lo = sc_convert(sc_value(v, s, e->subslice.lo), t);
        ScValue hi = sc_expr_is_open_end(end) ? sc_slice_value(v, s, e->subslice.base)
                                              : sc_convert(sc_value(v, s, end), t);
        ScValue len = sc_arithmetic(SC_TOK_MINUS, hi, lo);
        if (lo.type.bits != 0 && hi.type.bits != 0 &&
            sc_proves_order(v, s, lo, hi, true) && len.range.lo < 1 && len.range.hi >= 1) {
            len.range.lo = 1;
            if (len.range.lo == len.range.hi) len.bound = sc_constant_bound(len.range.lo);
        }
        sc_recursion_leave(v->sema->diag);
        return len;
    }
    return sc_unknown_value(t);
}

static ScRelation sc_quotient_relation(const ScVrp *v, const ScVrpState *s, const ScVrpBinding *binding,
                                       const ScExpr *e, ScValue value) {
    if (!sc_tracks(v, binding) || e == nullptr || e->kind != SC_EXPR_BINARY ||
        e->binary.op != SC_TOK_SLASH || !sc_in_range(value.range, sc_type_range(sc_binding_type(v, binding)))) {
        return (ScRelation){};
    }
    ScValue numerator = sc_value(v, s, e->binary.lhs);
    ScValue divisor = sc_value(v, s, e->binary.rhs);
    ScIntType type = sc_common_type(numerator.type, divisor.type);
    numerator = sc_convert(numerator, type);
    divisor = sc_convert(divisor, type);
    if (!numerator.bound.valid || numerator.bound.binding == binding || numerator.range.lo < 0 ||
        divisor.range.lo != divisor.range.hi || divisor.range.lo <= 1) return (ScRelation){};
    ScBound product = sc_bound_transform(sc_binding_bound(binding), divisor.range.lo, 0);
    return (ScRelation){ .lhs = product, .rhs = numerator.bound };
}

/* A direct slice load that returned successfully establishes a fact for
 * subsequent statements. Exclude aliases and expressions with side effects. */
static void sc_after_slice_read(const ScVrp *v, ScVrpState *s, const ScExpr *e) {
    if (e == nullptr || e->kind != SC_EXPR_INDEX) return;
    const ScVrpBinding *slice = e->index.base->vrp_binding;
    if (slice == nullptr || slice->type->kind != SC_TY_SLICE || slice->address_taken ||
        slice->type->is_volatile || e->ty->is_volatile) return;
    ScValue index = sc_value(v, s, e->index.index);
    ScValue length = sc_binding_value(v, s, slice);
    if (index.range.lo >= 0 && index.bound.valid &&
        (index.bound.binding == nullptr ||
         (!index.bound.binding->address_taken && !index.bound.binding->type->is_volatile))) {
        sc_assume_order(s, index, length, true);
    }
}

/* A pending remaining-length guard becomes a relation once its start is
 * bounded by its end. */
static void sc_settle_pending(const ScVrp *v, ScVrpState *s) {
    for (size_t i = 0; i < s->pending_count; ++i) {
        ScPending p = s->pending[i];
        ScValue start = sc_affine_value(v, s, p.start, p.type);
        ScValue end = sc_affine_value(v, s, p.end, p.type);
        if (sc_proves_order(v, s, start, end, false)) {
            sc_add_relation(s, sc_bound_transform(p.start, 1, p.minimum), p.end, p.strict);
        }
    }
}

/* Walk an effect-free expression in native evaluation order (operands left
 * to right). A slice read that returned establishes index < len for every
 * later operand, which settles a pending guard: after s[c], s.len - c >= k
 * proves s[c + j] for j < k. Those later reads get bounds_after_check, not
 * bounds_elided: Backend A's C leaves the operands unsequenced. The walk
 * stops at anything that is not evaluated unconditionally and in order. */
static void sc_sequenced_reads_impl(const ScVrp *v, ScVrpState *s, ScExpr *e);

static void sc_sequenced_reads(const ScVrp *v, ScVrpState *s, ScExpr *e) {
    ScDiagEngine *diag = v->sema->diag;
    if (e == nullptr || !sc_recursion_enter(diag, e->span)) return;
    sc_sequenced_reads_impl(v, s, e);
    sc_recursion_leave(diag);
}

static void sc_sequenced_reads_impl(const ScVrp *v, ScVrpState *s, ScExpr *e) {
    switch (e->kind) {
        case SC_EXPR_CAST:
            sc_sequenced_reads(v, s, e->cast.expr);
            break;
        case SC_EXPR_UNARY:
            if (e->unary.op != SC_TOK_AMP && e->unary.op != SC_TOK_PLUSPLUS && e->unary.op != SC_TOK_MINUSMINUS) {
                sc_sequenced_reads(v, s, e->unary.operand);
            }
            break;
        case SC_EXPR_BINARY:
            if (e->binary.op != SC_TOK_AMPAMP && e->binary.op != SC_TOK_PIPEPIPE && !sc_is_assign(e->binary.op)) {
                sc_sequenced_reads(v, s, e->binary.lhs);
                sc_sequenced_reads(v, s, e->binary.rhs);
            }
            break;
        case SC_EXPR_INDEX: {
            const ScVrpBinding *slice = e->index.base->vrp_binding;
            if (e->index.base->kind != SC_EXPR_IDENT || slice == nullptr || slice->type->kind != SC_TY_SLICE) break;
            sc_sequenced_reads(v, s, e->index.index);
            if (!e->index.bounds_elided) {
                ScValue len = sc_binding_value(v, s, slice);
                ScValue i = sc_value(v, s, e->index.index);
                e->index.bounds_after_check = (i.range.lo >= 0 && sc_proves_order(v, s, i, len, true)) ||
                                              sc_index_window_proves(v, s, e->index.index, len);
            }
            sc_after_slice_read(v, s, e);
            sc_settle_pending(v, s);
            break;
        }
        default:
            break;
    }
}

/* The ordered walk settles remaining-length guards, so it runs only when one
 * is pending; other reads keep exactly the proofs sc_visit gave them. */
static void sc_sequenced_check(const ScVrp *v, const ScVrpState *s, ScExpr *e) {
    if (s->pending_count == 0) return;
    ScVrpState order = sc_clone_state(v, s);
    sc_sequenced_reads(v, &order, e);
    free(order.ranges);
}

/* In a standalone slice initializer s[i++], the index is the old cursor.
 * On return from its check, the new cursor is at most the slice length. */
static bool sc_postincrement_read(const ScVrp *v, ScVrpState *s, ScExpr *e, bool check) {
    if (e == nullptr || e->kind != SC_EXPR_INDEX || e->index.base->kind != SC_EXPR_IDENT) return false;
    ScExpr *idx = e->index.index;
    if (idx->kind != SC_EXPR_UNARY || idx->unary.op != SC_TOK_PLUSPLUS || !idx->unary.is_postfix ||
        idx->unary.operand->kind != SC_EXPR_IDENT) return false;
    const ScVrpBinding *slice = e->index.base->vrp_binding;
    const ScVrpBinding *cursor = idx->unary.operand->vrp_binding;
    if (!sc_tracks(v, slice) || !sc_tracks(v, cursor) || slice->type->kind != SC_TY_SLICE ||
        slice->address_taken || cursor->address_taken || slice->type->is_volatile || cursor->type->is_volatile ||
        e->ty->is_volatile) return false;
    ScValue len = sc_binding_value(v, s, slice), index = sc_binding_value(v, s, cursor);
    if (!index.type.is_unsigned || index.type.bits != len.type.bits) return false;
    if (check) e->index.bounds_elided = sc_proves_order(v, s, index, len, true);
    sc_assume_order(s, index, len, true);
    sc_advance_cursor(v, s, cursor, sc_constant_value(index.type, 1));
    sc_add_relation(s, sc_binding_bound(cursor), sc_binding_bound(slice), false);
    return true;
}

static bool sc_transfer(const ScVrp *v, const ScVrpBlock *bb, ScVrpState *s, bool check) {
    ScExpr *e = bb->expr;
    if (bb->decl != nullptr) {
        if (sc_postincrement_read(v, s, e, check)) {
            sc_store(v, s, bb->decl, sc_unknown_value(sc_binding_type(v, bb->decl)));
            return false;
        }
        bool effects = sc_effects(v, s, e);
        if (check) sc_visit(v, s, e);
        if (check && !effects) sc_sequenced_check(v, s, e);
        bool slice = bb->decl->type->kind == SC_TY_SLICE;
        /* An open end is the length captured before any write in the lower bound. */
        bool stale = slice && effects && e != nullptr && e->kind == SC_EXPR_SUBSLICE && sc_expr_is_open_end(e->subslice.hi);
        ScValue val = !slice ? sc_value(v, s, e) : sc_slice_value(v, s, stale ? nullptr : e);
        ScRelation quotient = effects || slice ? (ScRelation){} : sc_quotient_relation(v, s, bb->decl, e, val);
        if (!effects) sc_after_slice_read(v, s, e);
        sc_store(v, s, bb->decl, val);
        sc_add_relation(s, quotient.lhs, quotient.rhs, false);
        return false;
    }
    if (!bb->branch && e != nullptr && e->kind == SC_EXPR_BINARY &&
        e->binary.lhs->vrp_binding != nullptr && sc_is_assign(e->binary.op) &&
        sc_binding_type(v, e->binary.lhs->vrp_binding).bits != 0) {
        ScExpr *rhs = e->binary.rhs;
        const ScVrpBinding *binding = e->binary.lhs->vrp_binding;
        bool effects = sc_effects(v, s, rhs);
        if (check) sc_visit(v, s, rhs);
        if (check && !effects) sc_sequenced_check(v, s, rhs);
        if (!effects && binding->type->kind == SC_TY_SLICE && e->binary.op == SC_TOK_EQ) {
            sc_store(v, s, binding, sc_slice_value(v, s, rhs));
        } else if (e->binary.op == SC_TOK_EQ && binding->type->kind != SC_TY_SLICE) {
            ScValue value = sc_value(v, s, rhs);
            ScRelation quotient = effects ? (ScRelation){} : sc_quotient_relation(v, s, binding, rhs, value);
            sc_store(v, s, binding, value);
            sc_add_relation(s, quotient.lhs, quotient.rhs, false);
        } else if (!effects && e->binary.op == SC_TOK_PLUS_EQ &&
                   sc_binding_type(v, binding).bits == sc_int_type(v, v->sema->ty_usize).bits &&
                   sc_binding_type(v, binding).is_unsigned) {
            sc_advance_cursor(v, s, binding, sc_value(v, s, rhs));
        } else if (!effects && (e->binary.op == SC_TOK_PLUS_EQ || e->binary.op == SC_TOK_MINUS_EQ)) {
            ScTokKind op = e->binary.op == SC_TOK_PLUS_EQ ? SC_TOK_PLUS : SC_TOK_MINUS;
            sc_store(v, s, binding, sc_arithmetic(op, sc_binding_value(v, s, binding), sc_value(v, s, rhs)));
        } else sc_invalidate(v, s, binding);
        return false;
    }
    if (!bb->branch && e != nullptr && e->kind == SC_EXPR_UNARY &&
        (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) &&
        e->unary.operand->vrp_binding != nullptr) {
        const ScVrpBinding *binding = e->unary.operand->vrp_binding;
        ScTokKind op = e->unary.op == SC_TOK_PLUSPLUS ? SC_TOK_PLUS : SC_TOK_MINUS;
        ScValue one = sc_constant_value((ScIntType){ 32, false }, 1);
        sc_store(v, s, binding, sc_arithmetic(op, sc_binding_value(v, s, binding), one));
        return false;
    }
    bool effects = sc_effects(v, s, e);
    if (check) sc_visit(v, s, e);
    if (check && !effects) sc_sequenced_check(v, s, e);
    return bb->branch && !effects;
}

/* Track a cursor/slice relationship only when a remaining-length expression
 * in the function can use it. Other loops keep the existing relation budget. */
static void sc_collect_cursors(ScVrp *v, const ScExpr *e) {
    if (e == nullptr || e->kind != SC_EXPR_BINARY ||
        v->cursor_limit_count == sizeof v->cursor_limits / sizeof *v->cursor_limits ||
        !sc_recursion_enter(v->sema->diag, e->span)) return;
    const ScExpr *left = e->binary.lhs, *right = e->binary.rhs;
    if (e->binary.op == SC_TOK_MINUS && sc_slice_len(v, left) && right->kind == SC_EXPR_IDENT) {
        const ScVrpBinding *slice = left->member.base->vrp_binding, *cursor = right->vrp_binding;
        if (sc_tracks(v, slice) && sc_tracks(v, cursor) && !slice->address_taken && !cursor->address_taken &&
            !slice->type->is_volatile && !cursor->type->is_volatile) {
            ScIntType length = sc_binding_type(v, slice), pos = sc_binding_type(v, cursor);
            if (pos.is_unsigned && pos.bits == length.bits) {
                ScRelation pair = { sc_binding_bound(cursor), sc_binding_bound(slice), false };
                bool seen = false;
                for (size_t i = 0; i < v->cursor_limit_count; ++i) {
                    seen |= sc_bound_equal(pair.lhs, v->cursor_limits[i].lhs) &&
                            sc_bound_equal(pair.rhs, v->cursor_limits[i].rhs);
                }
                if (!seen) v->cursor_limits[v->cursor_limit_count++] = pair;
            }
        }
    } else {
        sc_collect_cursors(v, left);
        sc_collect_cursors(v, right);
    }
    sc_recursion_leave(v->sema->diag);
}

/* The borrow-checking MIR abstracts away expression values and some source
 * edges. Build the range CFG from the typed AST so checks refer to the same
 * expressions and control flow as the generated code. */
static size_t sc_add_block(ScVrp *v, ScVrpBlock block) {
    if (v->block_count == v->block_cap) {
        size_t cap = v->block_cap == 0 ? 32 : v->block_cap * 2;
        ScVrpBlock *blocks = realloc(v->blocks, cap * sizeof(*blocks));
        if (blocks == nullptr) abort();
        v->blocks = blocks;
        v->block_cap = cap;
    }
    size_t id = v->block_count++;
    v->blocks[id] = block;
    return id;
}

static size_t sc_jump_block(ScVrp *v, size_t next) {
    return sc_add_block(v, (ScVrpBlock){ .next = next, .otherwise = SC_VRP_EXIT });
}

static size_t sc_label_block(ScVrp *v, ScSymId name) {
    for (ScVrpLabel *label = v->labels; label != nullptr; label = label->next) {
        if (label->name == name) return label->block;
    }
    ScVrpLabel *label = sc_arena_alloc(&v->scratch, ScVrpLabel);
    size_t block = sc_jump_block(v, SC_VRP_EXIT);
    v->blocks[block].widen = true; /* A goto may form a back edge. */
    *label = (ScVrpLabel){ .name = name, .block = block, .next = v->labels };
    v->labels = label;
    return block;
}

typedef struct ScVrpTargets {
    size_t brk, cont;
} ScVrpTargets;

static size_t sc_build_cfg(ScVrp *v, const ScStmt *s, size_t next, ScVrpTargets targets);

static size_t sc_build_switch(ScVrp *v, const ScStmt *s, size_t next, ScVrpTargets targets) {
    size_t dispatch = next;
    size_t following_case = next;
    targets.brk = next;
    for (size_t i = s->switch_s.case_count; i > 0; --i) {
        const ScSwitchCase *c = &s->switch_s.cases[i - 1];
        size_t entry = following_case;
        for (size_t j = c->stmt_count; j > 0; --j) {
            entry = sc_build_cfg(v, c->stmts[j - 1], entry, targets);
        }
        dispatch = sc_add_block(v, (ScVrpBlock){ .next = entry, .otherwise = dispatch, .branch = true });
        following_case = entry;
    }
    return sc_add_block(v, (ScVrpBlock){ .expr = s->switch_s.cond, .next = dispatch });
}

static bool sc_names_binding(const ScExpr *e, const ScVrpBinding *b) {
    return e != nullptr && e->kind == SC_EXPR_IDENT && e->vrp_binding == b;
}

/* A slice the backend can read directly: a local binding, never addressed,
 * with no volatile in its type. */
static bool sc_plain_slice(const ScExpr *e) {
    return e->kind == SC_EXPR_IDENT && e->vrp_binding != nullptr && !e->vrp_binding->address_taken &&
           e->ty->kind == SC_TY_SLICE && !e->ty->is_volatile && !e->ty->slice.elem->is_volatile;
}

static ScLoopFacts sc_loop_facts(const ScVrp *v, const ScStmt *s) {
    const ScStmt *init = s->for_s.init;
    const ScExpr *cond = s->for_s.cond, *step = s->for_s.step;
    if (init == nullptr || init->kind != SC_STMT_VAR || init->var.init == nullptr ||
        init->var.init->kind != SC_EXPR_INT || init->var.init->int_lit.val != 0 ||
        init->var.vrp_binding == nullptr || init->var.vrp_binding->address_taken ||
        init->var.resolved_type->is_volatile) return (ScLoopFacts){};
    ScCType index_type = sc_ctype_of_type(v->sema->target, init->var.resolved_type);
    if (index_type.kind != SC_C_INT || index_type.bits != 64 || !index_type.is_u) return (ScLoopFacts){};
    const ScVrpBinding *index = init->var.vrp_binding;
    if (cond == nullptr || cond->kind != SC_EXPR_BINARY || cond->binary.op != SC_TOK_LT ||
        !sc_names_binding(cond->binary.lhs, index) || step == nullptr || step->kind != SC_EXPR_UNARY ||
        step->unary.op != SC_TOK_PLUSPLUS || !sc_names_binding(step->unary.operand, index)) return (ScLoopFacts){};
    const ScExpr *bound = cond->binary.rhs;
    if (!sc_slice_len(v, bound) || !sc_plain_slice(bound->member.base)) return (ScLoopFacts){};
    return (ScLoopFacts){ .induction = index, .index = cond->binary.lhs, .bound = bound, .slice = bound->member.base };
}

static size_t sc_build_loop(ScVrp *v, const ScStmt *s, size_t next) {
    bool is_for = s->kind == SC_STMT_FOR;
    bool is_do = s->kind == SC_STMT_DO_WHILE;
    /* Range analysis annotates the tree it reads, as with bounds_elided. */
    if (is_for) ((ScStmt *)s)->for_s.facts = sc_loop_facts(v, s);
    ScExpr *cond = is_for ? s->for_s.cond : s->while_s.cond;
    size_t header = sc_add_block(v, (ScVrpBlock){
        .expr = cond, .otherwise = next, .branch = cond != nullptr, .widen = !is_do,
    });
    size_t step = header;
    if (is_for && s->for_s.step != nullptr) {
        step = sc_add_block(v, (ScVrpBlock){ .expr = s->for_s.step, .next = header });
    }
    size_t body = sc_build_cfg(v, is_for ? s->for_s.body : s->while_s.body,
                               step, (ScVrpTargets){ next, step });
    v->blocks[header].next = body;
    if (is_do) {
        size_t loop_entry = sc_jump_block(v, body);
        v->blocks[loop_entry].widen = true;
        v->blocks[header].next = loop_entry;
        return loop_entry;
    }
    return is_for ? sc_build_cfg(v, s->for_s.init, header, (ScVrpTargets){ next, step }) : header;
}

static size_t sc_build_cfg_impl(ScVrp *v, const ScStmt *s, size_t next, ScVrpTargets targets);

static size_t sc_build_cfg(ScVrp *v, const ScStmt *s, size_t next, ScVrpTargets targets) {
    ScDiagEngine *diag = v->sema->diag;
    if (s == nullptr || !sc_recursion_enter(diag, s->span)) return next;
    size_t entry = sc_build_cfg_impl(v, s, next, targets);
    sc_recursion_leave(diag);
    return entry;
}

/* sc_exit ends the process on every backend, so nothing follows the call. */
static bool sc_never_returns(const ScVrp *v, const ScExpr *e) {
    return e != nullptr && e->kind == SC_EXPR_CALL && e->call.is_builtin_call &&
           strcmp(sc_intern_str(v->sema->intern, e->call.callee->ident), "sc_exit") == 0;
}

static size_t sc_build_cfg_impl(ScVrp *v, const ScStmt *s, size_t next, ScVrpTargets targets) {
    ScVrpBlock block = { .next = next };
    switch (s->kind) {
        case SC_STMT_BLOCK:
            for (size_t i = s->block.count; i > 0; --i) {
                next = sc_build_cfg(v, s->block.stmts[i - 1], next, targets);
            }
            return next;
        case SC_STMT_VAR:
            block.expr = s->var.init;
            block.decl = s->var.vrp_binding;
            break;
        case SC_STMT_EXPR:
            block.expr = s->expr.expr;
            if (sc_never_returns(v, s->expr.expr)) block.next = SC_VRP_EXIT;
            break;
        case SC_STMT_IF:
            block.expr = s->if_s.cond;
            block.next = sc_build_cfg(v, s->if_s.then_br, next, targets);
            block.otherwise = sc_build_cfg(v, s->if_s.else_br, next, targets);
            block.branch = true;
            break;
        case SC_STMT_FOR:
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE:
            return sc_build_loop(v, s, next);
        case SC_STMT_BREAK:
            return targets.brk;
        case SC_STMT_CONTINUE:
            return targets.cont;
        case SC_STMT_RETURN:
            block.expr = s->ret.expr;
            block.next = SC_VRP_EXIT;
            break;
        case SC_STMT_GOTO:
            return sc_label_block(v, s->goto_s.label);
        case SC_STMT_LABEL: {
            size_t label = sc_label_block(v, s->label_s.label);
            size_t entry = sc_build_cfg(v, s->label_s.stmt, next, targets);
            v->blocks[label].next = entry;
            return label;
        }
        case SC_STMT_SWITCH:
            return sc_build_switch(v, s, next, targets);
        case SC_STMT_DEFER: {
            /* Defers run on scope exit. Analyze each body from an unknown
             * entry and exclude its possibly mutated bindings from proofs
             * in the containing function. */
            size_t body = sc_build_cfg(v, s->defer_s.body, SC_VRP_EXIT,
                                       (ScVrpTargets){ SC_VRP_EXIT, SC_VRP_EXIT });
            if (body != SC_VRP_EXIT) v->blocks[body].entry = true;
            return next;
        }
        case SC_STMT_ARENA:
            return sc_build_cfg(v, s->arena_s.body, next, targets);
        case SC_STMT_STATIC_ASSERT:
        case SC_STMT_ARENA_RESET:
        case SC_STMT_ARENA_FREE:
            return next;
    }
    return sc_add_block(v, block);
}

static ScVrpState sc_initial_state(ScVrp *v) {
    ScVrpState s = { .reachable = true };
    if (v->binding_count > 0) {
        s.ranges = sc_arena_alloc_array(&v->scratch, ScRange, v->binding_count);
        for (const ScVrpBinding *b = v->bindings; b != nullptr; b = b->next) {
            s.ranges[b->id] = sc_type_range(sc_binding_type(v, b));
        }
    }
    return s;
}

static ScVrpState *sc_alloc_states(ScVrp *v) {
    ScVrpState *states = sc_arena_alloc_array(&v->scratch, ScVrpState, v->block_count);
    for (size_t i = 0; i < v->block_count; ++i) {
        if (v->binding_count != 0) {
            states[i].ranges = sc_arena_alloc_array(&v->scratch, ScRange, v->binding_count);
        }
    }
    return states;
}

static bool sc_push_edge(const ScVrp *v, const ScVrpBlock *block, const ScVrpState *out,
                         ScVrpState *edge, ScVrpState *dest, bool truth, bool refine, bool widen) {
    sc_copy_state(v, edge, out);
    if (refine) sc_assume(v, edge, block->expr, truth);
    return sc_join(v, dest, edge, widen);
}

static void sc_widen_cfg(ScVrp *v, ScVrpState *in, const ScVrpState *initial) {
    size_t *work = sc_arena_alloc_array(&v->scratch, size_t, v->block_count);
    bool *queued = sc_arena_alloc_array(&v->scratch, bool, v->block_count);
    size_t count = 0;
    for (size_t b = 0; b < v->block_count; ++b) {
        if (v->blocks[b].entry) {
            sc_copy_state(v, &in[b], initial);
            work[count++] = b;
            queued[b] = true;
        }
    }
    ScVrpState out = sc_clone_state(v, initial);
    ScVrpState edge = sc_clone_state(v, initial);
    while (count > 0) {
        size_t b = work[--count];
        queued[b] = false;
        const ScVrpBlock *block = &v->blocks[b];
        sc_copy_state(v, &out, &in[b]);
        bool refine = sc_transfer(v, block, &out, false);
        size_t edges[] = { block->next, block->otherwise };
        for (size_t i = 0; i < (block->branch ? 2u : 1u); ++i) {
            size_t dst = edges[i];
            if (dst == SC_VRP_EXIT) continue;
            bool changed = sc_push_edge(v, block, &out, &edge, &in[dst], i == 0, refine,
                                        v->blocks[dst].widen);
            if (changed && !queued[dst]) {
                work[count++] = dst;
                queued[dst] = true;
            }
        }
    }
    free(out.ranges);
    free(edge.ranges);
}

static void sc_recompute(const ScVrp *v, const ScVrpState *from, ScVrpState *to,
                         const ScVrpState *initial) {
    ScVrpState out = sc_clone_state(v, initial);
    ScVrpState edge = sc_clone_state(v, initial);
    for (size_t b = 0; b < v->block_count; ++b) {
        to[b].reachable = false;
        if (v->blocks[b].entry) sc_copy_state(v, &to[b], initial);
    }
    for (size_t b = 0; b < v->block_count; ++b) {
        if (!from[b].reachable) continue;
        const ScVrpBlock *block = &v->blocks[b];
        sc_copy_state(v, &out, &from[b]);
        bool refine = sc_transfer(v, block, &out, false);
        if (block->next != SC_VRP_EXIT) {
            (void)sc_push_edge(v, block, &out, &edge, &to[block->next], true, refine, false);
        }
        if (block->branch && block->otherwise != SC_VRP_EXIT) {
            (void)sc_push_edge(v, block, &out, &edge, &to[block->otherwise], false, refine, false);
        }
    }
    free(out.ranges);
    free(edge.ranges);
}

static bool sc_covers(const ScVrp *v, const ScVrpState *cover, const ScVrpState *incoming) {
    if (!incoming->reachable) return true;
    if (!cover->reachable) return false;
    for (size_t i = 0; i < v->binding_count; ++i) {
        if (!sc_in_range(incoming->ranges[i], cover->ranges[i])) return false;
    }
    for (size_t i = 0; i < cover->relation_count; ++i) {
        if (!sc_relation_in(incoming, cover->relations[i])) return false;
    }
    for (size_t i = 0; i < cover->window_count; ++i) {
        if (!sc_window_in(incoming, cover->windows[i])) return false;
    }
    for (size_t i = 0; i < cover->pending_count; ++i) {
        if (!sc_pending_in(incoming, cover->pending[i])) return false;
    }
    return true;
}

static ScVrpState *sc_narrow_cfg(ScVrp *v, ScVrpState *wide, const ScVrpState *initial) {
    ScVrpState *current = wide;
    ScVrpState *a = sc_alloc_states(v);
    ScVrpState *b = sc_alloc_states(v);
    /* Recover bounds lost to widening by recomputing exact joins. Verify a
     * post-fixpoint before using a narrowed solution to remove checks. */
    for (size_t round = 0; round < 4; ++round) {
        ScVrpState *next = current == a ? b : a;
        sc_recompute(v, current, next, initial);
        bool stable = true;
        for (size_t i = 0; i < v->block_count; ++i) stable &= sc_covers(v, current + i, next + i);
        if (!stable) return wide;
        current = next;
    }
    ScVrpState *next = current == a ? b : a;
    sc_recompute(v, current, next, initial);
    for (size_t i = 0; i < v->block_count; ++i) {
        if (!sc_covers(v, current + i, next + i)) return wide;
    }
    return current;
}

static void sc_check_function(const ScSemaContext *sema, const ScDecl *d) {
    ScVrp v = { .sema = sema, .bindings = d->func.vrp_bindings,
                .binding_count = d->func.vrp_binding_count, .has_defer = d->func.has_defer };
    sc_arena_init(&v.scratch, 0);
    size_t entry = sc_build_cfg(&v, d->func.body, SC_VRP_EXIT,
                                (ScVrpTargets){ SC_VRP_EXIT, SC_VRP_EXIT });
    if (entry != SC_VRP_EXIT) v.blocks[entry].entry = true;
    for (size_t b = 0; b < v.block_count; ++b) sc_collect_cursors(&v, v.blocks[b].expr);
    if (v.block_count > 0) {
        ScVrpState initial = sc_initial_state(&v);
        ScVrpState *in = sc_alloc_states(&v);
        sc_widen_cfg(&v, in, &initial);
        in = sc_narrow_cfg(&v, in, &initial);
        ScVrpState visit = sc_clone_state(&v, &initial);
        for (size_t b = 0; b < v.block_count; ++b) {
            sc_copy_state(&v, &visit, in[b].reachable ? &in[b] : &initial);
            (void)sc_transfer(&v, &v.blocks[b], &visit, true);
        }
        free(visit.ranges);
    }
    free(v.blocks);
    sc_arena_destroy(&v.scratch);
}

bool sc_run_vrp(const ScSemaContext *sema, ScTranslationUnit *tu) {
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_FUNC && d->func.body != nullptr) sc_check_function(sema, d);
    }

    /* Calls outside executable CFGs (e.g. unevaluated expressions) still
     * receive a context-free check, as before. */
    ScVrp v = { .sema = sema };
    ScVrpState initial = { .reachable = true };
    for (const ScExtentCheck *c = sema->extent_checks; c != nullptr; c = c->next) {
        if (c->seen ? c->proven : sc_prove_extent(&v, &initial, c)) continue;
        char msg[256];
        const char *name = sc_intern_str(sema->intern, c->call->call.callee->ident);
        snprintf(msg, sizeof msg, "%s: pointer/length pair is not provably in bounds for every buffer; "
                 "prove the length fits the remaining byte extent or use __unsafe", name);
        sc_diag_error(sema->diag, "SC0225", c->call->span, msg);
    }
    return !sc_diag_has_errors(sema->diag);
}
