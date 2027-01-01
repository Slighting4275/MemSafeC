/* See selfhost_ctype.h. */

#include "selfhost_ctype.h"
#include "common/diag.h"
#include "common/target.h"
#include "ctype_sc.h"
#include "selfhost_target.h"
#include "sema/ctype.h"
#include "test_process.h"

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Forward declarations for Stage 0's src/sema/ctype.c twin. */
bool stage0_address_calls(const ScExpr *e);
bool stage0_ctype_is_unsigned(const ScTargetInfo *target, const ScType *ty);
ScCType stage0_ctype_of_type(const ScTargetInfo *target, const ScType *ty);
ScCType stage0_ctype_promote(ScCType t);
ScCType stage0_ctype_common(ScCType a, ScCType b);
ScCType stage0_ctype_common_float(ScCType a, ScCType b);
bool stage0_expr_packed_member(const ScExpr *e);
const ScStructField *stage0_expr_bitfield(const ScExpr *e);
bool stage0_func_locks_equal(const ScSymId *a, uint8_t ac, const ScSymId *b, uint8_t bc);
bool stage0_types_equal(const ScType *a, const ScType *b);
ScRefRelation stage0_type_ref_relation(const ScType *from, const ScType *to);
bool stage0_typedef_types_same(const ScType *a, const ScType *b);
bool stage0_ctype_generic_compatible(const ScTargetInfo *target, const ScType *a, const ScType *b);
ScType stage0_ctype_value_type(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *expr);
ScCType stage0_ctype_of_expr(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *expr);

#define sc_address_calls stage0_address_calls
#define sc_ctype_is_unsigned stage0_ctype_is_unsigned
#define sc_ctype_of_type stage0_ctype_of_type
#define sc_ctype_promote stage0_ctype_promote
#define sc_ctype_common stage0_ctype_common
#define sc_ctype_common_float stage0_ctype_common_float
#define sc_expr_packed_member stage0_expr_packed_member
#define sc_expr_bitfield stage0_expr_bitfield
#define sc_func_locks_equal stage0_func_locks_equal
#define sc_types_equal stage0_types_equal
#define sc_type_ref_relation stage0_type_ref_relation
#define sc_typedef_types_same stage0_typedef_types_same
#define sc_ctype_generic_compatible stage0_ctype_generic_compatible
#define sc_ctype_value_type stage0_ctype_value_type
#define sc_ctype_of_expr stage0_ctype_of_expr
#include "sema/ctype.c"
#undef sc_address_calls
#undef sc_ctype_is_unsigned
#undef sc_ctype_of_type
#undef sc_ctype_promote
#undef sc_ctype_common
#undef sc_ctype_common_float
#undef sc_expr_packed_member
#undef sc_expr_bitfield
#undef sc_func_locks_equal
#undef sc_types_equal
#undef sc_type_ref_relation
#undef sc_typedef_types_same
#undef sc_ctype_generic_compatible
#undef sc_ctype_value_type
#undef sc_ctype_of_expr

static constexpr size_t PRIM_COUNT = 19;
static constexpr uint32_t TEST_CT_NONE = 4294967295U;

static bool same_ctype(ScCType a, ScCType b) {
    return a.kind == b.kind && a.bits == b.bits && a.is_u == b.is_u && a.bit_precise == b.bit_precise;
}

static bool same_sctype_exact(const ScType *a, const ScType *b) {
    if (a->kind != b->kind || a->is_const != b->is_const ||
        a->is_volatile != b->is_volatile || a->is_restrict != b->is_restrict) {
        return false;
    }
    switch (a->kind) {
        case SC_TY_ERROR:
        case SC_TY_NULLPTR:
            return true;
        case SC_TY_PRIM:
            return a->prim == b->prim;
        case SC_TY_STRUCT:
            return a->record == b->record;
        case SC_TY_ENUM:
            return a->enum_info == b->enum_info;
        case SC_TY_BITINT:
            return a->bitint.bits == b->bitint.bits && a->bitint.is_unsigned == b->bitint.is_unsigned;
        case SC_TY_PTR:
            return a->ptr.inner == b->ptr.inner && a->ptr.is_owned == b->ptr.is_owned &&
                   a->ptr.is_nullable == b->ptr.is_nullable &&
                   a->ptr.is_static_lt == b->ptr.is_static_lt &&
                   a->ptr.is_noescape == b->ptr.is_noescape;
        case SC_TY_ARRAY:
            return a->array.elem == b->array.elem && a->array.len == b->array.len;
        case SC_TY_SLICE:
            return a->slice.elem == b->slice.elem &&
                   a->slice.is_const_elem == b->slice.is_const_elem &&
                   a->slice.is_owned == b->slice.is_owned;
        case SC_TY_FUNC:
            return a->func.ret == b->func.ret && a->func.params == b->func.params &&
                   a->func.param_count == b->func.param_count;
    }
    return false;
}

static void init_prim(ScType *o, ScPrimKind p) {
    memset(o, 0, sizeof *o);
    o->kind = SC_TY_PRIM;
    o->prim = p;
}

static void init_bitint(ScType *o, uint32_t bits, bool is_u) {
    memset(o, 0, sizeof *o);
    o->kind = SC_TY_BITINT;
    o->bitint.bits = bits;
    o->bitint.is_unsigned = is_u;
}

static void init_enum(ScType *o, ScEnumInfo *ei, ScSymId name, ScPrimKind underlying) {
    memset(ei, 0, sizeof *ei);
    ei->name = name;
    ei->underlying = underlying;
    memset(o, 0, sizeof *o);
    o->kind = SC_TY_ENUM;
    o->enum_info = ei;
}

static void init_ptr(ScType *o, ScType *inner) {
    memset(o, 0, sizeof *o);
    o->kind = SC_TY_PTR;
    o->ptr.inner = inner;
}

static void init_slice(ScType *o, ScType *elem, bool is_const_elem, bool is_owned) {
    memset(o, 0, sizeof *o);
    o->kind = SC_TY_SLICE;
    o->slice.elem = elem;
    o->slice.is_const_elem = is_const_elem;
    o->slice.is_owned = is_owned;
}

static void init_array(ScType *o, ScType *elem, uint64_t len) {
    memset(o, 0, sizeof *o);
    o->kind = SC_TY_ARRAY;
    o->array.elem = elem;
    o->array.len = len;
}

static void write_target(FILE *f, const ScTargetInfo *t) {
    fprintf(f, "%u %" PRIu32 " %" PRIu32 " %" PRIu32 " %u",
            (unsigned)t->os, t->long_size, t->llong_size, t->ptr_size,
            t->char_is_signed ? 1U : 0U);
}

static void write_scalar(FILE *f, ScCType s) {
    fprintf(f, "%u %" PRIu32 " %u %u",
            (unsigned)s.kind, s.bits, s.is_u ? 1U : 0U, s.bit_precise ? 1U : 0U);
}

static void write_ct_scalar(FILE *f, struct CtScalar s) {
    fprintf(f, "%u %" PRIu32 " %u %u",
            (unsigned)s.kind, s.bits, s.is_u ? 1U : 0U, s.bit_precise ? 1U : 0U);
}

static void init_ct_target(struct CtTarget *o, const ScTargetInfo *t) {
    memset(o, 0, sizeof *o);
    o->os = (uint8_t)t->os;
    o->long_size = t->long_size;
    o->llong_size = t->llong_size;
    o->ptr_size = t->ptr_size;
    o->char_is_signed = t->char_is_signed;
}

static void write_type_node(FILE *f, const struct CtTypeNode *n) {
    fprintf(f, "%u %u %u %u %u %" PRIu32 " %" PRIu32 " %u %" PRIu32 " %u %" PRIu32
               " %u %u %u %u %" PRIu64 " %u %u %" PRIu32 " %" PRIu32 " %u %u %" PRIu32 " %u\n",
            (unsigned)n->kind, (unsigned)n->prim,
            n->is_const ? 1U : 0U, n->is_volatile ? 1U : 0U, n->is_restrict ? 1U : 0U,
            n->record_id, n->enum_id, n->has_enum_info ? 1U : 0U,
            n->bitint_bits, n->bitint_is_unsigned ? 1U : 0U,
            n->child,
            n->ptr_is_owned ? 1U : 0U, n->ptr_is_nullable ? 1U : 0U,
            n->ptr_is_static_lt ? 1U : 0U, n->ptr_is_noescape ? 1U : 0U,
            n->array_len,
            n->slice_is_const_elem ? 1U : 0U, n->slice_is_owned ? 1U : 0U,
            n->param_start, n->param_count,
            n->func_is_variadic ? 1U : 0U, n->func_is_unsafe ? 1U : 0U,
            n->lock_start, (unsigned)n->lock_count);
}

/* =========================================================================
 * Family 1: Signedness & sc_ctype_of_type across all 5 targets
 * ========================================================================= */
static void test_family1_signedness_and_of_type(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                                FILE *queries, FILE *answers, CtypeCounts *counts) {
    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        for (uint8_t p = 0; p < PRIM_COUNT; ++p) {
            ScType ty;
            init_prim(&ty, (ScPrimKind)p);
            bool u0 = stage0_ctype_is_unsigned(t, &ty);
            bool u1 = sc_ctype_is_unsigned(t, &ty);
            ScCType c0 = stage0_ctype_of_type(t, &ty);
            ScCType c1 = sc_ctype_of_type(t, &ty);
            ScCType p0 = stage0_ctype_promote(c0);
            ScCType p1 = sc_ctype_promote(c1);
            REQUIRE(u0 == u1 && same_ctype(c0, c1) && same_ctype(p0, p1));
            if ((ScPrimKind)p == SC_PRIM_CHAR) {
                if (strcmp(t->triple, "aarch64-linux-gnu") == 0) {
                    REQUIRE(u1 && c1.is_u);
                } else {
                    REQUIRE(!u1 && !c1.is_u);
                }
            }
            ++counts->comparisons;

            fprintf(queries, "U ");
            write_target(queries, t);
            fprintf(queries, " %u %u 0 0 0 0\n", (unsigned)SC_TY_PRIM, (unsigned)p);
            fprintf(answers, "%u ", u0 ? 1U : 0U);
            write_scalar(answers, c0);
            fputc(' ', answers);
            write_scalar(answers, p0);
            fputc('\n', answers);
            ++counts->queries;
        }

        /* Enums with varied underlying types, plus nullptr enum_info. */
        static const ScPrimKind e_prims[] = { SC_PRIM_I8, SC_PRIM_U8, SC_PRIM_CHAR, SC_PRIM_I32, SC_PRIM_U32, SC_PRIM_LONG, SC_PRIM_U64 };
        for (size_t ei = 0; ei < sizeof e_prims / sizeof *e_prims; ++ei) {
            ScEnumInfo info;
            ScType ety;
            init_enum(&ety, &info, (ScSymId)(10 + ei), e_prims[ei]);
            bool u0 = stage0_ctype_is_unsigned(t, &ety);
            bool u1 = sc_ctype_is_unsigned(t, &ety);
            ScCType c0 = stage0_ctype_of_type(t, &ety);
            ScCType c1 = sc_ctype_of_type(t, &ety);
            ScCType p0 = stage0_ctype_promote(c0);
            ScCType p1 = sc_ctype_promote(c1);
            REQUIRE(u0 == u1 && same_ctype(c0, c1) && same_ctype(p0, p1));
            ++counts->comparisons;

            fprintf(queries, "U ");
            write_target(queries, t);
            fprintf(queries, " %u 0 1 %u 0 0\n", (unsigned)SC_TY_ENUM, (unsigned)e_prims[ei]);
            fprintf(answers, "%u ", u0 ? 1U : 0U);
            write_scalar(answers, c0);
            fputc(' ', answers);
            write_scalar(answers, p0);
            fputc('\n', answers);
            ++counts->queries;
        }

        /* Enum with null enum_info: is_unsigned must be false. */
        ScType null_enum = { .kind = SC_TY_ENUM, .enum_info = nullptr };
        REQUIRE(stage0_ctype_is_unsigned(t, &null_enum) == sc_ctype_is_unsigned(t, &null_enum));
        REQUIRE(!sc_ctype_is_unsigned(t, &null_enum));
        ++counts->comparisons;

        /* _BitInt signed and unsigned across narrow/medium/wide widths. */
        static const uint32_t widths[] = { 1, 7, 8, 17, 32, 40, 64, 128 };
        for (size_t wi = 0; wi < sizeof widths / sizeof *widths; ++wi) {
            for (unsigned su = 0; su < 2; ++su) {
                ScType bi;
                init_bitint(&bi, widths[wi], su != 0);
                bool u0 = stage0_ctype_is_unsigned(t, &bi);
                bool u1 = sc_ctype_is_unsigned(t, &bi);
                ScCType c0 = stage0_ctype_of_type(t, &bi);
                ScCType c1 = sc_ctype_of_type(t, &bi);
                ScCType p0 = stage0_ctype_promote(c0);
                ScCType p1 = sc_ctype_promote(c1);
                REQUIRE(u0 == u1 && same_ctype(c0, c1) && same_ctype(p0, p1));
                /* _BitInt is exempt from integer promotion! */
                REQUIRE(same_ctype(p1, c1) && p1.bit_precise);
                ++counts->comparisons;

                if (ti == 0) {
                    fprintf(queries, "U ");
                    write_target(queries, t);
                    fprintf(queries, " %u 0 0 0 %" PRIu32 " %u\n",
                            (unsigned)SC_TY_BITINT, widths[wi], su);
                    fprintf(answers, "%u ", u0 ? 1U : 0U);
                    write_scalar(answers, c0);
                    fputc(' ', answers);
                    write_scalar(answers, p0);
                    fputc('\n', answers);
                    ++counts->queries;
                }
            }
        }

        /* Non-scalar types & nullptr. */
        ScType i32;
        init_prim(&i32, SC_PRIM_I32);
        ScType ptr, sl, arr, nptr = { .kind = SC_TY_NULLPTR }, err = { .kind = SC_TY_ERROR };
        init_ptr(&ptr, &i32);
        init_slice(&sl, &i32, false, false);
        init_array(&arr, &i32, 4);
        const ScType *others[] = { nullptr, &ptr, &sl, &arr, &nptr, &err };
        for (size_t oi = 0; oi < sizeof others / sizeof *others; ++oi) {
            REQUIRE(stage0_ctype_is_unsigned(t, others[oi]) == sc_ctype_is_unsigned(t, others[oi]));
            REQUIRE(same_ctype(stage0_ctype_of_type(t, others[oi]), sc_ctype_of_type(t, others[oi])));
            ++counts->comparisons;
        }
    }
    /* nullptr target on plain char: must treat char as signed. */
    ScType ch;
    init_prim(&ch, SC_PRIM_CHAR);
    REQUIRE(stage0_ctype_is_unsigned(nullptr, &ch) == sc_ctype_is_unsigned(nullptr, &ch));
    REQUIRE(!sc_ctype_is_unsigned(nullptr, &ch));
    ++counts->comparisons;
    ++counts->families;
}

/* =========================================================================
 * Family 2: Promotions, usual arithmetic conversions, common float
 * ========================================================================= */
static void test_family2_promotions_and_common(FILE *queries, FILE *answers, CtypeCounts *counts) {
    static const ScCType scalars[] = {
        { SC_C_OTHER, 0, false, false },
        { SC_C_OTHER, 64, true, false },
        { SC_C_BOOL, 8, true, false },
        { SC_C_INT, 0, false, false },
        { SC_C_INT, 8, false, false },
        { SC_C_INT, 8, true, false },
        { SC_C_INT, 16, false, false },
        { SC_C_INT, 16, true, false },
        { SC_C_INT, 32, false, false },
        { SC_C_INT, 32, true, false },
        { SC_C_INT, 64, false, false },
        { SC_C_INT, 64, true, false },
        { SC_C_INT, 8, false, true },
        { SC_C_INT, 8, true, true },
        { SC_C_INT, 32, false, true },
        { SC_C_INT, 32, true, true },
        { SC_C_INT, 40, false, true },
        { SC_C_INT, 40, true, true },
        { SC_C_INT, 64, false, true },
        { SC_C_FLOAT, 32, false, false },
        { SC_C_FLOAT, 64, false, false },
    };
    static constexpr size_t N = sizeof scalars / sizeof *scalars;
    for (size_t i = 0; i < N; ++i) {
        ScCType p0 = stage0_ctype_promote(scalars[i]);
        ScCType p1 = sc_ctype_promote(scalars[i]);
        REQUIRE(same_ctype(p0, p1));
        ++counts->comparisons;
        for (size_t j = 0; j < N; ++j) {
            ScCType ci0 = stage0_ctype_common(scalars[i], scalars[j]);
            ScCType ci1 = sc_ctype_common(scalars[i], scalars[j]);
            ScCType cf0 = stage0_ctype_common_float(scalars[i], scalars[j]);
            ScCType cf1 = sc_ctype_common_float(scalars[i], scalars[j]);
            REQUIRE(same_ctype(ci0, ci1) && same_ctype(cf0, cf1));
            ++counts->comparisons;

            if ((i + j) % 5 == 0 || (scalars[i].bit_precise && scalars[j].bits == scalars[i].bits)) {
                fprintf(queries, "C ");
                write_scalar(queries, scalars[i]);
                fputc(' ', queries);
                write_scalar(queries, scalars[j]);
                fputc('\n', queries);
                write_scalar(answers, ci0);
                fputc(' ', answers);
                write_scalar(answers, cf0);
                fputc('\n', answers);
                ++counts->queries;
            }
        }
    }
    /* Explicit check: equal-width bit_precise + standard int drops bit_precise. */
    ScCType bi32 = { SC_C_INT, 32, false, true };
    ScCType s32 = { SC_C_INT, 32, false, false };
    ScCType mix = sc_ctype_common(bi32, s32);
    REQUIRE(mix.kind == SC_C_INT && mix.bits == 32 && !mix.is_u && !mix.bit_precise);
    ScCType both_bi = sc_ctype_common(bi32, (ScCType){ SC_C_INT, 32, true, true });
    REQUIRE(both_bi.kind == SC_C_INT && both_bi.bits == 32 && both_bi.is_u && both_bi.bit_precise);
    ++counts->families;
}

/* =========================================================================
 * Family 3: Narrow vs 64-bit bitfield place types & packed member detection
 * ========================================================================= */
static void test_family3_bitfields_and_packed(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                              FILE *queries, FILE *answers, CtypeCounts *counts) {
    ScDiagEngine diag0, diag1;
    sc_diag_init(&diag0, nullptr, stderr);
    sc_diag_init(&diag1, nullptr, stderr);

    ScType u32t, i32t, u64t, i64t, u16t, boolt;
    init_prim(&u32t, SC_PRIM_U32);
    init_prim(&i32t, SC_PRIM_I32);
    init_prim(&u64t, SC_PRIM_U64);
    init_prim(&i64t, SC_PRIM_I64);
    init_prim(&u16t, SC_PRIM_U16);
    init_prim(&boolt, SC_PRIM_BOOL);

    ScStructField flds[6] = {
        { .name = 1, .type = &u32t, .is_bitfield = true, .bit_width = 5 },
        { .name = 2, .type = &u32t, .is_bitfield = true, .bit_width = 32 },
        { .name = 3, .type = &i32t, .is_bitfield = true, .bit_width = 13 },
        { .name = 4, .type = &u64t, .is_bitfield = true, .bit_width = 5 },
        { .name = 5, .type = &u64t, .is_bitfield = true, .bit_width = 40 },
        { .name = 6, .type = &u16t, .is_bitfield = false, .bit_width = 0 },
    };
    ScStructInfo normal_rec = { .name = 10, .fields = flds, .field_count = 6, .is_packed = false };
    ScStructInfo packed_rec = { .name = 11, .fields = flds, .field_count = 6, .is_packed = true };
    ScType st_norm = { .kind = SC_TY_STRUCT, .record = &normal_rec };
    ScType st_pack = { .kind = SC_TY_STRUCT, .record = &packed_rec };
    ScType ptr_norm, ptr_pack;
    init_ptr(&ptr_norm, &st_norm);
    init_ptr(&ptr_pack, &st_pack);

    ScExpr base_norm = { .kind = SC_EXPR_IDENT, .ty = &st_norm };
    ScExpr base_pack = { .kind = SC_EXPR_IDENT, .ty = &st_pack };
    ScExpr base_pnorm = { .kind = SC_EXPR_IDENT, .ty = &ptr_norm };
    ScExpr base_ppack = { .kind = SC_EXPR_IDENT, .ty = &ptr_pack };

    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        for (size_t fi = 0; fi < 6; ++fi) {
            ScExpr dot_n = { .kind = SC_EXPR_MEMBER, .ty = flds[fi].type,
                             .member = { .base = &base_norm, .field = flds[fi].name, .is_arrow = false } };
            ScExpr arr_p = { .kind = SC_EXPR_MEMBER, .ty = flds[fi].type,
                             .member = { .base = &base_ppack, .field = flds[fi].name, .is_arrow = true } };
            ScExpr dot_p = { .kind = SC_EXPR_MEMBER, .ty = flds[fi].type,
                             .member = { .base = &base_pack, .field = flds[fi].name, .is_arrow = false } };
            ScExpr arr_n = { .kind = SC_EXPR_MEMBER, .ty = flds[fi].type,
                             .member = { .base = &base_pnorm, .field = flds[fi].name, .is_arrow = true } };

            const ScExpr *cases[4] = { &dot_n, &arr_p, &dot_p, &arr_n };
            for (size_t ci = 0; ci < 4; ++ci) {
                REQUIRE(stage0_expr_bitfield(cases[ci]) == sc_expr_bitfield(cases[ci]));
                REQUIRE(stage0_expr_packed_member(cases[ci]) == sc_expr_packed_member(cases[ci]));
                ScCType e0 = stage0_ctype_of_expr(t, &diag0, cases[ci]);
                ScCType e1 = sc_ctype_of_expr(t, &diag1, cases[ci]);
                REQUIRE(same_ctype(e0, e1));
                ++counts->comparisons;
            }
            /* Verify narrow <=32 bitfield narrows while 64-bit bitfield preserves 64 bits. */
            ScCType c_narrow = sc_ctype_of_expr(t, &diag1, &dot_n);
            if (fi == 0) REQUIRE(c_narrow.bits == 5 && c_narrow.is_u);
            if (fi == 1) REQUIRE(c_narrow.bits == 32 && c_narrow.is_u);
            if (fi == 3) REQUIRE(c_narrow.bits == 64 && c_narrow.is_u);

            if (ti == 0) {
                ScCType decl = sc_ctype_of_type(t, flds[fi].type);
                fprintf(queries, "B ");
                write_scalar(queries, decl);
                fprintf(queries, " %u %u\n", flds[fi].is_bitfield ? 1U : 0U, (unsigned)flds[fi].bit_width);
                write_scalar(answers, c_narrow);
                fputc('\n', answers);
                ++counts->queries;
            }
        }
    }
    /* Non-member / nullptr checks. */
    REQUIRE(stage0_expr_bitfield(nullptr) == sc_expr_bitfield(nullptr));
    REQUIRE(stage0_expr_packed_member(nullptr) == sc_expr_packed_member(nullptr));
    REQUIRE(!sc_expr_packed_member(&base_norm));
    REQUIRE(diag0.recursion_depth == 0 && diag1.recursion_depth == 0);
    ++counts->families;
}

/* =========================================================================
 * Family 4: Target-dependent integer ranks & _Generic compatibility (LP64 vs LLP64)
 * ========================================================================= */
static void test_family4_target_ranks_and_generic(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                                  FILE *queries, FILE *answers, CtypeCounts *counts) {
    static const ScPrimKind rank_prims[] = {
        SC_PRIM_I32, SC_PRIM_U32, SC_PRIM_LONG, SC_PRIM_ULONG,
        SC_PRIM_LLONG, SC_PRIM_ULLONG, SC_PRIM_I64, SC_PRIM_U64,
        SC_PRIM_ISIZE, SC_PRIM_USIZE
    };
    static constexpr size_t RN = sizeof rank_prims / sizeof *rank_prims;

    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        struct CtTarget ctt;
        init_ct_target(&ctt, t);

        for (size_t i = 0; i < RN; ++i) {
            ScType ta;
            init_prim(&ta, rank_prims[i]);
            ScCType ca = sc_ctype_of_type(t, &ta);
            struct CtScalar sca = { (enum CtKind)ca.kind, ca.bits, ca.is_u, ca.bit_precise };
            enum CtPrimKind gp = ct_generic_primitive(ctt, (enum CtPrimKind)rank_prims[i]);
            uint64_t rk = ct_integer_rank(ctt, CT_TY_PRIM, (enum CtPrimKind)rank_prims[i], sca);
            enum CtPrimKind cap = ct_common_arithmetic_prim(ctt, (enum CtPrimKind)rank_prims[i]);

            fprintf(queries, "R ");
            write_target(queries, t);
            fprintf(queries, " %u %u ", (unsigned)CT_TY_PRIM, (unsigned)rank_prims[i]);
            write_ct_scalar(queries, sca);
            fputc('\n', queries);
            fprintf(answers, "%u %" PRIu64 " %u\n", (unsigned)gp, rk, (unsigned)cap);
            ++counts->queries;

            for (size_t j = 0; j < RN; ++j) {
                ScType tb;
                init_prim(&tb, rank_prims[j]);
                bool g0 = stage0_ctype_generic_compatible(t, &ta, &tb);
                bool g1 = sc_ctype_generic_compatible(t, &ta, &tb);
                REQUIRE(g0 == g1);
                ++counts->comparisons;
            }
        }

        /* Target-specific LP64 vs macOS LP64 vs Windows LLP64 assertions. */
        ScType t_long, t_llong, t_i64, t_isize, t_i32;
        init_prim(&t_long, SC_PRIM_LONG);
        init_prim(&t_llong, SC_PRIM_LLONG);
        init_prim(&t_i64, SC_PRIM_I64);
        init_prim(&t_isize, SC_PRIM_ISIZE);
        init_prim(&t_i32, SC_PRIM_I32);
        if (t->os == SC_OS_LINUX) {
            REQUIRE(sc_ctype_generic_compatible(t, &t_i64, &t_long));
            REQUIRE(!sc_ctype_generic_compatible(t, &t_i64, &t_llong));
            REQUIRE(sc_ctype_generic_compatible(t, &t_isize, &t_long));
        } else if (t->os == SC_OS_MACOS) {
            REQUIRE(!sc_ctype_generic_compatible(t, &t_i64, &t_long));
            REQUIRE(sc_ctype_generic_compatible(t, &t_i64, &t_llong));
            REQUIRE(sc_ctype_generic_compatible(t, &t_isize, &t_long));
        } else {
            /* Windows LLP64: long is 32-bit, i64 and isize are long long. */
            REQUIRE(!sc_ctype_generic_compatible(t, &t_i64, &t_long));
            REQUIRE(sc_ctype_generic_compatible(t, &t_i64, &t_llong));
            REQUIRE(sc_ctype_generic_compatible(t, &t_isize, &t_llong));
            REQUIRE(!sc_ctype_generic_compatible(t, &t_isize, &t_long));
        }

        /* _BitInt(64) rank is strictly below standard 64-bit integer rank. */
        struct CtScalar bi64_sc = { CT_INT, 64U, false, true };
        struct CtScalar i64_sc = { CT_INT, 64U, false, false };
        uint64_t r_bi = ct_integer_rank(ctt, CT_TY_BITINT, CT_PRIM_VOID, bi64_sc);
        uint64_t r_i64 = ct_integer_rank(ctt, CT_TY_PRIM, CT_PRIM_I64, i64_sc);
        REQUIRE(r_bi < r_i64);
        fprintf(queries, "R ");
        write_target(queries, t);
        fprintf(queries, " %u %u ", (unsigned)CT_TY_BITINT, (unsigned)CT_PRIM_VOID);
        write_ct_scalar(queries, bi64_sc);
        fputc('\n', queries);
        fprintf(answers, "%u %" PRIu64 " %u\n",
                (unsigned)CT_PRIM_VOID, r_bi, (unsigned)CT_PRIM_U32);
        ++counts->queries;

        /* Enum vs underlying primitive in _Generic compatibility. */
        ScEnumInfo ei_long;
        ScType ty_enum;
        init_enum(&ty_enum, &ei_long, 200, SC_PRIM_I64);
        REQUIRE(stage0_ctype_generic_compatible(t, &ty_enum, &t_long) ==
                sc_ctype_generic_compatible(t, &ty_enum, &t_long));
        REQUIRE(stage0_ctype_generic_compatible(t, &t_llong, &ty_enum) ==
                sc_ctype_generic_compatible(t, &t_llong, &ty_enum));
        ++counts->comparisons;
    }
    ++counts->families;
}

/* =========================================================================
 * Family 5: Structural type equality, typedef identity & func locks
 * ========================================================================= */
static void test_family5_type_equality_and_locks(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                                 FILE *queries, FILE *answers, CtypeCounts *counts) {
    /* Lock equality cases including empty, reordered, mismatched, and 8-lock max. */
    static const struct {
        uint8_t ac, bc;
        ScSymId a[8], b[8];
    } lock_cases[] = {
        { 0, 0, {}, {} },
        { 1, 0, { 1 }, {} },
        { 1, 1, { 7 }, { 7 } },
        { 1, 1, { 7 }, { 8 } },
        { 2, 2, { 1, 2 }, { 2, 1 } },
        { 3, 3, { 10, 20, 30 }, { 30, 10, 20 } },
        { 3, 3, { 10, 20, 30 }, { 10, 20, 31 } },
        { 8, 8, { 1, 2, 3, 4, 5, 6, 7, 8 }, { 8, 7, 6, 5, 4, 3, 2, 1 } },
        { 8, 8, { 1, 2, 3, 4, 5, 6, 7, 8 }, { 8, 7, 6, 5, 4, 3, 2, 9 } },
    };
    for (size_t i = 0; i < sizeof lock_cases / sizeof *lock_cases; ++i) {
        bool e0 = stage0_func_locks_equal(lock_cases[i].a, lock_cases[i].ac,
                                          lock_cases[i].b, lock_cases[i].bc);
        bool e1 = sc_func_locks_equal(lock_cases[i].a, lock_cases[i].ac,
                                      lock_cases[i].b, lock_cases[i].bc);
        REQUIRE(e0 == e1);
        ++counts->comparisons;

        fprintf(queries, "L %u", (unsigned)lock_cases[i].ac);
        for (uint8_t k = 0; k < lock_cases[i].ac; ++k) fprintf(queries, " %" PRIu32, lock_cases[i].a[k]);
        fprintf(queries, " %u", (unsigned)lock_cases[i].bc);
        for (uint8_t k = 0; k < lock_cases[i].bc; ++k) fprintf(queries, " %" PRIu32, lock_cases[i].b[k]);
        fputc('\n', queries);
        fprintf(answers, "%u\n", e0 ? 1U : 0U);
        ++counts->queries;
    }

    /* Rich matrix of nested types compared under all 3 predicates. */
    ScType i32, ci32, vi32, u32, i64, l_ty, ll_ty, bi17s, bi17u;
    init_prim(&i32, SC_PRIM_I32);
    ci32 = i32; ci32.is_const = true;
    vi32 = i32; vi32.is_volatile = true;
    init_prim(&u32, SC_PRIM_U32);
    init_prim(&i64, SC_PRIM_I64);
    init_prim(&l_ty, SC_PRIM_LONG);
    init_prim(&ll_ty, SC_PRIM_LLONG);
    init_bitint(&bi17s, 17, false);
    init_bitint(&bi17u, 17, true);

    ScStructInfo recA = { .name = 1 }, recB = { .name = 2 };
    ScType stA = { .kind = SC_TY_STRUCT, .record = &recA };
    ScType stB = { .kind = SC_TY_STRUCT, .record = &recB };
    ScEnumInfo enA = { .name = 3, .underlying = SC_PRIM_I32 };
    ScEnumInfo enB = { .name = 4, .underlying = SC_PRIM_I32 };
    ScType tyEnA = { .kind = SC_TY_ENUM, .enum_info = &enA };
    ScType tyEnB = { .kind = SC_TY_ENUM, .enum_info = &enB };

    ScType p_i32, p_ci32, p_owned, p_null, p_static, p_noesc, p_nested;
    init_ptr(&p_i32, &i32);
    init_ptr(&p_ci32, &ci32);
    p_owned = p_i32; p_owned.ptr.is_owned = true;
    p_null = p_i32; p_null.ptr.is_nullable = true;
    p_static = p_i32; p_static.ptr.is_static_lt = true;
    p_noesc = p_i32; p_noesc.ptr.is_noescape = true;
    init_ptr(&p_nested, &p_static); /* inner _Static must NOT be stripped in _Generic! */
    ScType p_nested_plain;
    init_ptr(&p_nested_plain, &p_i32);

    ScType arr3, carr3, arr3_ci32, sl_mut, sl_const, sl_vol, sl_owned;
    init_array(&arr3, &i32, 3);
    carr3 = arr3; carr3.is_const = true;
    init_array(&arr3_ci32, &ci32, 3);
    init_slice(&sl_mut, &i32, false, false);
    init_slice(&sl_const, &i32, true, false);
    sl_vol = sl_mut; sl_vol.is_volatile = true;
    init_slice(&sl_owned, &i32, false, true);

    ScType *params1[] = { &i32, &arr3 };
    ScType *params2[] = { &ci32, &carr3 };
    ScType fn1 = { .kind = SC_TY_FUNC, .func = { .ret = &i32, .params = params1, .param_count = 2,
                                                 .requires_locks = { 1, 2 }, .requires_lock_count = 2 } };
    ScType fn2 = { .kind = SC_TY_FUNC, .func = { .ret = &ci32, .params = params2, .param_count = 2,
                                                 .requires_locks = { 2, 1 }, .requires_lock_count = 2 } };
    ScType fn3 = fn1; fn3.func.is_variadic = true;
    ScType fn4 = fn1; fn4.func.is_unsafe = true;
    ScType fn_ret_i32 = { .kind = SC_TY_FUNC, .func = { .ret = &i32, .params = params1, .param_count = 1 } };
    ScType fn_ret_ci32 = { .kind = SC_TY_FUNC, .func = { .ret = &ci32, .params = params1, .param_count = 1 } };
    ScType fn_p_i32 = { .kind = SC_TY_FUNC, .func = { .ret = &i32, .params = (ScType *[]){ &i32 }, .param_count = 1 } };
    ScType fn_p_ci32 = { .kind = SC_TY_FUNC, .func = { .ret = &i32, .params = (ScType *[]){ &ci32 }, .param_count = 1 } };

    const ScType *pool[] = {
        &i32, &ci32, &vi32, &u32, &i64, &l_ty, &ll_ty, &bi17s, &bi17u,
        &stA, &stB, &tyEnA, &tyEnB, &p_i32, &p_ci32, &p_owned, &p_null,
        &p_static, &p_noesc, &p_nested, &p_nested_plain,
        &arr3, &carr3, &arr3_ci32, &sl_mut, &sl_const, &sl_vol, &sl_owned,
        &fn1, &fn2, &fn3, &fn4, &fn_ret_i32, &fn_ret_ci32, &fn_p_i32, &fn_p_ci32,
    };
    static constexpr size_t PN = sizeof pool / sizeof *pool;
    for (size_t i = 0; i < PN; ++i) {
        for (size_t j = 0; j < PN; ++j) {
            REQUIRE(stage0_types_equal(pool[i], pool[j]) == sc_types_equal(pool[i], pool[j]));
            REQUIRE(stage0_typedef_types_same(pool[i], pool[j]) == sc_typedef_types_same(pool[i], pool[j]));
            REQUIRE(stage0_ctype_generic_compatible(&targets[0], pool[i], pool[j]) ==
                    sc_ctype_generic_compatible(&targets[0], pool[i], pool[j]));
            REQUIRE(stage0_ctype_generic_compatible(&targets[2], pool[i], pool[j]) ==
                    sc_ctype_generic_compatible(&targets[2], pool[i], pool[j]));
            counts->comparisons += 4;
        }
    }
    /* Explicit check: inner _Static is NOT stripped by generic_compatible. */
    REQUIRE(!sc_ctype_generic_compatible(&targets[0], &p_nested, &p_nested_plain));
    /* Explicit check: fn_p_i32 vs fn_p_ci32 differs under typedef_types_same, matches under generic_compatible. */
    REQUIRE(!sc_typedef_types_same(&fn_p_i32, &fn_p_ci32));
    REQUIRE(sc_ctype_generic_compatible(&targets[0], &fn_p_i32, &fn_p_ci32));
    /* Emit direct M harness queries for ct_types_match. */
    {
        struct CtTypeNode mnodes[4] = {
            { .kind = CT_TY_PRIM, .prim = CT_PRIM_I64, .record_id = TEST_CT_NONE, .enum_id = TEST_CT_NONE, .child = TEST_CT_NONE },
            { .kind = CT_TY_PRIM, .prim = CT_PRIM_LONG, .record_id = TEST_CT_NONE, .enum_id = TEST_CT_NONE, .child = TEST_CT_NONE },
            { .kind = CT_TY_FUNC, .record_id = TEST_CT_NONE, .enum_id = TEST_CT_NONE, .child = 0U, .param_start = 0U, .param_count = 1U, .lock_start = 0U, .lock_count = 2U },
            { .kind = CT_TY_FUNC, .record_id = TEST_CT_NONE, .enum_id = TEST_CT_NONE, .child = 1U, .param_start = 1U, .param_count = 1U, .lock_start = 2U, .lock_count = 2U },
        };
        uint32_t mparams[2] = { 0U, 1U };
        uint32_t mlocks[4] = { 10U, 20U, 20U, 10U };
        for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
            struct CtTarget ctt;
            init_ct_target(&ctt, &targets[ti]);
            struct CtMatchRules mr = { .target = ctt, .use_target = true, .check_outer_quals = true, .return_quals = true, .param_quals = false };
            bool ans = ct_types_match(mr,
                                      (sc_slice_c_struct_CtTypeNode){ mnodes, 4 },
                                      (sc_slice_c_struct_CtParamNode){ (const struct CtParamNode *)mparams, 2 },
                                      (sc_slice_c_uint32_t){ mlocks, 4 },
                                      2U, 3U);
            fprintf(queries, "M ");
            write_target(queries, &targets[ti]);
            fprintf(queries, " 1 1 1 0 4 2 4 2 3\n");
            for (size_t k = 0; k < 4; ++k) write_type_node(queries, &mnodes[k]);
            fprintf(queries, "0 1\n10 20 20 10\n");
            fprintf(answers, "%u\n", ans ? 1U : 0U);
            ++counts->queries;
        }
    }
    ++counts->families;
}

/* =========================================================================
 * Family 6: sc_type_ref_relation (opaque structs, cycles, exact 128-record cap)
 * ========================================================================= */
static void test_family6_ref_relation(FILE *queries, FILE *answers, CtypeCounts *counts) {
    ScType i32, u64, void_ty;
    init_prim(&i32, SC_PRIM_I32);
    init_prim(&u64, SC_PRIM_U64);
    init_prim(&void_ty, SC_PRIM_VOID);

    /* Opaque forward-declared struct: field_count == 0 && completion_order == SIZE_MAX. */
    ScStructInfo opaque = { .name = 1, .field_count = 0, .completion_order = SIZE_MAX };
    ScStructInfo empty_complete = { .name = 2, .field_count = 0, .completion_order = 0 };
    ScStructInfo cell_rec = { .name = 3, .field_count = 0, .completion_order = 0, .is_cell = true };
    ScType ty_opaque = { .kind = SC_TY_STRUCT, .record = &opaque };
    ScType ty_empty = { .kind = SC_TY_STRUCT, .record = &empty_complete };
    ScType ty_cell = { .kind = SC_TY_STRUCT, .record = &cell_rec };

    /* Self-referential cycle: struct Node { struct Node *_Owned next; int32_t val; }. */
    ScStructInfo node_rec = { .name = 4, .completion_order = 1 };
    ScType ty_node = { .kind = SC_TY_STRUCT, .record = &node_rec };
    ScType ty_node_owned;
    init_ptr(&ty_node_owned, &ty_node);
    ty_node_owned.ptr.is_owned = true;
    ScStructField node_fields[2] = {
        { .name = 10, .type = &ty_node_owned },
        { .name = 11, .type = &i32 },
    };
    node_rec.fields = node_fields;
    node_rec.field_count = 2;

    /* Mutual 2-cycle: A -> B*_Owned -> A*_Owned + u64. */
    ScStructInfo cycA = { .name = 5, .completion_order = 2 };
    ScStructInfo cycB = { .name = 6, .completion_order = 3 };
    ScType tyA = { .kind = SC_TY_STRUCT, .record = &cycA };
    ScType tyB = { .kind = SC_TY_STRUCT, .record = &cycB };
    ScType pA_own, pB_own;
    init_ptr(&pA_own, &tyA); pA_own.ptr.is_owned = true;
    init_ptr(&pB_own, &tyB); pB_own.ptr.is_owned = true;
    ScStructField fA[1] = { { .name = 20, .type = &pB_own } };
    ScStructField fB[2] = { { .name = 21, .type = &pA_own }, { .name = 22, .type = &u64 } };
    cycA.fields = fA; cycA.field_count = 1;
    cycB.fields = fB; cycB.field_count = 2;

    /* Owned slice of i32 and array of struct Node. */
    ScType sl_own_i32, arr_node;
    init_slice(&sl_own_i32, &i32, false, true);
    init_array(&arr_node, &ty_node, 4);

    const ScType *types[] = {
        nullptr, &void_ty, &i32, &u64, &ty_opaque, &ty_empty, &ty_cell,
        &ty_node, &ty_node_owned, &tyA, &tyB, &sl_own_i32, &arr_node,
    };
    static constexpr size_t TN = sizeof types / sizeof *types;
    for (size_t i = 0; i < TN; ++i) {
        for (size_t j = 0; j < TN; ++j) {
            ScRefRelation r0 = stage0_type_ref_relation(types[i], types[j]);
            ScRefRelation r1 = sc_type_ref_relation(types[i], types[j]);
            REQUIRE(r0.copied == r1.copied && r0.derived == r1.derived);
            ++counts->comparisons;
        }
    }
    /* Explicit invariants for opaque, empty, cell, and cycle. */
    REQUIRE(sc_type_ref_relation(&ty_opaque, &i32).derived == true);
    REQUIRE(sc_type_ref_relation(&ty_opaque, &ty_opaque).copied == true &&
            sc_type_ref_relation(&ty_opaque, &ty_opaque).derived == false);
    REQUIRE(sc_type_ref_relation(&ty_empty, &i32).derived == false);
    REQUIRE(sc_type_ref_relation(&ty_cell, &i32).derived == true);
    REQUIRE(sc_type_ref_relation(&ty_node, &ty_node).copied == true &&
            sc_type_ref_relation(&ty_node, &ty_node).derived == true);
    REQUIRE(sc_type_ref_relation(&tyA, &u64).derived == true);
    REQUIRE(sc_type_ref_relation(&tyA, &i32).derived == false);

    /* Exact 128-record seen[128] cycle-cap boundary:
     * chain of 128 distinct structs -> derived == false for unrelated u64;
     * chain of 129 distinct structs -> derived == true (conservative cap)! */
    ScStructInfo chain[130];
    ScStructField cfields[130];
    ScType ctypes[130];
    memset(chain, 0, sizeof chain);
    memset(cfields, 0, sizeof cfields);
    memset(ctypes, 0, sizeof ctypes);
    for (size_t k = 0; k < 130; ++k) {
        chain[k].name = (ScSymId)(1000 + k);
        chain[k].completion_order = k;
        ctypes[k].kind = SC_TY_STRUCT;
        ctypes[k].record = &chain[k];
    }
    /* 128 records: chain[0] -> chain[1] -> ... -> chain[127] -> i32. */
    for (size_t k = 0; k < 127; ++k) {
        cfields[k] = (ScStructField){ .name = 1, .type = &ctypes[k + 1] };
        chain[k].fields = &cfields[k];
        chain[k].field_count = 1;
    }
    cfields[127] = (ScStructField){ .name = 1, .type = &i32 };
    chain[127].fields = &cfields[127];
    chain[127].field_count = 1;

    ScRefRelation r128_0 = stage0_type_ref_relation(&ctypes[0], &u64);
    ScRefRelation r128_1 = sc_type_ref_relation(&ctypes[0], &u64);
    REQUIRE(r128_0.copied == r128_1.copied && r128_0.derived == r128_1.derived);
    REQUIRE(!r128_1.copied && !r128_1.derived);
    ++counts->comparisons;

    /* Extend to 129 records: chain[127] -> chain[128] -> i32. */
    cfields[127].type = &ctypes[128];
    cfields[128] = (ScStructField){ .name = 1, .type = &i32 };
    chain[128].fields = &cfields[128];
    chain[128].field_count = 1;

    ScRefRelation r129_0 = stage0_type_ref_relation(&ctypes[0], &u64);
    ScRefRelation r129_1 = sc_type_ref_relation(&ctypes[0], &u64);
    REQUIRE(r129_0.copied == r129_1.copied && r129_0.derived == r129_1.derived);
    REQUIRE(!r129_1.copied && r129_1.derived);
    ++counts->comparisons;

    /* Emit direct F harness queries (opaque, cycle, and 128 vs 129 record cap). */
    {
        /* Query 1: opaque struct -> i32 => 0 1; opaque -> opaque => 1 0 */
        struct CtTypeNode fnodes[2] = {
            { .kind = CT_TY_STRUCT, .record_id = 0U, .enum_id = TEST_CT_NONE, .child = TEST_CT_NONE },
            { .kind = CT_TY_PRIM, .prim = CT_PRIM_I32, .record_id = TEST_CT_NONE, .enum_id = TEST_CT_NONE, .child = TEST_CT_NONE },
        };
        fprintf(queries, "F 2 0 0 1 0 0 1\n");
        write_type_node(queries, &fnodes[0]);
        write_type_node(queries, &fnodes[1]);
        fprintf(queries, "0 0 0 0 1\n");
        fprintf(answers, "0 1\n");
        ++counts->queries;

        /* Query 2: 128-record chain vs 129-record chain in harness. */
        for (size_t chain_len = 128; chain_len <= 129; ++chain_len) {
            /* nodes[0..chain_len-1] = struct 0..chain_len-1, nodes[chain_len] = i32, nodes[chain_len+1] = u64 */
            size_t nn = chain_len + 2;
            fprintf(queries, "F %zu 0 0 %zu %zu 0 %zu\n", nn, chain_len, chain_len, chain_len + 1);
            for (size_t k = 0; k < chain_len; ++k) {
                struct CtTypeNode n = { .kind = CT_TY_STRUCT, .record_id = (uint32_t)k, .enum_id = TEST_CT_NONE, .child = TEST_CT_NONE };
                write_type_node(queries, &n);
            }
            struct CtTypeNode ni32 = { .kind = CT_TY_PRIM, .prim = CT_PRIM_I32, .record_id = TEST_CT_NONE, .enum_id = TEST_CT_NONE, .child = TEST_CT_NONE };
            struct CtTypeNode nu64 = { .kind = CT_TY_PRIM, .prim = CT_PRIM_U64, .record_id = TEST_CT_NONE, .enum_id = TEST_CT_NONE, .child = TEST_CT_NONE };
            write_type_node(queries, &ni32);
            write_type_node(queries, &nu64);
            for (size_t k = 0; k < chain_len; ++k) {
                fprintf(queries, "%zu %zu 1 0 0\n", k, k);
            }
            for (size_t k = 0; k < chain_len; ++k) {
                fprintf(queries, "%zu%c", k + 1, k + 1 == chain_len ? '\n' : ' ');
            }
            fprintf(answers, "0 %u\n", chain_len == 129 ? 1U : 0U);
            ++counts->queries;
        }
    }
    ++counts->families;
}

/* =========================================================================
 * Family 7: sc_ctype_value_type, sc_ctype_of_expr, recursion limit & sc_address_calls
 * ========================================================================= */
static void test_family7_exprs_recursion_and_address_calls(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                                           FILE *queries, FILE *answers, CtypeCounts *counts) {
    ScType i8t, u8t, u16t, i32t, u32t, longt, ulongt, llongt, ullongt, i64t, u64t, isizet, usizet, f32t, f64t;
    ScType bi17s, bi17u, bi40s, bi40u, bi64s, ptrt;
    init_prim(&i8t, SC_PRIM_I8);
    init_prim(&u8t, SC_PRIM_U8);
    init_prim(&u16t, SC_PRIM_U16);
    init_prim(&i32t, SC_PRIM_I32);
    init_prim(&u32t, SC_PRIM_U32);
    init_prim(&longt, SC_PRIM_LONG);
    init_prim(&ulongt, SC_PRIM_ULONG);
    init_prim(&llongt, SC_PRIM_LLONG);
    init_prim(&ullongt, SC_PRIM_ULLONG);
    init_prim(&i64t, SC_PRIM_I64);
    init_prim(&u64t, SC_PRIM_U64);
    init_prim(&isizet, SC_PRIM_ISIZE);
    init_prim(&usizet, SC_PRIM_USIZE);
    init_prim(&f32t, SC_PRIM_F32);
    init_prim(&f64t, SC_PRIM_F64);
    init_bitint(&bi17s, 17, false);
    init_bitint(&bi17u, 17, true);
    init_bitint(&bi40s, 40, false);
    init_bitint(&bi40u, 40, true);
    init_bitint(&bi64s, 64, false);
    init_ptr(&ptrt, &i32t);

    ScEnumInfo en_u8 = { .name = 50, .underlying = SC_PRIM_U8 };
    ScType ty_en_u8 = { .kind = SC_TY_ENUM, .enum_info = &en_u8 };

    ScExpr e_i8 = { .kind = SC_EXPR_IDENT, .ty = &i8t };
    ScExpr e_u8 = { .kind = SC_EXPR_IDENT, .ty = &u8t };
    ScExpr e_u16 = { .kind = SC_EXPR_IDENT, .ty = &u16t };
    ScExpr e_i32 = { .kind = SC_EXPR_IDENT, .ty = &i32t };
    ScExpr e_u32 = { .kind = SC_EXPR_IDENT, .ty = &u32t };
    ScExpr e_long = { .kind = SC_EXPR_IDENT, .ty = &longt };
    ScExpr e_ulong = { .kind = SC_EXPR_IDENT, .ty = &ulongt };
    ScExpr e_llong = { .kind = SC_EXPR_IDENT, .ty = &llongt };
    ScExpr e_i64 = { .kind = SC_EXPR_IDENT, .ty = &i64t };
    ScExpr e_u64 = { .kind = SC_EXPR_IDENT, .ty = &u64t };
    ScExpr e_isize = { .kind = SC_EXPR_IDENT, .ty = &isizet };
    ScExpr e_usize = { .kind = SC_EXPR_IDENT, .ty = &usizet };
    ScExpr e_f32 = { .kind = SC_EXPR_IDENT, .ty = &f32t };
    ScExpr e_f64 = { .kind = SC_EXPR_IDENT, .ty = &f64t };
    ScExpr e_bi17s = { .kind = SC_EXPR_IDENT, .ty = &bi17s };
    ScExpr e_bi17u = { .kind = SC_EXPR_IDENT, .ty = &bi17u };
    ScExpr e_bi40s = { .kind = SC_EXPR_IDENT, .ty = &bi40s };
    ScExpr e_bi40u = { .kind = SC_EXPR_IDENT, .ty = &bi40u };
    ScExpr e_bi64s = { .kind = SC_EXPR_IDENT, .ty = &bi64s };
    ScExpr e_ptr = { .kind = SC_EXPR_IDENT, .ty = &ptrt };
    ScExpr e_en = { .kind = SC_EXPR_IDENT, .ty = &ty_en_u8 };

    /* Bitfield member expressions used inside arithmetic & shifts. */
    ScStructField bf_flds[2] = {
        { .name = 1, .type = &u32t, .is_bitfield = true, .bit_width = 5 },
        { .name = 2, .type = &u64t, .is_bitfield = true, .bit_width = 5 },
    };
    ScStructInfo bf_rec = { .name = 60, .fields = bf_flds, .field_count = 2 };
    ScType ty_bf_rec = { .kind = SC_TY_STRUCT, .record = &bf_rec };
    ScExpr e_bf_base = { .kind = SC_EXPR_IDENT, .ty = &ty_bf_rec };
    ScExpr e_bf32 = { .kind = SC_EXPR_MEMBER, .ty = &u32t, .member = { .base = &e_bf_base, .field = 1 } };
    ScExpr e_bf64 = { .kind = SC_EXPR_MEMBER, .ty = &u64t, .member = { .base = &e_bf_base, .field = 2 } };

#define BIN(op_, l, r) ((ScExpr){ .kind = SC_EXPR_BINARY, .ty = (l).ty, .binary = { .op = (op_), .lhs = &(l), .rhs = &(r) } })
#define UN(op_, x) ((ScExpr){ .kind = SC_EXPR_UNARY, .ty = (x).ty, .unary = { .op = (op_), .operand = &(x) } })
    ScExpr exprs[] = {
        BIN(SC_TOK_PLUS, e_long, e_llong),
        BIN(SC_TOK_PLUS, e_long, e_u64),
        BIN(SC_TOK_PLUS, e_i64, e_u64),
        BIN(SC_TOK_PLUS, e_isize, e_usize),
        BIN(SC_TOK_PLUS, e_long, e_u32),
        BIN(SC_TOK_PLUS, e_ulong, e_i64),
        BIN(SC_TOK_PLUS, e_bi64s, e_long),
        BIN(SC_TOK_PLUS, e_bi64s, e_u64),
        BIN(SC_TOK_STAR, e_bi17u, e_u16),
        BIN(SC_TOK_PLUS, e_bi40s, e_bi40u),
        BIN(SC_TOK_PLUS, e_u8, e_i8),
        BIN(SC_TOK_PLUS, e_en, e_u8),
        BIN(SC_TOK_PLUS, e_bf32, e_i32),
        BIN(SC_TOK_PLUS, e_bf64, e_i32),
        BIN(SC_TOK_LSHIFT, e_bf32, e_i64),
        BIN(SC_TOK_LSHIFT, e_bf64, e_i32),
        BIN(SC_TOK_RSHIFT, e_bi17s, e_i32),
        BIN(SC_TOK_PERCENT, e_f32, e_f32),
        BIN(SC_TOK_SLASH, e_f32, e_f32),
        BIN(SC_TOK_PLUS, e_f32, e_f64),
        BIN(SC_TOK_PLUS, e_ptr, e_i64),
        BIN(SC_TOK_EQEQ, e_u64, e_u64),
        BIN(SC_TOK_AMPAMP, e_f64, e_i64),
        BIN(SC_TOK_EQ, e_u8, e_i64),
        UN(SC_TOK_MINUS, e_bf32),
        UN(SC_TOK_MINUS, e_bf64),
        UN(SC_TOK_TILDE, e_bi17u),
        UN(SC_TOK_BANG, e_u64),
        (ScExpr){ .kind = SC_EXPR_TERNARY, .ty = &u8t, .ternary = { .cond = &e_i32, .then_expr = &e_long, .else_expr = &e_u64 } },
        (ScExpr){ .kind = SC_EXPR_TERNARY, .ty = &f32t, .ternary = { .cond = &e_i32, .then_expr = &e_f32, .else_expr = &e_i32 } },
    };
#undef BIN
#undef UN

    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        ScDiagEngine d0, d1;
        sc_diag_init(&d0, nullptr, stderr);
        sc_diag_init(&d1, nullptr, stderr);

        for (size_t ei = 0; ei < sizeof exprs / sizeof *exprs; ++ei) {
            ScType v0 = stage0_ctype_value_type(t, &d0, &exprs[ei]);
            ScType v1 = sc_ctype_value_type(t, &d1, &exprs[ei]);
            ScCType c0 = stage0_ctype_of_expr(t, &d0, &exprs[ei]);
            ScCType c1 = sc_ctype_of_expr(t, &d1, &exprs[ei]);
            REQUIRE(same_sctype_exact(&v0, &v1) && same_ctype(c0, c1));
            REQUIRE(d0.recursion_depth == 0 && d1.recursion_depth == 0);
            ++counts->comparisons;
        }
        /* Also test nullptr expr & expr with nullptr ty. */
        ScExpr null_ty = { .kind = SC_EXPR_IDENT, .ty = nullptr };
        ScType v0 = stage0_ctype_value_type(t, &d0, nullptr);
        ScType v1 = sc_ctype_value_type(t, &d1, nullptr);
        REQUIRE(same_sctype_exact(&v0, &v1) && v1.kind == SC_TY_ERROR);
        v0 = stage0_ctype_value_type(t, &d0, &null_ty);
        v1 = sc_ctype_value_type(t, &d1, &null_ty);
        REQUIRE(same_sctype_exact(&v0, &v1) && v1.kind == SC_TY_ERROR);
        counts->comparisons += 2;
    }

    /* Deep expression recursion hitting diag->recursion_limit (SC0011 + balanced depth == 0). */
    {
        static constexpr size_t DEPTH = 24;
        ScExpr chain[DEPTH];
        memset(chain, 0, sizeof chain);
        chain[0] = (ScExpr){ .kind = SC_EXPR_IDENT, .ty = &i32t, .span = { 1, 10, 1, 0 } };
        for (size_t k = 1; k < DEPTH; ++k) {
            chain[k] = (ScExpr){
                .kind = SC_EXPR_UNARY,
                .ty = &i32t,
                .span = { 1, (uint32_t)(10 + k), 1, 0 },
                .unary = { .op = SC_TOK_MINUS, .operand = &chain[k - 1] },
            };
        }
        FILE *devnull = fopen("/dev/null", "wb");
        REQUIRE(devnull != nullptr);
        ScDiagEngine d0, d1;
        sc_diag_init(&d0, nullptr, devnull);
        sc_diag_init(&d1, nullptr, devnull);
        d0.recursion_limit = 8;
        d1.recursion_limit = 8;

        ScType v0 = stage0_ctype_value_type(&targets[0], &d0, &chain[DEPTH - 1]);
        ScType v1 = sc_ctype_value_type(&targets[0], &d1, &chain[DEPTH - 1]);
        REQUIRE(same_sctype_exact(&v0, &v1));
        REQUIRE(d0.error_count == 1 && d1.error_count == 1);
        REQUIRE(d0.recursion_limit_exceeded && d1.recursion_limit_exceeded);
        REQUIRE(d0.recursion_depth == 0 && d1.recursion_depth == 0);
        REQUIRE(fclose(devnull) == 0);
        ++counts->comparisons;
    }

    /* sc_address_calls parity across all expression constructors. */
    {
        ScExpr leaf = { .kind = SC_EXPR_IDENT, .ty = &i32t };
        ScExpr call = { .kind = SC_EXPR_CALL, .ty = &i32t };
        ScExpr take_ok = { .kind = SC_EXPR_TAKE, .take = { .place = &leaf } };
        ScExpr take_call = { .kind = SC_EXPR_TAKE, .take = { .place = &call } };
        ScExpr mem_call = { .kind = SC_EXPR_MEMBER, .member = { .base = &call } };
        ScExpr idx_call = { .kind = SC_EXPR_INDEX, .index = { .base = &leaf, .index = &call } };
        ScExpr idx_ok = { .kind = SC_EXPR_INDEX, .index = { .base = &leaf, .index = &leaf } };
        ScExpr sub_call = { .kind = SC_EXPR_SUBSLICE, .subslice = { .base = &leaf, .lo = &leaf, .hi = &call } };
        ScExpr tern_call = { .kind = SC_EXPR_TERNARY, .ternary = { .cond = &leaf, .then_expr = &leaf, .else_expr = &call } };
        ScExpr cast_call = { .kind = SC_EXPR_CAST, .cast = { .expr = &call } };
        ScExpr bcast_ok = { .kind = SC_EXPR_BIT_CAST, .cast = { .expr = &leaf } };
        ScExpr bin_call = { .kind = SC_EXPR_BINARY, .binary = { .lhs = &leaf, .rhs = &call } };
        ScExpr un_call = { .kind = SC_EXPR_UNARY, .unary = { .operand = &call } };
        ScInitItem items_call[2] = { { .value = &leaf }, { .value = &call } };
        ScInitItem items_ok[2] = { { .value = &leaf }, { .value = &leaf } };
        ScExpr il_call = { .kind = SC_EXPR_INIT_LIST, .init_list = { .items = items_call, .count = 2 } };
        ScExpr il_ok = { .kind = SC_EXPR_INIT_LIST, .init_list = { .items = items_ok, .count = 2 } };

        const ScExpr *ac_cases[] = {
            nullptr, &leaf, &call, &take_ok, &take_call, &mem_call,
            &idx_call, &idx_ok, &sub_call, &tern_call, &cast_call, &bcast_ok,
            &bin_call, &un_call, &il_call, &il_ok,
        };
        for (size_t i = 0; i < sizeof ac_cases / sizeof *ac_cases; ++i) {
            bool a0 = stage0_address_calls(ac_cases[i]);
            bool a1 = sc_address_calls(ac_cases[i]);
            REQUIRE(a0 == a1);
            ++counts->comparisons;
        }
        /* All leaf ScExprKind variants return false. */
        static const ScExprKind leaf_kinds[] = {
            SC_EXPR_INT, SC_EXPR_FLOAT, SC_EXPR_BOOL, SC_EXPR_CHAR, SC_EXPR_STR,
            SC_EXPR_NULLPTR, SC_EXPR_IDENT, SC_EXPR_TYPE_QUERY, SC_EXPR_SIZEOF_EXPR,
            SC_EXPR_ARENA_ALLOC, SC_EXPR_DROP_FREE, SC_EXPR_GENERIC,
        };
        for (size_t i = 0; i < sizeof leaf_kinds / sizeof *leaf_kinds; ++i) {
            ScExpr e = { .kind = leaf_kinds[i] };
            REQUIRE(!stage0_address_calls(&e) && !sc_address_calls(&e));
            ++counts->comparisons;
        }
    }

    /* Emit direct E harness queries for ct_eval_expr_type across all 5 targets. */
    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        struct CtTarget ctt;
        init_ct_target(&ctt, &targets[ti]);
        struct CtExprNode enodes[3] = {
            { .op = CT_EOP_LEAF, .lhs = TEST_CT_NONE, .rhs = TEST_CT_NONE, .ty_kind = CT_TY_PRIM, .ty_prim = CT_PRIM_LONG },
            { .op = CT_EOP_LEAF, .lhs = TEST_CT_NONE, .rhs = TEST_CT_NONE, .ty_kind = CT_TY_PRIM, .ty_prim = CT_PRIM_U64 },
            { .op = CT_EOP_ARITH_FLOAT, .lhs = 0U, .rhs = 1U, .ty_kind = CT_TY_PRIM, .ty_prim = CT_PRIM_LONG },
        };
        struct CtValResult scratch[3] = {};
        struct CtValResult r = ct_eval_expr_type(ctt,
                                                 (sc_slice_c_struct_CtExprNode){ enodes, 3 },
                                                 2U,
                                                 (sc_slice_struct_CtValResult){ scratch, 3 });
        fprintf(queries, "E ");
        write_target(queries, &targets[ti]);
        fprintf(queries, " 3 2\n");
        for (size_t k = 0; k < 3; ++k) {
            fprintf(queries, "%u %" PRIu32 " %" PRIu32 " %u %u %u %u %" PRIu32 " %u %u %u\n",
                    (unsigned)enodes[k].op, enodes[k].lhs, enodes[k].rhs,
                    (unsigned)enodes[k].ty_kind, (unsigned)enodes[k].ty_prim,
                    enodes[k].has_enum_info ? 1U : 0U, (unsigned)enodes[k].enum_underlying,
                    enodes[k].bitint_bits, enodes[k].bitint_is_unsigned ? 1U : 0U,
                    enodes[k].is_bitfield ? 1U : 0U, (unsigned)enodes[k].bit_width);
        }
        fprintf(answers, "%u %" PRIu32 " %u %u %u %u %" PRIu32 " %u\n",
                (unsigned)r.source, r.source_node, (unsigned)r.kind, (unsigned)r.prim,
                r.has_enum_info ? 1U : 0U, (unsigned)r.enum_underlying,
                r.bitint_bits, r.bitint_is_unsigned ? 1U : 0U);
        ++counts->queries;
    }
    ++counts->families;
}

/* =========================================================================
 * Planted-fault detectors (>= 10; 12 independent semantic fault traps)
 * ========================================================================= */
static void test_planted_faults(const ScTargetInfo targets[SELFHOST_TARGET_COUNT], CtypeCounts *counts) {
    /* 1. Unsigned char on aarch64-linux-gnu vs signed char on x86_64-linux-gnu. */
    {
        ScType ch;
        init_prim(&ch, SC_PRIM_CHAR);
        bool wrong_signed_everywhere = false;
        REQUIRE(sc_ctype_is_unsigned(&targets[1], &ch) != wrong_signed_everywhere);
        ++counts->faults;
    }
    /* 2. _BitInt(8) integer promotion exemption. */
    {
        ScCType bi8 = { SC_C_INT, 8, true, true };
        ScCType promoted = sc_ctype_promote(bi8);
        ScCType wrong_int = { SC_C_INT, 32, false, false };
        REQUIRE(!same_ctype(promoted, wrong_int) && same_ctype(promoted, bi8));
        ++counts->faults;
    }
    /* 3. ct_common equal-width bit_precise preservation only when BOTH bit_precise. */
    {
        ScCType bi32 = { SC_C_INT, 32, false, true };
        ScCType s32 = { SC_C_INT, 32, false, false };
        ScCType res = sc_ctype_common(bi32, s32);
        ScCType wrong_keep_bp = { SC_C_INT, 32, false, true };
        REQUIRE(!same_ctype(res, wrong_keep_bp) && !res.bit_precise);
        ++counts->faults;
    }
    /* 4. Narrow bitfield <= 32 bits narrows place width. */
    {
        struct CtScalar u32_sc = { CT_INT, 32U, true, false };
        struct CtScalar res = ct_bitfield_place_type(u32_sc, true, 5U);
        REQUIRE(res.bits == 5U && res.bits != u32_sc.bits);
        ++counts->faults;
    }
    /* 5. 64-bit bitfield preserves declared 64-bit width. */
    {
        struct CtScalar u64_sc = { CT_INT, 64U, true, false };
        struct CtScalar res = ct_bitfield_place_type(u64_sc, true, 5U);
        REQUIRE(res.bits == 64U && res.bits != 5U);
        ++counts->faults;
    }
    /* 6. LP64 vs LLP64 _Generic compatibility for int64_t vs long. */
    {
        ScType t_i64, t_long;
        init_prim(&t_i64, SC_PRIM_I64);
        init_prim(&t_long, SC_PRIM_LONG);
        bool on_linux = sc_ctype_generic_compatible(&targets[0], &t_i64, &t_long);
        bool on_win = sc_ctype_generic_compatible(&targets[2], &t_i64, &t_long);
        REQUIRE(on_linux && !on_win);
        ++counts->faults;
    }
    /* 7. _BitInt(64) rank strictly below standard 64-bit integer rank. */
    {
        struct CtTarget lin;
        init_ct_target(&lin, &targets[0]);
        uint64_t bi_rk = ct_integer_rank(lin, CT_TY_BITINT, CT_PRIM_VOID, (struct CtScalar){ CT_INT, 64U, false, true });
        uint64_t std_rk = ct_integer_rank(lin, CT_TY_PRIM, CT_PRIM_LONG, (struct CtScalar){ CT_INT, 64U, false, false });
        REQUIRE(bi_rk < std_rk);
        ++counts->faults;
    }
    /* 8. Function lock equality is order-insensitive and set-exact. */
    {
        ScSymId a[2] = { 11, 22 }, b[2] = { 22, 11 }, c[2] = { 11, 33 };
        REQUIRE(sc_func_locks_equal(a, 2, b, 2) && !sc_func_locks_equal(a, 2, c, 2));
        ++counts->faults;
    }
    /* 9. Pointer nullability and slice element constness distinguish types. */
    {
        ScType i32;
        init_prim(&i32, SC_PRIM_I32);
        ScType p1, p2, s1, s2;
        init_ptr(&p1, &i32);
        p2 = p1; p2.ptr.is_nullable = true;
        init_slice(&s1, &i32, false, false);
        init_slice(&s2, &i32, true, false);
        REQUIRE(!sc_types_equal(&p1, &p2) && !sc_types_equal(&s1, &s2));
        ++counts->faults;
    }
    /* 10. Opaque forward-declared struct conservatively derives any distinct type. */
    {
        ScStructInfo op = { .name = 900, .field_count = 0, .completion_order = SIZE_MAX };
        ScStructInfo cl = { .name = 901, .field_count = 0, .completion_order = 1 };
        ScType top = { .kind = SC_TY_STRUCT, .record = &op };
        ScType tcl = { .kind = SC_TY_STRUCT, .record = &cl };
        ScType i32;
        init_prim(&i32, SC_PRIM_I32);
        REQUIRE(sc_type_ref_relation(&top, &i32).derived && !sc_type_ref_relation(&tcl, &i32).derived);
        ++counts->faults;
    }
    /* 11. Exact 128-record seen[128] cycle cap switches from false (128) to true (129). */
    {
        ScStructInfo ch[129];
        ScStructField cf[129];
        ScType ct[129];
        ScType i32, u64;
        init_prim(&i32, SC_PRIM_I32);
        init_prim(&u64, SC_PRIM_U64);
        memset(ch, 0, sizeof ch);
        memset(cf, 0, sizeof cf);
        memset(ct, 0, sizeof ct);
        for (size_t k = 0; k < 129; ++k) {
            ch[k].name = (ScSymId)(2000 + k);
            ch[k].completion_order = k;
            ct[k].kind = SC_TY_STRUCT;
            ct[k].record = &ch[k];
        }
        for (size_t k = 0; k < 128; ++k) {
            cf[k] = (ScStructField){ .name = 1, .type = &ct[k + 1] };
            ch[k].fields = &cf[k];
            ch[k].field_count = 1;
        }
        cf[128] = (ScStructField){ .name = 1, .type = &i32 };
        ch[128].fields = &cf[128];
        ch[128].field_count = 1;
        REQUIRE(!sc_type_ref_relation(&ct[1], &u64).derived); /* 128 records: false */
        REQUIRE(sc_type_ref_relation(&ct[0], &u64).derived);  /* 129 records: true */
        ++counts->faults;
    }
    /* 12. Recursion guard emits SC0011 and leaves recursion_depth == 0. */
    {
        ScType i32;
        init_prim(&i32, SC_PRIM_I32);
        ScExpr chain[10];
        memset(chain, 0, sizeof chain);
        chain[0] = (ScExpr){ .kind = SC_EXPR_IDENT, .ty = &i32 };
        for (size_t k = 1; k < 10; ++k) {
            chain[k] = (ScExpr){ .kind = SC_EXPR_UNARY, .ty = &i32, .unary = { .op = SC_TOK_PLUS, .operand = &chain[k - 1] } };
        }
        FILE *devnull = fopen("/dev/null", "wb");
        REQUIRE(devnull != nullptr);
        ScDiagEngine d;
        sc_diag_init(&d, nullptr, devnull);
        d.recursion_limit = 4;
        (void)sc_ctype_value_type(&targets[0], &d, &chain[9]);
        REQUIRE(d.error_count == 1 && d.recursion_limit_exceeded && d.recursion_depth == 0);
        REQUIRE(fclose(devnull) == 0);
        ++counts->faults;
    }
}

void selfhost_ctype_cases(FILE *queries, FILE *answers, CtypeCounts *out) {
    memset(out, 0, sizeof *out);
    ScTargetInfo targets[SELFHOST_TARGET_COUNT];
    for (size_t i = 0; i < SELFHOST_TARGET_COUNT; ++i) {
        REQUIRE(sc_target_parse(SELFHOST_TRIPLES[i], &targets[i]));
    }
    out->targets = SELFHOST_TARGET_COUNT;

    test_family1_signedness_and_of_type(targets, queries, answers, out);
    test_family2_promotions_and_common(queries, answers, out);
    test_family3_bitfields_and_packed(targets, queries, answers, out);
    test_family4_target_ranks_and_generic(targets, queries, answers, out);
    test_family5_type_equality_and_locks(targets, queries, answers, out);
    test_family6_ref_relation(queries, answers, out);
    test_family7_exprs_recursion_and_address_calls(targets, queries, answers, out);
    test_planted_faults(targets, out);

    REQUIRE(out->faults >= 10);
}
