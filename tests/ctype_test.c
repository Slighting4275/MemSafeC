/*
 * Table tests for the shared C integer rules (sema/ctype.c): signedness,
 * integer promotion and the usual arithmetic conversions. Value-range
 * analysis and native lowering both use these rules, so a change here changes
 * which bounds checks are elided and what arithmetic is emitted.
 */

#include "sema/checks.h"
#include "sema/ctype.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(cond)                                                                   \
    do {                                                                              \
        if (!(cond)) {                                                                \
            fprintf(stderr, "FAIL [ctype] %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                               \
        }                                                                             \
    } while (0)

static ScType prim(ScPrimKind p) { return (ScType){ .kind = SC_TY_PRIM, .prim = p }; }

static ScType bitint(uint32_t bits, bool is_unsigned) {
    return (ScType){ .kind = SC_TY_BITINT, .bitint = { .bits = bits, .is_unsigned = is_unsigned } };
}

static void test_signedness(void) {
    ScTargetInfo x64 = {}, a64 = {};
    CHECK(sc_target_parse("x86_64-linux-gnu", &x64));
    CHECK(sc_target_parse("aarch64-linux-gnu", &a64));
    static const struct { ScPrimKind prim; bool is_unsigned; } rows[] = {
        { SC_PRIM_BOOL, true },   { SC_PRIM_U8, true },     { SC_PRIM_U16, true },  { SC_PRIM_U32, true },
        { SC_PRIM_U64, true },    { SC_PRIM_ULONG, true },  { SC_PRIM_ULLONG, true }, { SC_PRIM_USIZE, true },
        { SC_PRIM_I8, false },    { SC_PRIM_I16, false },   { SC_PRIM_I32, false }, { SC_PRIM_I64, false },
        { SC_PRIM_LONG, false },  { SC_PRIM_LLONG, false }, { SC_PRIM_ISIZE, false },
        { SC_PRIM_F32, false },   { SC_PRIM_F64, false },   { SC_PRIM_VOID, false },
    };
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
        ScType t = prim(rows[i].prim);
        if (sc_ctype_is_unsigned(&x64, &t) != rows[i].is_unsigned || sc_ctype_is_unsigned(&a64, &t) != rows[i].is_unsigned) {
            fprintf(stderr, "FAIL [ctype] signedness of prim %d\n", (int)rows[i].prim);
            ++failures;
        }
    }
    ScType c = prim(SC_PRIM_CHAR);
    CHECK(x64.char_is_signed && !sc_ctype_is_unsigned(&x64, &c));
    CHECK(!a64.char_is_signed && sc_ctype_is_unsigned(&a64, &c));
    ScType ub = bitint(8, true), sb = bitint(8, false);
    CHECK(sc_ctype_is_unsigned(&x64, &ub) && !sc_ctype_is_unsigned(&x64, &sb));
    ScType e = { .kind = SC_TY_ENUM }, p = { .kind = SC_TY_PTR };
    CHECK(!sc_ctype_is_unsigned(&x64, &e) && !sc_ctype_is_unsigned(&x64, &p));
    CHECK(!sc_ctype_is_unsigned(&x64, nullptr));
}

static bool same(ScCType a, ScCType b) {
    return a.kind == b.kind && a.bits == b.bits && a.is_u == b.is_u && a.bit_precise == b.bit_precise;
}

static void test_conversions(void) {
    const ScCType i8 = { SC_C_INT, 8, false, false }, u8 = { SC_C_INT, 8, true, false }, u16 = { SC_C_INT, 16, true, false };
    const ScCType i32 = { SC_C_INT, 32, false, false }, u32 = { SC_C_INT, 32, true, false };
    const ScCType i64 = { SC_C_INT, 64, false, false }, u64 = { SC_C_INT, 64, true, false };
    const ScCType boolean = { SC_C_BOOL, 8, true, false }, none = {};
    const ScCType ub8 = { SC_C_INT, 8, true, true }, sb8 = { SC_C_INT, 8, false, true };

    /* Integer promotion. */
    CHECK(same(sc_ctype_promote(u8), i32));
    CHECK(same(sc_ctype_promote(u16), i32));
    CHECK(same(sc_ctype_promote(boolean), i32));
    CHECK(same(sc_ctype_promote(u32), u32));
    CHECK(same(sc_ctype_promote(i64), i64));
    CHECK(same(sc_ctype_promote(ub8), ub8)); /* _BitInt is not promoted. */
    CHECK(same(sc_ctype_promote(none), none));

    /* The usual arithmetic conversions. */
    static const struct { ScCType a, b, result; } rows[] = {
        { u16, u16, { SC_C_INT, 32, false, false } }, /* u16 * u16 is int */
        { i8, u32, u32 },                   /* i8 + u32 is unsigned int */
        { i32, u32, u32 },
        { u32, i64, i64 },                  /* long represents every unsigned int */
        { i32, u64, u64 },
        { u64, i64, u64 },
        { boolean, u8, i32 },
        { ub8, ub8, ub8 },                  /* unsigned _BitInt(8) + itself wraps at 8 bits */
        { ub8, sb8, ub8 },
        { none, i32, none },
        { i32, none, none },
    };
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
        if (!same(sc_ctype_common(rows[i].a, rows[i].b), rows[i].result)) {
            fprintf(stderr, "FAIL [ctype] usual arithmetic conversions, row %zu\n", i);
            ++failures;
        }
    }
}

/* The C type of an expression is what every backend computes in. The type
 * checker records u40 * i64 as u40 (its left operand); C says int64_t. */
static void test_expressions(void) {
    ScTargetInfo x64 = {};
    CHECK(sc_target_parse("x86_64-linux-gnu", &x64));
    ScDiagEngine diag;
    sc_diag_init(&diag, nullptr, stderr);

    ScType u8t = prim(SC_PRIM_U8), u16t = prim(SC_PRIM_U16), i32t = prim(SC_PRIM_I32), u32t = prim(SC_PRIM_U32);
    ScType i64t = prim(SC_PRIM_I64), f32t = prim(SC_PRIM_F32), f64t = prim(SC_PRIM_F64), boolt = prim(SC_PRIM_BOOL);
    ScType u17t = bitint(17, true), u40t = bitint(40, true), s40t = bitint(40, false);
    ScExpr u8v = { .ty = &u8t }, u16v = { .ty = &u16t }, i32v = { .ty = &i32t }, u32v = { .ty = &u32t };
    ScExpr i64v = { .ty = &i64t }, f32v = { .ty = &f32t }, f64v = { .ty = &f64t };
    ScExpr u17v = { .ty = &u17t }, u40v = { .ty = &u40t }, s40v = { .ty = &s40t };

    const ScCType c_int = { SC_C_INT, 32, false, false }, c_u32 = { SC_C_INT, 32, true, false };
    const ScCType c_i64 = { SC_C_INT, 64, false, false }, c_u17 = { SC_C_INT, 17, true, true };
    const ScCType c_u40 = { SC_C_INT, 40, true, true }, c_f32 = { SC_C_FLOAT, 32, false, false };
    const ScCType c_f64 = { SC_C_FLOAT, 64, false, false }, c_bool = { SC_C_BOOL, 8, true, false };
    const ScCType c_u8 = { SC_C_INT, 8, true, false };

#define BIN(op_, l, r) ((ScExpr){ .kind = SC_EXPR_BINARY, .ty = (l).ty, .binary = { .op = (op_), .lhs = &(l), .rhs = &(r) } })
#define UN(op_, x) ((ScExpr){ .kind = SC_EXPR_UNARY, .ty = (x).ty, .unary = { .op = (op_), .operand = &(x) } })
    ScExpr rows_in[] = {
        BIN(SC_TOK_STAR, u16v, u16v),   /* u16 * u16 is int */
        BIN(SC_TOK_PLUS, u8v, u32v),    /* unsigned int */
        BIN(SC_TOK_STAR, u17v, u16v),   /* unsigned _BitInt(17) * u16: int wins on width */
        BIN(SC_TOK_STAR, u40v, i64v),   /* recorded as u40, computed as int64_t */
        BIN(SC_TOK_PLUS, u40v, s40v),   /* both bit-precise: unsigned _BitInt(40) */
        BIN(SC_TOK_LSHIFT, u8v, i64v),  /* a shift has its promoted left operand's type */
        BIN(SC_TOK_LT, i64v, i64v),     /* comparisons are int */
        BIN(SC_TOK_STAR, f32v, f32v),   /* float * float stays float */
        BIN(SC_TOK_PERCENT, f32v, f32v),/* any other float operation is double */
        BIN(SC_TOK_PLUS, i32v, f64v),
        BIN(SC_TOK_EQ, u8v, i32v),      /* an assignment has its left operand's type */
        UN(SC_TOK_MINUS, u8v),          /* unary - promotes */
        UN(SC_TOK_TILDE, u17v),         /* but not a _BitInt */
        UN(SC_TOK_BANG, i64v),          /* ! is int */
        UN(SC_TOK_MINUS, f32v),
        { .ty = &boolt },               /* a plain value has its type's C type */
    };
    const ScCType rows_want[] = { c_int, c_u32, c_int, c_i64, c_u40, c_int, c_int, c_f32, c_f64, c_f64,
                                  c_u8, c_int, c_u17, c_int, c_f32, c_bool };
#undef BIN
#undef UN
    static_assert(sizeof rows_in / sizeof rows_in[0] == sizeof rows_want / sizeof rows_want[0]);
    for (size_t i = 0; i < sizeof rows_in / sizeof rows_in[0]; ++i) {
        if (!same(sc_ctype_of_expr(&x64, &diag, &rows_in[i]), rows_want[i])) {
            fprintf(stderr, "FAIL [ctype] expression type, row %zu\n", i);
            ++failures;
        }
    }
    ScExpr tern = { .kind = SC_EXPR_TERNARY, .ty = &u8t, .ternary = { .cond = &i32v, .then_expr = &u8v, .else_expr = &i64v } };
    CHECK(same(sc_ctype_of_expr(&x64, &diag, &tern), c_i64)); /* ?: has its arms' common type */
    tern.ty = &f32t;
    tern.ternary.then_expr = &f32v;
    tern.ternary.else_expr = &f32v;
    CHECK(same(sc_ctype_of_expr(&x64, &diag, &tern), c_f32));
    CHECK(diag.recursion_depth == 0);
}

/* The arithmetic plan both backends follow: type, Q13 check, --trap-overflow
 * and wrapping. Each row would have caught one of the divergences the
 * differential test found by chance. */
static void test_arith_plan(void) {
    const ScCType i8 = { SC_C_INT, 8, false, false }, u8 = { SC_C_INT, 8, true, false };
    const ScCType u16 = { SC_C_INT, 16, true, false }, i32 = { SC_C_INT, 32, false, false };
    const ScCType u32 = { SC_C_INT, 32, true, false }, i64 = { SC_C_INT, 64, false, false };
    const ScCType s17 = { SC_C_INT, 17, false, true }, u17 = { SC_C_INT, 17, true, true };
    const ScCType s40 = { SC_C_INT, 40, false, true }, u40 = { SC_C_INT, 40, true, true };
    const ScCType f64 = { SC_C_FLOAT, 64, false, false }, none = {};
    static const struct {
        ScTokKind op;
        ScCType a, b;
        bool flag;
        ScCType type;
        ScArithCheck check;
        bool trap, wraps;
    } rows[] = {
        { SC_TOK_PLUS, i32, i32, true, i32, SC_ARITH_NONE, true, true },
        { SC_TOK_PLUS, i32, i32, false, i32, SC_ARITH_NONE, false, true },   /* flag off */
        { SC_TOK_PLUS, u32, i32, true, u32, SC_ARITH_NONE, false, true },    /* unsigned wraps */
        { SC_TOK_STAR, u17, u16, true, i32, SC_ARITH_NONE, true, true },     /* int, so checked */
        { SC_TOK_STAR, u40, i64, true, i64, SC_ARITH_NONE, true, true },     /* int64_t, so checked */
        { SC_TOK_PLUS, s40, i32, true, s40, SC_ARITH_NONE, false, true },    /* bit-precise wraps */
        { SC_TOK_PLUS_EQ, i8, i32, true, i32, SC_ARITH_NONE, true, true },   /* x op= y is x op y */
        { SC_TOK_SLASH, i32, i32, true, i32, SC_ARITH_DIVISOR, false, false },
        { SC_TOK_PERCENT_EQ, u8, u8, true, i32, SC_ARITH_DIVISOR, false, false },
        { SC_TOK_LSHIFT, u8, i64, true, i32, SC_ARITH_SHIFT, false, true },  /* promoted left operand */
        { SC_TOK_RSHIFT_EQ, u17, i32, true, u17, SC_ARITH_SHIFT, false, false },
        { SC_TOK_LT, i32, u32, true, u32, SC_ARITH_NONE, false, false },
        { SC_TOK_PLUS, f64, i32, true, none, SC_ARITH_NONE, false, false },  /* floats: no plan */
        { SC_TOK_SLASH, f64, f64, true, none, SC_ARITH_NONE, false, false },
    };
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
        ScArithPlan p = sc_arith_plan(rows[i].op, rows[i].a, rows[i].b, rows[i].flag);
        if (!same(p.type, rows[i].type) || p.check != rows[i].check || p.trap_overflow != rows[i].trap ||
            p.wraps != rows[i].wraps) {
            fprintf(stderr, "FAIL [ctype] arithmetic plan, row %zu\n", i);
            ++failures;
        }
    }
    /* x++ is x + 1 with an int 1; -x is 0 - x in x's promoted type. */
    CHECK(sc_arith_plan_incdec(SC_TOK_PLUSPLUS, s17, true).trap_overflow);   /* int */
    CHECK(same(sc_arith_plan_incdec(SC_TOK_PLUSPLUS, s17, true).type, i32));
    CHECK(!sc_arith_plan_incdec(SC_TOK_MINUSMINUS, u32, true).trap_overflow);
    CHECK(!sc_arith_plan_incdec(SC_TOK_PLUSPLUS, s40, true).trap_overflow);
    CHECK(sc_arith_plan_negate(u8, true).trap_overflow);                      /* -u8 is int */
    CHECK(!sc_arith_plan_negate(u32, true).trap_overflow);
    CHECK(!sc_arith_plan_negate(s40, true).trap_overflow);                    /* not promoted */
    CHECK(same(sc_arith_plan_negate(s17, true).type, s17));
    CHECK(!sc_arith_traps(u40, true) && sc_arith_traps(i64, true) && !sc_arith_traps(i64, false));
}

/* Two function types that differ in one place, some of which no source can
 * spell: a safe pointer type is never __unsafe, variadic or locked. All three
 * comparisons must tell them apart, directly and behind a pointer. */
static void test_type_equality(void) {
    ScTargetInfo x64 = {};
    CHECK(sc_target_parse("x86_64-linux-gnu", &x64));
    ScType i32 = prim(SC_PRIM_I32), ci32 = i32, vi32 = i32, s8 = bitint(8, false), s64 = bitint(64, false);
    ScType u8 = bitint(8, true), null = { .kind = SC_TY_NULLPTR };
    ci32.is_const = vi32.is_volatile = true;
    ScType ptr = { .kind = SC_TY_PTR, .ptr.inner = &i32 };
    ScType cptr = ptr, vptr = ptr, owned = ptr, nullable = ptr, fixed = ptr, noescape = ptr, rptr = ptr, named = ptr;
    cptr.ptr.inner = &ci32;
    vptr.ptr.inner = &vi32;
    owned.ptr.is_owned = nullable.ptr.is_nullable = fixed.ptr.is_static_lt = noescape.ptr.is_noescape = true;
    rptr.is_restrict = true;
    named.ptr.lifetime = 1;
    ScType slice = { .kind = SC_TY_SLICE, .slice.elem = &i32 }, cslice = slice, oslice = slice, pslice = slice;
    cslice.slice.is_const_elem = oslice.slice.is_owned = true;
    pslice.slice.elem = &ptr;
    ScType row = { .kind = SC_TY_ARRAY, .array = { .elem = &i32, .len = 3 } }, crow = row, row_of_const = row, longer = row;
    crow.is_const = true;
    row_of_const.array.elem = &ci32;
    longer.array.len = 4;

    const ScType *kinds[] = { &i32, &s8, &s64, &u8, &null, &ptr, &cptr, &vptr, &owned, &nullable, &fixed, &noescape,
                              &slice, &cslice, &oslice, &pslice, &row, &crow, &longer };
    static constexpr size_t kind_count = sizeof kinds / sizeof kinds[0];
    for (size_t i = 0; i < kind_count; ++i) {
        for (size_t j = 0; j < kind_count; ++j) {
            const bool equal = i == j;
            ScType a = { .kind = SC_TY_PTR, .ptr.inner = (ScType *)kinds[i] }, b = a;
            b.ptr.inner = (ScType *)kinds[j];
            ScType fa = { .kind = SC_TY_FUNC, .func = { .ret = &i32, .params = &a.ptr.inner, .param_count = 1 } }, fb = fa;
            fb.func.params = &b.ptr.inner;
            ScType ra = { .kind = SC_TY_FUNC, .func.ret = a.ptr.inner }, rb = ra;
            rb.func.ret = b.ptr.inner;
            const ScType *views[][2] = { { &a, &b }, { &fa, &fb }, { &ra, &rb } };
            for (size_t v = 0; v < sizeof views / sizeof views[0]; ++v) {
                const ScType *l = views[v][0], *r = views[v][1];
                if (sc_types_equal(l, r) != equal || sc_typedef_types_same(l, r) != equal ||
                    sc_ctype_generic_compatible(&x64, l, r) != equal) {
                    fprintf(stderr, "FAIL [ctype] type equality, kinds %zu and %zu, view %zu\n", i, j, v);
                    ++failures;
                }
            }
        }
    }

    ScType *params[] = { &i32 };
    const ScType fn = { .kind = SC_TY_FUNC, .func = { .ret = &i32, .params = params, .param_count = 1 } };
    ScType variadic = fn, unchecked = fn, locked = fn, shorter = fn;
    variadic.func.is_variadic = unchecked.func.is_unsafe = true;
    locked.func.requires_locks[0] = 1;
    locked.func.requires_lock_count = 1;
    shorter.func.param_count = 0;
    const ScType *functions[] = { &variadic, &unchecked, &locked, &shorter };
    for (size_t i = 0; i < sizeof functions / sizeof functions[0]; ++i) {
        CHECK(sc_types_equal(functions[i], functions[i]) && !sc_types_equal(&fn, functions[i]));
        CHECK(!sc_typedef_types_same(&fn, functions[i]) && !sc_ctype_generic_compatible(&x64, &fn, functions[i]));
    }

    /* The outermost qualifiers are the caller's to check in one, and count in the others. */
    CHECK(sc_types_equal(&i32, &ci32) && !sc_typedef_types_same(&i32, &ci32));
    CHECK(!sc_ctype_generic_compatible(&x64, &i32, &ci32));
    CHECK(sc_types_equal(&ptr, &rptr) && !sc_typedef_types_same(&ptr, &rptr));
    /* const on a row is const on its elements, and a lifetime name is no part of the type. */
    CHECK(sc_typedef_types_same(&crow, &row_of_const) && sc_ctype_generic_compatible(&x64, &crow, &row_of_const));
    CHECK(sc_types_equal(&row, &crow) && sc_quals_dropped(sc_type_quals(&row), sc_type_quals(&row_of_const)));
    CHECK(!sc_quals_dropped(sc_type_quals(&crow), sc_type_quals(&row)));
    CHECK(sc_types_equal(&ptr, &named) && sc_typedef_types_same(&ptr, &named));
    /* A literal's _Static does not stop it from selecting `const char *`. */
    CHECK(sc_ctype_generic_compatible(&x64, &ptr, &fixed) && !sc_types_equal(&ptr, &fixed));
    ScType c_long = prim(SC_PRIM_LONG), i64 = prim(SC_PRIM_I64);
    CHECK(sc_ctype_generic_compatible(&x64, &c_long, &i64) && !sc_types_equal(&c_long, &i64));
}

int main(void) {
    test_signedness();
    test_conversions();
    test_expressions();
    test_arith_plan();
    test_type_equality();
    if (failures != 0) return 1;
    printf("PASS [ctype] signedness, promotion, usual arithmetic conversions, expression types, the arithmetic plan and type equality\n");
    return 0;
}
