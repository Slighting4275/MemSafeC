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
        };
        for (size_t i = 0U; i < sizeof PROGS / sizeof *PROGS; ++i) {
            compare_typeck_prog(PROGS[i], lp64, false, nullptr, &cmp);
            compare_typeck_prog(PROGS[i], llp64, false, nullptr, &cmp);
        }
        /* Multi-TU mangling paths: both __sc_tu<id>_ and msc11_tu_<hex>_n_<hex>. */
        compare_typeck_prog(PROGS[7], lp64, true, nullptr, &cmp);
        compare_typeck_prog(PROGS[7], lp64, true, "pkg/alpha", &cmp);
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
