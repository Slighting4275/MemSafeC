/* See selfhost_layout.h. */

#include "selfhost_layout.h"
#include "common/target.h"
#include "layout_sc.h"
#include "selfhost_target.h"
#include "sema/layout.h"
#include "target_sc.h"
#include "test_process.h"

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

ScLayout stage0_layout_of(const ScTargetInfo *target, ScType *ty);
#define sc_layout_prim stage0_layout_prim
#define sc_layout_of stage0_layout_of
#define sc_layout_compute_struct stage0_layout_compute_struct
#define sc_type_is_bit_cast_valid stage0_type_is_bit_cast_valid
#include "sema/layout.c"
#undef sc_layout_prim
#undef sc_layout_of
#undef sc_layout_compute_struct
#undef sc_type_is_bit_cast_valid

static constexpr size_t PRIM_COUNT = 19;
static constexpr size_t MAX_TEST_FIELDS = 96;

typedef struct LayoutOutcome {
    ScLayout layout;
    bool bit_cast_valid;
    size_t field_count;
    uint64_t byte_offsets[MAX_TEST_FIELDS];
    uint64_t bit_offsets[MAX_TEST_FIELDS];
    bool layout_computed;
} LayoutOutcome;

static bool outcomes_equal(const LayoutOutcome *a, const LayoutOutcome *b) {
    if (a->layout.size != b->layout.size ||
        a->layout.align != b->layout.align ||
        a->layout.has_padding != b->layout.has_padding ||
        a->bit_cast_valid != b->bit_cast_valid ||
        a->field_count != b->field_count ||
        a->layout_computed != b->layout_computed) {
        return false;
    }
    for (size_t i = 0; i < a->field_count; ++i) {
        if (a->byte_offsets[i] != b->byte_offsets[i] ||
            a->bit_offsets[i] != b->bit_offsets[i]) {
            return false;
        }
    }
    return true;
}

static void init_prim_type(ScType *out, ScPrimKind prim) {
    memset(out, 0, sizeof *out);
    out->kind = SC_TY_PRIM;
    out->prim = prim;
}

static void init_bitint_type(ScType *out, uint32_t bits, bool is_unsigned) {
    memset(out, 0, sizeof *out);
    out->kind = SC_TY_BITINT;
    out->bitint.bits = bits;
    out->bitint.is_unsigned = is_unsigned;
}

static void init_array_type(ScType *out, ScType *elem, uint64_t len) {
    memset(out, 0, sizeof *out);
    out->kind = SC_TY_ARRAY;
    out->array.elem = elem;
    out->array.len = len;
}

static void init_ptr_type(ScType *out, ScType *inner) {
    memset(out, 0, sizeof *out);
    out->kind = SC_TY_PTR;
    out->ptr.inner = inner;
}

static void init_slice_type(ScType *out, ScType *elem) {
    memset(out, 0, sizeof *out);
    out->kind = SC_TY_SLICE;
    out->slice.elem = elem;
}

static void init_enum_type(ScType *out, ScEnumInfo *ei, ScPrimKind underlying) {
    memset(ei, 0, sizeof *ei);
    ei->name = 100;
    ei->underlying = underlying;
    memset(out, 0, sizeof *out);
    out->kind = SC_TY_ENUM;
    out->enum_info = ei;
}

static void clone_struct(const ScStructInfo *src, ScStructInfo *dst, ScStructField *dst_fields) {
    REQUIRE(src->field_count <= MAX_TEST_FIELDS);
    *dst = *src;
    dst->fields = dst_fields;
    dst->layout_computed = false;
    dst->byte_size = 0;
    dst->byte_align = 0;
    dst->has_padding = false;
    for (size_t i = 0; i < src->field_count; ++i) {
        dst_fields[i] = src->fields[i];
        dst_fields[i].byte_offset = 0;
        dst_fields[i].bit_offset = 0;
    }
}

static void run_struct_oracle(const ScTargetInfo *target, const ScStructInfo *spec,
                              bool use_stage0, LayoutOutcome *out) {
    memset(out, 0, sizeof *out);
    ScStructInfo copy;
    ScStructField fields[MAX_TEST_FIELDS];
    clone_struct(spec, &copy, fields);
    ScType ty = { .kind = SC_TY_STRUCT, .record = &copy };

    if (use_stage0) {
        out->layout = stage0_layout_of(target, &ty);
        out->bit_cast_valid = stage0_type_is_bit_cast_valid(target, &ty);
    } else {
        out->layout = sc_layout_of(target, &ty);
        out->bit_cast_valid = sc_type_is_bit_cast_valid(target, &ty);
    }
    out->field_count = copy.field_count;
    out->layout_computed = copy.layout_computed;
    for (size_t i = 0; i < copy.field_count; ++i) {
        out->byte_offsets[i] = copy.fields[i].byte_offset;
        out->bit_offsets[i] = copy.fields[i].bit_offset;
    }
}

static void write_target_fields(FILE *f, const ScTargetInfo *t) {
    fprintf(f, "%u %u %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32,
            (unsigned)t->arch, (unsigned)t->os,
            t->ptr_size, t->ptr_align,
            t->long_size, t->long_align,
            t->llong_size, t->llong_align);
}

static void emit_record_harness(FILE *queries, FILE *answers, const ScTargetInfo *target,
                                const ScStructInfo *spec, const LayoutOutcome *stage0_out,
                                LayoutCounts *counts) {
    if (queries == nullptr || answers == nullptr) return;
    fprintf(queries, "R ");
    write_target_fields(queries, target);
    fprintf(queries, " %" PRIu32 " %u %u %u %zu\n",
            spec->explicit_align,
            spec->is_packed ? 1U : 0U,
            spec->is_union ? 1U : 0U,
            spec->is_tagged_union ? 1U : 0U,
            spec->field_count);
    for (size_t i = 0; i < spec->field_count; ++i) {
        const ScStructField *f = &spec->fields[i];
        ScLayout fl = stage0_layout_of(target, f->type);
        bool bc = f->is_bitfield ? false : stage0_type_is_bit_cast_valid(target, f->type);
        fprintf(queries, "%" PRIu64 " %" PRIu32 " %u %u %u %u %u %u\n",
                fl.size, fl.align, (unsigned)f->bit_width,
                fl.has_padding ? 1U : 0U,
                f->is_bitfield ? 1U : 0U,
                f->is_union_variant ? 1U : 0U,
                f->name != SC_SYM_NONE ? 1U : 0U,
                bc ? 1U : 0U);
    }

    fprintf(answers, "%" PRIu64 " %" PRIu32 " %u %u",
            stage0_out->layout.size, stage0_out->layout.align,
            stage0_out->layout.has_padding ? 1U : 0U,
            stage0_out->bit_cast_valid ? 1U : 0U);
    for (size_t i = 0; i < stage0_out->field_count; ++i) {
        uint64_t bo = spec->fields[i].is_bitfield ? stage0_out->bit_offsets[i] : 0ULL;
        fprintf(answers, " %" PRIu64 ":%" PRIu64, stage0_out->byte_offsets[i], bo);
    }
    fputc('\n', answers);
    ++counts->queries;
}

static void compare_struct(const ScTargetInfo *target, const ScStructInfo *spec,
                           FILE *queries, FILE *answers, LayoutOutcome *out_stage0,
                           LayoutCounts *counts) {
    LayoutOutcome a, b;
    run_struct_oracle(target, spec, true, &a);
    run_struct_oracle(target, spec, false, &b);
    if (!outcomes_equal(&a, &b)) {
        fprintf(stderr, "layout mismatch on %s: stage0=(%" PRIu64 ",%" PRIu32 ",%u,bc=%u) shipped=(%" PRIu64 ",%" PRIu32 ",%u,bc=%u)\n",
                target->triple,
                a.layout.size, a.layout.align, (unsigned)a.layout.has_padding, (unsigned)a.bit_cast_valid,
                b.layout.size, b.layout.align, (unsigned)b.layout.has_padding, (unsigned)b.bit_cast_valid);
    }
    REQUIRE(outcomes_equal(&a, &b));
    ++counts->comparisons;
    emit_record_harness(queries, answers, target, spec, &a, counts);
    if (out_stage0 != nullptr) {
        *out_stage0 = a;
    }
}

static void compare_type(const ScTargetInfo *target, ScType *ty, LayoutCounts *counts) {
    ScLayout a = stage0_layout_of(target, ty);
    ScLayout b = sc_layout_of(target, ty);
    bool bca = stage0_type_is_bit_cast_valid(target, ty);
    bool bcb = sc_type_is_bit_cast_valid(target, ty);
    REQUIRE(a.size == b.size && a.align == b.align && a.has_padding == b.has_padding && bca == bcb);
    ++counts->comparisons;
}

static void test_family1_prims_and_enums(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                         FILE *queries, FILE *answers, LayoutCounts *counts) {
    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        for (uint8_t p = 0; p < PRIM_COUNT; ++p) {
            ScPrimKind pk = (ScPrimKind)p;
            ScLayout a = stage0_layout_prim(t, pk);
            ScLayout b = sc_layout_prim(t, pk);
            REQUIRE(a.size == b.size && a.align == b.align && a.has_padding == b.has_padding);

            ScType ty;
            init_prim_type(&ty, pk);
            compare_type(t, &ty, counts);

            bool bc = sc_type_is_bit_cast_valid(t, &ty);
            if (pk == SC_PRIM_VOID || pk == SC_PRIM_BOOL) {
                REQUIRE(!bc);
            } else {
                REQUIRE(bc);
            }
            if (pk == SC_PRIM_LONG || pk == SC_PRIM_ULONG) {
                if (t->os == SC_OS_WINDOWS) {
                    REQUIRE(b.size == 4 && b.align == 4);
                } else {
                    REQUIRE(b.size == 8 && b.align == 8);
                }
            }
            fprintf(queries, "P ");
            write_target_fields(queries, t);
            fprintf(queries, " %u\n", (unsigned)p);
            fprintf(answers, "%" PRIu64 " %" PRIu32 " %u %u\n",
                    a.size, a.align, a.has_padding ? 1U : 0U, bc ? 1U : 0U);
            ++counts->queries;
        }
        /* Out-of-range primitive fallback. */
        ScLayout a_bad = stage0_layout_prim(t, (ScPrimKind)99);
        ScLayout b_bad = sc_layout_prim(t, (ScPrimKind)99);
        REQUIRE(a_bad.size == 0 && a_bad.align == 1 && !a_bad.has_padding);
        REQUIRE(a_bad.size == b_bad.size && a_bad.align == b_bad.align && a_bad.has_padding == b_bad.has_padding);
        fprintf(queries, "P ");
        write_target_fields(queries, t);
        fprintf(queries, " 99\n");
        fprintf(answers, "0 1 0 0\n");
        ++counts->queries;
        ++counts->comparisons;

        /* Enums with varying underlying primitives. */
        static const ScPrimKind underlyings[] = { SC_PRIM_U8, SC_PRIM_I32, SC_PRIM_LONG, SC_PRIM_U64 };
        for (size_t u = 0; u < sizeof underlyings / sizeof *underlyings; ++u) {
            ScEnumInfo ei;
            ScType ety;
            init_enum_type(&ety, &ei, underlyings[u]);
            compare_type(t, &ety, counts);
            REQUIRE(!sc_type_is_bit_cast_valid(t, &ety));
        }
    }
}

static void test_family2_bitint(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                FILE *queries, FILE *answers, LayoutCounts *counts) {
    static const uint32_t BITS[] = { 0, 1, 2, 7, 8, 9, 16, 17, 32, 33, 64, 65, 128, 129, 256, 512, 65535, 65536 };
    for (size_t bi = 0; bi < sizeof BITS / sizeof *BITS; ++bi) {
        ScType ty_s, ty_u;
        init_bitint_type(&ty_s, BITS[bi], false);
        init_bitint_type(&ty_u, BITS[bi], true);
        for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
            compare_type(&targets[ti], &ty_s, counts);
            compare_type(&targets[ti], &ty_u, counts);
            REQUIRE(!sc_type_is_bit_cast_valid(&targets[ti], &ty_s));
            REQUIRE(!sc_type_is_bit_cast_valid(&targets[ti], &ty_u));
        }
        ScLayout r = stage0_layout_of(&targets[0], &ty_s);
        if (BITS[bi] == 0) REQUIRE(r.size == 1 && r.align == 1 && !r.has_padding);
        if (BITS[bi] == 8) REQUIRE(r.size == 1 && r.align == 1);
        if (BITS[bi] == 9) REQUIRE(r.size == 2 && r.align == 2);
        if (BITS[bi] == 17) REQUIRE(r.size == 4 && r.align == 4);
        if (BITS[bi] == 33) REQUIRE(r.size == 8 && r.align == 8);
        if (BITS[bi] == 65) REQUIRE(r.size == 16 && r.align == 8);
        if (BITS[bi] == 129) REQUIRE(r.size == 24 && r.align == 8);
        if (BITS[bi] == 256) REQUIRE(r.size == 32 && r.align == 8);

        fprintf(queries, "B %" PRIu32 "\n", BITS[bi]);
        fprintf(answers, "%" PRIu64 " %" PRIu32 " %u\n", r.size, r.align, r.has_padding ? 1U : 0U);
        ++counts->queries;
    }

    /* Struct containing _BitInt(32) has zero padding yet must reject bit_cast. */
    ScType b32;
    init_bitint_type(&b32, 32, true);
    ScStructField bf[2] = {
        { .name = 1, .type = &b32, .index = 0 },
        { .name = 2, .type = &b32, .index = 1 },
    };
    ScStructInfo s_bi = { .name = 200, .fields = bf, .field_count = 2 };
    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        LayoutOutcome out;
        compare_struct(&targets[ti], &s_bi, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 8 && out.layout.align == 4 && !out.layout.has_padding && !out.bit_cast_valid);
    }
}

static void test_family3_structs_arrays_heap(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                           FILE *queries, FILE *answers, LayoutCounts *counts) {
    ScType t_u8, t_i32, t_long, t_u64;
    init_prim_type(&t_u8, SC_PRIM_U8);
    init_prim_type(&t_i32, SC_PRIM_I32);
    init_prim_type(&t_long, SC_PRIM_LONG);
    init_prim_type(&t_u64, SC_PRIM_U64);

    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        LayoutOutcome out;

        /* Zero-field struct with default and explicit alignment. */
        ScStructInfo s_empty = { .name = 300, .fields = nullptr, .field_count = 0, .explicit_align = 0 };
        compare_struct(t, &s_empty, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 0 && out.layout.align == 1 && !out.layout.has_padding && out.bit_cast_valid);

        ScStructInfo s_empty16 = { .name = 301, .fields = nullptr, .field_count = 0, .explicit_align = 16 };
        compare_struct(t, &s_empty16, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 0 && out.layout.align == 16 && !out.layout.has_padding && out.bit_cast_valid);

        /* explicit_align raising max_align and causing tail padding. */
        ScStructField f_exp[1] = { { .name = 1, .type = &t_i32, .index = 0 } };
        ScStructInfo s_exp = { .name = 302, .fields = f_exp, .field_count = 1, .explicit_align = 16 };
        compare_struct(t, &s_exp, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 16 && out.layout.align == 16 && out.layout.has_padding && !out.bit_cast_valid);

        /* LP64 vs LLP64 struct { i32; long; }. */
        ScStructField f_lp[2] = {
            { .name = 1, .type = &t_i32, .index = 0 },
            { .name = 2, .type = &t_long, .index = 1 },
        };
        ScStructInfo s_lp = { .name = 303, .fields = f_lp, .field_count = 2 };
        compare_struct(t, &s_lp, queries, answers, &out, counts);
        if (t->os == SC_OS_WINDOWS) {
            REQUIRE(out.layout.size == 8 && out.layout.align == 4 && !out.layout.has_padding && out.bit_cast_valid);
        } else {
            REQUIRE(out.layout.size == 16 && out.layout.align == 8 && out.layout.has_padding && !out.bit_cast_valid);
        }

        /* Tail padding + recursive padding + T[0] clearing has_padding. */
        ScStructField f_tail[2] = {
            { .name = 1, .type = &t_i32, .index = 0 },
            { .name = 2, .type = &t_u8, .index = 1 },
        };
        ScStructInfo s_tail0 = { .name = 304, .fields = f_tail, .field_count = 2 };
        ScStructField f_tail_c[2] = { f_tail[0], f_tail[1] };
        ScStructInfo s_tail1 = { .name = 304, .fields = f_tail_c, .field_count = 2 };
        ScType ty_tail0 = { .kind = SC_TY_STRUCT, .record = &s_tail0 };
        ScType ty_tail1 = { .kind = SC_TY_STRUCT, .record = &s_tail1 };

        ScType arr0_a, arr0_b, arr3_a, arr3_b;
        init_array_type(&arr0_a, &ty_tail0, 0);
        init_array_type(&arr0_b, &ty_tail1, 0);
        init_array_type(&arr3_a, &ty_tail0, 3);
        init_array_type(&arr3_b, &ty_tail1, 3);

        ScLayout la0 = stage0_layout_of(t, &arr0_a);
        ScLayout lb0 = sc_layout_of(t, &arr0_b);
        REQUIRE(la0.size == 0 && la0.align == 4 && !la0.has_padding);
        REQUIRE(la0.size == lb0.size && la0.align == lb0.align && la0.has_padding == lb0.has_padding);
        REQUIRE(stage0_type_is_bit_cast_valid(t, &arr0_a) == sc_type_is_bit_cast_valid(t, &arr0_b));
        REQUIRE(!sc_type_is_bit_cast_valid(t, &arr0_b));
        ++counts->comparisons;

        ScLayout la3 = stage0_layout_of(t, &arr3_a);
        ScLayout lb3 = sc_layout_of(t, &arr3_b);
        REQUIRE(la3.size == 24 && la3.align == 4 && la3.has_padding);
        REQUIRE(la3.size == lb3.size && la3.align == lb3.align && la3.has_padding == lb3.has_padding);
        ++counts->comparisons;

        fprintf(queries, "A 8 4 1 0\nA 8 4 1 3\n");
        fprintf(answers, "0 4 0\n24 4 1\n");
        counts->queries += 2;

        /* Recursive padding struct. */
        ScStructField f_rec[1] = { { .name = 1, .type = &ty_tail0, .index = 0 } };
        ScStructInfo s_rec = { .name = 305, .fields = f_rec, .field_count = 1 };
        compare_struct(t, &s_rec, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 8 && out.layout.align == 4 && out.layout.has_padding && !out.bit_cast_valid);

        /* >64-field structs exercising host heap fallback (80 fields). */
        ScStructField f_big_tight[80];
        ScStructField f_big_pad[80];
        for (size_t i = 0; i < 80; ++i) {
            f_big_tight[i] = (ScStructField){ .name = (ScSymId)(i + 1), .type = &t_u8, .index = (uint32_t)i };
            f_big_pad[i] = (ScStructField){
                .name = (ScSymId)(i + 1),
                .type = (i == 79) ? &t_u64 : &t_u8,
                .index = (uint32_t)i,
            };
        }
        ScStructInfo s_big_tight = { .name = 306, .fields = f_big_tight, .field_count = 80 };
        ScStructInfo s_big_pad = { .name = 307, .fields = f_big_pad, .field_count = 80 };
        compare_struct(t, &s_big_tight, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 80 && out.layout.align == 1 && !out.layout.has_padding && out.bit_cast_valid);
        REQUIRE(out.byte_offsets[79] == 79);

        compare_struct(t, &s_big_pad, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 88 && out.layout.align == 8 && out.layout.has_padding && !out.bit_cast_valid);
        REQUIRE(out.byte_offsets[79] == 80);

        /* Caching check: second sc_layout_compute_struct call is a no-op. */
        ScStructField f_cache[2] = { { .name = 1, .type = &t_i32, .index = 0 }, { .name = 2, .type = &t_i32, .index = 1 } };
        ScStructInfo s_cache = { .name = 308, .fields = f_cache, .field_count = 2 };
        sc_layout_compute_struct(t, &s_cache);
        REQUIRE(s_cache.layout_computed && s_cache.byte_size == 8);
        s_cache.byte_size = 999;
        sc_layout_compute_struct(t, &s_cache);
        REQUIRE(s_cache.byte_size == 999);
        sc_layout_compute_struct(t, nullptr);
    }
}

static void test_family4_packed(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                FILE *queries, FILE *answers, LayoutCounts *counts) {
    ScType t_u8, t_u64, t_bool, t_i32;
    init_prim_type(&t_u8, SC_PRIM_U8);
    init_prim_type(&t_u64, SC_PRIM_U64);
    init_prim_type(&t_bool, SC_PRIM_BOOL);
    init_prim_type(&t_i32, SC_PRIM_I32);

    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        LayoutOutcome out;

        /* Packed { u8; u64; u8; } -> size 10, align 1, no padding, bit_cast valid. */
        ScStructField f_p[3] = {
            { .name = 1, .type = &t_u8, .index = 0 },
            { .name = 2, .type = &t_u64, .index = 1 },
            { .name = 3, .type = &t_u8, .index = 2 },
        };
        ScStructInfo s_p = { .name = 400, .fields = f_p, .field_count = 3, .is_packed = true };
        compare_struct(t, &s_p, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 10 && out.layout.align == 1 && !out.layout.has_padding && out.bit_cast_valid);
        REQUIRE(out.byte_offsets[0] == 0 && out.byte_offsets[1] == 1 && out.byte_offsets[2] == 9);

        /* Propagate align=1 into outer non-packed struct and array. */
        ScStructField f_p_inner[3] = { f_p[0], f_p[1], f_p[2] };
        ScStructInfo s_p_inner = { .name = 401, .fields = f_p_inner, .field_count = 3, .is_packed = true };
        ScType ty_p_inner = { .kind = SC_TY_STRUCT, .record = &s_p_inner };
        ScType arr_p;
        init_array_type(&arr_p, &ty_p_inner, 3);
        compare_type(t, &arr_p, counts);
        REQUIRE(sc_layout_of(t, &arr_p).size == 30 && sc_layout_of(t, &arr_p).align == 1 && sc_type_is_bit_cast_valid(t, &arr_p));

        ScStructField f_outer[2] = {
            { .name = 1, .type = &t_u8, .index = 0 },
            { .name = 2, .type = &ty_p_inner, .index = 1 },
        };
        ScStructInfo s_outer = { .name = 402, .fields = f_outer, .field_count = 2 };
        compare_struct(t, &s_outer, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 11 && out.layout.align == 1 && !out.layout.has_padding && out.bit_cast_valid);
        REQUIRE(out.byte_offsets[1] == 1);

        /* Packed + explicit_align = 8 -> tail padding returns. */
        ScStructInfo s_p_exp = { .name = 403, .fields = f_p, .field_count = 3, .is_packed = true, .explicit_align = 8 };
        compare_struct(t, &s_p_exp, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 16 && out.layout.align == 8 && out.layout.has_padding && !out.bit_cast_valid);

        /* Packed with inner non-packed padded struct -> recursive padding propagates. */
        ScStructField f_pad[2] = {
            { .name = 1, .type = &t_i32, .index = 0 },
            { .name = 2, .type = &t_u8, .index = 1 },
        };
        ScStructInfo s_pad = { .name = 404, .fields = f_pad, .field_count = 2 };
        ScType ty_pad = { .kind = SC_TY_STRUCT, .record = &s_pad };
        ScStructField f_p_rec[2] = {
            { .name = 1, .type = &t_u8, .index = 0 },
            { .name = 2, .type = &ty_pad, .index = 1 },
        };
        ScStructInfo s_p_rec = { .name = 405, .fields = f_p_rec, .field_count = 2, .is_packed = true };
        compare_struct(t, &s_p_rec, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 9 && out.layout.align == 1 && out.layout.has_padding && !out.bit_cast_valid);

        /* Packed containing bool -> no padding, still bit_cast invalid. */
        ScStructField f_p_bool[2] = {
            { .name = 1, .type = &t_u8, .index = 0 },
            { .name = 2, .type = &t_bool, .index = 1 },
        };
        ScStructInfo s_p_bool = { .name = 406, .fields = f_p_bool, .field_count = 2, .is_packed = true };
        compare_struct(t, &s_p_bool, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 2 && out.layout.align == 1 && !out.layout.has_padding && !out.bit_cast_valid);
    }
}

static void test_family5_bitfields(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                   FILE *queries, FILE *answers, LayoutCounts *counts) {
    ScType t_u8, t_u16, t_u32, t_i32, t_u64;
    init_prim_type(&t_u8, SC_PRIM_U8);
    init_prim_type(&t_u16, SC_PRIM_U16);
    init_prim_type(&t_u32, SC_PRIM_U32);
    init_prim_type(&t_i32, SC_PRIM_I32);
    init_prim_type(&t_u64, SC_PRIM_U64);

    /* Case A: mixed-type adjacent bitfields (SysV/AAPCS64/Apple share units; MSVC splits). */
    ScStructField f_mixed[4] = {
        { .name = 1, .type = &t_u8,  .index = 0, .is_bitfield = true, .bit_width = 3 },
        { .name = 2, .type = &t_u32, .index = 1, .is_bitfield = true, .bit_width = 5 },
        { .name = 3, .type = &t_u32, .index = 2, .is_bitfield = true, .bit_width = 28 },
        { .name = 4, .type = &t_u16, .index = 3, .is_bitfield = true, .bit_width = 4 },
    };
    ScStructInfo s_mixed = { .name = 500, .fields = f_mixed, .field_count = 4 };

    /* Case B: unnamed bitfield alignment (AAPCS64 raises max_align; SysV & Apple do NOT). */
    ScStructField f_unnamed[3] = {
        { .name = 1,           .type = &t_u8,  .index = 0, .is_bitfield = true, .bit_width = 3 },
        { .name = SC_SYM_NONE, .type = &t_u32, .index = 1, .is_bitfield = true, .bit_width = 5 },
        { .name = 2,           .type = &t_u8,  .index = 2, .is_bitfield = true, .bit_width = 1 },
    };
    ScStructInfo s_unnamed = { .name = 501, .fields = f_unnamed, .field_count = 3 };

    /* Case C: zero-width : 0 after non-zero bitfield (aligns & tests unnamed align rule). */
    ScStructField f_zero_after[3] = {
        { .name = 1,           .type = &t_u8,  .index = 0, .is_bitfield = true, .bit_width = 3 },
        { .name = SC_SYM_NONE, .type = &t_u32, .index = 1, .is_bitfield = true, .bit_width = 0 },
        { .name = 2,           .type = &t_u8,  .index = 2, .is_bitfield = true, .bit_width = 1 },
    };
    ScStructInfo s_zero_after = { .name = 502, .fields = f_zero_after, .field_count = 3 };

    /* Case D: zero-width : 0 at start and after non-bitfield (MSVC ignores both!). */
    ScStructField f_zero_ignored[4] = {
        { .name = SC_SYM_NONE, .type = &t_u64, .index = 0, .is_bitfield = true, .bit_width = 0 },
        { .name = 1,           .type = &t_u8,  .index = 1, .is_bitfield = false },
        { .name = SC_SYM_NONE, .type = &t_u64, .index = 2, .is_bitfield = true, .bit_width = 0 },
        { .name = 2,           .type = &t_u8,  .index = 3, .is_bitfield = true, .bit_width = 4 },
    };
    ScStructInfo s_zero_ignored = { .name = 503, .fields = f_zero_ignored, .field_count = 4 };

    /* Case E: MSVC same-sizeof(T) packing (u32:10, i32:10, u32:12, u32:1). */
    ScStructField f_same_size[4] = {
        { .name = 1, .type = &t_u32, .index = 0, .is_bitfield = true, .bit_width = 10 },
        { .name = 2, .type = &t_i32, .index = 1, .is_bitfield = true, .bit_width = 10 },
        { .name = 3, .type = &t_u32, .index = 2, .is_bitfield = true, .bit_width = 12 },
        { .name = 4, .type = &t_u32, .index = 3, .is_bitfield = true, .bit_width = 1 },
    };
    ScStructInfo s_same_size = { .name = 504, .fields = f_same_size, .field_count = 4 };

    /* Case F: bitfields interleaved with regular non-bitfield fields. */
    ScStructField f_interleaved[3] = {
        { .name = 1, .type = &t_u8, .index = 0, .is_bitfield = true,  .bit_width = 3 },
        { .name = 2, .type = &t_u8, .index = 1, .is_bitfield = false },
        { .name = 3, .type = &t_u8, .index = 2, .is_bitfield = true,  .bit_width = 3 },
    };
    ScStructInfo s_interleaved = { .name = 505, .fields = f_interleaved, .field_count = 3 };

    /* Case G: completely packed 32-bit bitfield struct (no padding, still bit_cast invalid). */
    ScStructField f_full[2] = {
        { .name = 1, .type = &t_u32, .index = 0, .is_bitfield = true, .bit_width = 16 },
        { .name = 2, .type = &t_u32, .index = 1, .is_bitfield = true, .bit_width = 16 },
    };
    ScStructInfo s_full = { .name = 506, .fields = f_full, .field_count = 2 };

    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        LayoutOutcome out;

        compare_struct(t, &s_mixed, queries, answers, &out, counts);
        REQUIRE(!out.bit_cast_valid);
        if (t->os == SC_OS_WINDOWS) {
            /* MSVC: u8@0, u32@32, u32@64, u16@96 -> size 16, align 4. */
            REQUIRE(out.bit_offsets[0] == 0 && out.bit_offsets[1] == 32 &&
                    out.bit_offsets[2] == 64 && out.bit_offsets[3] == 96);
            REQUIRE(out.layout.size == 16 && out.layout.align == 4);
        } else {
            /* Itanium: u8@0, u32@3, u32@32, u16@60 -> size 8, align 4. */
            REQUIRE(out.bit_offsets[0] == 0 && out.bit_offsets[1] == 3 &&
                    out.bit_offsets[2] == 32 && out.bit_offsets[3] == 60);
            REQUIRE(out.layout.size == 8 && out.layout.align == 4);
        }

        compare_struct(t, &s_unnamed, queries, answers, &out, counts);
        if (t->os == SC_OS_WINDOWS) {
            REQUIRE(out.layout.align == 4 && out.layout.size == 12);
        } else if (t->arch == SC_ARCH_AARCH64 && t->os == SC_OS_LINUX) {
            /* AAPCS64: unnamed u32:5 raises align to 4. */
            REQUIRE(out.layout.align == 4 && out.layout.size == 4);
        } else {
            /* SysV x86-64 and Apple x86-64/arm64: unnamed u32:5 does NOT raise align. */
            REQUIRE(out.layout.align == 1 && out.layout.size == 2);
        }

        compare_struct(t, &s_zero_after, queries, answers, &out, counts);
        if (t->os == SC_OS_WINDOWS) {
            REQUIRE(out.layout.align == 4 && out.layout.size == 8 && out.bit_offsets[2] == 32);
        } else if (t->arch == SC_ARCH_AARCH64 && t->os == SC_OS_LINUX) {
            /* AAPCS64: : 0 raises align to 4. */
            REQUIRE(out.layout.align == 4 && out.layout.size == 8 && out.bit_offsets[2] == 32);
        } else {
            /* SysV x86-64 and Apple: : 0 aligns next field to byte 4, does NOT raise align. */
            REQUIRE(out.layout.align == 1 && out.layout.size == 5 && out.bit_offsets[2] == 32);
        }

        compare_struct(t, &s_zero_ignored, queries, answers, &out, counts);
        if (t->os == SC_OS_WINDOWS) {
            /* MSVC ignores : 0 at start and right after non-bitfield -> align 1, size 2. */
            REQUIRE(out.layout.align == 1 && out.layout.size == 2 && out.byte_offsets[3] == 1);
        } else if (t->arch == SC_ARCH_AARCH64 && t->os == SC_OS_LINUX) {
            REQUIRE(out.layout.align == 8 && out.layout.size == 16 && out.byte_offsets[3] == 8);
        } else {
            REQUIRE(out.layout.align == 1 && out.layout.size == 9 && out.byte_offsets[3] == 8);
        }

        compare_struct(t, &s_same_size, queries, answers, &out, counts);
        REQUIRE(out.bit_offsets[0] == 0 && out.bit_offsets[1] == 10 &&
                out.bit_offsets[2] == 20 && out.bit_offsets[3] == 32);
        REQUIRE(out.layout.size == 8 && out.layout.align == 4);

        compare_struct(t, &s_interleaved, queries, answers, &out, counts);
        REQUIRE(out.byte_offsets[0] == 0 && out.byte_offsets[1] == 1 && out.byte_offsets[2] == 2);
        REQUIRE(out.layout.size == 3 && out.layout.align == 1 && out.layout.has_padding);

        compare_struct(t, &s_full, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 4 && out.layout.align == 4 && !out.layout.has_padding && !out.bit_cast_valid);
    }
}

static void test_family6_unions(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                FILE *queries, FILE *answers, LayoutCounts *counts) {
    ScType t_u8, t_u16, t_u32, t_u64, t_i32;
    init_prim_type(&t_u8, SC_PRIM_U8);
    init_prim_type(&t_u16, SC_PRIM_U16);
    init_prim_type(&t_u32, SC_PRIM_U32);
    init_prim_type(&t_u64, SC_PRIM_U64);
    init_prim_type(&t_i32, SC_PRIM_I32);

    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        LayoutOutcome out;

        /* Contiguous tagged union: tag(u8) + variants(u32, u64). */
        ScStructField f_tu[3] = {
            { .name = 1, .type = &t_u8,  .index = 0, .is_union_variant = false },
            { .name = 2, .type = &t_u32, .index = 1, .is_union_variant = true },
            { .name = 3, .type = &t_u64, .index = 2, .is_union_variant = true },
        };
        ScStructInfo s_tu = { .name = 600, .fields = f_tu, .field_count = 3, .is_tagged_union = true };
        compare_struct(t, &s_tu, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 16 && out.layout.align == 8 && out.layout.has_padding);
        REQUIRE(out.byte_offsets[0] == 0 && out.byte_offsets[1] == 8 && out.byte_offsets[2] == 8);

        /* Non-contiguous / interleaved tagged union variants. */
        ScStructField f_inter[5] = {
            { .name = 1, .type = &t_u8,  .index = 0, .is_union_variant = false },
            { .name = 2, .type = &t_u32, .index = 1, .is_union_variant = true },
            { .name = 3, .type = &t_u16, .index = 2, .is_union_variant = false },
            { .name = 4, .type = &t_u64, .index = 3, .is_union_variant = true },
            { .name = 5, .type = &t_u8,  .index = 4, .is_union_variant = false },
        };
        ScStructInfo s_inter = { .name = 601, .fields = f_inter, .field_count = 5, .is_tagged_union = true };
        compare_struct(t, &s_inter, queries, answers, &out, counts);
        REQUIRE(out.byte_offsets[0] == 0 && out.byte_offsets[1] == 8 &&
                out.byte_offsets[2] == 16 && out.byte_offsets[3] == 8 &&
                out.byte_offsets[4] == 18);
        REQUIRE(out.layout.size == 24 && out.layout.align == 8 && out.layout.has_padding);

        /* Tagged union with padded payload variant (even if outer offsets align cleanly). */
        ScStructField f_pad[2] = {
            { .name = 1, .type = &t_i32, .index = 0 },
            { .name = 2, .type = &t_u8,  .index = 1 },
        };
        ScStructInfo s_pad = { .name = 602, .fields = f_pad, .field_count = 2 };
        ScType ty_pad = { .kind = SC_TY_STRUCT, .record = &s_pad };
        ScStructField f_tu_pad[3] = {
            { .name = 1, .type = &t_u32,   .index = 0, .is_union_variant = false },
            { .name = 2, .type = &ty_pad,  .index = 1, .is_union_variant = true },
            { .name = 3, .type = &t_u32,   .index = 2, .is_union_variant = true },
        };
        ScStructInfo s_tu_pad = { .name = 603, .fields = f_tu_pad, .field_count = 3, .is_tagged_union = true };
        compare_struct(t, &s_tu_pad, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 12 && out.layout.align == 4 && out.layout.has_padding && !out.bit_cast_valid);

        /* Packed tagged union. */
        ScStructInfo s_tu_packed = {
            .name = 604, .fields = f_tu, .field_count = 3, .is_packed = true, .is_tagged_union = true,
        };
        compare_struct(t, &s_tu_packed, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 9 && out.layout.align == 1 && !out.layout.has_padding);
        REQUIRE(out.byte_offsets[0] == 0 && out.byte_offsets[1] == 1 && out.byte_offsets[2] == 1);

        /* Plain union: rejected by sc_type_is_bit_cast_valid, and layout_computed stays false on short-circuit. */
        ScStructField f_pu[2] = {
            { .name = 1, .type = &t_u32, .index = 0 },
            { .name = 2, .type = &t_u32, .index = 1 },
        };
        ScStructInfo s_pu = { .name = 605, .fields = f_pu, .field_count = 2, .is_union = true };
        compare_struct(t, &s_pu, queries, answers, &out, counts);
        REQUIRE(!out.bit_cast_valid);

        /* Direct short-circuit side-effect check on uncomputed plain union. */
        ScStructField f_pu0[2] = { f_pu[0], f_pu[1] };
        ScStructField f_pu1[2] = { f_pu[0], f_pu[1] };
        ScStructInfo s_pu0 = { .name = 606, .fields = f_pu0, .field_count = 2, .is_union = true };
        ScStructInfo s_pu1 = { .name = 606, .fields = f_pu1, .field_count = 2, .is_union = true };
        ScType ty_pu0 = { .kind = SC_TY_STRUCT, .record = &s_pu0 };
        ScType ty_pu1 = { .kind = SC_TY_STRUCT, .record = &s_pu1 };
        REQUIRE(!stage0_type_is_bit_cast_valid(t, &ty_pu0));
        REQUIRE(!sc_type_is_bit_cast_valid(t, &ty_pu1));
        REQUIRE(!s_pu0.layout_computed && !s_pu1.layout_computed);
        ++counts->comparisons;
    }
}

static void test_family7_special_and_boundaries(const ScTargetInfo targets[SELFHOST_TARGET_COUNT],
                                                FILE *queries, FILE *answers, LayoutCounts *counts) {
    ScType t_u8, t_u64, t_ptr, t_slice, t_err, t_func, t_null;
    init_prim_type(&t_u8, SC_PRIM_U8);
    init_prim_type(&t_u64, SC_PRIM_U64);
    init_ptr_type(&t_ptr, &t_u8);
    init_slice_type(&t_slice, &t_u8);
    memset(&t_err, 0, sizeof t_err);
    t_err.kind = SC_TY_ERROR;
    memset(&t_func, 0, sizeof t_func);
    t_func.kind = SC_TY_FUNC;
    memset(&t_null, 0, sizeof t_null);
    t_null.kind = SC_TY_NULLPTR;

    for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
        const ScTargetInfo *t = &targets[ti];
        LayoutOutcome out;

        /* nullptr, SC_TY_ERROR, SC_TY_FUNC, SC_TY_PTR, SC_TY_NULLPTR, SC_TY_SLICE. */
        compare_type(t, nullptr, counts);
        REQUIRE(sc_layout_of(t, nullptr).size == 0 && sc_layout_of(t, nullptr).align == 1 &&
                !sc_type_is_bit_cast_valid(t, nullptr));
        compare_type(t, &t_err, counts);
        compare_type(t, &t_func, counts);
        compare_type(t, &t_ptr, counts);
        compare_type(t, &t_null, counts);
        compare_type(t, &t_slice, counts);
        REQUIRE(sc_layout_of(t, &t_slice).size == (uint64_t)t->ptr_size * 2ULL);
        REQUIRE(!sc_type_is_bit_cast_valid(t, &t_ptr) && !sc_type_is_bit_cast_valid(t, &t_slice));

        fprintf(queries, "X ");
        write_target_fields(queries, t);
        fputc('\n', queries);
        fprintf(answers, "%" PRIu32 " %" PRIu32 " 0 %" PRIu64 " %" PRIu32 " 0\n",
                t->ptr_size, t->ptr_align, (uint64_t)t->ptr_size * UINT64_C(2), t->ptr_align);
        ++counts->queries;

        /* Opaque forward-declared struct (field_count == 0, completion_order == SIZE_MAX). */
        ScStructInfo s_opaque = { .name = 700, .fields = nullptr, .field_count = 0, .completion_order = SIZE_MAX };
        compare_struct(t, &s_opaque, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 0 && out.layout.align == 1 && !out.layout.has_padding);

        /* Synthetic field with align == 0 clamped to 1 (both non-bitfield and bitfield paths). */
        ScStructInfo s_zero_align = {
            .name = 701, .byte_size = 5, .byte_align = 0, .has_padding = false, .layout_computed = true,
        };
        ScType ty_za = { .kind = SC_TY_STRUCT, .record = &s_zero_align };
        ScStructField f_za[2] = {
            { .name = 1, .type = &t_u8,  .index = 0 },
            { .name = 2, .type = &ty_za, .index = 1 },
        };
        ScStructInfo s_wrap_za = { .name = 702, .fields = f_za, .field_count = 2 };
        compare_struct(t, &s_wrap_za, queries, answers, &out, counts);
        REQUIRE(out.layout.size == 6 && out.layout.align == 1 && !out.layout.has_padding);

        /* align_up near UINT64_MAX modular wrap parity. */
        ScStructInfo s_huge = {
            .name = 703, .byte_size = UINT64_MAX - 2ULL, .byte_align = 1, .has_padding = false, .layout_computed = true,
        };
        ScType ty_huge = { .kind = SC_TY_STRUCT, .record = &s_huge };
        ScStructField f_huge[2] = {
            { .name = 1, .type = &ty_huge, .index = 0 },
            { .name = 2, .type = &t_u64,   .index = 1 },
        };
        ScStructInfo s_huge_wrap = { .name = 704, .fields = f_huge, .field_count = 2 };
        compare_struct(t, &s_huge_wrap, queries, answers, &out, counts);
        /* UINT64_MAX - 2 = 0xfffffffffffffffd -> aligned to 8 wraps to 0; offset = 0 + 8 = 8. */
        REQUIRE(out.byte_offsets[1] == 0ULL && out.layout.size == 8ULL);

        /* Array modular wrap parity: (0x8000000000000001ULL * 2) == 2ULL. */
        ScStructInfo s_half = {
            .name = 705, .byte_size = UINT64_C(0x8000000000000001), .byte_align = 1, .has_padding = true, .layout_computed = true,
        };
        ScType ty_half = { .kind = SC_TY_STRUCT, .record = &s_half };
        ScType ty_arr_wrap;
        init_array_type(&ty_arr_wrap, &ty_half, 2ULL);
        compare_type(t, &ty_arr_wrap, counts);
        REQUIRE(sc_layout_of(t, &ty_arr_wrap).size == 2ULL && sc_layout_of(t, &ty_arr_wrap).has_padding);

        fprintf(queries, "A %" PRIu64 " 1 1 2\n", (uint64_t)UINT64_C(0x8000000000000001));
        fprintf(answers, "2 1 1\n");
        ++counts->queries;

        /* Bitfield (off + fl.size) * 8 modular wrap parity. */
        ScStructInfo s_bf_huge = {
            .name = 706, .byte_size = UINT64_C(0x2000000000000001), .byte_align = 1, .has_padding = false, .layout_computed = true,
        };
        ScType ty_bf_huge = { .kind = SC_TY_STRUCT, .record = &s_bf_huge };
        ScStructField f_bf_wrap[2] = {
            { .name = 1, .type = &ty_bf_huge, .index = 0, .is_bitfield = false },
            { .name = 2, .type = &t_u8,       .index = 1, .is_bitfield = true, .bit_width = 3 },
        };
        ScStructInfo s_bf_wrap = { .name = 707, .fields = f_bf_wrap, .field_count = 2 };
        compare_struct(t, &s_bf_wrap, queries, answers, &out, counts);
        REQUIRE(out.bit_offsets[1] == 8ULL);
    }
}

static size_t test_planted_faults(const ScTargetInfo targets[SELFHOST_TARGET_COUNT]) {
    size_t detected = 0;
    ScType t_u8, t_i32, t_u32, t_u64, t_long;
    init_prim_type(&t_u8, SC_PRIM_U8);
    init_prim_type(&t_i32, SC_PRIM_I32);
    init_prim_type(&t_u32, SC_PRIM_U32);
    init_prim_type(&t_u64, SC_PRIM_U64);
    init_prim_type(&t_long, SC_PRIM_LONG);

    const ScTargetInfo *lin = &targets[TG_X86_64_LINUX_GNU];
    const ScTargetInfo *arm = &targets[TG_AARCH64_LINUX_GNU];
    const ScTargetInfo *win = &targets[TG_X86_64_WINDOWS_MSVC];

    /* 1. Field byte_offset regression. */
    {
        ScStructField f[2] = { { .name = 1, .type = &t_u8 }, { .name = 2, .type = &t_i32 } };
        ScStructInfo s = { .name = 801, .fields = f, .field_count = 2 };
        LayoutOutcome ref, mut;
        run_struct_oracle(lin, &s, true, &ref);
        run_struct_oracle(lin, &s, false, &mut);
        mut.byte_offsets[1] = 1; /* planted fault */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    /* 2. Bitfield bit_offset regression. */
    {
        ScStructField f[2] = {
            { .name = 1, .type = &t_u32, .is_bitfield = true, .bit_width = 3 },
            { .name = 2, .type = &t_u32, .is_bitfield = true, .bit_width = 5 },
        };
        ScStructInfo s = { .name = 802, .fields = f, .field_count = 2 };
        LayoutOutcome ref, mut;
        run_struct_oracle(lin, &s, true, &ref);
        run_struct_oracle(lin, &s, false, &mut);
        mut.bit_offsets[1] = 4; /* planted fault */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    /* 3. Padding detection regression. */
    {
        ScStructField f[2] = { { .name = 1, .type = &t_i32 }, { .name = 2, .type = &t_u8 } };
        ScStructInfo s = { .name = 803, .fields = f, .field_count = 2 };
        LayoutOutcome ref, mut;
        run_struct_oracle(lin, &s, true, &ref);
        run_struct_oracle(lin, &s, false, &mut);
        mut.layout.has_padding = false; /* planted fault */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    /* 4. AAPCS64 unnamed-bitfield alignment regression (confusing with SysV x86-64). */
    {
        ScStructField f[2] = {
            { .name = 1, .type = &t_u8, .is_bitfield = true, .bit_width = 3 },
            { .name = SC_SYM_NONE, .type = &t_u32, .is_bitfield = true, .bit_width = 5 },
        };
        ScStructInfo s = { .name = 804, .fields = f, .field_count = 2 };
        LayoutOutcome ref, mut;
        run_struct_oracle(arm, &s, true, &ref);
        run_struct_oracle(lin, &s, false, &mut); /* wrong target ABI! */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    /* 5. MSVC : 0 after non-bitfield regression (confusing with SysV). */
    {
        ScStructField f[3] = {
            { .name = 1, .type = &t_u8, .is_bitfield = false },
            { .name = SC_SYM_NONE, .type = &t_u64, .is_bitfield = true, .bit_width = 0 },
            { .name = 2, .type = &t_u8, .is_bitfield = true, .bit_width = 2 },
        };
        ScStructInfo s = { .name = 805, .fields = f, .field_count = 3 };
        LayoutOutcome ref, mut;
        run_struct_oracle(win, &s, true, &ref);
        run_struct_oracle(lin, &s, false, &mut); /* wrong target ABI! */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    /* 6. [[sc::packed]] alignment regression. */
    {
        ScStructField f[2] = { { .name = 1, .type = &t_u8 }, { .name = 2, .type = &t_u64 } };
        ScStructInfo s_p = { .name = 806, .fields = f, .field_count = 2, .is_packed = true };
        ScStructInfo s_u = { .name = 806, .fields = f, .field_count = 2, .is_packed = false };
        LayoutOutcome ref, mut;
        run_struct_oracle(lin, &s_p, true, &ref);
        run_struct_oracle(lin, &s_u, false, &mut); /* dropped is_packed */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    /* 7. Tagged-union interleaved variant offset regression. */
    {
        ScStructField f[4] = {
            { .name = 1, .type = &t_u8,  .is_union_variant = false },
            { .name = 2, .type = &t_u32, .is_union_variant = true },
            { .name = 3, .type = &t_u8,  .is_union_variant = false },
            { .name = 4, .type = &t_u64, .is_union_variant = true },
        };
        ScStructInfo s_tu = { .name = 807, .fields = f, .field_count = 4, .is_tagged_union = true };
        ScStructInfo s_no = { .name = 807, .fields = f, .field_count = 4, .is_tagged_union = false };
        LayoutOutcome ref, mut;
        run_struct_oracle(lin, &s_tu, true, &ref);
        run_struct_oracle(lin, &s_no, false, &mut); /* dropped is_tagged_union */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    /* 8. bit_cast validity regression on bitfield record. */
    {
        ScStructField f[2] = {
            { .name = 1, .type = &t_u32, .is_bitfield = true, .bit_width = 16 },
            { .name = 2, .type = &t_u32, .is_bitfield = true, .bit_width = 16 },
        };
        ScStructInfo s = { .name = 808, .fields = f, .field_count = 2 };
        LayoutOutcome ref, mut;
        run_struct_oracle(lin, &s, true, &ref);
        run_struct_oracle(lin, &s, false, &mut);
        mut.bit_cast_valid = true; /* planted fault */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    /* 9. Plain union bit_cast validity regression. */
    {
        ScStructField f[2] = { { .name = 1, .type = &t_u32 }, { .name = 2, .type = &t_u32 } };
        ScStructInfo s_u = { .name = 809, .fields = f, .field_count = 2, .is_union = true };
        ScStructInfo s_s = { .name = 809, .fields = f, .field_count = 2, .is_union = false };
        LayoutOutcome ref, mut;
        run_struct_oracle(lin, &s_u, true, &ref);
        run_struct_oracle(lin, &s_s, false, &mut); /* dropped is_union */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    /* 10. LP64 vs LLP64 long layout regression. */
    {
        ScStructField f[2] = { { .name = 1, .type = &t_i32 }, { .name = 2, .type = &t_long } };
        ScStructInfo s = { .name = 810, .fields = f, .field_count = 2 };
        LayoutOutcome ref, mut;
        run_struct_oracle(lin, &s, true, &ref);
        run_struct_oracle(win, &s, false, &mut); /* wrong target model */
        REQUIRE(!outcomes_equal(&ref, &mut));
        ++detected;
    }

    return detected;
}

void selfhost_layout_cases(FILE *queries, FILE *answers, LayoutCounts *out) {
    memset(out, 0, sizeof *out);
    ScTargetInfo targets[SELFHOST_TARGET_COUNT];
    for (size_t i = 0; i < SELFHOST_TARGET_COUNT; ++i) {
        memset(&targets[i], 0, sizeof targets[i]);
        REQUIRE(sc_target_parse(SELFHOST_TRIPLES[i], &targets[i]));
    }
    out->targets = SELFHOST_TARGET_COUNT;
    out->families = 7;

    test_family1_prims_and_enums(targets, queries, answers, out);
    test_family2_bitint(targets, queries, answers, out);
    test_family3_structs_arrays_heap(targets, queries, answers, out);
    test_family4_packed(targets, queries, answers, out);
    test_family5_bitfields(targets, queries, answers, out);
    test_family6_unions(targets, queries, answers, out);
    test_family7_special_and_boundaries(targets, queries, answers, out);
    out->faults = test_planted_faults(targets);
    REQUIRE(out->faults >= 8);
}
