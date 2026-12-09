/*
 * Table tests for the shared C integer rules (sema/ctype.c): signedness,
 * integer promotion and the usual arithmetic conversions. Value-range
 * analysis and native lowering both use these rules, so a change here changes
 * which bounds checks are elided and what arithmetic is emitted.
 */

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

static bool same(ScCInt a, ScCInt b) {
    return a.bits == b.bits && a.is_unsigned == b.is_unsigned && a.bit_precise == b.bit_precise;
}

static void test_conversions(void) {
    const ScCInt i8 = { 8, false, false }, u8 = { 8, true, false }, u16 = { 16, true, false };
    const ScCInt i32 = { 32, false, false }, u32 = { 32, true, false };
    const ScCInt i64 = { 64, false, false }, u64 = { 64, true, false };
    const ScCInt boolean = { 1, true, false }, none = {};
    const ScCInt ub8 = { 8, true, true }, sb8 = { 8, false, true };

    /* Integer promotion. */
    CHECK(same(sc_ctype_promote(u8), i32));
    CHECK(same(sc_ctype_promote(u16), i32));
    CHECK(same(sc_ctype_promote(boolean), i32));
    CHECK(same(sc_ctype_promote(u32), u32));
    CHECK(same(sc_ctype_promote(i64), i64));
    CHECK(same(sc_ctype_promote(ub8), ub8)); /* _BitInt is not promoted. */
    CHECK(same(sc_ctype_promote(none), none));

    /* The usual arithmetic conversions. */
    static const struct { ScCInt a, b, result; } rows[] = {
        { u16, u16, { 32, false, false } }, /* u16 * u16 is int */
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

int main(void) {
    test_signedness();
    test_conversions();
    if (failures != 0) return 1;
    printf("PASS [ctype] signedness, promotion and usual arithmetic conversions\n");
    return 0;
}
