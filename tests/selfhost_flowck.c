/* See selfhost_flowck.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_flowck.h"
#include "check/check.h"
#include "common/target.h"
#include "flowck_sc.h"
#include "front/lex.h"
#include "front/parse.h"
#include "mir/lower.h"
#include "sema/typeck.h"
#include "test_process.h"

#include <inttypes.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Forward declaration for Stage 0's src/check/flowck.c twin. */
[[nodiscard]] bool stage0_check_flow(ScDiagEngine *diag, const ScMirProgram *prog);

#define sc_check_flow stage0_check_flow
#include "check/flowck.c"
#undef sc_check_flow

/* ---- Conversion & equality helpers -------------------------------------- */

static struct FlowSlot to_flow_slot(ScFlowSlot s) {
    return (struct FlowSlot){
        .null_st = (enum FlowNullState)s.null_st,
        .has_tag = s.has_tag,
        .tag_unreachable = s.tag_unreachable,
        .known_tag = s.known_tag,
    };
}

static bool same_slot(ScFlowSlot a, struct FlowSlot b) {
    return (unsigned)a.null_st == (unsigned)b.null_st &&
           a.has_tag == b.has_tag &&
           a.tag_unreachable == b.tag_unreachable &&
           a.known_tag == b.known_tag;
}

static struct FlowLocalDesc to_flow_local(const ScType *t) {
    const bool has_type = (t != nullptr);
    const bool is_ptr = has_type && t->kind == SC_TY_PTR;
    const ScType *inner = is_ptr ? t->ptr.inner : nullptr;
    return (struct FlowLocalDesc){
        .has_type = has_type,
        .type_kind = has_type ? (enum FlowTypeKind)t->kind : FLOW_TY_ERROR,
        .ptr_is_nullable = is_ptr && t->ptr.is_nullable,
        .ptr_has_inner = (inner != nullptr),
        .ptr_inner_is_const = (inner != nullptr && inner->is_const),
        .ptr_inner_is_interior_mutable = (inner != nullptr && sc_type_is_interior_mutable(inner)),
    };
}

static struct FlowPlaceDesc to_flow_place(ScMirPlace p) {
    return (struct FlowPlaceDesc){
        .local = p.local,
        .field_depth = p.field_depth,
        .has_deref = p.has_deref,
        .has_index = p.has_index,
    };
}

/* ---- Harness query emitters --------------------------------------------- */

static void emit_slot(FILE *f, struct FlowSlot s) {
    fprintf(f, "%u %u %u %" PRIu64,
            (unsigned)s.null_st, s.has_tag ? 1U : 0U,
            s.tag_unreachable ? 1U : 0U, (uint64_t)s.known_tag);
}

static void emit_local(FILE *f, struct FlowLocalDesc d) {
    fprintf(f, "%u %u %u %u %u %u",
            d.has_type ? 1U : 0U, (unsigned)d.type_kind,
            d.ptr_is_nullable ? 1U : 0U, d.ptr_has_inner ? 1U : 0U,
            d.ptr_inner_is_const ? 1U : 0U, d.ptr_inner_is_interior_mutable ? 1U : 0U);
}

static void emit_place(FILE *f, struct FlowPlaceDesc p) {
    fprintf(f, "%" PRIu32 " %u %u %u",
            p.local, (unsigned)p.field_depth,
            p.has_deref ? 1U : 0U, p.has_index ? 1U : 0U);
}

static void emit_stmt(FILE *f, struct FlowStmtDesc s) {
    fprintf(f, "%u ", (unsigned)s.kind);
    emit_place(f, s.dst);
    fputc(' ', f);
    emit_place(f, s.src);
    fprintf(f, " %u %u %" PRIu64,
            s.is_mut ? 1U : 0U, s.in_unsafe ? 1U : 0U, (uint64_t)s.tag_val);
}

static void q_join(FILE *q, FILE *a, struct FlowSlot x, struct FlowSlot y, size_t *qc) {
    const struct FlowSlot r = flow_join(x, y);
    fputs("J ", q);
    emit_slot(q, x);
    fputc(' ', q);
    emit_slot(q, y);
    fputc('\n', q);
    emit_slot(a, r);
    fputc('\n', a);
    ++*qc;
}

static void q_init_null(FILE *q, FILE *a, struct FlowLocalDesc d, size_t *qc) {
    const enum FlowNullState r = flow_initial_null_state(d);
    fputs("I ", q);
    emit_local(q, d);
    fputc('\n', q);
    fprintf(a, "%u\n", (unsigned)r);
    ++*qc;
}

static void q_whole_local(FILE *q, FILE *a, size_t local_count, struct FlowPlaceDesc p, size_t *qc) {
    const bool r = flow_whole_local(local_count, p);
    fprintf(q, "W %zu ", local_count);
    emit_place(q, p);
    fputc('\n', q);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_local_forgets(FILE *q, FILE *a, struct FlowLocalDesc d, size_t *qc) {
    const bool r = flow_local_forgets_tag(d);
    fputs("L ", q);
    emit_local(q, d);
    fputc('\n', q);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_forget_tags(FILE *q, FILE *a, const struct FlowLocalDesc *locals,
                          const struct FlowSlot *init_st, size_t n, size_t *qc) {
    REQUIRE(n <= 128U);
    struct FlowSlot st[128] = {};
    for (size_t i = 0U; i < n; ++i) st[i] = init_st[i];
    flow_forget_pointer_tags(
        (sc_slice_c_struct_FlowLocalDesc){ .ptr = locals, .len = n },
        (sc_slice_struct_FlowSlot){ .ptr = st, .len = n });
    fprintf(q, "F %zu", n);
    for (size_t i = 0U; i < n; ++i) { fputc(' ', q); emit_local(q, locals[i]); }
    for (size_t i = 0U; i < n; ++i) { fputc(' ', q); emit_slot(q, init_st[i]); }
    fputc('\n', q);
    for (size_t i = 0U; i < n; ++i) {
        if (i > 0U) fputc(' ', a);
        emit_slot(a, st[i]);
    }
    fputc('\n', a);
    ++*qc;
}

static void q_transfer(FILE *q, FILE *a, const struct FlowLocalDesc *locals, size_t n_locals,
                       const struct FlowSlot *init_st, const struct FlowStmtDesc *stmts,
                       size_t n_stmts, uint32_t block_idx, bool emit_diags, size_t *qc) {
    REQUIRE(n_locals <= 128U && n_stmts <= 256U);
    struct FlowSlot st[128] = {};
    struct FlowDiagEvent diags[256] = {};
    for (size_t i = 0U; i < n_locals; ++i) st[i] = init_st[i];
    const size_t emitted = flow_transfer_block(
        (sc_slice_c_struct_FlowLocalDesc){ .ptr = locals, .len = n_locals },
        (sc_slice_c_struct_FlowStmtDesc){ .ptr = stmts, .len = n_stmts },
        0U, n_stmts, block_idx,
        (sc_slice_struct_FlowSlot){ .ptr = st, .len = n_locals },
        emit_diags,
        (sc_slice_struct_FlowDiagEvent){ .ptr = diags, .len = 256U },
        0U);
    fprintf(q, "T %zu %zu %" PRIu32 " %u", n_locals, n_stmts, block_idx, emit_diags ? 1U : 0U);
    for (size_t i = 0U; i < n_locals; ++i) { fputc(' ', q); emit_local(q, locals[i]); }
    for (size_t i = 0U; i < n_locals; ++i) { fputc(' ', q); emit_slot(q, init_st[i]); }
    for (size_t i = 0U; i < n_stmts; ++i) { fputc(' ', q); emit_stmt(q, stmts[i]); }
    fputc('\n', q);
    fprintf(a, "%zu", emitted);
    for (size_t i = 0U; i < emitted; ++i) {
        fprintf(a, " %u:%" PRIu32 ":%" PRIu32,
                (unsigned)diags[i].kind, diags[i].block_idx, diags[i].stmt_idx);
    }
    for (size_t i = 0U; i < n_locals; ++i) { fputc(' ', a); emit_slot(a, st[i]); }
    fputc('\n', a);
    ++*qc;
}

static void q_solve(FILE *q, FILE *a, const struct FlowLocalDesc *locals, size_t n_locals,
                    const struct FlowBlockDesc *blocks, size_t n_blocks,
                    const uint32_t *preds, size_t n_preds,
                    const struct FlowStmtDesc *stmts, size_t n_stmts,
                    bool emit_diags, size_t *qc) {
    const size_t total_slots = n_blocks * n_locals;
    REQUIRE(n_locals <= 128U && n_blocks <= 128U && n_preds <= 256U && n_stmts <= 256U && total_slots <= 1024U);
    struct FlowSlot in_st[1024] = {};
    struct FlowSlot out_st[1024] = {};
    struct FlowSlot tmp[128] = {};
    struct FlowDiagEvent diags[256] = {};
    const size_t emitted = flow_solve_func(
        (sc_slice_c_struct_FlowLocalDesc){ .ptr = locals, .len = n_locals },
        (sc_slice_c_struct_FlowBlockDesc){ .ptr = blocks, .len = n_blocks },
        (sc_slice_c_uint32_t){ .ptr = preds, .len = n_preds },
        (sc_slice_c_struct_FlowStmtDesc){ .ptr = stmts, .len = n_stmts },
        (sc_slice_struct_FlowSlot){ .ptr = in_st, .len = total_slots },
        (sc_slice_struct_FlowSlot){ .ptr = out_st, .len = total_slots },
        (sc_slice_struct_FlowSlot){ .ptr = tmp, .len = n_locals },
        emit_diags,
        (sc_slice_struct_FlowDiagEvent){ .ptr = diags, .len = 256U });
    fprintf(q, "S %zu %zu %zu %zu %u", n_locals, n_blocks, n_preds, n_stmts, emit_diags ? 1U : 0U);
    for (size_t i = 0U; i < n_locals; ++i) { fputc(' ', q); emit_local(q, locals[i]); }
    for (size_t i = 0U; i < n_blocks; ++i) {
        fprintf(q, " %zu %zu %zu %zu", blocks[i].stmt_start, blocks[i].stmt_count,
                blocks[i].pred_start, blocks[i].pred_count);
    }
    for (size_t i = 0U; i < n_preds; ++i) fprintf(q, " %" PRIu32, preds[i]);
    for (size_t i = 0U; i < n_stmts; ++i) { fputc(' ', q); emit_stmt(q, stmts[i]); }
    fputc('\n', q);
    fprintf(a, "%zu", emitted);
    for (size_t i = 0U; i < emitted; ++i) {
        fprintf(a, " %u:%" PRIu32 ":%" PRIu32,
                (unsigned)diags[i].kind, diags[i].block_idx, diags[i].stmt_idx);
    }
    for (size_t i = 0U; i < total_slots; ++i) { fputc(' ', a); emit_slot(a, out_st[i]); }
    fputc('\n', a);
    ++*qc;
}

/* ---- Differential comparison of Stage 0 vs shipped sc_check_flow -------- */

typedef struct FlowDiagResult {
    bool ok;
    uint32_t error_count;
    uint32_t warning_count;
    char *buf;
    size_t len;
} FlowDiagResult;

static void run_flow_one(const ScMirProgram *prog, const ScSourceManager *sm,
                         bool use_stage0, FlowDiagResult *out) {
    *out = (FlowDiagResult){};
    FILE *df = open_memstream(&out->buf, &out->len);
    REQUIRE(df != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, sm, df);
    out->ok = use_stage0 ? stage0_check_flow(&diag, prog) : sc_check_flow(&diag, prog);
    out->error_count = diag.error_count;
    out->warning_count = diag.warning_count;
    REQUIRE(fclose(df) == 0);
}

static void compare_flow_program(const ScMirProgram *prog, const ScSourceManager *sm,
                                 bool expect_ok, uint32_t expect_errors,
                                 const char *expect_code, size_t *comparisons) {
    FlowDiagResult r0, r1;
    run_flow_one(prog, sm, true, &r0);
    run_flow_one(prog, sm, false, &r1);

    if (r0.ok != r1.ok || r0.error_count != r1.error_count ||
        r0.warning_count != r1.warning_count || r0.len != r1.len ||
        (r0.len > 0U && memcmp(r0.buf, r1.buf, r0.len) != 0)) {
        fprintf(stderr, "flowck differential mismatch:\n--- stage0 (ok=%d errs=%u) ---\n%s\n"
                        "--- shipped (ok=%d errs=%u) ---\n%s\n",
                r0.ok, r0.error_count, r0.buf ? r0.buf : "",
                r1.ok, r1.error_count, r1.buf ? r1.buf : "");
        REQUIRE(false);
    }
    if (r0.ok != expect_ok || r0.error_count != expect_errors) {
        fprintf(stderr, "flowck unexpected count: ok=%d (expect %d) errs=%u (expect %u)\n%s\n",
                r0.ok, expect_ok, r0.error_count, expect_errors, r1.buf ? r1.buf : "");
    }
    REQUIRE(r0.ok == expect_ok);
    REQUIRE(r0.error_count == expect_errors);
    if (expect_code != nullptr) {
        REQUIRE(r1.buf != nullptr && strstr(r1.buf, expect_code) != nullptr);
    }

    /* diag == nullptr must be a safe no-op returning true in shipped host. */
    REQUIRE(sc_check_flow(nullptr, prog));

    free(r0.buf);
    free(r1.buf);
    ++*comparisons;
}

/* ---- End-to-end Safe C23 compile-and-check parity ----------------------- */

typedef struct FlowE2eCtx {
    ScArena arena;
    ScSourceManager srcmgr;
    ScInterner intern;
    ScTokenVec tokens;
    ScTranslationUnit tu;
    ScSemaContext sema;
    ScMirProgram prog;
} FlowE2eCtx;

static void compare_flow_source(const char *src, bool expect_ok, uint32_t expect_errors,
                                const char *expect_code, size_t *comparisons) {
    FlowE2eCtx ctx = {};
    sc_arena_init(&ctx.arena, 32768);
    sc_srcmgr_init(&ctx.srcmgr);
    sc_intern_init(&ctx.intern, &ctx.arena, 256);
    sc_tokvec_init(&ctx.tokens);

    char *fe_buf = nullptr;
    size_t fe_len = 0U;
    FILE *fe_f = open_memstream(&fe_buf, &fe_len);
    REQUIRE(fe_f != nullptr);
    ScDiagEngine fe_diag = {};
    sc_diag_init(&fe_diag, &ctx.srcmgr, fe_f);

    const ScFileId fid = sc_srcmgr_add_buffer(&ctx.srcmgr, "flowck_diff.sc", src, strlen(src));
    if (!sc_lex_file(&ctx.srcmgr, &ctx.intern, &fe_diag, fid, &ctx.tokens) ||
        !sc_parse(&ctx.arena, &ctx.intern, &fe_diag, &ctx.tokens, &ctx.tu)) {
        fflush(fe_f);
        fprintf(stderr, "flowck e2e frontend failed:\n%s\nsource:\n%s\n", fe_buf ? fe_buf : "", src);
        REQUIRE(false);
    }
    const ScTargetInfo target = sc_target_default();
    if (!sc_typecheck(&ctx.arena, &ctx.intern, &fe_diag, &target, &ctx.tu, &ctx.sema) ||
        !sc_lower_to_mir(&ctx.arena, &ctx.intern, &fe_diag, &ctx.sema, &ctx.tu, &ctx.prog)) {
        fflush(fe_f);
        fprintf(stderr, "flowck e2e sema/mir failed:\n%s\nsource:\n%s\n", fe_buf ? fe_buf : "", src);
        REQUIRE(false);
    }
    REQUIRE(fclose(fe_f) == 0);
    free(fe_buf);

    compare_flow_program(&ctx.prog, &ctx.srcmgr, expect_ok, expect_errors, expect_code, comparisons);

    sc_mir_program_destroy(&ctx.prog);
    sc_sema_destroy(&ctx.sema);
    sc_tokvec_destroy(&ctx.tokens);
    sc_srcmgr_destroy(&ctx.srcmgr);
    sc_intern_destroy(&ctx.intern);
    sc_arena_destroy(&ctx.arena);
}

/* ---- Main qualification entry point ------------------------------------- */

void selfhost_flowck_cases(FILE *queries, FILE *answers, FlowckCounts *out) {
    *out = (FlowckCounts){};
    size_t families = 0U, comparisons = 0U, faults = 0U, qc = 0U;

    /* Shared synthetic ScType fixtures for MIR differential tests. */
    ScType ty_i32 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
    ScType ty_const_i32 = { .kind = SC_TY_PRIM, .is_const = true, .prim = SC_PRIM_I32 };
    ScType ty_nullptr = { .kind = SC_TY_NULLPTR };
    ScType ty_ptr_nonnull = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_i32, .is_nullable = false } };
    ScType ty_ptr_nullable = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_i32, .is_nullable = true } };
    ScType ty_ptr_const_plain = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_const_i32, .is_nullable = false } };
    ScType ty_ptr_null_inner = { .kind = SC_TY_PTR, .ptr = { .inner = nullptr, .is_nullable = false } };

    ScStructInfo rec_plain = { .is_interior_mutable = false };
    ScStructInfo rec_cell = { .is_cell = true, .is_interior_mutable = true };
    ScStructInfo rec_opaque = { .completion_order = SIZE_MAX, .is_interior_mutable = true };

    ScType ty_const_rec_plain = { .kind = SC_TY_STRUCT, .is_const = true, .record = &rec_plain };
    ScType ty_const_rec_cell = { .kind = SC_TY_STRUCT, .is_const = true, .record = &rec_cell };
    ScType ty_const_rec_opaque = { .kind = SC_TY_STRUCT, .is_const = true, .record = &rec_opaque };
    ScType ty_const_arr_cell = { .kind = SC_TY_ARRAY, .is_const = true, .array = { .elem = &ty_const_rec_cell, .len = 4U } };

    ScType ty_ptr_const_rec_plain = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_const_rec_plain } };
    ScType ty_ptr_const_rec_cell = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_const_rec_cell } };
    ScType ty_ptr_const_rec_opaque = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_const_rec_opaque } };
    ScType ty_ptr_const_arr_cell = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_const_arr_cell } };
    ScType ty_arr_i32 = { .kind = SC_TY_ARRAY, .array = { .elem = &ty_i32, .len = 4U } };
    ScType ty_slice_i32 = { .kind = SC_TY_SLICE, .slice = { .elem = &ty_i32 } };

    /* =====================================================================
     * Family 1: Exhaustive 4x4 ScNullState x tag_unreachable x has_tag x
     *           int64_t known_tag (INT64_MIN, -1, 0, INT64_MAX) lattice joins
     * ===================================================================== */
    ++families;
    {
        static const ScNullState NULL_STATES[4] = {
            SC_NULL_UNREACHABLE, SC_NULL_NONNULL, SC_NULL_NULLABLE, SC_NULL_NULL,
        };
        static const int64_t TAG_VALS[4] = { INT64_MIN, -1, 0, INT64_MAX };

        for (size_t na = 0U; na < 4U; ++na) {
            for (size_t nb = 0U; nb < 4U; ++nb) {
                for (unsigned ua = 0U; ua < 2U; ++ua) {
                    for (unsigned ub = 0U; ub < 2U; ++ub) {
                        for (unsigned ha = 0U; ha < 2U; ++ha) {
                            for (unsigned hb = 0U; hb < 2U; ++hb) {
                                for (size_t ta = 0U; ta < 4U; ++ta) {
                                    for (size_t tb = 0U; tb < 4U; ++tb) {
                                        const ScFlowSlot sa = {
                                            .null_st = NULL_STATES[na],
                                            .has_tag = ha != 0U,
                                            .tag_unreachable = ua != 0U,
                                            .known_tag = TAG_VALS[ta],
                                        };
                                        const ScFlowSlot sb = {
                                            .null_st = NULL_STATES[nb],
                                            .has_tag = hb != 0U,
                                            .tag_unreachable = ub != 0U,
                                            .known_tag = TAG_VALS[tb],
                                        };
                                        const ScFlowSlot ref = sc_flow_join(sa, sb);
                                        const struct FlowSlot got = flow_join(to_flow_slot(sa), to_flow_slot(sb));
                                        REQUIRE(same_slot(ref, got));
                                        ++comparisons;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        /* Emit rich representative + boundary harness queries (all 4x4 null
         * states and all tag unreachable/has_tag/INT64_MIN..-1..0..INT64_MAX). */
        for (size_t na = 0U; na < 4U; ++na) {
            for (size_t nb = 0U; nb < 4U; ++nb) {
                const struct FlowSlot a = {
                    .null_st = (enum FlowNullState)na,
                    .has_tag = (na % 2U) == 1U,
                    .tag_unreachable = (na == 0U),
                    .known_tag = TAG_VALS[na],
                };
                const struct FlowSlot b = {
                    .null_st = (enum FlowNullState)nb,
                    .has_tag = (nb % 2U) == 1U,
                    .tag_unreachable = (nb == 0U),
                    .known_tag = TAG_VALS[nb],
                };
                q_join(queries, answers, a, b, &qc);
            }
        }
        /* Explicit tag-only boundary pairs: INT64_MIN, -1, 0, INT64_MAX. */
        for (size_t t = 0U; t < 4U; ++t) {
            const struct FlowSlot same_a = { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = TAG_VALS[t] };
            const struct FlowSlot diff_b = { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = TAG_VALS[(t + 1U) % 4U] };
            const struct FlowSlot unreach = { .null_st = FLOW_NULL_UNREACHABLE, .tag_unreachable = true, .known_tag = 77 };
            q_join(queries, answers, same_a, same_a, &qc);
            q_join(queries, answers, same_a, diff_b, &qc);
            q_join(queries, answers, unreach, same_a, &qc);
            q_join(queries, answers, same_a, unreach, &qc);
        }
    }

    /* =====================================================================
     * Family 2: sc_initial_null_state & sc_whole_local boundaries
     * ===================================================================== */
    ++families;
    {
        const ScType *types[] = {
            nullptr, &ty_i32, &ty_nullptr, &ty_ptr_nonnull, &ty_ptr_nullable,
            &ty_ptr_const_plain, &ty_ptr_null_inner, &ty_const_rec_plain,
            &ty_arr_i32, &ty_slice_i32,
        };
        for (size_t i = 0U; i < sizeof types / sizeof *types; ++i) {
            const ScNullState ref = sc_initial_null_state(types[i]);
            const struct FlowLocalDesc d = to_flow_local(types[i]);
            const enum FlowNullState got = flow_initial_null_state(d);
            REQUIRE((unsigned)ref == (unsigned)got);
            q_init_null(queries, answers, d, &qc);
            ++comparisons;
        }
        /* All FlowTypeKind enum values with ptr_is_nullable false/true. */
        for (unsigned k = 0U; k <= (unsigned)FLOW_TY_FUNC; ++k) {
            for (unsigned nul = 0U; nul < 2U; ++nul) {
                ScType synthetic = { .kind = (ScTypeKind)k };
                if (synthetic.kind == SC_TY_PTR) synthetic.ptr.is_nullable = (nul != 0U);
                const ScNullState ref = sc_initial_null_state(&synthetic);
                const struct FlowLocalDesc d = to_flow_local(&synthetic);
                REQUIRE((unsigned)ref == (unsigned)flow_initial_null_state(d));
                q_init_null(queries, answers, d, &qc);
                ++comparisons;
            }
        }

        /* sc_whole_local exhaustive matrix */
        static const uint32_t COUNTS[] = { 0U, 1U, 5U };
        static const uint32_t LOCALS[] = { 0U, 1U, 4U, 5U, SC_LOCAL_NONE };
        static const uint8_t DEPTHS[] = { 0U, 1U, 8U };
        for (size_t ci = 0U; ci < sizeof COUNTS / sizeof *COUNTS; ++ci) {
            ScMirFunc fn = { .local_count = COUNTS[ci] };
            for (size_t li = 0U; li < sizeof LOCALS / sizeof *LOCALS; ++li) {
                for (size_t di = 0U; di < sizeof DEPTHS / sizeof *DEPTHS; ++di) {
                    for (unsigned dr = 0U; dr < 2U; ++dr) {
                        for (unsigned ix = 0U; ix < 2U; ++ix) {
                            const ScMirPlace p = {
                                .local = LOCALS[li],
                                .field_depth = DEPTHS[di],
                                .has_deref = dr != 0U,
                                .has_index = ix != 0U,
                            };
                            const bool ref = sc_whole_local(&fn, p);
                            const bool got = flow_whole_local(fn.local_count, to_flow_place(p));
                            REQUIRE(ref == got);
                            ++comparisons;
                            if (di <= 1U && (li == 0U || li == 3U || li == 4U) && ci != 1U) {
                                q_whole_local(queries, answers, fn.local_count, to_flow_place(p), &qc);
                            }
                        }
                    }
                }
            }
        }
    }

    /* =====================================================================
     * Family 3: sc_forget_pointer_tags (SC_MIR_CALL & SC_MIR_RESET_TAG with
     *           dst.local >= local_count; non-const, null inner, [[sc::cell]],
     *           opaque interior-mutable, array of cell vs immutable const T *
     *           & non-pointers)
     * ===================================================================== */
    ++families;
    {
        ScMirLocal mir_locals[10] = {
            { .id = 0U, .type = &ty_ptr_nonnull },        /* non-const ptr -> FORGET */
            { .id = 1U, .type = &ty_ptr_nullable },       /* non-const nullable ptr -> FORGET */
            { .id = 2U, .type = &ty_ptr_null_inner },     /* null inner ptr -> FORGET */
            { .id = 3U, .type = &ty_ptr_const_rec_cell }, /* const [[sc::cell]]* -> FORGET */
            { .id = 4U, .type = &ty_ptr_const_rec_opaque }, /* const opaque* -> FORGET */
            { .id = 5U, .type = &ty_ptr_const_arr_cell }, /* const (cell[4])* -> FORGET */
            { .id = 6U, .type = &ty_ptr_const_plain },    /* const int* -> KEEP */
            { .id = 7U, .type = &ty_ptr_const_rec_plain },/* const struct* -> KEEP */
            { .id = 8U, .type = &ty_i32 },                /* non-pointer -> KEEP */
            { .id = 9U, .type = nullptr },                /* nullptr type -> KEEP */
        };
        ScMirFunc fn = { .locals = mir_locals, .local_count = 10U };
        ScFlowSlot ref_st[10] = {};
        struct FlowLocalDesc f_locals[10] = {};
        struct FlowSlot f_st[10] = {};
        for (size_t l = 0U; l < 10U; ++l) {
            ref_st[l] = (ScFlowSlot){ .null_st = SC_NULL_NONNULL, .has_tag = true, .known_tag = (int64_t)(l + 10U) };
            f_locals[l] = to_flow_local(mir_locals[l].type);
            f_st[l] = to_flow_slot(ref_st[l]);
            q_local_forgets(queries, answers, f_locals[l], &qc);
        }
        q_forget_tags(queries, answers, f_locals, f_st, 10U, &qc);

        sc_forget_pointer_tags(&fn, ref_st);
        flow_forget_pointer_tags(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = f_locals, .len = 10U },
            (sc_slice_struct_FlowSlot){ .ptr = f_st, .len = 10U });
        for (size_t l = 0U; l < 10U; ++l) {
            REQUIRE(same_slot(ref_st[l], f_st[l]));
            const bool expect_kept = (l >= 6U);
            REQUIRE(f_st[l].has_tag == expect_kept);
            ++comparisons;
        }

        /* Full MIR differential for SC_MIR_CALL and SC_MIR_RESET_TAG (dst >= local_count). */
        for (unsigned via_reset = 0U; via_reset < 2U; ++via_reset) {
            ScMirStmt stmts[21] = {};
            size_t sn = 0U;
            for (uint32_t l = 0U; l < 10U; ++l) {
                stmts[sn++] = (ScMirStmt){
                    .kind = SC_MIR_ASSUME_TAG,
                    .src = sc_place_local(l),
                    .tag_val = (int64_t)(l + 1U),
                };
            }
            if (via_reset == 0U) {
                stmts[sn++] = (ScMirStmt){ .kind = SC_MIR_CALL };
            } else {
                stmts[sn++] = (ScMirStmt){ .kind = SC_MIR_RESET_TAG, .dst = sc_place_local(SC_LOCAL_NONE) };
            }
            for (uint32_t l = 0U; l < 10U; ++l) {
                stmts[sn++] = (ScMirStmt){
                    .kind = SC_MIR_TAG_CHECK,
                    .span = { .file_id = 0U, .offset = 100U + l, .len = 1U },
                    .src = sc_place_local(l),
                    .tag_val = (int64_t)(l + 1U),
                };
            }
            ScMirBlock blk = { .id = 0U, .stmts = stmts, .stmt_count = sn };
            ScMirFunc cfn = { .locals = mir_locals, .local_count = 10U, .blocks = &blk, .block_count = 1U };
            ScMirProgram prog = { .funcs = &cfn, .func_count = 1U };
            /* Locals 0..5 lose tag -> 6 SC0504 errors; locals 6..9 keep tag -> 0 errors. */
            compare_flow_program(&prog, nullptr, false, 6U, "SC0504", &comparisons);
        }
    }

    /* =====================================================================
     * Family 4: Every MIR statement kind + in_unsafe suppression on
     *           SC0501 / SC0504 / SC0505
     * ===================================================================== */
    ++families;
    {
        ScMirLocal locals[6] = {
            { .id = 0U, .type = &ty_ptr_nullable },    /* _Nullable */
            { .id = 1U, .type = &ty_ptr_nonnull },     /* non-null ptr */
            { .id = 2U, .type = &ty_nullptr },         /* nullptr_t */
            { .id = 3U, .type = &ty_ptr_const_plain }, /* const int* */
            { .id = 4U, .type = &ty_i32 },             /* scalar / tagged union */
            { .id = 5U, .type = &ty_ptr_nullable },    /* second _Nullable */
        };
        struct FlowLocalDesc fl[6] = {};
        for (size_t i = 0U; i < 6U; ++i) fl[i] = to_flow_local(locals[i].type);

        /* Exercise every statement kind in sequence via direct transfer oracle + harness. */
        ScMirStmt stmts[28] = {
            /* 0: INIT from invalid src -> initial state (NULLABLE), clears tag */
            { .kind = SC_MIR_INIT, .dst = sc_place_local(0U), .src = sc_place_local(SC_LOCAL_NONE) },
            /* 1: ASSUME_NONNULL on 0 */
            { .kind = SC_MIR_ASSUME_NONNULL, .src = sc_place_local(0U) },
            /* 2: INIT 5 from 0 -> inherits NONNULL */
            { .kind = SC_MIR_INIT, .dst = sc_place_local(5U), .src = sc_place_local(0U) },
            /* 3: ASSUME_TAG on 4 = INT64_MIN */
            { .kind = SC_MIR_ASSUME_TAG, .src = sc_place_local(4U), .tag_val = INT64_MIN },
            /* 4: MOVE 1 = move 4 (copies null_st + tag) */
            { .kind = SC_MIR_MOVE, .dst = sc_place_local(1U), .src = sc_place_local(4U) },
            /* 5: TAG_CHECK on 1 == INT64_MIN (passes!) */
            { .kind = SC_MIR_TAG_CHECK, .src = sc_place_local(1U), .tag_val = INT64_MIN },
            /* 6: TAKE whole local 0 -> 0 becomes NULL, dst 5 becomes initial (NULLABLE) */
            { .kind = SC_MIR_TAKE, .dst = sc_place_local(5U), .src = sc_place_local(0U) },
            /* 7: TAKE non-whole (field_depth=1) on 1 -> 1 stays NONNULL */
            { .kind = SC_MIR_TAKE, .dst = sc_place_local(SC_LOCAL_NONE),
              .src = { .local = 1U, .field_depth = 1U } },
            /* 8: BORROW immutable: dst 0 becomes NONNULL, src 4 keeps tag */
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(0U), .src = sc_place_local(4U), .is_mut = false },
            /* 9: BORROW mutable with has_index=true on 4: clears tag, keeps null_st! */
            { .kind = SC_MIR_ASSUME_NULL, .src = sc_place_local(4U) },
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(0U),
              .src = { .local = 4U, .has_index = true }, .is_mut = true },
            /* 10->11: BORROW mutable whole local 0 -> resets null_st to initial (NULLABLE) */
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(3U), .src = sc_place_local(0U), .is_mut = true },
            /* 12: WRITE_PLACE whole local 0 = 3 (NONNULL) */
            { .kind = SC_MIR_WRITE_PLACE, .dst = sc_place_local(0U), .src = sc_place_local(3U) },
            /* 13: WRITE_PLACE non-whole (has_deref) -> no change */
            { .kind = SC_MIR_WRITE_PLACE, .dst = { .local = 0U, .has_deref = true }, .src = sc_place_local(2U) },
            /* 14: WRITE_PLACE whole local 0 from invalid src -> initial (NULLABLE) */
            { .kind = SC_MIR_WRITE_PLACE, .dst = sc_place_local(0U), .src = sc_place_local(SC_LOCAL_NONE) },
            /* 15: COPY_BORROW 1 = 0 -> NULLABLE */
            { .kind = SC_MIR_COPY_BORROW, .dst = sc_place_local(1U), .src = sc_place_local(0U) },
            /* 16: ASSUME_TAG on 3 (const int*) and 1 (non-const int*), then CALL */
            { .kind = SC_MIR_ASSUME_TAG, .src = sc_place_local(3U), .tag_val = 99 },
            { .kind = SC_MIR_ASSUME_TAG, .src = sc_place_local(1U), .tag_val = 99 },
            { .kind = SC_MIR_CALL },
            /* 19: RESET_TAG specific local 3 */
            { .kind = SC_MIR_RESET_TAG, .dst = sc_place_local(3U) },
            /* 20: Default / ignored MIR kinds (READ_PLACE, DROP, BOUNDS_CHECK, REF, etc.) */
            { .kind = SC_MIR_READ_PLACE, .src = sc_place_local(0U) },
            { .kind = SC_MIR_DROP, .dst = sc_place_local(0U) },
            { .kind = SC_MIR_BOUNDS_CHECK, .src = sc_place_local(0U) },
            /* 23: Failing checks with in_unsafe = true (ALL 3 suppressed!) */
            { .kind = SC_MIR_NULL_CHECK, .src = sc_place_local(0U), .in_unsafe = true },
            { .kind = SC_MIR_NONNULL_STORE, .src = sc_place_local(0U), .in_unsafe = true },
            { .kind = SC_MIR_TAG_CHECK, .src = sc_place_local(SC_LOCAL_NONE), .tag_val = 1, .in_unsafe = true },
            /* 26: Failing checks with in_unsafe = false (SC0501 + SC0504 for OOB src + SC0505) */
            { .kind = SC_MIR_NULL_CHECK, .src = sc_place_local(0U), .in_unsafe = false },
            { .kind = SC_MIR_TAG_CHECK, .src = sc_place_local(SC_LOCAL_NONE), .tag_val = 1, .in_unsafe = false },
        };
        ScMirBlock blk = { .id = 0U, .stmts = stmts, .stmt_count = 28U };
        ScMirFunc fn = { .locals = locals, .local_count = 6U, .blocks = &blk, .block_count = 1U };
        ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
        compare_flow_program(&prog, nullptr, false, 2U, "SC0501", &comparisons);

        /* Direct transfer comparison + harness query */
        ScFlowSlot ref_st[6] = {};
        struct FlowSlot f_st[6] = {};
        struct FlowSlot init_f[6] = {};
        struct FlowStmtDesc f_stmts[28] = {};
        struct FlowDiagEvent f_diags[28] = {};
        for (size_t i = 0U; i < 6U; ++i) {
            ref_st[i] = (ScFlowSlot){ .null_st = sc_initial_null_state(locals[i].type) };
            f_st[i] = to_flow_slot(ref_st[i]);
            init_f[i] = f_st[i];
        }
        for (size_t i = 0U; i < 28U; ++i) {
            f_stmts[i] = (struct FlowStmtDesc){
                .kind = (enum FlowStmtKind)stmts[i].kind,
                .dst = to_flow_place(stmts[i].dst),
                .src = to_flow_place(stmts[i].src),
                .is_mut = stmts[i].is_mut,
                .in_unsafe = stmts[i].in_unsafe,
                .tag_val = stmts[i].tag_val,
            };
        }
        sc_transfer_flow_block(&fn, &blk, ref_st, nullptr);
        const size_t em = flow_transfer_block(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = fl, .len = 6U },
            (sc_slice_c_struct_FlowStmtDesc){ .ptr = f_stmts, .len = 28U },
            0U, 28U, 0U,
            (sc_slice_struct_FlowSlot){ .ptr = f_st, .len = 6U },
            true,
            (sc_slice_struct_FlowDiagEvent){ .ptr = f_diags, .len = 28U },
            0U);
        REQUIRE(em == 2U && f_diags[0].kind == FLOW_DIAG_SC0501 && f_diags[0].stmt_idx == 26U &&
                f_diags[1].kind == FLOW_DIAG_SC0504 && f_diags[1].stmt_idx == 27U);
        for (size_t i = 0U; i < 6U; ++i) {
            REQUIRE(same_slot(ref_st[i], f_st[i]));
            ++comparisons;
        }
        q_transfer(queries, answers, fl, 6U, init_f, f_stmts, 28U, 0U, true, &qc);
        q_transfer(queries, answers, fl, 6U, init_f, f_stmts, 28U, 0U, false, &qc);

        /* Subtle distinction: UNREACHABLE null_st fires SC0501 on NULL_CHECK,
         * but does NOT fire SC0505 on NONNULL_STORE! */
        ScMirStmt unreach_b0[1] = { { .kind = SC_MIR_READ_PLACE } };
        ScMirStmt unreach_b1[2] = {
            { .kind = SC_MIR_NONNULL_STORE, .src = sc_place_local(0U) }, /* no diag on UNREACHABLE */
            { .kind = SC_MIR_NULL_CHECK, .src = sc_place_local(0U) },    /* SC0501 on UNREACHABLE */
        };
        ScMirBlock ublks[2] = {
            { .id = 0U, .stmts = unreach_b0, .stmt_count = 1U, .pred_count = 0U },
            { .id = 1U, .stmts = unreach_b1, .stmt_count = 2U, .pred_count = 0U }, /* unreachable block */
        };
        ScMirFunc ufn = { .locals = locals, .local_count = 1U, .blocks = ublks, .block_count = 2U };
        ScMirProgram uprog = { .funcs = &ufn, .func_count = 1U };
        compare_flow_program(&uprog, nullptr, false, 1U, "SC0501", &comparisons);
    }

    /* =====================================================================
     * Family 5: CFG fixpoint & loops (empty func, diamond joins, unreachable
     *           preds, back-edge loops invalidating narrowed states,
     *           post-convergence-only diags, >64 heap-fallback stress)
     * ===================================================================== */
    ++families;
    {
        /* 5a. Empty function (block_count == 0, local_count == 0, both == 0) */
        ScMirLocal one_loc[1] = { { .id = 0U, .type = &ty_ptr_nullable } };
        ScMirBlock one_blk[1] = { { .id = 0U } };
        ScMirFunc f_empty_b = { .locals = one_loc, .local_count = 1U, .blocks = nullptr, .block_count = 0U };
        ScMirFunc f_empty_l = { .locals = nullptr, .local_count = 0U, .blocks = one_blk, .block_count = 1U };
        ScMirFunc f_empty_both = { .locals = nullptr, .local_count = 0U, .blocks = nullptr, .block_count = 0U };
        ScMirFunc empties[3] = { f_empty_b, f_empty_l, f_empty_both };
        ScMirProgram p_empty = { .funcs = empties, .func_count = 3U };
        compare_flow_program(&p_empty, nullptr, true, 0U, nullptr, &comparisons);

        /* Harness query for empty solve */
        struct FlowLocalDesc dummy_l[1] = { to_flow_local(&ty_ptr_nullable) };
        struct FlowBlockDesc dummy_b[1] = { {} };
        uint32_t dummy_p[1] = {};
        struct FlowStmtDesc dummy_s[1] = {};
        q_solve(queries, answers, dummy_l, 0U, dummy_b, 1U, dummy_p, 0U, dummy_s, 0U, true, &qc);
        q_solve(queries, answers, dummy_l, 1U, dummy_b, 0U, dummy_p, 0U, dummy_s, 0U, true, &qc);

        /* 5b. Diamond join: both narrow vs one narrows; same tag vs diff tag */
        ScMirLocal d_locs[2] = {
            { .id = 0U, .type = &ty_ptr_nullable },
            { .id = 1U, .type = &ty_i32 },
        };
        uint32_t p_from_0[1] = { 0U };
        uint32_t p_merge[2] = { 1U, 2U };
        for (unsigned both_narrow = 0U; both_narrow < 2U; ++both_narrow) {
            ScMirStmt sb1[2] = {
                { .kind = SC_MIR_ASSUME_NONNULL, .src = sc_place_local(0U) },
                { .kind = SC_MIR_ASSUME_TAG, .src = sc_place_local(1U), .tag_val = INT64_MAX },
            };
            ScMirStmt sb2[2] = {
                { .kind = both_narrow ? SC_MIR_ASSUME_NONNULL : SC_MIR_ASSUME_NULL, .src = sc_place_local(0U) },
                { .kind = SC_MIR_ASSUME_TAG, .src = sc_place_local(1U), .tag_val = both_narrow ? INT64_MAX : -1 },
            };
            ScMirStmt sb3[3] = {
                { .kind = SC_MIR_NULL_CHECK, .src = sc_place_local(0U) },
                { .kind = SC_MIR_NONNULL_STORE, .src = sc_place_local(0U) },
                { .kind = SC_MIR_TAG_CHECK, .src = sc_place_local(1U), .tag_val = INT64_MAX },
            };
            ScMirBlock blks[4] = {
                { .id = 0U, .stmts = nullptr, .stmt_count = 0U, .preds = nullptr, .pred_count = 0U },
                { .id = 1U, .stmts = sb1, .stmt_count = 2U, .preds = p_from_0, .pred_count = 1U },
                { .id = 2U, .stmts = sb2, .stmt_count = 2U, .preds = p_from_0, .pred_count = 1U },
                { .id = 3U, .stmts = sb3, .stmt_count = 3U, .preds = p_merge, .pred_count = 2U },
            };
            ScMirFunc fn = { .locals = d_locs, .local_count = 2U, .blocks = blks, .block_count = 4U };
            ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
            compare_flow_program(&prog, nullptr, both_narrow != 0U, both_narrow ? 0U : 3U,
                                 both_narrow ? nullptr : "SC0505", &comparisons);

            struct FlowLocalDesc fl[2] = { to_flow_local(d_locs[0].type), to_flow_local(d_locs[1].type) };
            struct FlowBlockDesc fb[4] = {
                { .stmt_start = 0U, .stmt_count = 0U, .pred_start = 0U, .pred_count = 0U },
                { .stmt_start = 0U, .stmt_count = 2U, .pred_start = 0U, .pred_count = 1U },
                { .stmt_start = 2U, .stmt_count = 2U, .pred_start = 1U, .pred_count = 1U },
                { .stmt_start = 4U, .stmt_count = 3U, .pred_start = 2U, .pred_count = 2U },
            };
            uint32_t fp[4] = { 0U, 0U, 1U, 2U };
            struct FlowStmtDesc fs[7] = {};
            for (size_t i = 0U; i < 2U; ++i) {
                fs[i] = (struct FlowStmtDesc){ .kind = (enum FlowStmtKind)sb1[i].kind, .src = to_flow_place(sb1[i].src), .tag_val = sb1[i].tag_val };
                fs[2U + i] = (struct FlowStmtDesc){ .kind = (enum FlowStmtKind)sb2[i].kind, .src = to_flow_place(sb2[i].src), .tag_val = sb2[i].tag_val };
            }
            for (size_t i = 0U; i < 3U; ++i) {
                fs[4U + i] = (struct FlowStmtDesc){ .kind = (enum FlowStmtKind)sb3[i].kind, .src = to_flow_place(sb3[i].src), .tag_val = sb3[i].tag_val };
            }
            q_solve(queries, answers, fl, 2U, fb, 4U, fp, 4U, fs, 7U, true, &qc);
        }

        /* 5c. Back-edge loop invalidating previously narrowed null & tag state
         * (block 0 narrows -> block 1 checks & loops -> block 2 invalidates -> back to 1).
         * On iteration 1 block 1 looks valid; after back-edge converges it MUST emit SC0501 + SC0504! */
        {
            uint32_t p_hdr[2] = { 0U, 2U };
            uint32_t p_body[1] = { 1U };
            ScMirStmt sb0[2] = {
                { .kind = SC_MIR_ASSUME_NONNULL, .src = sc_place_local(0U) },
                { .kind = SC_MIR_ASSUME_TAG, .src = sc_place_local(1U), .tag_val = 42 },
            };
            ScMirStmt sb1[2] = {
                { .kind = SC_MIR_NULL_CHECK, .src = sc_place_local(0U) },
                { .kind = SC_MIR_TAG_CHECK, .src = sc_place_local(1U), .tag_val = 42 },
            };
            ScMirStmt sb2[2] = {
                { .kind = SC_MIR_ASSUME_NULL, .src = sc_place_local(0U) },
                { .kind = SC_MIR_RESET_TAG, .dst = sc_place_local(1U) },
            };
            ScMirBlock blks[3] = {
                { .id = 0U, .stmts = sb0, .stmt_count = 2U },
                { .id = 1U, .stmts = sb1, .stmt_count = 2U, .preds = p_hdr, .pred_count = 2U },
                { .id = 2U, .stmts = sb2, .stmt_count = 2U, .preds = p_body, .pred_count = 1U },
            };
            ScMirFunc fn = { .locals = d_locs, .local_count = 2U, .blocks = blks, .block_count = 3U };
            ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
            compare_flow_program(&prog, nullptr, false, 2U, "SC0504", &comparisons);

            struct FlowLocalDesc fl[2] = { to_flow_local(d_locs[0].type), to_flow_local(d_locs[1].type) };
            struct FlowBlockDesc fb[3] = {
                { .stmt_start = 0U, .stmt_count = 2U, .pred_start = 0U, .pred_count = 0U },
                { .stmt_start = 2U, .stmt_count = 2U, .pred_start = 0U, .pred_count = 2U },
                { .stmt_start = 4U, .stmt_count = 2U, .pred_start = 2U, .pred_count = 1U },
            };
            uint32_t fp[3] = { 0U, 2U, 1U };
            struct FlowStmtDesc fs[6] = {
                { .kind = FLOW_MIR_ASSUME_NONNULL, .src = { .local = 0U } },
                { .kind = FLOW_MIR_ASSUME_TAG, .src = { .local = 1U }, .tag_val = 42 },
                { .kind = FLOW_MIR_NULL_CHECK, .src = { .local = 0U } },
                { .kind = FLOW_MIR_TAG_CHECK, .src = { .local = 1U }, .tag_val = 42 },
                { .kind = FLOW_MIR_ASSUME_NULL, .src = { .local = 0U } },
                { .kind = FLOW_MIR_RESET_TAG, .dst = { .local = 1U } },
            };
            q_solve(queries, answers, fl, 2U, fb, 3U, fp, 3U, fs, 6U, true, &qc);
        }

        /* 5d. Self-loop preserving tag (checks exact calloc out_st.tag_unreachable == false parity) */
        {
            uint32_t p_self[2] = { 0U, 1U };
            ScMirStmt sb0[1] = { { .kind = SC_MIR_ASSUME_TAG, .src = sc_place_local(1U), .tag_val = 7 } };
            ScMirStmt sb1[1] = { { .kind = SC_MIR_TAG_CHECK, .src = sc_place_local(1U), .tag_val = 7 } };
            ScMirBlock blks[2] = {
                { .id = 0U, .stmts = sb0, .stmt_count = 1U },
                { .id = 1U, .stmts = sb1, .stmt_count = 1U, .preds = p_self, .pred_count = 2U },
            };
            ScMirFunc fn = { .locals = d_locs, .local_count = 2U, .blocks = blks, .block_count = 2U };
            ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
            compare_flow_program(&prog, nullptr, false, 1U, "SC0504", &comparisons);
        }

        /* 5e. Heap-fallback path in flowck_host.c (> 64 locals, > 64 blocks,
         * > 64 preds, > 64 stmts, > 256 total slots, > 64 diags). */
        {
            static constexpr size_t BIG_L = 70U;
            static constexpr size_t BIG_B = 70U;
            ScMirLocal big_locs[BIG_L] = {};
            ScMirBlock big_blks[BIG_B] = {};
            ScMirStmt big_stmts[BIG_B] = {};
            uint32_t big_preds[BIG_B] = {};
            for (size_t l = 0U; l < BIG_L; ++l) {
                big_locs[l] = (ScMirLocal){ .id = (uint32_t)l, .type = (l % 2U == 0U) ? &ty_ptr_nullable : &ty_ptr_nonnull };
            }
            for (size_t b = 0U; b < BIG_B; ++b) {
                big_preds[b] = (b > 0U) ? (uint32_t)(b - 1U) : 0U;
                big_stmts[b] = (ScMirStmt){
                    .kind = SC_MIR_NULL_CHECK,
                    .span = { .file_id = 0U, .offset = (uint32_t)b, .len = 1U },
                    .src = sc_place_local((uint32_t)(b % BIG_L)),
                };
                big_blks[b] = (ScMirBlock){
                    .id = (uint32_t)b,
                    .stmts = &big_stmts[b],
                    .stmt_count = 1U,
                    .preds = (b > 0U) ? &big_preds[b] : nullptr,
                    .pred_count = (b > 0U) ? 1U : 0U,
                };
            }
            ScMirFunc big_fn = { .locals = big_locs, .local_count = BIG_L, .blocks = big_blks, .block_count = BIG_B };
            ScMirProgram big_prog = { .funcs = &big_fn, .func_count = 1U };
            /* Even blocks check nullable locals (35 errors); odd blocks check non-null locals (0 errors).
             * Add a second block pass by checking 2x errors via 2nd func -> 70 total errors (> STACK_DIAGS=64!). */
            ScMirStmt big_multi[70] = {};
            for (size_t i = 0U; i < 70U; ++i) {
                big_multi[i] = (ScMirStmt){
                    .kind = (i % 3U == 0U) ? SC_MIR_NULL_CHECK : (i % 3U == 1U ? SC_MIR_NONNULL_STORE : SC_MIR_TAG_CHECK),
                    .span = { .file_id = 0U, .offset = (uint32_t)i, .len = 1U },
                    .src = sc_place_local(0U),
                    .tag_val = 5,
                };
            }
            ScMirBlock mblk = { .id = 0U, .stmts = big_multi, .stmt_count = 70U };
            ScMirFunc mfn = { .locals = big_locs, .local_count = BIG_L, .blocks = &mblk, .block_count = 1U };
            ScMirFunc funcs[2] = { big_fn, mfn };
            ScMirProgram multi_prog = { .funcs = funcs, .func_count = 2U };
            compare_flow_program(&big_prog, nullptr, false, 35U, "SC0501", &comparisons);
            compare_flow_program(&multi_prog, nullptr, false, 105U, "SC0505", &comparisons);
        }
    }

    /* =====================================================================
     * Family 6: Exact diagnostic codes (SC0501/SC0504/SC0505), span
     *           preservation, multiple errors per block, and diag == nullptr
     * ===================================================================== */
    ++families;
    {
        ScSourceManager sm = {};
        sc_srcmgr_init(&sm);
        static const char FAKE_SRC[] = "int a;\nint b;\nint c;\n";
        const ScFileId fid = sc_srcmgr_add_buffer(&sm, "spans.sc", FAKE_SRC, strlen(FAKE_SRC));
        ScMirLocal locs[2] = {
            { .id = 0U, .type = &ty_ptr_nullable },
            { .id = 1U, .type = &ty_i32 },
        };
        ScMirStmt stmts[3] = {
            { .kind = SC_MIR_NULL_CHECK, .span = { .file_id = fid, .offset = 0U, .len = 5U }, .src = sc_place_local(0U) },
            { .kind = SC_MIR_TAG_CHECK, .span = { .file_id = fid, .offset = 7U, .len = 5U }, .src = sc_place_local(1U), .tag_val = 3 },
            { .kind = SC_MIR_NONNULL_STORE, .span = { .file_id = fid, .offset = 14U, .len = 5U }, .src = sc_place_local(0U) },
        };
        ScMirBlock blk = { .id = 0U, .stmts = stmts, .stmt_count = 3U };
        ScMirFunc fn = { .locals = locs, .local_count = 2U, .blocks = &blk, .block_count = 1U };
        ScMirProgram prog = { .funcs = &fn, .func_count = 1U };

        FlowDiagResult r0, r1;
        run_flow_one(&prog, &sm, true, &r0);
        run_flow_one(&prog, &sm, false, &r1);
        REQUIRE(!r0.ok && !r1.ok && r0.error_count == 3U && r1.error_count == 3U);
        REQUIRE(r0.len == r1.len && memcmp(r0.buf, r1.buf, r0.len) == 0);
        REQUIRE(strstr(r1.buf, "error[SC0501]") != nullptr &&
                strstr(r1.buf, "error[SC0504]") != nullptr &&
                strstr(r1.buf, "error[SC0505]") != nullptr &&
                strstr(r1.buf, "spans.sc:1:1") != nullptr &&
                strstr(r1.buf, "spans.sc:2:1") != nullptr &&
                strstr(r1.buf, "spans.sc:3:1") != nullptr);
        REQUIRE(sc_check_flow(nullptr, &prog));
        REQUIRE(sc_check_flow(nullptr, nullptr));
        free(r0.buf);
        free(r1.buf);
        sc_srcmgr_destroy(&sm);
        ++comparisons;
    }

    /* =====================================================================
     * Family 7: >= 10 planted-fault detectors + end-to-end Safe C23
     *           compile-and-check parity cases
     * ===================================================================== */
    ++families;
    {
        /* Fault 1: flow_join widening NONNULL + NULL to NONNULL instead of NULLABLE */
        const struct FlowSlot f1 = flow_join(
            (struct FlowSlot){ .null_st = FLOW_NULL_NONNULL },
            (struct FlowSlot){ .null_st = FLOW_NULL_NULL });
        REQUIRE(f1.null_st == FLOW_NULL_NULLABLE);
        ++faults;

        /* Fault 2: flow_join failing to treat UNREACHABLE as identity for NULL */
        const struct FlowSlot f2 = flow_join(
            (struct FlowSlot){ .null_st = FLOW_NULL_UNREACHABLE, .tag_unreachable = true },
            (struct FlowSlot){ .null_st = FLOW_NULL_NULL, .has_tag = true, .known_tag = -1 });
        REQUIRE(f2.null_st == FLOW_NULL_NULL && f2.has_tag && !f2.tag_unreachable && f2.known_tag == -1);
        ++faults;

        /* Fault 3: flow_join truncating 64-bit known_tag to 32-bit (0x100000001 vs 1) */
        const struct FlowSlot f3 = flow_join(
            (struct FlowSlot){ .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 0x100000001LL },
            (struct FlowSlot){ .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 1LL });
        REQUIRE(!f3.has_tag);
        ++faults;

        /* Fault 4: flow_join breaking INT64_MIN tag agreement */
        const struct FlowSlot f4 = flow_join(
            (struct FlowSlot){ .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = INT64_MIN },
            (struct FlowSlot){ .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = INT64_MIN });
        REQUIRE(f4.has_tag && f4.known_tag == INT64_MIN);
        ++faults;

        /* Fault 5: flow_initial_null_state confusing nullptr_t vs _Nullable vs non-null */
        REQUIRE(flow_initial_null_state(to_flow_local(&ty_nullptr)) == FLOW_NULL_NULL &&
                flow_initial_null_state(to_flow_local(&ty_ptr_nullable)) == FLOW_NULL_NULLABLE &&
                flow_initial_null_state(to_flow_local(&ty_ptr_nonnull)) == FLOW_NULL_NONNULL &&
                flow_initial_null_state(to_flow_local(nullptr)) == FLOW_NULL_NONNULL);
        ++faults;

        /* Fault 6: flow_whole_local accepting field_depth > 0 or has_index or local == count */
        REQUIRE(!flow_whole_local(3U, (struct FlowPlaceDesc){ .local = 3U }) &&
                !flow_whole_local(3U, (struct FlowPlaceDesc){ .local = 0U, .field_depth = 1U }) &&
                !flow_whole_local(3U, (struct FlowPlaceDesc){ .local = 0U, .has_deref = true }) &&
                !flow_whole_local(3U, (struct FlowPlaceDesc){ .local = 0U, .has_index = true }) &&
                flow_whole_local(3U, (struct FlowPlaceDesc){ .local = 2U }));
        ++faults;

        /* Fault 7: flow_forget_pointer_tags forgetting immutable const T* or keeping [[sc::cell]] const T* */
        const struct FlowLocalDesc f7_l[3] = {
            to_flow_local(&ty_ptr_const_plain),
            to_flow_local(&ty_ptr_const_rec_cell),
            to_flow_local(&ty_ptr_null_inner),
        };
        struct FlowSlot f7_st[3] = {
            { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 1 },
            { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 2 },
            { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 3 },
        };
        flow_forget_pointer_tags(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = f7_l, .len = 3U },
            (sc_slice_struct_FlowSlot){ .ptr = f7_st, .len = 3U });
        REQUIRE(f7_st[0].has_tag && !f7_st[1].has_tag && !f7_st[2].has_tag);
        ++faults;

        /* Fault 8: BORROW is_mut with has_index=true resetting null_st (should only clear has_tag!) */
        const struct FlowLocalDesc f8_l[1] = { to_flow_local(&ty_ptr_nullable) };
        struct FlowSlot f8_st[1] = { { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 5 } };
        const struct FlowStmtDesc f8_s[1] = {
            { .kind = FLOW_MIR_BORROW, .dst = { .local = SC_LOCAL_NONE },
              .src = { .local = 0U, .has_index = true }, .is_mut = true },
        };
        struct FlowDiagEvent f8_d[1] = {};
        (void)flow_transfer_block(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = f8_l, .len = 1U },
            (sc_slice_c_struct_FlowStmtDesc){ .ptr = f8_s, .len = 1U },
            0U, 1U, 0U,
            (sc_slice_struct_FlowSlot){ .ptr = f8_st, .len = 1U },
            true, (sc_slice_struct_FlowDiagEvent){ .ptr = f8_d, .len = 1U }, 0U);
        REQUIRE(!f8_st[0].has_tag && f8_st[0].null_st == FLOW_NULL_NONNULL);
        ++faults;

        /* Fault 9: TAG_CHECK with src.local >= local_count failing to emit SC0504 */
        const struct FlowLocalDesc f9_l[1] = { to_flow_local(&ty_i32) };
        struct FlowSlot f9_st[1] = { { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 9 } };
        const struct FlowStmtDesc f9_s[1] = {
            { .kind = FLOW_MIR_TAG_CHECK, .src = { .local = SC_LOCAL_NONE }, .tag_val = 9 },
        };
        struct FlowDiagEvent f9_d[1] = {};
        const size_t f9_n = flow_transfer_block(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = f9_l, .len = 1U },
            (sc_slice_c_struct_FlowStmtDesc){ .ptr = f9_s, .len = 1U },
            0U, 1U, 0U,
            (sc_slice_struct_FlowSlot){ .ptr = f9_st, .len = 1U },
            true, (sc_slice_struct_FlowDiagEvent){ .ptr = f9_d, .len = 1U }, 0U);
        REQUIRE(f9_n == 1U && f9_d[0].kind == FLOW_DIAG_SC0504);
        ++faults;

        /* Fault 10: in_unsafe failing to suppress SC0501/SC0504/SC0505 */
        const struct FlowLocalDesc f10_l[1] = { to_flow_local(&ty_ptr_nullable) };
        struct FlowSlot f10_st[1] = { { .null_st = FLOW_NULL_NULLABLE } };
        const struct FlowStmtDesc f10_s[3] = {
            { .kind = FLOW_MIR_NULL_CHECK, .src = { .local = 0U }, .in_unsafe = true },
            { .kind = FLOW_MIR_TAG_CHECK, .src = { .local = 0U }, .tag_val = 1, .in_unsafe = true },
            { .kind = FLOW_MIR_NONNULL_STORE, .src = { .local = 0U }, .in_unsafe = true },
        };
        struct FlowDiagEvent f10_d[3] = {};
        REQUIRE(flow_transfer_block(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = f10_l, .len = 1U },
            (sc_slice_c_struct_FlowStmtDesc){ .ptr = f10_s, .len = 3U },
            0U, 3U, 0U,
            (sc_slice_struct_FlowSlot){ .ptr = f10_st, .len = 1U },
            true, (sc_slice_struct_FlowDiagEvent){ .ptr = f10_d, .len = 3U }, 0U) == 0U);
        ++faults;

        /* Fault 11: NONNULL_STORE erroneously emitting SC0505 on UNREACHABLE (vs NULL_CHECK emitting SC0501) */
        struct FlowSlot f11_st[1] = { { .null_st = FLOW_NULL_UNREACHABLE } };
        const struct FlowStmtDesc f11_s[2] = {
            { .kind = FLOW_MIR_NONNULL_STORE, .src = { .local = 0U } },
            { .kind = FLOW_MIR_NULL_CHECK, .src = { .local = 0U } },
        };
        struct FlowDiagEvent f11_d[2] = {};
        const size_t f11_n = flow_transfer_block(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = f10_l, .len = 1U },
            (sc_slice_c_struct_FlowStmtDesc){ .ptr = f11_s, .len = 2U },
            0U, 2U, 0U,
            (sc_slice_struct_FlowSlot){ .ptr = f11_st, .len = 1U },
            true, (sc_slice_struct_FlowDiagEvent){ .ptr = f11_d, .len = 2U }, 0U);
        REQUIRE(f11_n == 1U && f11_d[0].kind == FLOW_DIAG_SC0501);
        ++faults;

        /* Fault 12: TAKE failing to set whole src local to NULL */
        struct FlowSlot f12_st[2] = {
            { .null_st = FLOW_NULL_NONNULL },
            { .null_st = FLOW_NULL_NONNULL },
        };
        const struct FlowLocalDesc f12_l[2] = { to_flow_local(&ty_ptr_nullable), to_flow_local(&ty_ptr_nullable) };
        const struct FlowStmtDesc f12_s[1] = {
            { .kind = FLOW_MIR_TAKE, .dst = { .local = 1U }, .src = { .local = 0U } },
        };
        struct FlowDiagEvent f12_d[1] = {};
        (void)flow_transfer_block(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = f12_l, .len = 2U },
            (sc_slice_c_struct_FlowStmtDesc){ .ptr = f12_s, .len = 1U },
            0U, 1U, 0U,
            (sc_slice_struct_FlowSlot){ .ptr = f12_st, .len = 2U },
            false, (sc_slice_struct_FlowDiagEvent){ .ptr = f12_d, .len = 1U }, 0U);
        REQUIRE(f12_st[0].null_st == FLOW_NULL_NULL && f12_st[1].null_st == FLOW_NULL_NULLABLE);
        ++faults;

        /* Fault 13: Fixpoint omitting back-edge re-evaluation */
        const struct FlowBlockDesc f13_b[3] = {
            { .stmt_start = 0U, .stmt_count = 1U, .pred_start = 0U, .pred_count = 0U },
            { .stmt_start = 1U, .stmt_count = 1U, .pred_start = 0U, .pred_count = 2U },
            { .stmt_start = 2U, .stmt_count = 1U, .pred_start = 2U, .pred_count = 1U },
        };
        const uint32_t f13_p[3] = { 0U, 2U, 1U };
        const struct FlowStmtDesc f13_s[3] = {
            { .kind = FLOW_MIR_ASSUME_NONNULL, .src = { .local = 0U } },
            { .kind = FLOW_MIR_NULL_CHECK, .src = { .local = 0U } },
            { .kind = FLOW_MIR_ASSUME_NULL, .src = { .local = 0U } },
        };
        struct FlowSlot f13_in[3] = {}, f13_out[3] = {}, f13_tmp[1] = {};
        struct FlowDiagEvent f13_d[3] = {};
        const size_t f13_n = flow_solve_func(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = f10_l, .len = 1U },
            (sc_slice_c_struct_FlowBlockDesc){ .ptr = f13_b, .len = 3U },
            (sc_slice_c_uint32_t){ .ptr = f13_p, .len = 3U },
            (sc_slice_c_struct_FlowStmtDesc){ .ptr = f13_s, .len = 3U },
            (sc_slice_struct_FlowSlot){ .ptr = f13_in, .len = 3U },
            (sc_slice_struct_FlowSlot){ .ptr = f13_out, .len = 3U },
            (sc_slice_struct_FlowSlot){ .ptr = f13_tmp, .len = 1U },
            true, (sc_slice_struct_FlowDiagEvent){ .ptr = f13_d, .len = 3U });
        REQUIRE(f13_n == 1U && f13_d[0].kind == FLOW_DIAG_SC0501 && f13_d[0].block_idx == 1U);
        ++faults;

        /* Fault 14: RESET_TAG with dst.local >= local_count failing to forget pointer tags */
        struct FlowSlot f14_st[3] = {
            { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 1 },
            { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 2 },
            { .null_st = FLOW_NULL_NONNULL, .has_tag = true, .known_tag = 3 },
        };
        const struct FlowStmtDesc f14_s[1] = {
            { .kind = FLOW_MIR_RESET_TAG, .dst = { .local = SC_LOCAL_NONE } },
        };
        struct FlowDiagEvent f14_d[1] = {};
        (void)flow_transfer_block(
            (sc_slice_c_struct_FlowLocalDesc){ .ptr = f7_l, .len = 3U },
            (sc_slice_c_struct_FlowStmtDesc){ .ptr = f14_s, .len = 1U },
            0U, 1U, 0U,
            (sc_slice_struct_FlowSlot){ .ptr = f14_st, .len = 3U },
            false, (sc_slice_struct_FlowDiagEvent){ .ptr = f14_d, .len = 1U }, 0U);
        REQUIRE(f14_st[0].has_tag && !f14_st[1].has_tag && !f14_st[2].has_tag);
        ++faults;

        /* End-to-end Safe C23 compile-and-check parity cases */
        compare_flow_source(
            "int f(const int *_Nullable p) { return *p; }\n",
            false, 1U, "SC0501", &comparisons);

        compare_flow_source(
            "int f(const int *_Nullable p) { if (p != nullptr) { return *p; } return 0; }\n",
            true, 0U, nullptr, &comparisons);

        compare_flow_source(
            "void f(const int *_Nullable p) { const int *q = p; (void)q; }\n",
            false, 1U, "SC0505", &comparisons);

        compare_flow_source(
            "int f(const int *_Nullable p, const int *_Nullable r) {\n"
            "    if (p != nullptr) { p = r; return *p; }\n"
            "    return 0;\n"
            "}\n",
            false, 1U, "SC0501", &comparisons);

        compare_flow_source(
            "int f(const int *_Nullable p, int c) {\n"
            "    if (c) { if (p == nullptr) return 0; } else { if (p == nullptr) return 1; }\n"
            "    return *p;\n"
            "}\n",
            true, 0U, nullptr, &comparisons);

        compare_flow_source(
            "int f(int *_Owned _Nullable p) {\n"
            "    if (p != nullptr) {\n"
            "        int *_Owned _Nullable q = _Take(p);\n"
            "        (void)q;\n"
            "        return *p;\n"
            "    }\n"
            "    return 0;\n"
            "}\n",
            false, 1U, "SC0501", &comparisons);

        compare_flow_source(
            "enum Kind : int { K_INT = 1, K_LONG = 2 };\n"
            "[[sc::tagged_by(tag)]] struct Val {\n"
            "    enum Kind tag;\n"
            "    union { [[sc::when(K_INT)]] int i; [[sc::when(K_LONG)]] long l; };\n"
            "};\n"
            "int bad(const struct Val *v) { return v->i; }\n",
            false, 1U, "SC0504", &comparisons);

        compare_flow_source(
            "enum Kind : int { K_INT = 1, K_LONG = 2 };\n"
            "[[sc::tagged_by(tag)]] struct Val {\n"
            "    enum Kind tag;\n"
            "    union { [[sc::when(K_INT)]] int i; [[sc::when(K_LONG)]] long l; };\n"
            "};\n"
            "void side(void) {}\n"
            "int ok(const struct Val *v) {\n"
            "    if (v->tag == K_INT) { side(); return v->i; }\n"
            "    return 0;\n"
            "}\n",
            true, 0U, nullptr, &comparisons);

        compare_flow_source(
            "enum Kind : int { K_INT = 1, K_LONG = 2 };\n"
            "[[sc::tagged_by(tag)]] struct Val {\n"
            "    enum Kind tag;\n"
            "    union { [[sc::when(K_INT)]] int i; [[sc::when(K_LONG)]] long l; };\n"
            "};\n"
            "void side(void) {}\n"
            "int mut_bad(struct Val *v) {\n"
            "    if (v->tag == K_INT) { side(); return v->i; }\n"
            "    return 0;\n"
            "}\n",
            false, 1U, "SC0504", &comparisons);

        compare_flow_source(
            "enum Kind : int { K_INT = 1, K_LONG = 2 };\n"
            "[[sc::cell]] struct Box { int x; };\n"
            "[[sc::tagged_by(tag)]] struct Val {\n"
            "    enum Kind tag;\n"
            "    union { [[sc::when(K_INT)]] struct Box b; [[sc::when(K_LONG)]] long l; };\n"
            "};\n"
            "void side(void) {}\n"
            "int cell_bad(const struct Val *v) {\n"
            "    if (v->tag == K_INT) { side(); return v->b.x; }\n"
            "    return 0;\n"
            "}\n",
            false, 1U, "SC0504", &comparisons);

        compare_flow_source(
            "int loop_bad(const int *_Nullable p, const int *_Nullable q, int n) {\n"
            "    int acc = 0;\n"
            "    if (p != nullptr) {\n"
            "        for (int i = 0; i < n; ++i) {\n"
            "            acc += *p;\n"
            "            p = q;\n"
            "        }\n"
            "    }\n"
            "    return acc;\n"
            "}\n",
            false, 1U, "SC0501", &comparisons);
    }

    *out = (FlowckCounts){
        .families = families,
        .comparisons = comparisons,
        .faults = faults,
        .queries = qc,
    };
}
