/* See selfhost_typeck.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_typeck.h"
#include "common/target.h"
#include "front/lex.h"
#include "front/parse.h"
#include "front/pp.h"
#include "sema/typeck.h"
#include "test_process.h"
#include "typeck_sc.h"

#include <inttypes.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Forward declarations for Stage 0's src/sema/typeck.c twin. */
[[nodiscard]] bool stage0_typecheck(ScArena *arena,
                                    ScInterner *intern,
                                    ScDiagEngine *diag,
                                    const ScTargetInfo *target,
                                    ScTranslationUnit *tu,
                                    ScSemaContext *out_ctx);
bool stage0_type_reaches_destructor(const ScType *t);
void stage0_sema_destroy(ScSemaContext *ctx);

#define sc_typecheck stage0_typecheck
#define sc_type_reaches_destructor stage0_type_reaches_destructor
#define sc_sema_destroy stage0_sema_destroy
#include "sema/typeck.c"
#undef sc_typecheck
#undef sc_type_reaches_destructor
#undef sc_sema_destroy

/* ---- Harness query emitters --------------------------------------------- */

static struct TcScalar to_tc_scalar(ScCType t) {
    return (struct TcScalar){
        .kind = (enum TcCKind)t.kind,
        .bits = t.bits,
        .is_u = t.is_u,
        .bit_precise = t.bit_precise,
    };
}

static void emit_scalar(FILE *f, struct TcScalar s) {
    fprintf(f, "%u %" PRIu32 " %u %u", (unsigned)s.kind, s.bits,
            s.is_u ? 1U : 0U, s.bit_precise ? 1U : 0U);
}

static void emit_fold_out(FILE *f, struct TcFoldOut r) {
    fprintf(f, "%u %" PRIu64 " ", r.ok ? 1U : 0U, r.val.v);
    emit_scalar(f, r.val.t);
    fputc('\n', f);
}

static void q_mangle_mod_len(FILE *q, FILE *a, size_t mod_len, size_t raw_len, size_t *qc) {
    struct TcLenPlan lp = tc_mangle_mod_len(mod_len, raw_len);
    fprintf(q, "M %zu %zu\n", mod_len, raw_len);
    fprintf(a, "%u %zu\n", lp.ok ? 1U : 0U, lp.len);
    ++*qc;
}

static void q_mangle_mod_fmt(FILE *q, FILE *a, const uint8_t *mod, size_t mlen,
                             const uint8_t *raw, size_t rlen, size_t *qc) {
    struct TcLenPlan lp = tc_mangle_mod_len(mlen, rlen);
    REQUIRE(lp.ok && lp.len <= 2048U);
    uint8_t dst[2048] = {};
    size_t written = tc_format_mangle_mod(
        (sc_slice_c_uint8_t){ .ptr = mod, .len = mlen },
        (sc_slice_c_uint8_t){ .ptr = raw, .len = rlen },
        (sc_slice_uint8_t){ .ptr = dst, .len = lp.len });
    fprintf(q, "m %zu", mlen);
    for (size_t i = 0U; i < mlen; ++i) fprintf(q, " %u", (unsigned)mod[i]);
    fprintf(q, " %zu", rlen);
    for (size_t i = 0U; i < rlen; ++i) fprintf(q, " %u", (unsigned)raw[i]);
    fputc('\n', q);
    fprintf(a, "%zu", written);
    for (size_t i = 0U; i < written; ++i) fprintf(a, " %u", (unsigned)dst[i]);
    fputc('\n', a);
    ++*qc;
}

static void q_mangle_tu_len(FILE *q, FILE *a, uint32_t tu_id, size_t raw_len, size_t *qc) {
    struct TcLenPlan lp = tc_mangle_tu_len(tu_id, raw_len);
    fprintf(q, "T %" PRIu32 " %zu\n", tu_id, raw_len);
    fprintf(a, "%u %zu\n", lp.ok ? 1U : 0U, lp.len);
    ++*qc;
}

static void q_mangle_tu_fmt(FILE *q, FILE *a, uint32_t tu_id, const uint8_t *raw,
                            size_t rlen, size_t *qc) {
    struct TcLenPlan lp = tc_mangle_tu_len(tu_id, rlen);
    REQUIRE(lp.ok && lp.len <= 2048U);
    uint8_t dst[2048] = {};
    size_t written = tc_format_mangle_tu(
        tu_id,
        (sc_slice_c_uint8_t){ .ptr = raw, .len = rlen },
        (sc_slice_uint8_t){ .ptr = dst, .len = lp.len });
    fprintf(q, "t %" PRIu32 " %zu", tu_id, rlen);
    for (size_t i = 0U; i < rlen; ++i) fprintf(q, " %u", (unsigned)raw[i]);
    fputc('\n', q);
    fprintf(a, "%zu", written);
    for (size_t i = 0U; i < written; ++i) fprintf(a, " %u", (unsigned)dst[i]);
    fputc('\n', a);
    ++*qc;
}

static void q_fold_strict(FILE *q, FILE *a, enum TcFoldMode m, size_t *qc) {
    fprintf(q, "S %u\n", (unsigned)m);
    fprintf(a, "%u\n", tc_fold_strict(m) ? 1U : 0U);
    ++*qc;
}

static void q_fold_reduce(FILE *q, FILE *a, uint64_t v, struct TcScalar t, size_t *qc) {
    fprintf(q, "R %" PRIu64 " ", v);
    emit_scalar(q, t);
    fputc('\n', q);
    fprintf(a, "%" PRIu64 "\n", tc_fold_reduce(v, t));
    ++*qc;
}

static void q_fold_is_min(FILE *q, FILE *a, uint64_t v, struct TcScalar t, size_t *qc) {
    fprintf(q, "I %" PRIu64 " ", v);
    emit_scalar(q, t);
    fputc('\n', q);
    fprintf(a, "%u\n", tc_fold_is_min(v, t) ? 1U : 0U);
    ++*qc;
}

static void q_fold_narrows(FILE *q, FILE *a, struct TcIntVal from, struct TcIntVal to, size_t *qc) {
    fprintf(q, "N %" PRIu64 " ", from.v);
    emit_scalar(q, from.t);
    fprintf(q, " %" PRIu64 " ", to.v);
    emit_scalar(q, to.t);
    fputc('\n', q);
    fprintf(a, "%u\n", tc_fold_narrows_int(from, to) ? 1U : 0U);
    ++*qc;
}

static void q_fold_unary(FILE *q, FILE *a, enum TcUnaryOp op, struct TcIntVal x,
                         struct TcScalar prom, enum TcFoldMode mode, size_t *qc) {
    fprintf(q, "U %u %" PRIu64 " ", (unsigned)op, x.v);
    emit_scalar(q, x.t);
    fputc(' ', q);
    emit_scalar(q, prom);
    fprintf(q, " %u\n", (unsigned)mode);
    emit_fold_out(a, tc_fold_unary_int(op, x, prom, mode));
    ++*qc;
}

static void q_fold_binary(FILE *q, FILE *a, enum TcBinOp op, struct TcIntVal lhs,
                          struct TcIntVal rhs, struct TcScalar tty, enum TcFoldMode mode,
                          size_t *qc) {
    fprintf(q, "B %u %" PRIu64 " ", (unsigned)op, lhs.v);
    emit_scalar(q, lhs.t);
    fprintf(q, " %" PRIu64 " ", rhs.v);
    emit_scalar(q, rhs.t);
    fputc(' ', q);
    emit_scalar(q, tty);
    fprintf(q, " %u\n", (unsigned)mode);
    emit_fold_out(a, tc_fold_binary_int(op, lhs, rhs, tty, mode));
    ++*qc;
}

static void q_banned(FILE *q, FILE *a, const char *name, size_t *qc) {
    size_t len = strlen(name);
    fprintf(q, "L %zu", len);
    for (size_t i = 0U; i < len; ++i) fprintf(q, " %u", (unsigned)(uint8_t)name[i]);
    fputc('\n', q);
    fprintf(a, "%u\n", tc_is_banned_unsafe_libc((sc_slice_c_uint8_t){ .ptr = (const uint8_t *)name, .len = len }) ? 1U : 0U);
    ++*qc;
}

static void q_stdckdint(FILE *q, FILE *a, enum TcPrimKind pk, size_t *qc) {
    fprintf(q, "K %u\n", (unsigned)pk);
    fprintf(a, "%u\n", tc_is_stdckdint_prim(pk) ? 1U : 0U);
    ++*qc;
}

static void q_bf_bits(FILE *q, FILE *a, enum TcTypeKind k, enum TcPrimKind pk,
                      uint32_t bi, uint32_t pb, size_t *qc) {
    fprintf(q, "W %u %u %" PRIu32 " %" PRIu32 "\n", (unsigned)k, (unsigned)pk, bi, pb);
    fprintf(a, "%" PRIu32 "\n", tc_bitfield_type_bits(k, pk, bi, pb));
    ++*qc;
}

static void q_bf_decl(FILE *q, FILE *a, struct TcBitfieldIn in, size_t *qc) {
    fprintf(q, "D %u %u %u %u %" PRIu32 " %u %" PRIu64 " %u %u\n",
            in.is_union_variant ? 1U : 0U, in.is_tagged_union ? 1U : 0U,
            in.is_union ? 1U : 0U, in.is_packed ? 1U : 0U, in.type_bits,
            in.width_is_const_int ? 1U : 0U, (uint64_t)in.width,
            in.has_name ? 1U : 0U, in.is_owned ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)tc_check_bitfield_decl(in));
    ++*qc;
}

static void q_int_lit(FILE *q, FILE *a, uint64_t val, bool is_u, uint8_t lc,
                      bool is_dec, bool lwide, size_t *qc) {
    fprintf(q, "P %" PRIu64 " %u %u %u %u\n", val, is_u ? 1U : 0U,
            (unsigned)lc, is_dec ? 1U : 0U, lwide ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)tc_int_literal_prim(val, is_u, lc, is_dec, lwide));
    ++*qc;
}

static void q_cast(FILE *q, FILE *a, enum TcTypeKind dk, bool dv, bool da,
                   enum TcTypeKind sk, bool sa, size_t *qc) {
    fprintf(q, "C %u %u %u %u %u\n", (unsigned)dk, dv ? 1U : 0U, da ? 1U : 0U,
            (unsigned)sk, sa ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)tc_check_cast_rule(dk, dv, da, sk, sa));
    ++*qc;
}

static void q_operand(FILE *q, FILE *a, enum TcBinOp op, enum TcTypeKind tk,
                      enum TcCKind ck, size_t *qc) {
    fprintf(q, "O %u %u %u\n", (unsigned)op, (unsigned)tk, (unsigned)ck);
    fprintf(a, "%u\n", (unsigned)tc_check_operand_rule(op, tk, ck));
    ++*qc;
}

static void q_truth(FILE *q, FILE *a, enum TcTypeKind tk, bool arith, size_t *qc) {
    fprintf(q, "H %u %u\n", (unsigned)tk, arith ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)tc_check_truth_rule(tk, arith));
    ++*qc;
}

static void q_eq(FILE *q, FILE *a, struct TcEqIn in, size_t *qc) {
    fprintf(q, "E %u %u %u %u %u %u %u %u %u %u %u\n",
            (unsigned)in.a_kind, (unsigned)in.b_kind,
            in.a_arith ? 1U : 0U, in.b_arith ? 1U : 0U,
            in.a_has_pointee ? 1U : 0U, in.b_has_pointee ? 1U : 0U,
            in.pointees_equal ? 1U : 0U,
            in.a_pointee_void ? 1U : 0U, in.b_pointee_void ? 1U : 0U,
            in.a_pointee_func ? 1U : 0U, in.b_pointee_func ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)tc_check_equality_rule(in));
    ++*qc;
}

static void q_switch(FILE *q, FILE *a, const struct TcSwitchCase *prior, size_t n,
                     struct TcSwitchCase cur, size_t *qc) {
    fprintf(q, "X %zu", n);
    for (size_t i = 0U; i < n; ++i) {
        fprintf(q, " %u %u %" PRIu64, prior[i].is_default ? 1U : 0U,
                prior[i].valid_value ? 1U : 0U, (uint64_t)prior[i].value);
    }
    fprintf(q, " %u %u %" PRIu64 "\n", cur.is_default ? 1U : 0U,
            cur.valid_value ? 1U : 0U, (uint64_t)cur.value);
    fprintf(a, "%u\n", tc_check_switch_dup((sc_slice_c_struct_TcSwitchCase){ .ptr = prior, .len = n }, cur) ? 1U : 0U);
    ++*qc;
}

static void q_nesting(FILE *q, FILE *a, uint32_t d, uint32_t lim, size_t *qc) {
    fprintf(q, "Z %" PRIu32 " %" PRIu32 "\n", d, lim);
    fprintf(a, "%u\n", tc_check_nesting_depth(d, lim) ? 1U : 0U);
    ++*qc;
}

static void q_array_fit(FILE *q, FILE *a, uint64_t len, uint64_t elem_bytes, size_t *qc) {
    fprintf(q, "A %" PRIu64 " %" PRIu64 "\n", len, elem_bytes);
    fprintf(a, "%u\n", tc_array_bytes_fit(len, elem_bytes) ? 1U : 0U);
    ++*qc;
}

static void q_grow(FILE *q, FILE *a, size_t count, size_t cap, size_t init_cap,
                   size_t elem_size, size_t *qc) {
    struct TcGrowPlan g = tc_plan_grow(count, cap, init_cap, elem_size);
    fprintf(q, "G %zu %zu %zu %zu\n", count, cap, init_cap, elem_size);
    fprintf(a, "%u %zu %zu\n", g.ok ? 1U : 0U, g.new_cap, g.bytes);
    ++*qc;
}

static unsigned tq_bits(struct TcQuals q) {
    return (q.is_const ? 1U : 0U) | (q.is_volatile ? 2U : 0U) | (q.is_restrict ? 4U : 0U);
}

static void emit_type_desc(FILE *f, struct TcTypeDesc d) {
    fprintf(f, "%u %u %u %u %u %u %u %u %u %u %u",
            (unsigned)d.kind, (unsigned)d.prim,
            (unsigned)d.inner_kind, (unsigned)d.inner_prim,
            tq_bits(d.quals), tq_bits(d.inner_quals),
            d.is_owned ? 1U : 0U, d.is_nullable ? 1U : 0U,
            d.is_noescape ? 1U : 0U, d.is_static_lt ? 1U : 0U,
            d.has_inner ? 1U : 0U);
}

static void emit_assign_in(FILE *f, struct TcAssignIn in) {
    emit_type_desc(f, in.dst);
    fputc(' ', f);
    emit_type_desc(f, in.src);
    fprintf(f, " %u %u %u %u",
            in.types_equal ? 1U : 0U, in.inner_equal ? 1U : 0U,
            in.ignore_null ? 1U : 0U, in.allow_array_decay ? 1U : 0U);
}

static void emit_lv_node(FILE *f, struct TcLvalueNode n) {
    fprintf(f, "%u %u %u %u %u %u",
            (unsigned)n.kind, n.member_is_arrow ? 1U : 0U,
            n.index_base_is_array ? 1U : 0U, n.index_has_crt_argc ? 1U : 0U,
            n.index_is_cstr_bytes ? 1U : 0U, n.init_has_type ? 1U : 0U);
}

static void emit_tag_tok(FILE *f, struct TcTagTok t) {
    fprintf(f, "%u %" PRIu32 " %" PRIu64 " %" PRIu64 " %u %u %u %u %u %u",
            (unsigned)t.kind, t.sym, t.int_val, (uint64_t)(t.float_val >= 0.0 ? t.float_val : 0.0),
            t.is_float_lit ? 1U : 0U, t.is_int_or_char_lit ? 1U : 0U,
            t.int_is_unsigned ? 1U : 0U, (unsigned)t.int_long_count,
            t.int_is_decimal ? 1U : 0U, t.float_is_f32 ? 1U : 0U);
}

static void q_atomic(FILE *q, FILE *a, enum TcTypeKind k, enum TcPrimKind p, size_t *qc) {
    fprintf(q, "a %u %u\n", (unsigned)k, (unsigned)p);
    fprintf(a, "%u\n", tc_is_atomic_scalar(k, p) ? 1U : 0U);
    ++*qc;
}

static void q_assign(FILE *q, FILE *a, struct TcAssignIn in, size_t *qc) {
    fputs("q ", q);
    emit_assign_in(q, in);
    fputc('\n', q);
    fprintf(a, "%u\n", tc_is_assignable(in) ? 1U : 0U);
    ++*qc;
}

static void q_owner_borrow(FILE *q, FILE *a, struct TcTypeDesc d, struct TcTypeDesc s, size_t *qc) {
    fputs("b ", q);
    emit_type_desc(q, d);
    fputc(' ', q);
    emit_type_desc(q, s);
    fputc('\n', q);
    fprintf(a, "%u\n", tc_owner_into_borrow(d, s) ? 1U : 0U);
    ++*qc;
}

static void q_join_ptr(FILE *q, FILE *a, struct TcJoinPtrIn in, size_t *qc) {
    struct TcJoinPtrPlan r = tc_join_pointers_plan(in);
    fputs("j ", q);
    emit_type_desc(q, in.a);
    fputc(' ', q);
    emit_type_desc(q, in.b);
    fprintf(q, " %u\n", in.inners_equal ? 1U : 0U);
    fprintf(a, "%u %u %u %u %u %u %u %u %u %u\n",
            r.ok ? 1U : 0U, r.swapped ? 1U : 0U, r.is_nullptr_arm ? 1U : 0U,
            r.is_nullable ? 1U : 0U, r.is_noescape ? 1U : 0U, r.is_static_lt ? 1U : 0U,
            r.inner_from_other ? 1U : 0U, r.lifetime_from_other ? 1U : 0U,
            r.clone_inner_quals ? 1U : 0U, tq_bits(r.new_inner_quals));
    ++*qc;
}

static void q_join_arms(FILE *q, FILE *a, struct TcJoinArmsIn in, size_t *qc) {
    struct TcJoinArmsPlan r = tc_join_arms_plan(in);
    fprintf(q, "J %u %u %u %" PRIu64 " %u %u %u %u %u %" PRIu64 " %u %u %u\n",
            (unsigned)in.a_kind, (unsigned)in.a_prim, tq_bits(in.a_quals), in.a_array_len,
            in.a_arith ? 1U : 0U, in.a_is_float ? 1U : 0U,
            (unsigned)in.b_kind, (unsigned)in.b_prim, tq_bits(in.b_quals), in.b_array_len,
            in.b_arith ? 1U : 0U, in.b_is_float ? 1U : 0U, in.array_elems_equal ? 1U : 0U);
    fprintf(a, "%u %u %u %u %" PRIu64 "\n",
            (unsigned)r.action, r.decay_a_func ? 1U : 0U, r.decay_b_func ? 1U : 0U,
            r.array_from_b ? 1U : 0U, r.array_len);
    ++*qc;
}

static void q_lv_node(FILE *q, FILE *a, struct TcLvalueNode n, size_t *qc) {
    fputs("l ", q);
    emit_lv_node(q, n);
    fputc('\n', q);
    fprintf(a, "%u\n", (unsigned)tc_classify_lvalue_node(n));
    ++*qc;
}

static void q_stored_node(FILE *q, FILE *a, struct TcLvalueNode n, size_t *qc) {
    fputs("s ", q);
    emit_lv_node(q, n);
    fputc('\n', q);
    fprintf(a, "%u\n", (unsigned)tc_classify_stored_array_node(n));
    ++*qc;
}

static void q_write_target(FILE *q, FILE *a, struct TcWriteIn in, size_t *qc) {
    fprintf(q, "w %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u\n",
            (unsigned)in.target_kind, in.target_is_const ? 1U : 0U,
            in.target_has_const_member ? 1U : 0U, in.is_lvalue ? 1U : 0U,
            in.is_ident ? 1U : 0U, in.ident_found ? 1U : 0U, in.ident_has_type ? 1U : 0U,
            (unsigned)in.ident_type_kind, in.ident_is_const ? 1U : 0U,
            in.ident_is_static_storage ? 1U : 0U, in.is_index ? 1U : 0U,
            in.index_base_is_const_slice ? 1U : 0U, in.is_member ? 1U : 0U,
            (unsigned)in.member_base_kind, in.member_is_tagged_tag ? 1U : 0U,
            in.member_is_count_locked ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)tc_check_write_target(in));
    ++*qc;
}

static void q_arr_storage(FILE *q, FILE *a, bool coa, size_t *qc) {
    fprintf(q, "r %u\n", coa ? 1U : 0U);
    fprintf(a, "%u\n", tc_check_array_storage(coa) ? 1U : 0U);
    ++*qc;
}

static void q_const_arr_owner(FILE *q, FILE *a, bool coa, enum TcTypeKind lk, bool qual,
                              bool lc, bool ld, size_t *qc) {
    fprintf(q, "o %u %u %u %u %u\n", coa ? 1U : 0U, (unsigned)lk,
            qual ? 1U : 0U, lc ? 1U : 0U, ld ? 1U : 0U);
    fprintf(a, "%u\n", tc_check_const_array_owner(coa, lk, qual, lc, ld) ? 1U : 0U);
    ++*qc;
}

static void q_arr_indir(FILE *q, FILE *a, bool own, enum TcTypeKind ek, bool ed, size_t *qc) {
    fprintf(q, "i %u %u %u\n", own ? 1U : 0U, (unsigned)ek, ed ? 1U : 0U);
    fprintf(a, "%u\n", tc_check_array_indirection(own, ek, ed) ? 1U : 0U);
    ++*qc;
}

static void q_packed(FILE *q, FILE *a, struct TcPackedFieldIn in, size_t *qc) {
    fprintf(q, "p %u %" PRIu32 " %u %u %u %u %" PRIu32 "\n",
            in.top_is_array ? 1U : 0U, in.top_align, in.any_volatile ? 1U : 0U,
            (unsigned)in.leaf_kind, (unsigned)in.leaf_prim,
            in.leaf_is_packed ? 1U : 0U, in.leaf_byte_align);
    fprintf(a, "%u\n", tc_supported_packed_field(in) ? 1U : 0U);
    ++*qc;
}

static void q_names_mutex(FILE *q, FILE *a, bool ao, bool om, bool oi, bool inf, size_t *qc) {
    fprintf(q, "x %u %u %u %u\n", ao ? 1U : 0U, om ? 1U : 0U, oi ? 1U : 0U, inf ? 1U : 0U);
    fprintf(a, "%u\n", tc_names_mutex(ao, om, oi, inf) ? 1U : 0U);
    ++*qc;
}

static void q_init_field(FILE *q, FILE *a, const struct TcFieldMeta *fs, size_t n,
                         uint32_t nm, size_t nxt, size_t *qc) {
    struct TcInitFieldOut r = tc_init_field((sc_slice_c_struct_TcFieldMeta){ fs, n }, nm, nxt);
    fprintf(q, "f %zu", n);
    for (size_t i = 0U; i < n; ++i) {
        fprintf(q, " %" PRIu32 " %u %u %u %" PRIu64, fs[i].name, fs[i].is_bitfield ? 1U : 0U,
                fs[i].is_union_variant ? 1U : 0U, fs[i].zero_invalid ? 1U : 0U, (uint64_t)fs[i].when_val);
    }
    fprintf(q, " %" PRIu32 " %zu\n", nm, nxt);
    fprintf(a, "%zu %zu\n", r.field, r.next);
    ++*qc;
}

static void q_omit_kind(FILE *q, FILE *a, enum TcTypeKind k, bool iu, bool he, uint64_t alen,
                        size_t ic, bool zi, size_t *qc) {
    fprintf(q, "k %u %u %u %" PRIu64 " %zu %u\n",
            (unsigned)k, iu ? 1U : 0U, he ? 1U : 0U, alen, ic, zi ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)tc_check_init_omission_kind(k, iu, he, alen, ic, zi));
    ++*qc;
}

static void q_find_omitted(FILE *q, FILE *a, const struct TcFieldMeta *fs, const uint8_t *cov,
                           size_t n, size_t *qc) {
    uint8_t rej[128] = {};
    REQUIRE(n <= 128U);
    size_t cnt = tc_find_omitted_fields(
        (sc_slice_c_struct_TcFieldMeta){ fs, n },
        (sc_slice_c_uint8_t){ cov, n },
        (sc_slice_uint8_t){ rej, n });
    fprintf(q, "F %zu", n);
    for (size_t i = 0U; i < n; ++i) {
        fprintf(q, " %" PRIu32 " %u %u %u", fs[i].name, fs[i].is_union_variant ? 1U : 0U,
                fs[i].zero_invalid ? 1U : 0U, (unsigned)cov[i]);
    }
    fputc('\n', q);
    fprintf(a, "%zu", cnt);
    for (size_t i = 0U; i < n; ++i) fprintf(a, " %u", (unsigned)rej[i]);
    fputc('\n', a);
    ++*qc;
}

static void q_tagged_scan(FILE *q, FILE *a, const struct TcFieldMeta *fs, size_t nf, uint32_t tby,
                          const struct TcInitItemDesc *items, size_t ni, size_t *qc) {
    struct TcTaggedScanOut r = tc_tagged_init_scan(
        (sc_slice_c_struct_TcFieldMeta){ fs, nf }, tby,
        (sc_slice_c_struct_TcInitItemDesc){ items, ni });
    fprintf(q, "v %zu", nf);
    for (size_t i = 0U; i < nf; ++i) {
        fprintf(q, " %" PRIu32 " %u %u %" PRIu64, fs[i].name, fs[i].is_union_variant ? 1U : 0U,
                fs[i].zero_invalid ? 1U : 0U, (uint64_t)fs[i].when_val);
    }
    fprintf(q, " %" PRIu32 " %zu", tby, ni);
    for (size_t i = 0U; i < ni; ++i) fprintf(q, " %zu", items[i].destination);
    fputc('\n', q);
    fprintf(a, "%u %zu %u %zu %u %zu %zu\n",
            (unsigned)r.err, r.bad_item_idx, r.has_tag_item ? 1U : 0U, r.tag_item_idx,
            r.has_variant ? 1U : 0U, r.variant_item_idx, r.variant_field_idx);
    ++*qc;
}

static void q_tagged_verify(FILE *q, FILE *a, const struct TcFieldMeta *fs, size_t nf,
                            bool hti, bool tic, int64_t tv, bool hv, size_t vfi, size_t *qc) {
    struct TcTaggedVerifyOut r = tc_tagged_init_verify(
        (sc_slice_c_struct_TcFieldMeta){ fs, nf }, hti, tic, tv, hv, vfi);
    fprintf(q, "V %zu", nf);
    for (size_t i = 0U; i < nf; ++i) {
        fprintf(q, " %" PRIu32 " %u %u %" PRIu64, fs[i].name, fs[i].is_union_variant ? 1U : 0U,
                fs[i].zero_invalid ? 1U : 0U, (uint64_t)fs[i].when_val);
    }
    fprintf(q, " %u %u %" PRIu64 " %u %zu\n", hti ? 1U : 0U, tic ? 1U : 0U,
            (uint64_t)tv, hv ? 1U : 0U, vfi);
    fprintf(a, "%u %zu\n", (unsigned)r.err, r.zero_invalid_count);
    ++*qc;
}

static void q_sym_scoped(FILE *q, FILE *a, const struct TcSymKey *ks, size_t n,
                         uint32_t nm, uint32_t tu, size_t *qc) {
    size_t idx = tc_lookup_sym_scoped((sc_slice_c_struct_TcSymKey){ ks, n }, nm, tu);
    fprintf(q, "y %zu", n);
    for (size_t i = 0U; i < n; ++i) {
        fprintf(q, " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %u %u",
                ks[i].name, ks[i].orig_name, ks[i].local_decl_name, ks[i].scope_depth,
                ks[i].tu_id, ks[i].is_tu_private ? 1U : 0U, ks[i].has_local_decl ? 1U : 0U);
    }
    fprintf(q, " %" PRIu32 " %" PRIu32 "\n", nm, tu);
    fprintf(a, "%zu\n", idx);
    ++*qc;
}

static void q_name_first(FILE *q, FILE *a, const uint32_t *ns, size_t n, uint32_t tgt, size_t *qc) {
    fprintf(q, "n %zu", n);
    for (size_t i = 0U; i < n; ++i) fprintf(q, " %" PRIu32, ns[i]);
    fprintf(q, " %" PRIu32 "\n", tgt);
    fprintf(a, "%zu\n", tc_lookup_name_first((sc_slice_c_uint32_t){ ns, n }, tgt));
    ++*qc;
}

static void q_struct_idx(FILE *q, FILE *a, const uint32_t *ns, size_t n,
                         bool hm, uint32_t mn, bool hg, uint32_t gn, uint32_t tgt, size_t *qc) {
    fprintf(q, "u %zu", n);
    for (size_t i = 0U; i < n; ++i) fprintf(q, " %" PRIu32, ns[i]);
    fprintf(q, " %u %" PRIu32 " %u %" PRIu32 " %" PRIu32 "\n",
            hm ? 1U : 0U, mn, hg ? 1U : 0U, gn, tgt);
    fprintf(a, "%zu\n", tc_lookup_struct_idx((sc_slice_c_uint32_t){ ns, n }, hm, mn, hg, gn, tgt));
    ++*qc;
}

static void q_enum_val(FILE *q, FILE *a, const struct TcEnumVarKey *vs, size_t n,
                       uint32_t tgt, size_t *qc) {
    struct TcEnumValOut r = tc_lookup_enum_val((sc_slice_c_struct_TcEnumVarKey){ vs, n }, tgt);
    fprintf(q, "e %zu", n);
    for (size_t i = 0U; i < n; ++i) fprintf(q, " %" PRIu32 " %" PRIu64, vs[i].name, (uint64_t)vs[i].value);
    fprintf(q, " %" PRIu32 "\n", tgt);
    fprintf(a, "%u %" PRIu64 "\n", r.found ? 1U : 0U, (uint64_t)r.value);
    ++*qc;
}

static void q_earlier_global(FILE *q, FILE *a, const struct TcGlobalKey *gs, size_t n,
                             uint32_t nm, uint32_t tu, size_t *qc) {
    fprintf(q, "g %zu", n);
    for (size_t i = 0U; i < n; ++i) {
        fprintf(q, " %" PRIu32 " %" PRIu32 " %u %u", gs[i].name, gs[i].tu_id,
                gs[i].is_global ? 1U : 0U, gs[i].is_static ? 1U : 0U);
    }
    fprintf(q, " %" PRIu32 " %" PRIu32 "\n", nm, tu);
    fprintf(a, "%zu\n", tc_lookup_earlier_global((sc_slice_c_struct_TcGlobalKey){ gs, n }, nm, tu));
    ++*qc;
}

static void q_same_tag_toks(FILE *q, FILE *a, bool is_s, bool ap, bool bp,
                            const struct TcTagTok *ta, size_t na,
                            const struct TcTagTok *tb, size_t nb, size_t *qc) {
    fprintf(q, "h %u %u %u %zu", is_s ? 1U : 0U, ap ? 1U : 0U, bp ? 1U : 0U, na);
    for (size_t i = 0U; i < na; ++i) { fputc(' ', q); emit_tag_tok(q, ta[i]); }
    fprintf(q, " %zu", nb);
    for (size_t i = 0U; i < nb; ++i) { fputc(' ', q); emit_tag_tok(q, tb[i]); }
    fputc('\n', q);
    fprintf(a, "%u\n", tc_same_tag_tokens(is_s, ap, bp,
        (sc_slice_c_struct_TcTagTok){ ta, na }, (sc_slice_c_struct_TcTagTok){ tb, nb }) ? 1U : 0U);
    ++*qc;
}

static void q_merge_tags(FILE *q, FILE *a, const struct TcTagDeclDesc *ds, size_t nd,
                         const struct TcTagTok *ts, size_t nt, size_t *qc) {
    enum TcTagMergeFlag flags[192] = {};
    REQUIRE(nd <= 192U);
    struct TcTagMergeOut r = tc_merge_tags_plan(
        (sc_slice_c_struct_TcTagDeclDesc){ ds, nd },
        (sc_slice_c_struct_TcTagTok){ ts, nt },
        (sc_slice_enum_TcTagMergeFlag){ flags, nd });
    fprintf(q, "Q %zu", nd);
    for (size_t i = 0U; i < nd; ++i) {
        fprintf(q, " %u %" PRIu32 " %" PRIu32 " %u %u %u %zu %zu",
                (unsigned)ds[i].kind, ds[i].name, ds[i].tag_input,
                ds[i].is_forward ? 1U : 0U, ds[i].is_union ? 1U : 0U,
                ds[i].is_packed ? 1U : 0U, ds[i].tok_off, ds[i].tok_len);
    }
    fprintf(q, " %zu", nt);
    for (size_t i = 0U; i < nt; ++i) { fputc(' ', q); emit_tag_tok(q, ts[i]); }
    fputc('\n', q);
    fprintf(a, "%u %zu", (unsigned)r.err, r.err_decl_idx);
    if (r.err == TC_TME_OK) {
        for (size_t i = 0U; i < nd; ++i) fprintf(a, " %u", (unsigned)flags[i]);
    }
    fputc('\n', a);
    ++*qc;
}

static void q_spawn(FILE *q, FILE *a, struct TcSpawnIn in, size_t *qc) {
    fprintf(q, "Y %u %zu %zu %u %u %u %u %u %u %u %u %u %u %u %u %u %u %zu %u %u %u\n",
            in.scoped ? 1U : 0U, in.arg_count, in.expected_params,
            in.scope_is_error ? 1U : 0U, (unsigned)in.scope_kind,
            in.scope_is_owned ? 1U : 0U, in.scope_has_inner ? 1U : 0U,
            in.scope_inner_const ? 1U : 0U, (unsigned)in.scope_inner_kind,
            in.scope_inner_is_thread_scope ? 1U : 0U, in.fn_arg_is_error ? 1U : 0U,
            (unsigned)in.fn_ty_kind, in.fn_is_foreign_or_filc ? 1U : 0U,
            in.fn_is_unsafe ? 1U : 0U, in.fn_is_variadic ? 1U : 0U,
            in.fn_needs_direct_call ? 1U : 0U, (unsigned)in.fn_requires_lock_count,
            in.fn_param_count, in.fn_has_ret ? 1U : 0U,
            (unsigned)in.fn_ret_kind, (unsigned)in.fn_ret_prim);
    fprintf(a, "%u\n", (unsigned)tc_check_spawn_call(in));
    ++*qc;
}

static void q_cell(FILE *q, FILE *a, struct TcCellIn in, size_t *qc) {
    fprintf(q, "c %zu %zu %u %u %u %u %u\n",
            in.arg_count, in.expected_params, in.has_arg0_type ? 1U : 0U,
            (unsigned)in.arg0_kind, in.arg0_has_inner ? 1U : 0U,
            (unsigned)in.arg0_inner_kind, in.arg0_inner_is_cell ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)tc_check_cell_call(in));
    ++*qc;
}

static void q_ckd(FILE *q, FILE *a, struct TcCkdIn in, size_t *qc) {
    fprintf(q, "d %zu %zu %u %u %u %u %u %u %u %u %u %u %u\n",
            in.arg_count, in.expected_params, in.any_arg_error ? 1U : 0U,
            in.arg0_has_type ? 1U : 0U, (unsigned)in.arg0_kind,
            in.arg0_has_inner ? 1U : 0U, in.arg0_inner_const ? 1U : 0U,
            (unsigned)in.arg0_inner_kind, (unsigned)in.arg0_inner_prim,
            (unsigned)in.arg1_kind, (unsigned)in.arg1_prim,
            (unsigned)in.arg2_kind, (unsigned)in.arg2_prim);
    fprintf(a, "%u\n", (unsigned)tc_check_ckd_call(in));
    ++*qc;
}

static void q_call_arity(FILE *q, FILE *a, bool v, size_t ac, size_t pc, size_t *qc) {
    fprintf(q, "z %u %zu %zu\n", v ? 1U : 0U, ac, pc);
    fprintf(a, "%u\n", (unsigned)tc_check_call_arity(v, ac, pc));
    ++*qc;
}

static void q_call_arg(FILE *q, FILE *a, struct TcCallArgIn in, size_t *qc) {
    fputs("1 ", q);
    emit_assign_in(q, in.assign);
    fprintf(q, " %u %u %u %u\n", in.projects_into_cell ? 1U : 0U,
            in.is_stored_array ? 1U : 0U, in.call_may_keep_pointer ? 1U : 0U,
            in.stdout_byte_fallback_ok ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)tc_check_call_arg(in));
    ++*qc;
}

static void q_bytes_name(FILE *q, FILE *a, const char *name, bool is_id, bool shd, size_t *qc) {
    size_t len = strlen(name);
    fprintf(q, "2 %zu", len);
    for (size_t i = 0U; i < len; ++i) fprintf(q, " %u", (unsigned)(uint8_t)name[i]);
    fprintf(q, " %u %u\n", is_id ? 1U : 0U, shd ? 1U : 0U);
    fprintf(a, "%u\n", tc_is_bytes_call_name(
        (sc_slice_c_uint8_t){ (const uint8_t *)name, len }, is_id, shd) ? 1U : 0U);
    ++*qc;
}

static void q_bytes_arg(FILE *q, FILE *a, size_t ac, bool istr, bool icrt, size_t *qc) {
    fprintf(q, "3 %zu %u %u\n", ac, istr ? 1U : 0U, icrt ? 1U : 0U);
    fprintf(a, "%u\n", tc_check_bytes_call_arg(ac, istr, icrt) ? 1U : 0U);
    ++*qc;
}

static void q_generic(FILE *q, FILE *a, const struct TcGenericAssoc *as, size_t n,
                      const uint8_t *mat, size_t *qc) {
    enum TcGenericAssocErr errs[16] = {};
    REQUIRE(n <= 16U);
    struct TcGenericPlan p = tc_select_generic_plan(
        (sc_slice_c_struct_TcGenericAssoc){ as, n },
        (sc_slice_c_uint8_t){ mat, n * n },
        (sc_slice_enum_TcGenericAssocErr){ errs, n });
    fprintf(q, "4 %zu", n);
    for (size_t i = 0U; i < n; ++i) {
        fprintf(q, " %u %u %u", as[i].is_default ? 1U : 0U,
                as[i].type_valid ? 1U : 0U, as[i].matches_control ? 1U : 0U);
    }
    for (size_t i = 0U; i < n * n; ++i) fprintf(q, " %u", (unsigned)mat[i]);
    fputc('\n', q);
    fprintf(a, "%u %u %zu", p.ok ? 1U : 0U, p.no_match ? 1U : 0U, p.selected_idx);
    for (size_t i = 0U; i < n; ++i) fprintf(a, " %u", (unsigned)errs[i]);
    fputc('\n', a);
    ++*qc;
}

/* ---- Stage 0 binary-fold oracle helper (invokes Stage 0's sc_fold_binary) - */

static ScTokKind tok_from_bop(enum TcBinOp op) {
    switch (op) {
        case TC_BOP_PLUS:    return SC_TOK_PLUS;
        case TC_BOP_MINUS:   return SC_TOK_MINUS;
        case TC_BOP_STAR:    return SC_TOK_STAR;
        case TC_BOP_SLASH:   return SC_TOK_SLASH;
        case TC_BOP_PERCENT: return SC_TOK_PERCENT;
        case TC_BOP_AMP:     return SC_TOK_AMP;
        case TC_BOP_PIPE:    return SC_TOK_PIPE;
        case TC_BOP_CARET:   return SC_TOK_CARET;
        case TC_BOP_LSHIFT:  return SC_TOK_LSHIFT;
        case TC_BOP_RSHIFT:  return SC_TOK_RSHIFT;
        case TC_BOP_EQEQ:    return SC_TOK_EQEQ;
        case TC_BOP_BANG_EQ: return SC_TOK_BANG_EQ;
        case TC_BOP_LT:      return SC_TOK_LT;
        case TC_BOP_LT_EQ:   return SC_TOK_LT_EQ;
        case TC_BOP_GT:      return SC_TOK_GT;
        case TC_BOP_GT_EQ:   return SC_TOK_GT_EQ;
        default:             return SC_TOK_EOF;
    }
}

static ScType make_scalar_sc_type(ScCType ct) {
    ScType t = {};
    if (ct.kind == SC_C_BOOL) {
        t.kind = SC_TY_PRIM;
        t.prim = SC_PRIM_BOOL;
        return t;
    }
    if (ct.bit_precise) {
        t.kind = SC_TY_BITINT;
        t.bitint.bits = ct.bits;
        t.bitint.is_unsigned = ct.is_u;
        return t;
    }
    t.kind = SC_TY_PRIM;
    if (ct.bits == 8U) t.prim = ct.is_u ? SC_PRIM_U8 : SC_PRIM_I8;
    else if (ct.bits == 16U) t.prim = ct.is_u ? SC_PRIM_U16 : SC_PRIM_I16;
    else if (ct.bits == 32U) t.prim = ct.is_u ? SC_PRIM_U32 : SC_PRIM_I32;
    else t.prim = ct.is_u ? SC_PRIM_U64 : SC_PRIM_I64;
    return t;
}

static bool stage0_fold_bin_oracle(const ScTargetInfo *target, ScDiagEngine *diag,
                                   enum TcBinOp op, uint64_t av, ScCType at,
                                   uint64_t bv, ScCType bt, ScFoldMode mode,
                                   ScConstVal *out) {
    ScSemaContext sctx = { .target = target, .diag = diag };
    ScTypeChecker tc = { .ctx = &sctx };
    ScType ta = make_scalar_sc_type(at);
    ScType tb = make_scalar_sc_type(bt);
    ScExpr ea = { .kind = SC_EXPR_INT, .ty = &ta, .int_lit = { .val = av, .is_unsigned = at.is_u } };
    ScExpr eb = { .kind = SC_EXPR_INT, .ty = &tb, .int_lit = { .val = bv, .is_unsigned = bt.is_u } };
    ScExpr bin = { .kind = SC_EXPR_BINARY, .binary = { .op = tok_from_bop(op), .lhs = &ea, .rhs = &eb } };
    return sc_fold_binary(&tc, &bin, mode, out);
}

static bool stage0_fold_un_oracle(const ScTargetInfo *target, ScDiagEngine *diag,
                                  enum TcUnaryOp op, uint64_t xv, ScCType xt,
                                  ScFoldMode mode, ScConstVal *out) {
    ScSemaContext sctx = { .target = target, .diag = diag };
    ScTypeChecker tc = { .ctx = &sctx };
    ScType tx = make_scalar_sc_type(xt);
    ScExpr ex = { .kind = SC_EXPR_INT, .ty = &tx, .int_lit = { .val = xv, .is_unsigned = xt.is_u } };
    ScTokKind tok = op == TC_UOP_PLUS ? SC_TOK_PLUS
                  : op == TC_UOP_MINUS ? SC_TOK_MINUS
                  : op == TC_UOP_TILDE ? SC_TOK_TILDE : SC_TOK_BANG;
    ScExpr un = { .kind = SC_EXPR_UNARY, .unary = { .op = tok, .operand = &ex } };
    return sc_fold_impl(&tc, &un, mode, out);
}

/* ---- End-to-end sc_typecheck differential runner (in-place Outcome) ----- */

typedef bool (*TypeckRunFn)(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                            const ScTargetInfo *target, ScTranslationUnit *tu,
                            ScSemaContext *out_ctx);

/* Caller-owned outcome struct initialized strictly in place for musl Fil-C safety. */
typedef struct TypeckOutcome {
    bool ok;
    uint32_t error_count;
    uint32_t warning_count;
    char *diag_bytes;
    size_t diag_len;
    ScArena arena;
    ScSourceManager srcmgr;
    ScInterner intern;
    ScTokenVec tokens;
    ScTranslationUnit tu;
    ScSemaContext ctx;
    bool has_ctx;
} TypeckOutcome;

static void typeck_outcome_free(TypeckOutcome *o) {
    if (o->has_ctx) sc_sema_destroy(&o->ctx);
    free(o->diag_bytes);
    sc_tokvec_destroy(&o->tokens);
    sc_srcmgr_destroy(&o->srcmgr);
    sc_intern_destroy(&o->intern);
    sc_arena_destroy(&o->arena);
}

static void run_typeck_prog(TypeckRunFn fn, const char *src, const ScTargetInfo *target,
                            bool multi_tu, const char *mod_id, TypeckOutcome *o) {
    *o = (TypeckOutcome){};
    sc_arena_init(&o->arena, 32768);
    sc_srcmgr_init(&o->srcmgr);
    sc_intern_init(&o->intern, &o->arena, 256);
    sc_tokvec_init(&o->tokens);

    FILE *fp = open_memstream(&o->diag_bytes, &o->diag_len);
    REQUIRE(fp != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &o->srcmgr, fp);

    ScFileId fid = sc_srcmgr_add_buffer(&o->srcmgr, "typeck_diff.sc", src, strlen(src));
    bool lex_ok = sc_lex_file(&o->srcmgr, &o->intern, &diag, fid, &o->tokens);
    REQUIRE(lex_ok);
    bool parse_ok = sc_parse(&o->arena, &o->intern, &diag, &o->tokens, &o->tu);
    REQUIRE(parse_ok);

    if (multi_tu) {
        o->tu.tu_count = 2U;
        for (size_t i = 0U; i < o->tu.decl_count; ++i) {
            o->tu.decls[i]->tu_id = (uint32_t)(i % 2U);
        }
        if (mod_id != nullptr) {
            const char **mids = sc_arena_alloc_array(&o->arena, const char *, 2U);
            mids[0] = mod_id;
            mids[1] = "pkg/sub_mod\x01\xfe";
            o->tu.module_ids = mids;
        }
    }

    o->ok = fn(&o->arena, &o->intern, &diag, target, &o->tu, &o->ctx);
    o->has_ctx = true;
    o->error_count = diag.error_count;
    o->warning_count = diag.warning_count;
    REQUIRE(fclose(fp) == 0);
}

static void compare_typeck_prog(const char *src, const ScTargetInfo *target,
                                bool multi_tu, const char *mod_id, size_t *cmp) {
    TypeckOutcome a, b;
    run_typeck_prog(stage0_typecheck, src, target, multi_tu, mod_id, &a);
    run_typeck_prog(sc_typecheck, src, target, multi_tu, mod_id, &b);

    REQUIRE(a.ok == b.ok);
    REQUIRE(a.error_count == b.error_count);
    REQUIRE(a.warning_count == b.warning_count);
    REQUIRE(a.diag_len == b.diag_len);
    if (a.diag_len > 0U) {
        REQUIRE(memcmp(a.diag_bytes, b.diag_bytes, a.diag_len) == 0);
    }
    REQUIRE(a.ctx.struct_count == b.ctx.struct_count);
    REQUIRE(a.ctx.enum_count == b.ctx.enum_count);
    REQUIRE(a.ctx.glue_count == b.ctx.glue_count);
    REQUIRE((a.ctx.static_slice != nullptr) == (b.ctx.static_slice != nullptr));
    REQUIRE(a.tu.decl_count == b.tu.decl_count);
    for (size_t i = 0U; i < a.tu.decl_count; ++i) {
        const ScDecl *da = a.tu.decls[i], *db = b.tu.decls[i];
        REQUIRE(da->kind == db->kind);
        REQUIRE(strcmp(sc_intern_str(&a.intern, da->name), sc_intern_str(&b.intern, db->name)) == 0);
        if (da->emitted_name != SC_SYM_NONE) {
            REQUIRE(db->emitted_name != SC_SYM_NONE);
            REQUIRE(strcmp(sc_intern_str(&a.intern, da->emitted_name),
                           sc_intern_str(&b.intern, db->emitted_name)) == 0);
        } else {
            REQUIRE(db->emitted_name == SC_SYM_NONE);
        }
    }
    typeck_outcome_free(&a);
    typeck_outcome_free(&b);
    ++*cmp;
}

/* ---- Main qualification driver ------------------------------------------ */

void selfhost_typeck_cases(FILE *queries, FILE *answers, TypeckCounts *out) {
    size_t families = 0U, cmp = 0U, faults = 0U, qc = 0U;
    ScTargetInfo lp64_val = {}, llp64_val = {};
    REQUIRE(sc_target_parse("x86_64-linux-gnu", &lp64_val));
    REQUIRE(sc_target_parse("x86_64-windows-msvc", &llp64_val));
    const ScTargetInfo *lp64 = &lp64_val;
    const ScTargetInfo *llp64 = &llp64_val;

    ScArena arena = {};
    ScSourceManager srcmgr = {};
    ScInterner intern = {};
    sc_arena_init(&arena, 32768);
    sc_srcmgr_init(&srcmgr);
    sc_intern_init(&intern, &arena, 256);
    char *diag_buf = nullptr;
    size_t diag_len = 0U;
    FILE *diag_fp = open_memstream(&diag_buf, &diag_len);
    REQUIRE(diag_fp != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, diag_fp);

    /* ==== Family 1: Multi-TU symbol mangling (4 ckd_* replacement sites) ==== */
    ++families;
    {
        /* Overflow guards near SIZE_MAX / 2 and SIZE_MAX. */
        const size_t half_ok = (SIZE_MAX - 13U) / 2U;
        const struct { size_t m, r; bool ok; } mod_lens[] = {
            { 0U, 0U, true },
            { 1U, 1U, true },
            { 12U, 300U, true },
            { half_ok, 0U, true },
            { 0U, half_ok, true },
            { half_ok, 1U, false },
            { half_ok + 1U, 0U, false },
            { SIZE_MAX, 0U, false },
            { SIZE_MAX, 1U, false },
            { SIZE_MAX / 2U, SIZE_MAX / 2U, false },
        };
        for (size_t i = 0U; i < sizeof mod_lens / sizeof *mod_lens; ++i) {
            struct TcLenPlan lp = tc_mangle_mod_len(mod_lens[i].m, mod_lens[i].r);
            REQUIRE(lp.ok == mod_lens[i].ok);
            if (lp.ok) REQUIRE(lp.len == (mod_lens[i].m + mod_lens[i].r) * 2U + 12U);
            q_mangle_mod_len(queries, answers, mod_lens[i].m, mod_lens[i].r, &qc);
            ++cmp;
        }

        const struct { uint32_t tu; size_t r; bool ok; size_t digits; } tu_lens[] = {
            { 0U, 0U, true, 1U },
            { 9U, 5U, true, 1U },
            { 10U, 5U, true, 2U },
            { 99U, 300U, true, 2U },
            { 4294967295U, 10U, true, 10U },
            { 0U, SIZE_MAX - 10U, true, 1U },
            { 0U, SIZE_MAX - 9U, false, 1U },
            { 4294967295U, SIZE_MAX - 19U, true, 10U },
            { 4294967295U, SIZE_MAX - 18U, false, 10U },
            { 1U, SIZE_MAX, false, 1U },
        };
        for (size_t i = 0U; i < sizeof tu_lens / sizeof *tu_lens; ++i) {
            struct TcLenPlan lp = tc_mangle_tu_len(tu_lens[i].tu, tu_lens[i].r);
            REQUIRE(lp.ok == tu_lens[i].ok);
            if (lp.ok) REQUIRE(lp.len == 8U + tu_lens[i].digits + tu_lens[i].r);
            q_mangle_tu_len(queries, answers, tu_lens[i].tu, tu_lens[i].r, &qc);
            ++cmp;
        }

        /* Direct differential vs Stage 0 sc_mangle_tu_sym (both __sc_tu and msc11_tu_). */
        char long_name[301];
        memset(long_name, 'z', 300);
        long_name[300] = '\0';
        const char *raws[] = { "", "x", "helper_fn", "\x01\x09\x0a\x7f\x80\xfe\xff", long_name };
        const char *mods[] = { "", "a", "pkg/core", "\x01\x0f\x10\xab\xff" };
        const uint32_t tids[] = { 0U, 1U, 9U, 10U, 42U, 100000U, UINT32_MAX };

        ScSemaContext sctx = { .arena = &arena, .intern = &intern, .diag = &diag };
        for (size_t ri = 0U; ri < sizeof raws / sizeof *raws; ++ri) {
            const char *raw = raws[ri];
            size_t rlen = strlen(raw);
            ScSymId sym = sc_intern_n(&intern, raw, rlen);

            /* TU-id mangling */
            for (size_t ti = 0U; ti < sizeof tids / sizeof *tids; ++ti) {
                ScTranslationUnit tu = {};
                ScDecl d = { .name = sym, .tu_id = tids[ti] };
                ScSymId s0 = sc_mangle_tu_sym(&sctx, &tu, &d);
                const char *s0_str = sc_intern_str(&intern, s0);
                size_t s0_len = sc_intern_len(&intern, s0);

                struct TcLenPlan lp = tc_mangle_tu_len(tids[ti], rlen);
                REQUIRE(lp.ok && lp.len == s0_len);
                uint8_t buf[512] = {};
                size_t w = tc_format_mangle_tu(
                    tids[ti],
                    (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)raw, .len = rlen },
                    (sc_slice_uint8_t){ .ptr = buf, .len = lp.len });
                REQUIRE(w == s0_len && memcmp(buf, s0_str, w) == 0);
                if (rlen <= 64U) q_mangle_tu_fmt(queries, answers, tids[ti], (const uint8_t *)raw, rlen, &qc);
                ++cmp;
            }

            /* Module-id mangling */
            for (size_t mi = 0U; mi < sizeof mods / sizeof *mods; ++mi) {
                const char *mod = mods[mi];
                size_t mlen = strlen(mod);
                const char *mod_arr[1] = { mod };
                ScTranslationUnit tu = { .module_ids = mod_arr };
                ScDecl d = { .name = sym, .tu_id = 0U };
                ScSymId s0 = sc_mangle_tu_sym(&sctx, &tu, &d);
                const char *s0_str = sc_intern_str(&intern, s0);
                size_t s0_len = sc_intern_len(&intern, s0);

                struct TcLenPlan lp = tc_mangle_mod_len(mlen, rlen);
                REQUIRE(lp.ok && lp.len == s0_len);
                uint8_t buf[1024] = {};
                size_t w = tc_format_mangle_mod(
                    (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)mod, .len = mlen },
                    (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)raw, .len = rlen },
                    (sc_slice_uint8_t){ .ptr = buf, .len = lp.len });
                REQUIRE(w == s0_len && memcmp(buf, s0_str, w) == 0);
                if (rlen <= 64U) {
                    q_mangle_mod_fmt(queries, answers, (const uint8_t *)mod, mlen,
                                     (const uint8_t *)raw, rlen, &qc);
                }
                ++cmp;
            }
        }
    }

    /* ==== Family 2: Constant-expression integer folding (3 ckd_* sites) ==== */
    ++families;
    {
        for (unsigned m = 0U; m <= 3U; ++m) {
            REQUIRE(sc_fold_strict((ScFoldMode)m) == tc_fold_strict((enum TcFoldMode)m));
            q_fold_strict(queries, answers, (enum TcFoldMode)m, &qc);
            ++cmp;
        }

        const ScCType scalars[] = {
            { SC_C_BOOL, 1U, true, false },
            { SC_C_INT, 1U, false, true },   /* signed _BitInt(1) */
            { SC_C_INT, 1U, true, true },    /* unsigned _BitInt(1) */
            { SC_C_INT, 5U, false, true },   /* signed _BitInt(5) */
            { SC_C_INT, 5U, true, true },    /* unsigned _BitInt(5) */
            { SC_C_INT, 8U, false, false },
            { SC_C_INT, 8U, true, false },
            { SC_C_INT, 17U, false, true },
            { SC_C_INT, 32U, false, false },
            { SC_C_INT, 32U, true, false },
            { SC_C_INT, 63U, false, true },
            { SC_C_INT, 64U, false, false },
            { SC_C_INT, 64U, true, false },
        };
        const uint64_t sample_vals[] = {
            0ULL, 1ULL, 2ULL, 15ULL, 16ULL, 127ULL, 128ULL, 255ULL,
            (uint64_t)(int64_t)INT32_MAX, (uint64_t)(int64_t)INT32_MIN,
            UINT32_MAX, (uint64_t)INT64_MAX, (uint64_t)INT64_MIN, UINT64_MAX,
        };
        for (size_t si = 0U; si < sizeof scalars / sizeof *scalars; ++si) {
            struct TcScalar ts = to_tc_scalar(scalars[si]);
            for (size_t vi = 0U; vi < sizeof sample_vals / sizeof *sample_vals; ++vi) {
                uint64_t v = sample_vals[vi];
                uint64_t r0 = sc_fold_reduce(v, scalars[si]);
                uint64_t r1 = tc_fold_reduce(v, ts);
                REQUIRE(r0 == r1);
                bool m0 = sc_fold_is_min(r0, scalars[si]);
                bool m1 = tc_fold_is_min(r1, ts);
                REQUIRE(m0 == m1);
                if (vi % 3U == 0U) {
                    q_fold_reduce(queries, answers, v, ts, &qc);
                    q_fold_is_min(queries, answers, r1, ts, &qc);
                }
                ++cmp;
            }
        }
        /* Zero-width safety check (tc_fold_reduce/is_min must not UB on bits==0). */
        struct TcScalar zero_s = { .kind = TC_C_INT, .bits = 0U, .is_u = false };
        REQUIRE(tc_fold_reduce(42ULL, zero_s) == 42ULL);
        REQUIRE(!tc_fold_is_min(0ULL, zero_s));
        q_fold_reduce(queries, answers, 42ULL, zero_s, &qc);
        q_fold_is_min(queries, answers, 0ULL, zero_s, &qc);
        ++cmp;

        /* Narrowing matrix */
        const struct { uint64_t fv; ScCType ft; ScCType tt; } narrow_cases[] = {
            { (uint64_t)(int64_t)-1,    { SC_C_INT, 32U, false, false }, { SC_C_INT, 8U, true, false } },
            { (uint64_t)(int64_t)-128,  { SC_C_INT, 32U, false, false }, { SC_C_INT, 8U, true, false } },
            { (uint64_t)(int64_t)-129,  { SC_C_INT, 32U, false, false }, { SC_C_INT, 8U, true, false } },
            { 255ULL,                   { SC_C_INT, 32U, true, false },  { SC_C_INT, 8U, false, false } },
            { 127ULL,                   { SC_C_INT, 32U, true, false },  { SC_C_INT, 8U, false, false } },
            { 128ULL,                   { SC_C_INT, 32U, false, false }, { SC_C_INT, 8U, false, false } },
            { 300ULL,                   { SC_C_INT, 32U, false, false }, { SC_C_BOOL, 1U, true, false } },
            { 0x1FFFULL,                { SC_C_INT, 16U, false, true },  { SC_C_INT, 12U, false, true } },
            { (uint64_t)(int64_t)-2048, { SC_C_INT, 16U, false, true },  { SC_C_INT, 12U, false, true } },
        };
        for (size_t i = 0U; i < sizeof narrow_cases / sizeof *narrow_cases; ++i) {
            ScConstVal from0 = { sc_fold_reduce(narrow_cases[i].fv, narrow_cases[i].ft), narrow_cases[i].ft };
            ScConstVal to0 = sc_fold_conv(from0, narrow_cases[i].tt);
            bool n0 = sc_fold_narrows(from0, to0);
            struct TcIntVal from1 = { from0.v, to_tc_scalar(from0.t) };
            struct TcIntVal to1 = { to0.v, to_tc_scalar(to0.t) };
            bool n1 = tc_fold_narrows_int(from1, to1);
            REQUIRE(n0 == n1);
            q_fold_narrows(queries, answers, from1, to1, &qc);
            ++cmp;
        }

        /* Unary folding matrix across all 4 modes */
        const ScCType i32_t = { SC_C_INT, 32U, false, false };
        const ScCType u32_t = { SC_C_INT, 32U, true, false };
        const ScCType i64_t = { SC_C_INT, 64U, false, false };
        const ScCType u64_t = { SC_C_INT, 64U, true, false };
        const ScCType bi1_t = { SC_C_INT, 1U, false, true };
        const ScCType bi5_t = { SC_C_INT, 5U, false, true };
        const struct { enum TcUnaryOp op; uint64_t v; ScCType t; } unary_cases[] = {
            { TC_UOP_PLUS,  42ULL, i32_t },
            { TC_UOP_MINUS, 42ULL, i32_t },
            { TC_UOP_MINUS, (uint64_t)(int64_t)INT32_MIN, i32_t },
            { TC_UOP_MINUS, (uint64_t)INT64_MIN, i64_t },
            { TC_UOP_MINUS, 0ULL, u64_t },
            { TC_UOP_MINUS, 1ULL, u64_t },
            { TC_UOP_MINUS, UINT64_MAX, bi1_t },
            { TC_UOP_MINUS, (uint64_t)(int64_t)-16, bi5_t },
            { TC_UOP_TILDE, 0ULL, i32_t },
            { TC_UOP_TILDE, 0ULL, u64_t },
            { TC_UOP_BANG,  0ULL, i32_t },
            { TC_UOP_BANG,  7ULL, i64_t },
        };
        for (size_t i = 0U; i < sizeof unary_cases / sizeof *unary_cases; ++i) {
            ScCType prom = sc_ctype_promote(sc_fold_type(unary_cases[i].t));
            for (unsigned m = 0U; m <= 3U; ++m) {
                ScConstVal s0 = {};
                bool ok0 = stage0_fold_un_oracle(lp64, &diag, unary_cases[i].op,
                                                 unary_cases[i].v, unary_cases[i].t,
                                                 (ScFoldMode)m, &s0);
                struct TcIntVal x = { tc_fold_reduce(unary_cases[i].v, to_tc_scalar(unary_cases[i].t)),
                                      to_tc_scalar(unary_cases[i].t) };
                struct TcFoldOut r1 = tc_fold_unary_int(unary_cases[i].op, x, to_tc_scalar(prom),
                                                        (enum TcFoldMode)m);
                REQUIRE(ok0 == r1.ok);
                if (ok0) {
                    REQUIRE(s0.v == r1.val.v && (unsigned)s0.t.kind == (unsigned)r1.val.t.kind &&
                            s0.t.bits == r1.val.t.bits && s0.t.is_u == r1.val.t.is_u);
                }
                q_fold_unary(queries, answers, unary_cases[i].op, x, to_tc_scalar(prom),
                             (enum TcFoldMode)m, &qc);
                ++cmp;
            }
        }

        /* Binary folding matrix across all 4 modes */
        const struct { enum TcBinOp op; uint64_t a; ScCType at; uint64_t b; ScCType bt; } bin_cases[] = {
            /* Signed 64-bit overflow extremes */
            { TC_BOP_PLUS,  (uint64_t)INT64_MAX, i64_t, 1ULL, i64_t },
            { TC_BOP_PLUS,  (uint64_t)INT64_MIN, i64_t, (uint64_t)(int64_t)-1, i64_t },
            { TC_BOP_PLUS,  (uint64_t)INT64_MAX, i64_t, (uint64_t)INT64_MIN, i64_t },
            { TC_BOP_MINUS, (uint64_t)INT64_MIN, i64_t, 1ULL, i64_t },
            { TC_BOP_MINUS, 0ULL, i64_t, (uint64_t)INT64_MIN, i64_t },
            { TC_BOP_MINUS, (uint64_t)(int64_t)-1, i64_t, (uint64_t)INT64_MIN, i64_t },
            { TC_BOP_MINUS, (uint64_t)INT64_MAX, i64_t, (uint64_t)(int64_t)-1, i64_t },
            { TC_BOP_STAR,  (uint64_t)INT64_MIN, i64_t, (uint64_t)(int64_t)-1, i64_t },
            { TC_BOP_STAR,  (uint64_t)INT64_MIN, i64_t, 2ULL, i64_t },
            { TC_BOP_STAR,  (uint64_t)INT64_MIN, i64_t, 1ULL, i64_t },
            { TC_BOP_STAR,  (uint64_t)INT64_MIN, i64_t, 0ULL, i64_t },
            { TC_BOP_STAR,  0ULL, i64_t, (uint64_t)INT64_MIN, i64_t },
            { TC_BOP_STAR,  (uint64_t)(int64_t)-(1LL << 31), i64_t, 1ULL << 32, i64_t },
            { TC_BOP_STAR,  1ULL << 31, i64_t, 1ULL << 32, i64_t },
            /* Narrower signed types (32-bit & _BitInt(5)) */
            { TC_BOP_PLUS,  (uint64_t)INT32_MAX, i32_t, 1ULL, i32_t },
            { TC_BOP_MINUS, (uint64_t)(int64_t)INT32_MIN, i32_t, 1ULL, i32_t },
            { TC_BOP_STAR,  (uint64_t)(int64_t)INT32_MIN, i32_t, (uint64_t)(int64_t)-1, i32_t },
            { TC_BOP_PLUS,  15ULL, bi5_t, 1ULL, bi5_t },
            { TC_BOP_PLUS,  14ULL, bi5_t, 1ULL, bi5_t },
            /* Unsigned wraparound */
            { TC_BOP_PLUS,  UINT64_MAX, u64_t, 1ULL, u64_t },
            { TC_BOP_MINUS, 0ULL, u64_t, 1ULL, u64_t },
            { TC_BOP_STAR,  UINT32_MAX, u32_t, UINT32_MAX, u32_t },
            /* Division & modulo */
            { TC_BOP_SLASH,   10ULL, i32_t, 0ULL, i32_t },
            { TC_BOP_PERCENT, 10ULL, i32_t, 0ULL, i32_t },
            { TC_BOP_SLASH,   (uint64_t)INT64_MIN, i64_t, (uint64_t)(int64_t)-1, i64_t },
            { TC_BOP_PERCENT, (uint64_t)INT64_MIN, i64_t, (uint64_t)(int64_t)-1, i64_t },
            { TC_BOP_SLASH,   (uint64_t)(int64_t)INT32_MIN, i32_t, (uint64_t)(int64_t)-1, i32_t },
            { TC_BOP_PERCENT, (uint64_t)(int64_t)INT32_MIN, i32_t, (uint64_t)(int64_t)-1, i32_t },
            { TC_BOP_SLASH,   (uint64_t)(int64_t)-7, i32_t, 2ULL, i32_t },
            { TC_BOP_PERCENT, (uint64_t)(int64_t)-7, i32_t, 2ULL, i32_t },
            { TC_BOP_SLASH,   (uint64_t)(int64_t)-7, i32_t, (uint64_t)(int64_t)-2, i32_t },
            { TC_BOP_PERCENT, (uint64_t)(int64_t)-7, i32_t, (uint64_t)(int64_t)-2, i32_t },
            { TC_BOP_SLASH,   7ULL, i32_t, (uint64_t)(int64_t)-2, i32_t },
            { TC_BOP_PERCENT, 7ULL, i32_t, (uint64_t)(int64_t)-2, i32_t },
            { TC_BOP_SLASH,   UINT64_MAX, u64_t, 3ULL, u64_t },
            { TC_BOP_PERCENT, UINT64_MAX, u64_t, 3ULL, u64_t },
            /* Shifts */
            { TC_BOP_LSHIFT, 1ULL, i32_t, (uint64_t)(int64_t)-1, i32_t },
            { TC_BOP_LSHIFT, 1ULL, i32_t, 32ULL, i32_t },
            { TC_BOP_LSHIFT, 1ULL, i32_t, 31ULL, i32_t },
            { TC_BOP_LSHIFT, 1ULL, i32_t, 30ULL, i32_t },
            { TC_BOP_LSHIFT, (uint64_t)(int64_t)-1, i32_t, 1ULL, i32_t },
            { TC_BOP_LSHIFT, 1ULL, u64_t, 63ULL, i32_t },
            { TC_BOP_LSHIFT, 1ULL, u64_t, 64ULL, i32_t },
            { TC_BOP_RSHIFT, (uint64_t)(int64_t)-8, i32_t, 1ULL, i32_t },
            { TC_BOP_RSHIFT, (uint64_t)INT64_MIN, i64_t, 63ULL, i32_t },
            { TC_BOP_RSHIFT, (uint64_t)INT64_MIN, u64_t, 63ULL, i32_t },
            { TC_BOP_RSHIFT, 1ULL, i32_t, (uint64_t)(int64_t)-1, i32_t },
            /* Bitwise & comparisons */
            { TC_BOP_AMP,     0xFF00ULL, u32_t, 0x0FF0ULL, u32_t },
            { TC_BOP_PIPE,    0xFF00ULL, u32_t, 0x00FFULL, u32_t },
            { TC_BOP_CARET,   0xAAAAULL, u32_t, 0x5555ULL, u32_t },
            { TC_BOP_LT,      (uint64_t)(int64_t)-1, i32_t, 1ULL, i32_t },
            { TC_BOP_LT,      UINT64_MAX, u64_t, 1ULL, u64_t },
            { TC_BOP_EQEQ,    (uint64_t)INT64_MIN, i64_t, (uint64_t)INT64_MIN, i64_t },
            { TC_BOP_BANG_EQ, 5ULL, i32_t, 6ULL, i32_t },
            { TC_BOP_LT_EQ,   5ULL, i32_t, 5ULL, i32_t },
            { TC_BOP_GT,      (uint64_t)INT64_MAX, i64_t, (uint64_t)INT64_MIN, i64_t },
            { TC_BOP_GT_EQ,   (uint64_t)(int64_t)-5, i32_t, (uint64_t)(int64_t)-5, i32_t },
        };
        for (size_t i = 0U; i < sizeof bin_cases / sizeof *bin_cases; ++i) {
            bool is_shift = bin_cases[i].op == TC_BOP_LSHIFT || bin_cases[i].op == TC_BOP_RSHIFT;
            ScCType tty = is_shift
                ? sc_ctype_promote(sc_fold_type(bin_cases[i].at))
                : sc_ctype_common(sc_fold_type(bin_cases[i].at), sc_fold_type(bin_cases[i].bt));
            for (unsigned m = 0U; m <= 3U; ++m) {
                ScConstVal s0 = {};
                bool ok0 = stage0_fold_bin_oracle(lp64, &diag, bin_cases[i].op,
                                                  bin_cases[i].a, bin_cases[i].at,
                                                  bin_cases[i].b, bin_cases[i].bt,
                                                  (ScFoldMode)m, &s0);
                struct TcIntVal av = { tc_fold_reduce(bin_cases[i].a, to_tc_scalar(bin_cases[i].at)),
                                       to_tc_scalar(bin_cases[i].at) };
                struct TcIntVal bv = { tc_fold_reduce(bin_cases[i].b, to_tc_scalar(bin_cases[i].bt)),
                                       to_tc_scalar(bin_cases[i].bt) };
                struct TcFoldOut r1 = tc_fold_binary_int(bin_cases[i].op, av, bv,
                                                         to_tc_scalar(tty), (enum TcFoldMode)m);
                REQUIRE(ok0 == r1.ok);
                if (ok0) {
                    REQUIRE(s0.v == r1.val.v && (unsigned)s0.t.kind == (unsigned)r1.val.t.kind &&
                            s0.t.bits == r1.val.t.bits && s0.t.is_u == r1.val.t.is_u);
                }
                q_fold_binary(queries, answers, bin_cases[i].op, av, bv,
                              to_tc_scalar(tty), (enum TcFoldMode)m, &qc);
                ++cmp;
            }
        }
    }

    /* ==== Family 3: Banned unsafe libc & <stdckdint.h> prim eligibility ==== */
    ++families;
    {
        const char *names[] = {
            "gets", "strcpy", "strcat", "sprintf", "vsprintf",
            "strtok", "rand", "localtime", "strerror", "tmpnam",
            "setjmp", "longjmp", "alloca",
            "", "get", "gets_s", "strtok_r", "my_strcpy", "ALLOCA",
            "snprintf", "localtimes", "strerror_r", "malloc", "free",
        };
        for (size_t i = 0U; i < sizeof names / sizeof *names; ++i) {
            bool b0 = sc_is_banned_unsafe_libc(names[i]);
            bool b1 = tc_is_banned_unsafe_libc((sc_slice_c_uint8_t){
                .ptr = (const uint8_t *)names[i], .len = strlen(names[i]) });
            REQUIRE(b0 == b1);
            REQUIRE(b1 == (i < 13U));
            q_banned(queries, answers, names[i], &qc);
            ++cmp;
        }
        for (unsigned pk = 0U; pk <= (unsigned)SC_PRIM_F64; ++pk) {
            ScType ty = { .kind = SC_TY_PRIM, .prim = (ScPrimKind)pk };
            REQUIRE(sc_is_stdckdint_type(&ty) == tc_is_stdckdint_prim((enum TcPrimKind)pk));
            q_stdckdint(queries, answers, (enum TcPrimKind)pk, &qc);
            ++cmp;
        }
    }

    /* ==== Family 4: Bitfield type bits & declaration rules ==== */
    ++families;
    {
        const ScTargetInfo *targets[2] = { lp64, llp64 };
        for (size_t ti = 0U; ti < 2U; ++ti) {
            for (unsigned pk = 0U; pk <= (unsigned)SC_PRIM_F64; ++pk) {
                ScType ty = { .kind = SC_TY_PRIM, .prim = (ScPrimKind)pk };
                uint32_t b0 = sc_bitfield_type_bits(targets[ti], &ty);
                uint32_t pb = (uint32_t)sc_layout_prim(targets[ti], (ScPrimKind)pk).size;
                uint32_t b1 = tc_bitfield_type_bits(TC_TY_PRIM, (enum TcPrimKind)pk, 0U, pb);
                REQUIRE(b0 == b1);
                q_bf_bits(queries, answers, TC_TY_PRIM, (enum TcPrimKind)pk, 0U, pb, &qc);
                ++cmp;
            }
        }
        const uint32_t bi_widths[] = { 1U, 7U, 32U, 64U, 65U };
        for (size_t i = 0U; i < sizeof bi_widths / sizeof *bi_widths; ++i) {
            ScType ty = { .kind = SC_TY_BITINT, .bitint = { .bits = bi_widths[i] } };
            REQUIRE(sc_bitfield_type_bits(lp64, &ty) == tc_bitfield_type_bits(TC_TY_BITINT, TC_PRIM_VOID, bi_widths[i], 0U));
            q_bf_bits(queries, answers, TC_TY_BITINT, TC_PRIM_VOID, bi_widths[i], 0U, &qc);
            ++cmp;
        }
        ScType ptr_ty = { .kind = SC_TY_PTR };
        REQUIRE(sc_bitfield_type_bits(lp64, &ptr_ty) == tc_bitfield_type_bits(TC_TY_PTR, TC_PRIM_VOID, 0U, 0U));
        q_bf_bits(queries, answers, TC_TY_PTR, TC_PRIM_VOID, 0U, 0U, &qc);
        ++cmp;

        const struct { struct TcBitfieldIn in; enum TcBitfieldErr expect; } bf_cases[] = {
            { { .is_union = true, .type_bits = 32U, .width_is_const_int = true, .width = 4 }, TC_BF_UNION },
            { { .is_tagged_union = true, .type_bits = 32U, .width_is_const_int = true, .width = 4 }, TC_BF_UNION },
            { { .is_union_variant = true, .type_bits = 32U, .width_is_const_int = true, .width = 4 }, TC_BF_UNION },
            { { .is_packed = true, .type_bits = 32U, .width_is_const_int = true, .width = 4 }, TC_BF_PACKED },
            { { .type_bits = 0U, .width_is_const_int = true, .width = 4 }, TC_BF_BAD_TYPE },
            { { .type_bits = 65U, .width_is_const_int = true, .width = 4 }, TC_BF_BAD_TYPE },
            { { .type_bits = 32U, .width_is_const_int = false, .width = 4 }, TC_BF_NON_CONST },
            { { .type_bits = 32U, .width_is_const_int = true, .width = -1 }, TC_BF_BAD_WIDTH },
            { { .type_bits = 1U, .width_is_const_int = true, .width = 2 }, TC_BF_BAD_WIDTH },
            { { .type_bits = 32U, .width_is_const_int = true, .width = 33 }, TC_BF_BAD_WIDTH },
            { { .type_bits = 32U, .width_is_const_int = true, .width = 0, .has_name = true }, TC_BF_NAMED_ZERO },
            { { .type_bits = 32U, .width_is_const_int = true, .width = 0, .has_name = false }, TC_BF_OK },
            { { .type_bits = 32U, .width_is_const_int = true, .width = 4, .has_name = true, .is_owned = true }, TC_BF_OWNED },
            { { .type_bits = 1U, .width_is_const_int = true, .width = 1, .has_name = true }, TC_BF_OK },
            { { .type_bits = 64U, .width_is_const_int = true, .width = 64, .has_name = true }, TC_BF_OK },
        };
        for (size_t i = 0U; i < sizeof bf_cases / sizeof *bf_cases; ++i) {
            REQUIRE(tc_check_bitfield_decl(bf_cases[i].in) == bf_cases[i].expect);
            q_bf_decl(queries, answers, bf_cases[i].in, &qc);
            ++cmp;
        }
    }

    /* ==== Family 5: Integer literal typing across LP64 vs. LLP64 ==== */
    ++families;
    {
        const uint64_t lvals[] = {
            0ULL, 1ULL, (uint64_t)INT32_MAX, (uint64_t)INT32_MAX + 1ULL,
            UINT32_MAX, (uint64_t)UINT32_MAX + 1ULL, (uint64_t)INT64_MAX,
            (uint64_t)INT64_MAX + 1ULL, UINT64_MAX,
        };
        const ScTargetInfo *targets[2] = { lp64, llp64 };
        for (size_t ti = 0U; ti < 2U; ++ti) {
            ScType ty_i32 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
            ScType ty_u32 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_U32 };
            ScSemaContext sctx = { .arena = &arena, .target = targets[ti], .diag = &diag,
                                   .ty_i32 = &ty_i32, .ty_u32 = &ty_u32 };
            ScTypeChecker tc = { .ctx = &sctx };
            for (size_t vi = 0U; vi < sizeof lvals / sizeof *lvals; ++vi) {
                for (unsigned isu = 0U; isu <= 1U; ++isu) {
                    for (uint8_t lc = 0U; lc <= 2U; ++lc) {
                        for (unsigned dec = 0U; dec <= 1U; ++dec) {
                            ScExpr e = { .kind = SC_EXPR_INT,
                                         .int_lit = { .val = lvals[vi], .is_unsigned = isu != 0U,
                                                      .long_count = lc, .is_decimal = dec != 0U } };
                            ScType *t0 = sc_check_expr_impl(&tc, &e, nullptr);
                            enum TcPrimKind pk1 = tc_int_literal_prim(
                                lvals[vi], isu != 0U, lc, dec != 0U, targets[ti]->long_size == 8);
                            REQUIRE(t0->kind == SC_TY_PRIM && (unsigned)t0->prim == (unsigned)pk1);
                            if (vi % 2U == 0U) {
                                q_int_lit(queries, answers, lvals[vi], isu != 0U, lc, dec != 0U,
                                          targets[ti]->long_size == 8, &qc);
                            }
                            ++cmp;
                        }
                    }
                }
            }
        }
    }

    /* ==== Family 6: Cast, operand, truth, and equality rules ==== */
    ++families;
    {
        const enum TcTypeKind kinds[] = {
            TC_TY_ERROR, TC_TY_PRIM, TC_TY_STRUCT, TC_TY_ENUM, TC_TY_PTR,
            TC_TY_ARRAY, TC_TY_SLICE, TC_TY_BITINT, TC_TY_NULLPTR, TC_TY_FUNC,
        };
        for (size_t di = 0U; di < sizeof kinds / sizeof *kinds; ++di) {
            for (size_t si = 0U; si < sizeof kinds / sizeof *kinds; ++si) {
                bool da = kinds[di] == TC_TY_PRIM || kinds[di] == TC_TY_ENUM || kinds[di] == TC_TY_BITINT;
                bool sa = kinds[si] == TC_TY_PRIM || kinds[si] == TC_TY_ENUM || kinds[si] == TC_TY_BITINT;
                bool dv = kinds[di] == TC_TY_PRIM && si == 0U;
                q_cast(queries, answers, kinds[di], dv, da && !dv, kinds[si], sa, &qc);
                ++cmp;
            }
            bool arith = kinds[di] == TC_TY_PRIM || kinds[di] == TC_TY_ENUM || kinds[di] == TC_TY_BITINT;
            q_truth(queries, answers, kinds[di], arith, &qc);
            ++cmp;
        }
        const enum TcBinOp ops[] = { TC_BOP_PLUS, TC_BOP_PERCENT, TC_BOP_AMP, TC_BOP_LSHIFT, TC_BOP_TILDE };
        for (size_t oi = 0U; oi < sizeof ops / sizeof *ops; ++oi) {
            for (size_t ki = 0U; ki < sizeof kinds / sizeof *kinds; ++ki) {
                enum TcCKind ck = kinds[ki] == TC_TY_PRIM ? TC_C_FLOAT
                                : kinds[ki] == TC_TY_BITINT ? TC_C_INT : TC_C_OTHER;
                q_operand(queries, answers, ops[oi], kinds[ki], ck, &qc);
                ++cmp;
            }
        }
        const struct TcEqIn eq_cases[] = {
            { .a_kind = TC_TY_ERROR, .b_kind = TC_TY_STRUCT },
            { .a_kind = TC_TY_PRIM, .b_kind = TC_TY_PRIM, .a_arith = true, .b_arith = true },
            { .a_kind = TC_TY_PTR, .b_kind = TC_TY_PTR, .a_has_pointee = true, .b_has_pointee = true, .pointees_equal = true },
            { .a_kind = TC_TY_PTR, .b_kind = TC_TY_NULLPTR, .a_has_pointee = true },
            { .a_kind = TC_TY_PTR, .b_kind = TC_TY_PTR, .a_has_pointee = true, .b_has_pointee = true, .a_pointee_void = true },
            { .a_kind = TC_TY_PTR, .b_kind = TC_TY_PTR, .a_has_pointee = true, .b_has_pointee = true, .a_pointee_void = true, .b_pointee_func = true },
            { .a_kind = TC_TY_PTR, .b_kind = TC_TY_PTR, .a_has_pointee = true, .b_has_pointee = true },
            { .a_kind = TC_TY_PTR, .b_kind = TC_TY_PRIM, .a_has_pointee = true, .b_arith = true },
            { .a_kind = TC_TY_PRIM, .b_kind = TC_TY_NULLPTR, .a_arith = true },
            { .a_kind = TC_TY_STRUCT, .b_kind = TC_TY_SLICE },
        };
        const enum TcEqErr eq_expect[] = {
            TC_EQ_OK, TC_EQ_OK, TC_EQ_OK, TC_EQ_OK, TC_EQ_OK,
            TC_EQ_INCOMPAT_PTR, TC_EQ_INCOMPAT_PTR, TC_EQ_PTR_NUMBER, TC_EQ_PTR_NUMBER, TC_EQ_NON_SCALAR,
        };
        for (size_t i = 0U; i < sizeof eq_cases / sizeof *eq_cases; ++i) {
            REQUIRE(tc_check_equality_rule(eq_cases[i]) == eq_expect[i]);
            q_eq(queries, answers, eq_cases[i], &qc);
            ++cmp;
        }
    }

    /* ==== Family 7: Switch dup, nesting depth, array fit, table growth ==== */
    ++families;
    {
        struct TcSwitchCase sc[4] = {
            { .is_default = false, .valid_value = true, .value = 10 },
            { .is_default = false, .valid_value = false, .value = 99 },
            { .is_default = true, .valid_value = false, .value = 0 },
            { .is_default = false, .valid_value = true, .value = -1 },
        };
        REQUIRE(!tc_check_switch_dup((sc_slice_c_struct_TcSwitchCase){ .ptr = sc, .len = 4U },
                                     (struct TcSwitchCase){ .valid_value = true, .value = 99 }));
        REQUIRE(tc_check_switch_dup((sc_slice_c_struct_TcSwitchCase){ .ptr = sc, .len = 4U },
                                    (struct TcSwitchCase){ .valid_value = true, .value = -1 }));
        REQUIRE(tc_check_switch_dup((sc_slice_c_struct_TcSwitchCase){ .ptr = sc, .len = 4U },
                                    (struct TcSwitchCase){ .is_default = true }));
        REQUIRE(!tc_check_switch_dup((sc_slice_c_struct_TcSwitchCase){ .ptr = sc, .len = 4U },
                                     (struct TcSwitchCase){ .valid_value = true, .value = 42 }));
        q_switch(queries, answers, sc, 4U, (struct TcSwitchCase){ .valid_value = true, .value = 99 }, &qc);
        q_switch(queries, answers, sc, 4U, (struct TcSwitchCase){ .valid_value = true, .value = -1 }, &qc);
        q_switch(queries, answers, sc, 4U, (struct TcSwitchCase){ .is_default = true }, &qc);
        q_switch(queries, answers, sc, 4U, (struct TcSwitchCase){ .valid_value = true, .value = 42 }, &qc);
        cmp += 4U;

        const struct { uint32_t d, l; bool ok; } nest[] = {
            { 0U, 0U, true }, { 1U, 0U, false }, { 64U, 64U, true }, { 65U, 64U, false },
        };
        for (size_t i = 0U; i < sizeof nest / sizeof *nest; ++i) {
            REQUIRE(tc_check_nesting_depth(nest[i].d, nest[i].l) == nest[i].ok);
            q_nesting(queries, answers, nest[i].d, nest[i].l, &qc);
            ++cmp;
        }

        const struct { uint64_t len, eb; bool ok; } afit[] = {
            { 1U, 0U, false },
            { 0U, 4U, true },
            { (uint64_t)INT32_MAX, 1U, true },
            { (uint64_t)INT32_MAX + 1ULL, 1U, false },
            { (uint64_t)INT32_MAX / 4U, 4U, true },
            { (uint64_t)INT32_MAX / 4U + 1ULL, 4U, false },
            { UINT64_MAX, 8U, false },
        };
        for (size_t i = 0U; i < sizeof afit / sizeof *afit; ++i) {
            REQUIRE(tc_array_bytes_fit(afit[i].len, afit[i].eb) == afit[i].ok);
            q_array_fit(queries, answers, afit[i].len, afit[i].eb, &qc);
            ++cmp;
        }

        const struct { size_t c, cap, ic, es; bool ok; size_t nc; } grows[] = {
            { 0U, 16U, 16U, 8U, true, 16U },
            { 0U, 0U, 64U, 16U, true, 64U },
            { 64U, 64U, 64U, 16U, true, 128U },
            { 18U, 16U, 16U, 24U, true, 32U },
            { 100U, 16U, 16U, 8U, true, 128U },
            { 0U, 0U, 16U, 0U, false, 0U },
            { 0U, 0U, 0U, 8U, false, 0U },
            { SIZE_MAX, 0U, 16U, 1U, false, 0U },
            { SIZE_MAX / 2U + 1U, SIZE_MAX / 2U + 1U, 16U, 1U, false, 0U },
            { 64U, 64U, 64U, SIZE_MAX / 64U, false, 0U },
        };
        for (size_t i = 0U; i < sizeof grows / sizeof *grows; ++i) {
            struct TcGrowPlan g = tc_plan_grow(grows[i].c, grows[i].cap, grows[i].ic, grows[i].es);
            REQUIRE(g.ok == grows[i].ok && g.new_cap == grows[i].nc);
            q_grow(queries, answers, grows[i].c, grows[i].cap, grows[i].ic, grows[i].es, &qc);
            ++cmp;
        }
    }

    /* ==== Family 8: End-to-end sc_typecheck differential comparisons ==== */
    ++families;
    {
        static const char *const PROGS[] = {
            /* 1. Valid constant expressions, short-circuit unevaluated div0, bitfields, switch, literals */
            "struct Flags { bool a : 1; unsigned int b : 7; unsigned int : 0; _BitInt(12) c : 12; };\n"
            "static constexpr int64_t K1 = 9223372036854775807LL - 1LL;\n"
            "static constexpr int K2 = (0 && (1 / 0)) ? 1 : (-8 >> 1);\n"
            "int f(int x) {\n"
            "    static_assert(sizeof(int[4]) == 16);\n"
            "    int arr[1 + 2 * 3] = {};\n"
            "    switch (x) { case 0: return arr[0]; case -1: return (int)K2; default: return (int)K1; }\n"
            "}\n",
            /* 2. Signed overflow & div-by-zero in integer constant expressions */
            "int a[2147483647 + 1];\n"
            "int b[1 / 0];\n"
            "int c[1 << 31];\n"
            "int d[1 << 32];\n"
            "int e[1 >> -1];\n",
            /* 3. Signed 64-bit mul/sub overflow & INT64_MIN / -1 in static_assert */
            "static_assert((-9223372036854775807LL - 1LL) - 1LL == 0);\n"
            "static_assert((-9223372036854775807LL - 1LL) * -1LL == 0);\n"
            "static_assert((-9223372036854775807LL - 1LL) / -1LL == 0);\n",
            /* 4. Banned libc calls and ckd_add type eligibility */
            "extern char *strcpy(char *d, const char *s);\n"
            "int bad(int x) { bool r = ckd_add(&x, x, 1); bool b = false; bool r2 = ckd_add(&b, b, b); return r + r2; }\n",
            /* 5. Bitfield error cases */
            "[[sc::packed]] struct P { unsigned x : 3; };\n"
            "struct B { unsigned z : 0; unsigned over : 33; float f : 1; _BitInt(65) w : 5; };\n",
            /* 6. Duplicate switch default and wrapped case values (>64 unique cases + 1 dup) */
            "int sw(uint8_t x) {\n"
            "    switch (x) {\n"
            "        case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7:\n"
            "        case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 15:\n"
            "        case 16: case 17: case 18: case 19: case 20: case 21: case 22: case 23:\n"
            "        case 24: case 25: case 26: case 27: case 28: case 29: case 30: case 31:\n"
            "        case 32: case 33: case 34: case 35: case 36: case 37: case 38: case 39:\n"
            "        case 40: case 41: case 42: case 43: case 44: case 45: case 46: case 47:\n"
            "        case 48: case 49: case 50: case 51: case 52: case 53: case 54: case 55:\n"
            "        case 56: case 57: case 58: case 59: case 60: case 61: case 62: case 63:\n"
            "        case 64: case 65: case 0: return 1;\n"
            "        default: return 2;\n"
            "        default: return 3;\n"
            "    }\n"
            "}\n",
            /* 7. Cast, operand, truth, equality, and oversized array diagnostics */
            "struct S { int x; };\n"
            "int g(struct S s, int *p, double *q) {\n"
            "    int big[1073741824];\n"
            "    int a = (int)p;\n"
            "    int *b = p + 1;\n"
            "    if (s) return 1;\n"
            "    if (p == q) return 2;\n"
            "    if (p == 0) return 3;\n"
            "    return a + (b != nullptr) + big[0];\n"
            "}\n",
            /* 8. Multi-TU static symbol mangling + owned drop glue */
            "struct Box { int *_Owned p; };\n"
            "static int helper(int x) { return x + 1; }\n"
            "static int g_val = 7;\n"
            "int entry(struct Box b) { return helper(g_val) + *b.p; }\n",
            /* 9. Integer literal typing difference between LP64 and LLP64 */
            "int lit_check(void) {\n"
            "    auto a = 2147483648L;\n"
            "    auto b = 0xFFFFFFFF;\n"
            "    auto c = 9223372036854775808ULL;\n"
            "    return (int)(sizeof(a) + sizeof(b) + sizeof(c));\n"
            "}\n",
            /* 10. Tier 1: Assignability, nullability, _Owned -> borrow, void*, slices, ternary joins, atomics */
            "static _Atomic int g_atm = 1;\n"
            "int assign_join(bool cond, int *p, const int *cp, int *_Nullable np, int *_Owned op,\n"
            "                int[_Slice] sl, const int[_Slice] csl, int[_Slice] _Owned osl) {\n"
            "    const int *q = cond ? p : cp;\n"
            "    const void *vp = cond ? (const int *)p : nullptr;\n"
            "    int *bad_owned = op;\n"
            "    int[_Slice] bad_slice = osl;\n"
            "    const int[_Slice] ok_slice = sl;\n"
            "    int[_Slice] bad_const_slice = csl;\n"
            "    int *bad_null = nullptr;\n"
            "    int a[4] = {}; int b[2] = {};\n"
            "    auto arr = cond ? a : b;\n"
            "    return (q != nullptr) + (vp != nullptr) + (np != nullptr) + (bad_owned != nullptr) +\n"
            "           (int)(bad_slice.len + ok_slice.len + bad_const_slice.len + sizeof(arr)) + (bad_null != nullptr);\n"
            "}\n",
            /* 11. Tier 1: Lvalue, write-target, slice meta SC0230, tagged-union SC0502, packed fields, mutex */
            "struct ConstMem { const int x; int y; };\n"
            "enum Kind { K_A = 0, K_B = 1 };\n"
            "[[sc::tagged_by(tag)]] struct TU {\n"
            "    enum Kind tag;\n"
            "    union {\n"
            "        [[sc::when(K_A)]] int a;\n"
            "        [[sc::when(K_B)]] int *b;\n"
            "    };\n"
            "};\n"
            "[[sc::packed]] struct PackedBad { volatile int v; double d; int arr[2]; uint8_t ok_arr[4]; };\n"
            "void write_checks(int[_Slice] s, const int[_Slice] cs, struct ConstMem cm, struct TU u) {\n"
            "    const int cx = 1;\n"
            "    cx = 2;\n"
            "    cm = cm;\n"
            "    cs[0] = 3;\n"
            "    s.len = 99;\n"
            "    u.tag = K_B;\n"
            "    (1 + 2) = 4;\n"
            "}\n",
            /* 12. Tier 1: Initializer field-index, bitfields, omissions SC0214, tagged-union SC0504 */
            "struct InitS { int a; unsigned : 0; int *p; int b; };\n"
            "enum Tag { T0 = 0, T1 = 1 };\n"
            "[[sc::tagged_by(tag)]] struct Tagged {\n"
            "    enum Tag tag;\n"
            "    union {\n"
            "        [[sc::when(T0)]] int *ptr;\n"
            "        [[sc::when(T1)]] int num;\n"
            "    };\n"
            "};\n"
            "void init_checks(int x, int *okp) {\n"
            "    struct InitS s1 = { .b = 2 };\n"
            "    struct InitS s2 = { 1, okp, 2 };\n"
            "    int *arr[3] = { okp };\n"
            "    struct Tagged t1 = { .tag = T0 };\n"
            "    struct Tagged t2 = { .tag = T1, .ptr = okp };\n"
            "    struct Tagged t3 = { .tag = (enum Tag)x, .num = 5 };\n"
            "    struct Tagged t4 = { .tag = T0, .ptr = okp, .num = 1 };\n"
            "    (void)s1; (void)s2; (void)arr; (void)t1; (void)t2; (void)t3; (void)t4;\n"
            "}\n",
            /* 13. Tier 2: Built-in contracts (spawn, cell, ckd_*, sc_bytes) & call-arg checks */
            "[[sc::cell]] struct Counter { int v; };\n"
            "struct NotCell { int v; };\n"
            "void worker_ok(int x) { (void)x; }\n"
            "double worker_bad_ret(int x) { return (double)x; }\n"
            "void worker_bad_args(int x, int y) { (void)x; (void)y; }\n"
            "int call_contracts(int x, struct Counter *c, struct NotCell *nc) {\n"
            "    int res = 0;\n"
            "    const int cres = 0;\n"
            "    bool ok1 = ckd_add(&res, x, 1);\n"
            "    bool bad1 = ckd_add(&cres, x, 1);\n"
            "    bool bad2 = ckd_add(&res, x);\n"
            "    struct Counter cv = sc_cell_get(c);\n"
            "    sc_cell_get(nc);\n"
            "    sc_cell_set(c);\n"
            "    auto h1 = sc_thread_spawn(worker_ok, x);\n"
            "    auto h2 = sc_thread_spawn(worker_bad_ret, x);\n"
            "    auto h3 = sc_thread_spawn(worker_bad_args, x);\n"
            "    const uint8_t[_Slice] bs = sc_bytes(\"hi\");\n"
            "    auto bad_bs = sc_bytes(x);\n"
            "    (void)h1; (void)h2; (void)h3; (void)bad_bs;\n"
            "    return ok1 + bad1 + bad2 + cv.v + (int)bs.len;\n"
            "}\n",
            /* 14. Tier 2: _Generic selection (match, default, >8 assocs, dup default, dup type, no match, incomplete) */
            "struct Incomp;\n"
            "int generic_checks(int x, double d) {\n"
            "    int r1 = _Generic(x,\n"
            "        int8_t: 1, uint8_t: 2, int16_t: 3, uint16_t: 4,\n"
            "        int32_t: 5, uint32_t: 6, int64_t: 7, uint64_t: 8,\n"
            "        float: 9, double: 10, default: 11);\n"
            "    int r2 = _Generic(d, int: 1, default: 2);\n"
            "    int r3 = _Generic(x, default: 1, default: 2);\n"
            "    int r4 = _Generic(x, int: 1, int32_t: 2);\n"
            "    int r5 = _Generic(d, int: 1, char: 2);\n"
            "    int r6 = _Generic(x, void: 1, int: 2);\n"
            "    return r1 + r2 + r3 + r4 + r5 + r6;\n"
            "}\n",
        };
        for (size_t i = 0U; i < sizeof PROGS / sizeof *PROGS; ++i) {
            compare_typeck_prog(PROGS[i], lp64, false, nullptr, &cmp);
            compare_typeck_prog(PROGS[i], llp64, false, nullptr, &cmp);
        }
        /* Multi-TU mangling paths & cross-TU static shadowing + tag merge. */
        compare_typeck_prog(PROGS[7], lp64, true, nullptr, &cmp);
        compare_typeck_prog(PROGS[7], lp64, true, "pkg/alpha", &cmp);
        static const char MULTI_TU_SHADOW[] =
            "struct Shared { int x; uint32_t y; };\n"
            "struct Shared { int x; uint32_t y; };\n"
            "static int priv = 10;\n"
            "static int priv = 20;\n"
            "int use_a(void) { return priv; }\n"
            "int use_b(void) { return priv; }\n";
        compare_typeck_prog(MULTI_TU_SHADOW, lp64, true, nullptr, &cmp);
    }

    /* ==== Family 9: Tier 1 Assignability, pointer/arm joins & atomic scalar ==== */
    ++families;
    {
        for (unsigned pk = 0U; pk <= (unsigned)SC_PRIM_F64; ++pk) {
            ScType ty = { .kind = SC_TY_PRIM, .prim = (ScPrimKind)pk };
            REQUIRE(sc_type_is_atomic_scalar(&ty) == tc_is_atomic_scalar(TC_TY_PRIM, (enum TcPrimKind)pk));
            q_atomic(queries, answers, TC_TY_PRIM, (enum TcPrimKind)pk, &qc);
            ++cmp;
        }
        ScType bi = { .kind = SC_TY_BITINT, .bitint = { .bits = 32U } };
        REQUIRE(sc_type_is_atomic_scalar(&bi) == tc_is_atomic_scalar(TC_TY_BITINT, TC_PRIM_VOID));
        q_atomic(queries, answers, TC_TY_BITINT, TC_PRIM_VOID, &qc);
        ++cmp;

        /* Assignability & owner-into-borrow matrix against Stage 0 */
        ScType ty_i32 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
        ScType ty_ci32 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32, .is_const = true };
        ScType ty_vi32 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32, .is_volatile = true };
        ScType ty_cvi32 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32, .is_const = true, .is_volatile = true };
        ScType ty_void = { .kind = SC_TY_PRIM, .prim = SC_PRIM_VOID };
        ScType ty_cvoid = { .kind = SC_TY_PRIM, .prim = SC_PRIM_VOID, .is_const = true };
        ScType ty_bool = { .kind = SC_TY_PRIM, .prim = SC_PRIM_BOOL };
        ScType ty_f64 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_F64 };
        ScType ty_null = { .kind = SC_TY_NULLPTR };
        ScType ty_fn = { .kind = SC_TY_FUNC, .func = { .ret = &ty_i32 } };
        ScType ty_p_i32 = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_i32 } };
        ScType ty_p_ci32 = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_ci32 } };
        ScType ty_p_vi32 = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_vi32 } };
        ScType ty_p_null = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_i32, .is_nullable = true } };
        ScType ty_p_own = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_i32, .is_owned = true } };
        ScType ty_p_void = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_void } };
        ScType ty_p_cvoid = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_cvoid } };
        ScType ty_p_ovoid = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_void, .is_owned = true } };
        ScType ty_p_fn = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_fn } };
        ScType ty_s_i32 = { .kind = SC_TY_SLICE, .slice = { .elem = &ty_i32 } };
        ScType ty_s_ci32 = { .kind = SC_TY_SLICE, .slice = { .elem = &ty_ci32, .is_const_elem = true } };
        ScType ty_s_own = { .kind = SC_TY_SLICE, .slice = { .elem = &ty_i32, .is_owned = true } };
        ScType ty_a_i32 = { .kind = SC_TY_ARRAY, .array = { .elem = &ty_i32, .len = 4U } };
        ScType ty_a_ci32 = { .kind = SC_TY_ARRAY, .is_const = true, .array = { .elem = &ty_ci32, .len = 4U } };

        const ScType *types[] = {
            &ty_i32, &ty_bool, &ty_f64, &ty_null, &ty_fn,
            &ty_p_i32, &ty_p_ci32, &ty_p_vi32, &ty_p_null, &ty_p_own,
            &ty_p_void, &ty_p_cvoid, &ty_p_ovoid, &ty_p_fn,
            &ty_s_i32, &ty_s_ci32, &ty_s_own, &ty_a_i32, &ty_a_ci32,
        };
        const size_t ntypes = sizeof types / sizeof *types;
        for (size_t di = 0U; di < ntypes; ++di) {
            for (size_t si = 0U; si < ntypes; ++si) {
                const ScType *d = types[di], *s = types[si];
                /* Build TcTypeDesc via helper matching host */
                struct TcTypeDesc dd = { .kind = (enum TcTypeKind)d->kind,
                    .prim = d->kind == SC_TY_PRIM ? (enum TcPrimKind)d->prim : TC_PRIM_VOID,
                    .quals = { sc_type_quals(d).is_const, sc_type_quals(d).is_volatile, sc_type_quals(d).is_restrict } };
                if (d->kind == SC_TY_PTR) {
                    dd.is_owned = d->ptr.is_owned; dd.is_nullable = d->ptr.is_nullable;
                    dd.has_inner = d->ptr.inner != nullptr;
                    dd.inner_kind = (enum TcTypeKind)d->ptr.inner->kind;
                    dd.inner_prim = d->ptr.inner->kind == SC_TY_PRIM ? (enum TcPrimKind)d->ptr.inner->prim : TC_PRIM_VOID;
                    ScQuals iq = sc_type_quals(d->ptr.inner);
                    dd.inner_quals = (struct TcQuals){ iq.is_const, iq.is_volatile, iq.is_restrict };
                } else if (d->kind == SC_TY_SLICE) {
                    dd.is_owned = d->slice.is_owned; dd.has_inner = true;
                    dd.inner_kind = (enum TcTypeKind)d->slice.elem->kind;
                    dd.inner_prim = d->slice.elem->kind == SC_TY_PRIM ? (enum TcPrimKind)d->slice.elem->prim : TC_PRIM_VOID;
                    ScQuals iq = sc_slice_elem_quals(d);
                    dd.inner_quals = (struct TcQuals){ iq.is_const, iq.is_volatile, iq.is_restrict };
                }
                struct TcTypeDesc sd = { .kind = (enum TcTypeKind)s->kind,
                    .prim = s->kind == SC_TY_PRIM ? (enum TcPrimKind)s->prim : TC_PRIM_VOID,
                    .quals = { sc_type_quals(s).is_const, sc_type_quals(s).is_volatile, sc_type_quals(s).is_restrict } };
                if (s->kind == SC_TY_PTR) {
                    sd.is_owned = s->ptr.is_owned; sd.is_nullable = s->ptr.is_nullable;
                    sd.has_inner = s->ptr.inner != nullptr;
                    sd.inner_kind = (enum TcTypeKind)s->ptr.inner->kind;
                    sd.inner_prim = s->ptr.inner->kind == SC_TY_PRIM ? (enum TcPrimKind)s->ptr.inner->prim : TC_PRIM_VOID;
                    ScQuals iq = sc_type_quals(s->ptr.inner);
                    sd.inner_quals = (struct TcQuals){ iq.is_const, iq.is_volatile, iq.is_restrict };
                } else if (s->kind == SC_TY_SLICE) {
                    sd.is_owned = s->slice.is_owned; sd.has_inner = true;
                    sd.inner_kind = (enum TcTypeKind)s->slice.elem->kind;
                    sd.inner_prim = s->slice.elem->kind == SC_TY_PRIM ? (enum TcPrimKind)s->slice.elem->prim : TC_PRIM_VOID;
                    ScQuals iq = sc_slice_elem_quals(s);
                    sd.inner_quals = (struct TcQuals){ iq.is_const, iq.is_volatile, iq.is_restrict };
                } else if (s->kind == SC_TY_ARRAY && s->array.elem != nullptr) {
                    ScType el = *s->array.elem; el.is_const |= s->is_const; el.is_volatile |= s->is_volatile;
                    sd.has_inner = true;
                    sd.inner_kind = (enum TcTypeKind)el.kind;
                    sd.inner_prim = el.kind == SC_TY_PRIM ? (enum TcPrimKind)el.prim : TC_PRIM_VOID;
                    ScQuals iq = sc_type_quals(&el);
                    sd.inner_quals = (struct TcQuals){ iq.is_const, iq.is_volatile, iq.is_restrict };
                }
                bool ieq = false;
                if (d->kind == SC_TY_PTR && d->ptr.inner->kind == SC_TY_FUNC && s->kind == SC_TY_FUNC) ieq = sc_types_equal(d->ptr.inner, s);
                else if (d->kind == SC_TY_PTR && s->kind == SC_TY_PTR) ieq = sc_types_equal(d->ptr.inner, s->ptr.inner);
                else if (d->kind == SC_TY_SLICE && s->kind == SC_TY_SLICE) ieq = sc_types_equal(d->slice.elem, s->slice.elem);
                bool ieq_dec = ieq;
                if (d->kind == SC_TY_PTR && s->kind == SC_TY_ARRAY && s->array.elem != nullptr) {
                    ScType el = *s->array.elem; el.is_const |= s->is_const; el.is_volatile |= s->is_volatile;
                    ieq_dec = sc_types_equal(d->ptr.inner, &el);
                }
                bool teq = (d->kind == s->kind) && sc_types_equal(d, s);
                struct TcAssignIn ai0 = { dd, sd, teq, ieq, false, false };
                struct TcAssignIn ai1 = { dd, sd, teq, ieq_dec, true, true };
                REQUIRE(sc_is_assignable(d, s) == tc_is_assignable(ai0));
                REQUIRE(sc_assignable_but_null(d, s, true) == tc_is_assignable(ai1));
                REQUIRE(sc_owner_into_borrow(d, s) == tc_owner_into_borrow(dd, sd));
                if ((di * ntypes + si) % 9U == 0U) {
                    q_assign(queries, answers, ai0, &qc);
                    q_assign(queries, answers, ai1, &qc);
                    q_owner_borrow(queries, answers, dd, sd, &qc);
                }
                ++cmp;
            }
        }

        /* Pointer join plans */
        struct TcTypeDesc td_p_ci = { .kind = TC_TY_PTR, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_I32,
                                      .inner_quals = { .is_const = true }, .has_inner = true, .is_static_lt = true };
        struct TcTypeDesc td_p_vi = { .kind = TC_TY_PTR, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_I32,
                                      .inner_quals = { .is_volatile = true }, .has_inner = true, .is_noescape = true };
        struct TcTypeDesc td_p_null = { .kind = TC_TY_NULLPTR };
        struct TcTypeDesc td_p_own = { .kind = TC_TY_PTR, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_I32,
                                       .is_owned = true, .has_inner = true };
        struct TcTypeDesc td_p_void = { .kind = TC_TY_PTR, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_VOID,
                                        .has_inner = true };
        struct TcJoinPtrPlan jp1 = tc_join_pointers_plan((struct TcJoinPtrIn){ td_p_ci, td_p_vi, true });
        REQUIRE(jp1.ok && jp1.clone_inner_quals && jp1.new_inner_quals.is_const && jp1.new_inner_quals.is_volatile &&
                jp1.is_noescape && !jp1.is_static_lt && jp1.lifetime_from_other);
        struct TcJoinPtrPlan jp2 = tc_join_pointers_plan((struct TcJoinPtrIn){ td_p_null, td_p_ci, false });
        REQUIRE(jp2.ok && jp2.swapped && jp2.is_nullptr_arm && jp2.is_nullable && jp2.is_static_lt);
        struct TcJoinPtrPlan jp3 = tc_join_pointers_plan((struct TcJoinPtrIn){ td_p_ci, td_p_own, true });
        REQUIRE(!jp3.ok);
        struct TcJoinPtrPlan jp4 = tc_join_pointers_plan((struct TcJoinPtrIn){ td_p_ci, td_p_void, false });
        REQUIRE(jp4.ok && jp4.inner_from_other && jp4.clone_inner_quals && jp4.new_inner_quals.is_const);
        q_join_ptr(queries, answers, (struct TcJoinPtrIn){ td_p_ci, td_p_vi, true }, &qc);
        q_join_ptr(queries, answers, (struct TcJoinPtrIn){ td_p_null, td_p_ci, false }, &qc);
        q_join_ptr(queries, answers, (struct TcJoinPtrIn){ td_p_ci, td_p_own, true }, &qc);
        q_join_ptr(queries, answers, (struct TcJoinPtrIn){ td_p_ci, td_p_void, false }, &qc);
        (void)ty_cvi32;
        cmp += 4U;

        /* Ternary arm join plans */
        const struct TcJoinArmsIn ja_cases[] = {
            { .a_kind = TC_TY_FUNC, .b_kind = TC_TY_PTR },
            { .a_kind = TC_TY_ARRAY, .a_array_len = 8U, .b_kind = TC_TY_ARRAY, .b_quals = { .is_const = true }, .b_array_len = 4U, .array_elems_equal = true },
            { .a_kind = TC_TY_ARRAY, .a_quals = { .is_const = true }, .a_array_len = 4U, .b_kind = TC_TY_ARRAY, .b_quals = { .is_volatile = true }, .b_array_len = 4U, .array_elems_equal = true },
            { .a_kind = TC_TY_PRIM, .a_prim = TC_PRIM_I32, .a_arith = true, .b_kind = TC_TY_PRIM, .b_prim = TC_PRIM_F64, .b_arith = true, .b_is_float = true },
            { .a_kind = TC_TY_PRIM, .a_prim = TC_PRIM_VOID, .b_kind = TC_TY_PRIM, .b_prim = TC_PRIM_VOID },
            { .a_kind = TC_TY_STRUCT, .b_kind = TC_TY_SLICE },
        };
        const enum TcJoinArmAction ja_expect[] = {
            TC_JOIN_PTRS, TC_JOIN_ARRAY, TC_JOIN_ERR_ARRAY, TC_JOIN_COMMON_FLOAT, TC_JOIN_USE_A, TC_JOIN_ERR_TYPES,
        };
        for (size_t i = 0U; i < sizeof ja_cases / sizeof *ja_cases; ++i) {
            REQUIRE(tc_join_arms_plan(ja_cases[i]).action == ja_expect[i]);
            q_join_arms(queries, answers, ja_cases[i], &qc);
            ++cmp;
        }
    }

    /* ==== Family 10: Tier 1 Lvalue, write-target, array/packed/mutex rules ==== */
    ++families;
    {
        const struct TcLvalueNode lv_nodes[] = {
            { .kind = TC_LVK_IDENT },
            { .kind = TC_LVK_DEREF },
            { .kind = TC_LVK_MEMBER, .member_is_arrow = true },
            { .kind = TC_LVK_MEMBER, .member_is_arrow = false },
            { .kind = TC_LVK_INDEX, .index_base_is_array = true },
            { .kind = TC_LVK_INDEX, .index_has_crt_argc = true },
            { .kind = TC_LVK_INDEX, .index_is_cstr_bytes = true },
            { .kind = TC_LVK_INDEX },
            { .kind = TC_LVK_INIT_LIST, .init_has_type = true },
            { .kind = TC_LVK_INIT_LIST, .init_has_type = false },
            { .kind = TC_LVK_TERNARY },
            { .kind = TC_LVK_OTHER },
        };
        for (size_t i = 0U; i < sizeof lv_nodes / sizeof *lv_nodes; ++i) {
            q_lv_node(queries, answers, lv_nodes[i], &qc);
            q_stored_node(queries, answers, lv_nodes[i], &qc);
            ++cmp;
        }

        const struct { struct TcWriteIn in; enum TcWriteErr exp; } wt_cases[] = {
            { { .target_kind = TC_TY_ERROR }, TC_WRITE_OK },
            { { .target_kind = TC_TY_PRIM, .is_lvalue = true, .is_ident = true, .ident_found = true, .ident_has_type = true, .ident_type_kind = TC_TY_PRIM, .ident_is_const = true }, TC_WRITE_CONST_OBJECT },
            { { .target_kind = TC_TY_SLICE, .is_lvalue = true, .is_ident = true, .ident_found = true, .ident_has_type = true, .ident_type_kind = TC_TY_SLICE, .ident_is_const = true, .ident_is_static_storage = false }, TC_WRITE_OK },
            { { .target_kind = TC_TY_SLICE, .is_lvalue = true, .is_ident = true, .ident_found = true, .ident_has_type = true, .ident_type_kind = TC_TY_SLICE, .ident_is_const = true, .ident_is_static_storage = true }, TC_WRITE_CONST_OBJECT },
            { { .target_kind = TC_TY_ARRAY, .is_lvalue = true }, TC_WRITE_NOT_LVALUE },
            { { .target_kind = TC_TY_PRIM, .is_lvalue = true, .target_is_const = true }, TC_WRITE_CONST_OBJECT },
            { { .target_kind = TC_TY_STRUCT, .is_lvalue = true, .target_has_const_member = true }, TC_WRITE_CONST_MEMBER },
            { { .target_kind = TC_TY_PRIM, .is_lvalue = true, .is_index = true, .index_base_is_const_slice = true }, TC_WRITE_CONST_SLICE_ELEM },
            { { .target_kind = TC_TY_PRIM, .is_lvalue = true, .is_member = true, .member_base_kind = TC_TY_SLICE }, TC_WRITE_SLICE_META },
            { { .target_kind = TC_TY_ENUM, .is_lvalue = true, .is_member = true, .member_base_kind = TC_TY_STRUCT, .member_is_tagged_tag = true }, TC_WRITE_TAGGED_LOCK },
            { { .target_kind = TC_TY_PRIM, .is_lvalue = true, .is_member = true, .member_base_kind = TC_TY_STRUCT, .member_is_count_locked = true }, TC_WRITE_COUNT_LOCK },
            { { .target_kind = TC_TY_PRIM, .is_lvalue = true, .is_member = true, .member_base_kind = TC_TY_STRUCT, .member_is_tagged_tag = true, .member_is_count_locked = true }, TC_WRITE_TAGGED_AND_COUNT_LOCK },
        };
        for (size_t i = 0U; i < sizeof wt_cases / sizeof *wt_cases; ++i) {
            REQUIRE(tc_check_write_target(wt_cases[i].in) == wt_cases[i].exp);
            q_write_target(queries, answers, wt_cases[i].in, &qc);
            ++cmp;
        }

        q_arr_storage(queries, answers, false, &qc);
        q_arr_storage(queries, answers, true, &qc);
        q_const_arr_owner(queries, answers, true, TC_TY_STRUCT, true, false, true, &qc);
        q_const_arr_owner(queries, answers, true, TC_TY_STRUCT, false, false, true, &qc);
        q_arr_indir(queries, answers, true, TC_TY_ARRAY, true, &qc);
        q_arr_indir(queries, answers, false, TC_TY_ARRAY, true, &qc);
        cmp += 6U;

        const struct { struct TcPackedFieldIn in; bool exp; } pk_cases[] = {
            { { .leaf_kind = TC_TY_PRIM, .leaf_prim = TC_PRIM_I32 }, true },
            { { .leaf_kind = TC_TY_PRIM, .leaf_prim = TC_PRIM_F64 }, false },
            { { .any_volatile = true, .leaf_kind = TC_TY_PRIM, .leaf_prim = TC_PRIM_I32 }, false },
            { { .top_is_array = true, .top_align = 1U, .leaf_kind = TC_TY_PRIM, .leaf_prim = TC_PRIM_U8 }, true },
            { { .top_is_array = true, .top_align = 4U, .leaf_kind = TC_TY_PRIM, .leaf_prim = TC_PRIM_I32 }, false },
            { { .leaf_kind = TC_TY_STRUCT, .leaf_is_packed = true, .leaf_byte_align = 1U }, true },
            { { .leaf_kind = TC_TY_STRUCT, .leaf_is_packed = false, .leaf_byte_align = 1U }, false },
            { { .leaf_kind = TC_TY_ERROR }, true },
        };
        for (size_t i = 0U; i < sizeof pk_cases / sizeof *pk_cases; ++i) {
            REQUIRE(tc_supported_packed_field(pk_cases[i].in) == pk_cases[i].exp);
            q_packed(queries, answers, pk_cases[i].in, &qc);
            ++cmp;
        }

        q_names_mutex(queries, answers, false, true, false, false, &qc);
        q_names_mutex(queries, answers, true, true, false, false, &qc);
        q_names_mutex(queries, answers, true, false, true, true, &qc);
        q_names_mutex(queries, answers, true, false, true, false, &qc);
        cmp += 4U;
    }

    /* ==== Family 11: Tier 1 Initializer field-index, omissions & tagged-union ==== */
    ++families;
    {
        /* Exercise >64 fields (70 fields) against Stage 0 sc_init_field too! */
        ScStructField sf[70] = {};
        struct TcFieldMeta fm[70] = {};
        for (size_t i = 0U; i < 70U; ++i) {
            sf[i].name = (i == 1U || i == 2U) ? SC_SYM_NONE : (ScSymId)(100U + i);
            sf[i].is_bitfield = (i == 1U || i == 2U);
            sf[i].is_union_variant = (i == 68U || i == 69U);
            sf[i].when_val = (int64_t)(i - 68U);
            fm[i] = (struct TcFieldMeta){
                .name = sf[i].name, .is_bitfield = sf[i].is_bitfield,
                .is_union_variant = sf[i].is_union_variant,
                .zero_invalid = (i == 3U || i == 68U), .when_val = sf[i].when_val };
        }
        ScStructInfo rec = { .fields = sf, .field_count = 70U };
        size_t n0 = 1U;
        size_t f0 = sc_init_field(&rec, SC_SYM_NONE, &n0);
        struct TcInitFieldOut f1 = tc_init_field((sc_slice_c_struct_TcFieldMeta){ fm, 70U }, 0U, 1U);
        REQUIRE(f0 == f1.field && n0 == f1.next && f1.field == 3U && f1.next == 4U);
        n0 = 0U;
        f0 = sc_init_field(&rec, 165U, &n0);
        f1 = tc_init_field((sc_slice_c_struct_TcFieldMeta){ fm, 70U }, 165U, 0U);
        REQUIRE(f0 == f1.field && n0 == f1.next && f1.field == 65U && f1.next == 66U);
        q_init_field(queries, answers, fm, 8U, 0U, 1U, &qc);
        q_init_field(queries, answers, fm, 8U, 105U, 0U, &qc);
        q_init_field(queries, answers, fm, 8U, 999U, 2U, &qc);
        cmp += 5U;

        q_omit_kind(queries, answers, TC_TY_ARRAY, false, true, 4U, 2U, true, &qc);
        q_omit_kind(queries, answers, TC_TY_STRUCT, false, false, 0U, 1U, false, &qc);
        q_omit_kind(queries, answers, TC_TY_STRUCT, true, false, 0U, 0U, true, &qc);
        q_omit_kind(queries, answers, TC_TY_PTR, false, false, 0U, 0U, true, &qc);
        uint8_t cov[6] = { 1U, 0U, 0U, 0U, 1U, 0U };
        q_find_omitted(queries, answers, fm, cov, 6U, &qc);
        cmp += 5U;

        struct TcFieldMeta tfields[3] = {
            { .name = 10U, .is_union_variant = false, .zero_invalid = false, .when_val = 0 },
            { .name = 11U, .is_union_variant = true,  .zero_invalid = true,  .when_val = 0 },
            { .name = 12U, .is_union_variant = true,  .zero_invalid = false, .when_val = 1 },
        };
        struct TcInitItemDesc it_ok[2] = { { 0U }, { 1U } };
        struct TcInitItemDesc it_multi[3] = { { 0U }, { 1U }, { 2U } };
        q_tagged_scan(queries, answers, tfields, 3U, 10U, it_ok, 2U, &qc);
        q_tagged_scan(queries, answers, tfields, 3U, 10U, it_multi, 3U, &qc);
        q_tagged_verify(queries, answers, tfields, 3U, true, false, 0, true, 1U, &qc);
        q_tagged_verify(queries, answers, tfields, 3U, true, true, 1, true, 1U, &qc);
        q_tagged_verify(queries, answers, tfields, 3U, false, true, 0, false, 0U, &qc);
        q_tagged_verify(queries, answers, tfields, 3U, true, true, 1, false, 0U, &qc);
        cmp += 6U;
    }

    /* ==== Family 12: Tier 2 Scoped lookups & multi-TU tag compat/merge ==== */
    ++families;
    {
        /* Exercise >128 symbols (140 entries) comparing against Stage 0 sc_lookup_sym_scoped */
        ScSymEntry syms[140] = {};
        struct TcSymKey keys[140] = {};
        for (size_t i = 0U; i < 140U; ++i) {
            syms[i].name = (ScSymId)(1000U + i);
            syms[i].orig_name = syms[i].name;
            syms[i].scope_depth = 0U;
            syms[i].tu_id = (uint32_t)(i % 3U);
            syms[i].is_tu_private = (i % 2U == 1U);
            keys[i] = (struct TcSymKey){
                .name = syms[i].name, .orig_name = syms[i].orig_name,
                .scope_depth = syms[i].scope_depth, .tu_id = syms[i].tu_id,
                .is_tu_private = syms[i].is_tu_private };
        }
        /* Extern (idx 135), TU0 private (idx 136), TU1 private (idx 137), Local (idx 138) sharing name 42 */
        syms[135] = (ScSymEntry){ .name = 42U, .orig_name = 42U, .scope_depth = 0U, .tu_id = 0U, .is_tu_private = false };
        syms[136] = (ScSymEntry){ .name = 999U, .orig_name = 42U, .scope_depth = 0U, .tu_id = 0U, .is_tu_private = true };
        syms[137] = (ScSymEntry){ .name = 998U, .orig_name = 42U, .scope_depth = 0U, .tu_id = 1U, .is_tu_private = true };
        syms[138] = (ScSymEntry){ .name = 42U, .orig_name = 42U, .scope_depth = 1U, .tu_id = 1U, .is_tu_private = false };
        for (size_t i = 135U; i <= 138U; ++i) {
            keys[i] = (struct TcSymKey){ .name = syms[i].name, .orig_name = syms[i].orig_name,
                .scope_depth = syms[i].scope_depth, .tu_id = syms[i].tu_id, .is_tu_private = syms[i].is_tu_private };
        }
        ScTypeChecker stc = { .syms = syms, .sym_count = 139U, .current_tu_id = 0U };
        const ScSymEntry *r0 = sc_lookup_sym_scoped(&stc, 42U);
        size_t r1 = tc_lookup_sym_scoped((sc_slice_c_struct_TcSymKey){ keys, 139U }, 42U, 0U);
        REQUIRE(r0 == &syms[138] && r1 == 138U);
        stc.sym_count = 138U;
        r0 = sc_lookup_sym_scoped(&stc, 42U);
        r1 = tc_lookup_sym_scoped((sc_slice_c_struct_TcSymKey){ keys, 138U }, 42U, 0U);
        REQUIRE(r0 == &syms[136] && r1 == 136U);
        stc.current_tu_id = 2U;
        r0 = sc_lookup_sym_scoped(&stc, 42U);
        r1 = tc_lookup_sym_scoped((sc_slice_c_struct_TcSymKey){ keys, 138U }, 42U, 2U);
        REQUIRE(r0 == &syms[135] && r1 == 135U);
        q_sym_scoped(queries, answers, &keys[135], 4U, 42U, 0U, &qc);
        q_sym_scoped(queries, answers, &keys[135], 3U, 42U, 0U, &qc);
        q_sym_scoped(queries, answers, &keys[135], 3U, 42U, 1U, &qc);
        q_sym_scoped(queries, answers, &keys[135], 3U, 42U, 2U, &qc);
        cmp += 7U;

        const uint32_t sids[3] = { 10U, 20U, 30U };
        q_name_first(queries, answers, sids, 3U, 20U, &qc);
        q_name_first(queries, answers, sids, 3U, 99U, &qc);
        q_struct_idx(queries, answers, sids, 3U, true, 77U, true, 88U, 77U, &qc);
        q_struct_idx(queries, answers, sids, 3U, true, 77U, true, 88U, 88U, &qc);
        q_struct_idx(queries, answers, sids, 3U, true, 77U, true, 88U, 99U, &qc);
        const struct TcEnumVarKey evs[2] = { { 11U, -5 }, { 12U, 42 } };
        q_enum_val(queries, answers, evs, 2U, 11U, &qc);
        q_enum_val(queries, answers, evs, 2U, 99U, &qc);
        const struct TcGlobalKey gks[3] = {
            { 50U, 0U, true, false }, { 50U, 1U, true, true }, { 50U, 0U, false, false },
        };
        q_earlier_global(queries, answers, gks, 3U, 50U, 1U, &qc);
        q_earlier_global(queries, answers, gks, 3U, 50U, 0U, &qc);
        cmp += 9U;

        /* Structural tag token equality (including -0.0 == +0.0 and NaN != NaN) */
        struct TcTagTok tneg0 = { .kind = 5U, .float_val = -0.0, .is_float_lit = true };
        struct TcTagTok tpos0 = { .kind = 5U, .float_val = +0.0, .is_float_lit = true };
        struct TcTagTok tnan = { .kind = 5U, .float_val = 0.0 / 0.0, .is_float_lit = true };
        REQUIRE(tc_same_tag_tokens(true, false, false,
            (sc_slice_c_struct_TcTagTok){ &tneg0, 1U }, (sc_slice_c_struct_TcTagTok){ &tpos0, 1U }));
        REQUIRE(!tc_same_tag_tokens(true, false, false,
            (sc_slice_c_struct_TcTagTok){ &tnan, 1U }, (sc_slice_c_struct_TcTagTok){ &tnan, 1U }));
        struct TcTagTok ti1[2] = { { .kind = 1U, .sym = 7U }, { .kind = 2U, .int_val = 16ULL, .is_int_or_char_lit = true } };
        struct TcTagTok ti2[2] = { { .kind = 1U, .sym = 7U }, { .kind = 2U, .int_val = 16ULL, .is_int_or_char_lit = true, .int_is_unsigned = true } };
        q_same_tag_toks(queries, answers, true, false, false, ti1, 2U, ti1, 2U, &qc);
        q_same_tag_toks(queries, answers, true, true, false, ti1, 2U, ti1, 2U, &qc);
        q_same_tag_toks(queries, answers, true, false, false, ti1, 2U, ti2, 2U, &qc);
        cmp += 5U;

        /* Tag merging plan including >128-decl table (132 entries) */
        struct TcTagDeclDesc big_ds[132] = {};
        enum TcTagMergeFlag big_fl[132] = {};
        for (size_t i = 0U; i < 130U; ++i) {
            big_ds[i] = (struct TcTagDeclDesc){
                .kind = TC_TDECL_STRUCT, .name = (uint32_t)(200U + i), .tag_input = 1U,
                .tok_off = 0U, .tok_len = 2U };
        }
        /* Decl 130: forward of name 200 in input 1; Decl 131: identical def of name 200 in input 2 */
        big_ds[130] = (struct TcTagDeclDesc){ .kind = TC_TDECL_STRUCT, .name = 200U, .tag_input = 1U, .is_forward = true };
        big_ds[131] = (struct TcTagDeclDesc){ .kind = TC_TDECL_STRUCT, .name = 200U, .tag_input = 2U, .tok_off = 0U, .tok_len = 2U };
        struct TcTagMergeOut bm = tc_merge_tags_plan(
            (sc_slice_c_struct_TcTagDeclDesc){ big_ds, 132U },
            (sc_slice_c_struct_TcTagTok){ ti1, 2U },
            (sc_slice_enum_TcTagMergeFlag){ big_fl, 132U });
        REQUIRE(bm.err == TC_TME_OK && big_fl[0] == TC_TMF_KEEP &&
                big_fl[130] == TC_TMF_DROP_REPEATED && big_fl[131] == TC_TMF_DROP_REPEATED);
        /* Forward before def in same input sets TC_TMF_SET_HAS_FORWARD */
        struct TcTagDeclDesc fwd_ds[3] = {
            { .kind = TC_TDECL_STRUCT, .name = 55U, .tag_input = 1U, .is_forward = true },
            { .kind = TC_TDECL_STRUCT, .name = 55U, .tag_input = 1U, .tok_off = 0U, .tok_len = 2U },
            { .kind = TC_TDECL_STRUCT, .name = 55U, .tag_input = 2U, .tok_off = 0U, .tok_len = 2U },
        };
        q_merge_tags(queries, answers, fwd_ds, 3U, ti1, 2U, &qc);
        /* Forward union conflict */
        struct TcTagDeclDesc bad_fwd[2] = {
            { .kind = TC_TDECL_STRUCT, .name = 55U, .tag_input = 1U, .is_forward = true, .is_union = false },
            { .kind = TC_TDECL_STRUCT, .name = 55U, .tag_input = 1U, .is_union = true },
        };
        q_merge_tags(queries, answers, bad_fwd, 2U, ti1, 2U, &qc);
        /* Same-input duplicate def conflict */
        struct TcTagDeclDesc dup_same[2] = {
            { .kind = TC_TDECL_STRUCT, .name = 55U, .tag_input = 1U, .tok_off = 0U, .tok_len = 2U },
            { .kind = TC_TDECL_STRUCT, .name = 55U, .tag_input = 1U, .tok_off = 0U, .tok_len = 2U },
        };
        q_merge_tags(queries, answers, dup_same, 2U, ti1, 2U, &qc);
        cmp += 4U;
    }

    /* ==== Family 13: Tier 2 Built-in call & call-argument contract classifiers ==== */
    ++families;
    {
        struct TcSpawnIn sp_ok = {
            .scoped = true, .arg_count = 3U, .expected_params = 3U,
            .scope_kind = TC_TY_PTR, .scope_has_inner = true, .scope_inner_kind = TC_TY_STRUCT,
            .scope_inner_is_thread_scope = true, .fn_ty_kind = TC_TY_FUNC,
            .fn_param_count = 1U, .fn_has_ret = true, .fn_ret_kind = TC_TY_PRIM, .fn_ret_prim = TC_PRIM_VOID,
        };
        REQUIRE(tc_check_spawn_call(sp_ok) == TC_SPAWN_OK);
        q_spawn(queries, answers, sp_ok, &qc);
        struct TcSpawnIn sp_bad_scope = sp_ok; sp_bad_scope.scope_inner_const = true;
        REQUIRE(tc_check_spawn_call(sp_bad_scope) == TC_SPAWN_BAD_SCOPE);
        q_spawn(queries, answers, sp_bad_scope, &qc);
        struct TcSpawnIn sp_lock = sp_ok; sp_lock.fn_requires_lock_count = 1U;
        REQUIRE(tc_check_spawn_call(sp_lock) == TC_SPAWN_REQUIRES_LOCK);
        q_spawn(queries, answers, sp_lock, &qc);
        struct TcSpawnIn sp_ret = sp_ok; sp_ret.fn_ret_prim = TC_PRIM_F64;
        REQUIRE(tc_check_spawn_call(sp_ret) == TC_SPAWN_BAD_RET_TYPE);
        q_spawn(queries, answers, sp_ret, &qc);
        struct TcSpawnIn sp_for = sp_ok; sp_for.fn_is_foreign_or_filc = true;
        q_spawn(queries, answers, sp_for, &qc);
        cmp += 5U;

        struct TcCellIn c_ok = { .arg_count = 1U, .expected_params = 1U, .has_arg0_type = true,
            .arg0_kind = TC_TY_PTR, .arg0_has_inner = true, .arg0_inner_kind = TC_TY_STRUCT, .arg0_inner_is_cell = true };
        struct TcCellIn c_bad = c_ok; c_bad.arg0_inner_is_cell = false;
        struct TcCellIn c_ar = c_ok; c_ar.arg_count = 2U;
        q_cell(queries, answers, c_ok, &qc);
        q_cell(queries, answers, c_bad, &qc);
        q_cell(queries, answers, c_ar, &qc);
        cmp += 3U;

        struct TcCkdIn k_ok = { .arg_count = 3U, .expected_params = 3U, .arg0_has_type = true,
            .arg0_kind = TC_TY_PTR, .arg0_has_inner = true, .arg0_inner_kind = TC_TY_PRIM, .arg0_inner_prim = TC_PRIM_I32,
            .arg1_kind = TC_TY_PRIM, .arg1_prim = TC_PRIM_I32, .arg2_kind = TC_TY_PRIM, .arg2_prim = TC_PRIM_U64 };
        struct TcCkdIn k_c0 = k_ok; k_c0.arg0_inner_const = true;
        struct TcCkdIn k_b1 = k_ok; k_b1.arg1_prim = TC_PRIM_BOOL;
        struct TcCkdIn k_b2 = k_ok; k_b2.arg2_prim = TC_PRIM_CHAR;
        struct TcCkdIn k_err = k_ok; k_err.any_arg_error = true;
        q_ckd(queries, answers, k_ok, &qc);
        q_ckd(queries, answers, k_c0, &qc);
        q_ckd(queries, answers, k_b1, &qc);
        q_ckd(queries, answers, k_b2, &qc);
        q_ckd(queries, answers, k_err, &qc);
        cmp += 5U;

        q_call_arity(queries, answers, false, 1U, 2U, &qc);
        q_call_arity(queries, answers, false, 3U, 2U, &qc);
        q_call_arity(queries, answers, true, 5U, 2U, &qc);
        struct TcCallArgIn ca_cell = {
            .assign = { .dst = { .kind = TC_TY_PTR, .has_inner = true, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_I32 },
                        .src = { .kind = TC_TY_ARRAY, .has_inner = true, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_I32 },
                        .inner_equal = true, .ignore_null = true, .allow_array_decay = true },
            .projects_into_cell = true, .is_stored_array = true };
        struct TcCallArgIn ca_rval = ca_cell; ca_rval.projects_into_cell = false; ca_rval.is_stored_array = false; ca_rval.call_may_keep_pointer = true;
        struct TcCallArgIn ca_stdout = {
            .assign = { .dst = { .kind = TC_TY_PTR, .has_inner = true, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_CHAR },
                        .src = { .kind = TC_TY_PTR, .has_inner = true, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_U8 },
                        .ignore_null = true, .allow_array_decay = true },
            .stdout_byte_fallback_ok = true };
        q_call_arg(queries, answers, ca_cell, &qc);
        q_call_arg(queries, answers, ca_rval, &qc);
        q_call_arg(queries, answers, ca_stdout, &qc);
        q_bytes_name(queries, answers, "sc_bytes", true, false, &qc);
        q_bytes_name(queries, answers, "sc_bytes", true, true, &qc);
        q_bytes_name(queries, answers, "other", true, false, &qc);
        q_bytes_arg(queries, answers, 1U, true, false, &qc);
        q_bytes_arg(queries, answers, 1U, false, true, &qc);
        q_bytes_arg(queries, answers, 2U, true, false, &qc);
        cmp += 12U;
    }

    /* ==== Family 14: Tier 2 _Generic association selection planner ==== */
    ++families;
    {
        /* 12 associations (>8 heap fallback boundary), match at index 10 */
        struct TcGenericAssoc a12[12] = {};
        uint8_t m12[144] = {};
        enum TcGenericAssocErr e12[12] = {};
        for (size_t i = 0U; i < 11U; ++i) a12[i] = (struct TcGenericAssoc){ .type_valid = true, .matches_control = (i == 10U) };
        a12[11] = (struct TcGenericAssoc){ .is_default = true };
        struct TcGenericPlan p12 = tc_select_generic_plan(
            (sc_slice_c_struct_TcGenericAssoc){ a12, 12U },
            (sc_slice_c_uint8_t){ m12, 144U },
            (sc_slice_enum_TcGenericAssocErr){ e12, 12U });
        REQUIRE(p12.ok && !p12.no_match && p12.selected_idx == 10U);
        q_generic(queries, answers, a12, 12U, m12, &qc);

        /* Default fallback */
        struct TcGenericAssoc adef[3] = {
            { .type_valid = true }, { .is_default = true }, { .type_valid = true },
        };
        uint8_t m3[9] = {};
        q_generic(queries, answers, adef, 3U, m3, &qc);

        /* Duplicate default */
        struct TcGenericAssoc adupdef[2] = { { .is_default = true }, { .is_default = true } };
        uint8_t m2[4] = {};
        q_generic(queries, answers, adupdef, 2U, m2, &qc);

        /* Duplicate compatible type */
        struct TcGenericAssoc adupt[2] = {
            { .type_valid = true, .matches_control = true },
            { .type_valid = true, .matches_control = true },
        };
        uint8_t m2_compat[4] = { 0U, 0U, 1U, 0U };
        q_generic(queries, answers, adupt, 2U, m2_compat, &qc);

        /* Multi-match (distinct non-compatible types both matching control) */
        q_generic(queries, answers, adupt, 2U, m2, &qc);

        /* No match */
        struct TcGenericAssoc anom[2] = { { .type_valid = true }, { .type_valid = true } };
        q_generic(queries, answers, anom, 2U, m2, &qc);
        cmp += 6U;
    }

    /* ==== Planted-fault detectors (14 distinct regressions) ==== */
    {
        const struct TcScalar i64 = { .kind = TC_C_INT, .bits = 64U };
        const struct TcScalar i32 = { .kind = TC_C_INT, .bits = 32U };
        const struct TcScalar u8 = { .kind = TC_C_INT, .bits = 8U, .is_u = true };
        const struct TcScalar bi5 = { .kind = TC_C_INT, .bits = 5U, .bit_precise = true };

        /* 1. Signed 64-bit add overflow must be rejected in INTEGER_CONSTANT */
        REQUIRE(!tc_fold_binary_int(TC_BOP_PLUS,
            (struct TcIntVal){ (uint64_t)INT64_MAX, i64 },
            (struct TcIntVal){ 1ULL, i64 }, i64, TC_FOLD_INTEGER_CONSTANT).ok);
        ++faults;

        /* 2. Signed 64-bit sub overflow must be rejected in STATIC */
        REQUIRE(!tc_fold_binary_int(TC_BOP_MINUS,
            (struct TcIntVal){ (uint64_t)INT64_MIN, i64 },
            (struct TcIntVal){ 1ULL, i64 }, i64, TC_FOLD_STATIC).ok);
        ++faults;

        /* 3. Signed 64-bit mul INT64_MIN * -1 must be rejected */
        REQUIRE(!tc_fold_binary_int(TC_BOP_STAR,
            (struct TcIntVal){ (uint64_t)INT64_MIN, i64 },
            (struct TcIntVal){ (uint64_t)(int64_t)-1, i64 }, i64, TC_FOLD_INTEGER_CONSTANT).ok);
        ++faults;

        /* 4. Signed INT64_MIN / -1 must be rejected */
        REQUIRE(!tc_fold_binary_int(TC_BOP_SLASH,
            (struct TcIntVal){ (uint64_t)INT64_MIN, i64 },
            (struct TcIntVal){ (uint64_t)(int64_t)-1, i64 }, i64, TC_FOLD_VALUE).ok);
        ++faults;

        /* 5. Shift count >= width and negative shift count must be rejected */
        REQUIRE(!tc_fold_binary_int(TC_BOP_LSHIFT,
            (struct TcIntVal){ 1ULL, i32 },
            (struct TcIntVal){ 32ULL, i32 }, i32, TC_FOLD_VALUE).ok);
        REQUIRE(!tc_fold_binary_int(TC_BOP_RSHIFT,
            (struct TcIntVal){ 1ULL, i32 },
            (struct TcIntVal){ (uint64_t)(int64_t)-1, i32 }, i32, TC_FOLD_VALUE).ok);
        ++faults;

        /* 6. _BitInt(5) reduction & narrowing distinction (-1 vs -129 into uint8_t) */
        REQUIRE(tc_fold_reduce(16ULL, bi5) == (uint64_t)(int64_t)-16);
        REQUIRE(!tc_fold_narrows_int((struct TcIntVal){ (uint64_t)(int64_t)-1, i32 },
                                     (struct TcIntVal){ 255ULL, u8 }));
        REQUIRE(tc_fold_narrows_int((struct TcIntVal){ (uint64_t)(int64_t)-129, i32 },
                                    (struct TcIntVal){ 127ULL, u8 }));
        ++faults;

        /* 7. Mangling double-underscore prefix and lowercase hex */
        uint8_t mbuf[64] = {};
        size_t tw = tc_format_mangle_tu(0U, (sc_slice_c_uint8_t){ (const uint8_t *)"f", 1U },
                                        (sc_slice_uint8_t){ mbuf, 10U });
        REQUIRE(tw == 10U && memcmp(mbuf, "__sc_tu0_f", 10U) == 0);
        const uint8_t hi[1] = { 0xABU };
        size_t mw = tc_format_mangle_mod((sc_slice_c_uint8_t){ hi, 1U },
                                         (sc_slice_c_uint8_t){ hi, 1U },
                                         (sc_slice_uint8_t){ mbuf, 16U });
        REQUIRE(mw == 16U && memcmp(mbuf, "msc11_tu_ab_n_ab", 16U) == 0);
        ++faults;

        /* 8. Mangling overflow near SIZE_MAX / 2 must be refused */
        REQUIRE(!tc_mangle_mod_len((SIZE_MAX - 13U) / 2U + 1U, 0U).ok);
        REQUIRE(!tc_mangle_tu_len(0U, SIZE_MAX - 9U).ok);
        ++faults;

        /* 9. Banned libc exact 13 match vs near-miss */
        REQUIRE(tc_is_banned_unsafe_libc((sc_slice_c_uint8_t){ (const uint8_t *)"alloca", 6U }));
        REQUIRE(!tc_is_banned_unsafe_libc((sc_slice_c_uint8_t){ (const uint8_t *)"gets_s", 6U }));
        ++faults;

        /* 10. Bitfield named zero-width rejected, unnamed zero-width accepted */
        REQUIRE(tc_check_bitfield_decl((struct TcBitfieldIn){
            .type_bits = 32U, .width_is_const_int = true, .width = 0, .has_name = true }) == TC_BF_NAMED_ZERO);
        REQUIRE(tc_check_bitfield_decl((struct TcBitfieldIn){
            .type_bits = 32U, .width_is_const_int = true, .width = 0, .has_name = false }) == TC_BF_OK);
        ++faults;

        /* 11. Switch duplicate detector catches duplicate default and matching value */
        const struct TcSwitchCase one[1] = { { .is_default = false, .valid_value = true, .value = -1 } };
        REQUIRE(tc_check_switch_dup((sc_slice_c_struct_TcSwitchCase){ one, 1U },
                                    (struct TcSwitchCase){ .valid_value = true, .value = -1 }));
        ++faults;

        /* 12. LP64 vs LLP64 literal typing differs on 2147483648L */
        REQUIRE(tc_int_literal_prim((uint64_t)INT32_MAX + 1ULL, false, 1U, true, true) == TC_PRIM_LONG);
        REQUIRE(tc_int_literal_prim((uint64_t)INT32_MAX + 1ULL, false, 1U, true, false) == TC_PRIM_LLONG);
        ++faults;

        /* 13. Array byte-fit refuses elem_bytes == 0 and len > INT32_MAX / elem_bytes */
        REQUIRE(!tc_array_bytes_fit(1U, 0U));
        REQUIRE(!tc_array_bytes_fit((uint64_t)INT32_MAX / 4U + 1ULL, 4U));
        ++faults;

        /* 14. Growth planner refuses elem_size == 0 and byte multiplication overflow */
        REQUIRE(!tc_plan_grow(0U, 0U, 16U, 0U).ok);
        REQUIRE(!tc_plan_grow(64U, 64U, 64U, SIZE_MAX / 64U).ok);
        ++faults;

        /* 15. _Owned -> borrow rejected and flagged by tc_owner_into_borrow */
        struct TcTypeDesc p_borrow = { .kind = TC_TY_PTR, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_I32, .has_inner = true };
        struct TcTypeDesc p_owned = p_borrow; p_owned.is_owned = true;
        REQUIRE(!tc_is_assignable((struct TcAssignIn){ p_borrow, p_owned, false, true, true, false }));
        REQUIRE(tc_owner_into_borrow(p_borrow, p_owned));
        ++faults;

        /* 16. nullptr into non-null ptr rejected even with ignore_null=true */
        struct TcTypeDesc null_d = { .kind = TC_TY_NULLPTR };
        REQUIRE(!tc_is_assignable((struct TcAssignIn){ p_borrow, null_d, false, false, true, false }));
        ++faults;

        /* 17. Opaque void *_Owned cannot accept int *_Owned */
        struct TcTypeDesc v_owned = { .kind = TC_TY_PTR, .inner_kind = TC_TY_PRIM, .inner_prim = TC_PRIM_VOID, .is_owned = true, .has_inner = true };
        REQUIRE(!tc_is_assignable((struct TcAssignIn){ v_owned, p_owned, false, false, false, false }));
        ++faults;

        /* 18. Pointer join rejects incompatible array-pointee qualifiers (const vs volatile) */
        struct TcTypeDesc pa_c = { .kind = TC_TY_PTR, .inner_kind = TC_TY_ARRAY, .inner_quals = { .is_const = true }, .has_inner = true };
        struct TcTypeDesc pa_v = { .kind = TC_TY_PTR, .inner_kind = TC_TY_ARRAY, .inner_quals = { .is_volatile = true }, .has_inner = true };
        REQUIRE(!tc_join_pointers_plan((struct TcJoinPtrIn){ pa_c, pa_v, true }).ok);
        ++faults;

        /* 19. Local const slice re-slice allowed vs static const slice rejected */
        struct TcWriteIn w_sl = { .target_kind = TC_TY_SLICE, .is_lvalue = true, .is_ident = true,
            .ident_found = true, .ident_has_type = true, .ident_type_kind = TC_TY_SLICE, .ident_is_const = true };
        REQUIRE(tc_check_write_target(w_sl) == TC_WRITE_OK);
        w_sl.ident_is_static_storage = true;
        REQUIRE(tc_check_write_target(w_sl) == TC_WRITE_CONST_OBJECT);
        ++faults;

        /* 20. Tagged-union tag write (SC0502) and counted_by write (SC0503) rejected */
        struct TcWriteIn w_tag = { .target_kind = TC_TY_ENUM, .is_lvalue = true, .is_member = true,
            .member_base_kind = TC_TY_STRUCT, .member_is_tagged_tag = true };
        REQUIRE(tc_check_write_target(w_tag) == TC_WRITE_TAGGED_LOCK);
        w_tag.member_is_count_locked = true;
        REQUIRE(tc_check_write_target(w_tag) == TC_WRITE_TAGGED_AND_COUNT_LOCK);
        ++faults;

        /* 21. Packed field rejects volatile and non-byte-aligned arrays */
        REQUIRE(!tc_supported_packed_field((struct TcPackedFieldIn){ .any_volatile = true, .leaf_kind = TC_TY_PRIM, .leaf_prim = TC_PRIM_I32 }));
        REQUIRE(!tc_supported_packed_field((struct TcPackedFieldIn){ .top_is_array = true, .top_align = 4U, .leaf_kind = TC_TY_PRIM, .leaf_prim = TC_PRIM_I32 }));
        ++faults;

        /* 22. Tagged-union omitted non-nullable active variant rejected */
        struct TcFieldMeta zf[2] = {
            { .name = 1U }, { .name = 2U, .is_union_variant = true, .zero_invalid = true, .when_val = 0 },
        };
        struct TcTaggedVerifyOut zv = tc_tagged_init_verify((sc_slice_c_struct_TcFieldMeta){ zf, 2U }, false, true, 0, false, 0U);
        REQUIRE(zv.err == TC_TINIT_ZERO_INVALID_VARIANT && zv.zero_invalid_count == 1U);
        ++faults;

        /* 23. Scoped symbol lookup hides other-TU static while exposing extern */
        struct TcSymKey sk[2] = {
            { .name = 7U, .orig_name = 7U, .scope_depth = 0U, .tu_id = 0U, .is_tu_private = false },
            { .name = 88U, .orig_name = 7U, .scope_depth = 0U, .tu_id = 1U, .is_tu_private = true },
        };
        REQUIRE(tc_lookup_sym_scoped((sc_slice_c_struct_TcSymKey){ sk, 2U }, 7U, 0U) == 0U);
        REQUIRE(tc_lookup_sym_scoped((sc_slice_c_struct_TcSymKey){ sk, 2U }, 7U, 1U) == 1U);
        ++faults;

        /* 24. Tag merge rejects same-input duplicate definition even with identical tokens */
        struct TcTagTok t1[1] = { { .kind = 1U, .sym = 3U } };
        struct TcTagDeclDesc d_same[2] = {
            { .kind = TC_TDECL_STRUCT, .name = 9U, .tag_input = 1U, .tok_off = 0U, .tok_len = 1U },
            { .kind = TC_TDECL_STRUCT, .name = 9U, .tag_input = 1U, .tok_off = 0U, .tok_len = 1U },
        };
        enum TcTagMergeFlag df[2] = {};
        REQUIRE(tc_merge_tags_plan((sc_slice_c_struct_TcTagDeclDesc){ d_same, 2U },
                                   (sc_slice_c_struct_TcTagTok){ t1, 1U },
                                   (sc_slice_enum_TcTagMergeFlag){ df, 2U }).err == TC_TME_CONFLICT_OR_REPEATED);
        ++faults;

        /* 25. Spawn rejects [[sc::requires_lock]] and float-returning thread entry */
        struct TcSpawnIn s_base = { .arg_count = 2U, .expected_params = 2U, .fn_ty_kind = TC_TY_FUNC,
            .fn_param_count = 1U, .fn_has_ret = true, .fn_ret_kind = TC_TY_PRIM, .fn_ret_prim = TC_PRIM_F32 };
        REQUIRE(tc_check_spawn_call(s_base) == TC_SPAWN_BAD_RET_TYPE);
        s_base.fn_requires_lock_count = 1U;
        REQUIRE(tc_check_spawn_call(s_base) == TC_SPAWN_REQUIRES_LOCK);
        ++faults;

        /* 26. ckd_* rejects const result pointer and bool operand */
        struct TcCkdIn ck = { .arg_count = 3U, .expected_params = 3U, .arg0_has_type = true,
            .arg0_kind = TC_TY_PTR, .arg0_has_inner = true, .arg0_inner_const = true,
            .arg0_inner_kind = TC_TY_PRIM, .arg0_inner_prim = TC_PRIM_I32,
            .arg1_kind = TC_TY_PRIM, .arg1_prim = TC_PRIM_BOOL,
            .arg2_kind = TC_TY_PRIM, .arg2_prim = TC_PRIM_I32 };
        REQUIRE(tc_check_ckd_call(ck) == TC_CKD_BAD_RESULT_PTR);
        ck.arg0_inner_const = false;
        REQUIRE(tc_check_ckd_call(ck) == TC_CKD_BAD_ARG1);
        ++faults;

        /* 27. _Generic rejects duplicate default, duplicate compatible type, and no match */
        struct TcGenericAssoc ga[2] = { { .type_valid = true, .matches_control = true },
                                        { .type_valid = true, .matches_control = true } };
        uint8_t gm_dup[4] = { 0U, 0U, 1U, 0U };
        enum TcGenericAssocErr ge[2] = {};
        struct TcGenericPlan gp = tc_select_generic_plan(
            (sc_slice_c_struct_TcGenericAssoc){ ga, 2U },
            (sc_slice_c_uint8_t){ gm_dup, 4U },
            (sc_slice_enum_TcGenericAssocErr){ ge, 2U });
        REQUIRE(!gp.ok && !gp.no_match && ge[1] == TC_GEN_AERR_DUP_TYPE);
        struct TcGenericAssoc gnone[1] = { { .type_valid = true } };
        uint8_t gm1[1] = {};
        gp = tc_select_generic_plan(
            (sc_slice_c_struct_TcGenericAssoc){ gnone, 1U },
            (sc_slice_c_uint8_t){ gm1, 1U },
            (sc_slice_enum_TcGenericAssocErr){ ge, 1U });
        REQUIRE(!gp.ok && gp.no_match);
        ++faults;

        /* 28. sc_bytes shadowed by local/global declaration is not treated as builtin */
        REQUIRE(tc_is_bytes_call_name((sc_slice_c_uint8_t){ (const uint8_t *)"sc_bytes", 8U }, true, false));
        REQUIRE(!tc_is_bytes_call_name((sc_slice_c_uint8_t){ (const uint8_t *)"sc_bytes", 8U }, true, true));
        ++faults;
    }

    REQUIRE(fclose(diag_fp) == 0);
    free(diag_buf);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);

    *out = (TypeckCounts){
        .families = families,
        .comparisons = cmp,
        .faults = faults,
        .queries = qc,
    };
}
