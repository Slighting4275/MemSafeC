/* See selfhost_lockck.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_lockck.h"
#include "check/check.h"
#include "common/target.h"
#include "front/lex.h"
#include "front/parse.h"
#include "lockck_sc.h"
#include "mir/lower.h"
#include "sema/typeck.h"
#include "test_process.h"

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Forward declaration for Stage 0's src/check/lockck.c twin. */
[[nodiscard]] bool stage0_check_locks(ScDiagEngine *diag, const ScMirProgram *prog);

#define sc_check_locks stage0_check_locks
#include "check/lockck.c"
#undef sc_check_locks

static constexpr uint32_t TEST_UNTRACKED = UINT32_MAX;

/* ---- Differential comparison of Stage 0 vs shipped sc_check_locks ------- */

typedef struct LockDiagResult {
    bool ok;
    uint32_t error_count;
    uint32_t warning_count;
    char *buf;
    size_t len;
} LockDiagResult;

static void run_lock_one(const ScMirProgram *prog, const ScSourceManager *sm,
                         bool use_stage0, LockDiagResult *out) {
    *out = (LockDiagResult){};
    FILE *df = open_memstream(&out->buf, &out->len);
    REQUIRE(df != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, sm, df);
    out->ok = use_stage0 ? stage0_check_locks(&diag, prog) : sc_check_locks(&diag, prog);
    out->error_count = diag.error_count;
    out->warning_count = diag.warning_count;
    REQUIRE(fclose(df) == 0);
}

static void compare_lock_program(const ScMirProgram *prog, const ScSourceManager *sm,
                                 bool expect_ok, uint32_t expect_errors,
                                 const char *expect_substr, size_t *comparisons) {
    LockDiagResult r0, r1;
    run_lock_one(prog, sm, true, &r0);
    run_lock_one(prog, sm, false, &r1);

    if (r0.ok != r1.ok || r0.error_count != r1.error_count ||
        r0.warning_count != r1.warning_count || r0.len != r1.len ||
        (r0.len > 0U && memcmp(r0.buf, r1.buf, r0.len) != 0)) {
        fprintf(stderr, "lockck differential mismatch:\n--- stage0 (ok=%d errs=%u) ---\n%s\n"
                        "--- shipped (ok=%d errs=%u) ---\n%s\n",
                r0.ok, r0.error_count, r0.buf ? r0.buf : "",
                r1.ok, r1.error_count, r1.buf ? r1.buf : "");
        REQUIRE(false);
    }
    if (r0.ok != expect_ok || r0.error_count != expect_errors) {
        fprintf(stderr, "lockck unexpected count: ok=%d (expect %d) errs=%u (expect %u)\n%s\n",
                r0.ok, expect_ok, r0.error_count, expect_errors, r1.buf ? r1.buf : "");
    }
    REQUIRE(r0.ok == expect_ok);
    REQUIRE(r0.error_count == expect_errors);
    if (expect_substr != nullptr) {
        REQUIRE(r1.buf != nullptr && strstr(r1.buf, expect_substr) != nullptr);
    }

    /* diag == nullptr must be a safe no-op returning true in shipped host. */
    REQUIRE(sc_check_locks(nullptr, prog));

    free(r0.buf);
    free(r1.buf);
    ++*comparisons;
}

/* ---- End-to-end Safe C23 compile-and-check parity ----------------------- */

typedef struct LockE2eCtx {
    ScArena arena;
    ScSourceManager srcmgr;
    ScInterner intern;
    ScTokenVec tokens;
    ScTranslationUnit tu;
    ScSemaContext sema;
    ScMirProgram prog;
} LockE2eCtx;

static void compare_lock_source(const char *src, bool expect_ok, uint32_t expect_errors,
                                const char *expect_substr, size_t *comparisons) {
    LockE2eCtx ctx = {};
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

    const ScFileId fid = sc_srcmgr_add_buffer(&ctx.srcmgr, "lockck_diff.sc", src, strlen(src));
    if (!sc_lex_file(&ctx.srcmgr, &ctx.intern, &fe_diag, fid, &ctx.tokens) ||
        !sc_parse(&ctx.arena, &ctx.intern, &fe_diag, &ctx.tokens, &ctx.tu)) {
        fflush(fe_f);
        fprintf(stderr, "lockck e2e frontend failed:\n%s\nsource:\n%s\n", fe_buf ? fe_buf : "", src);
        REQUIRE(false);
    }
    const ScTargetInfo target = sc_target_default();
    if (!sc_typecheck(&ctx.arena, &ctx.intern, &fe_diag, &target, &ctx.tu, &ctx.sema) ||
        !sc_lower_to_mir(&ctx.arena, &ctx.intern, &fe_diag, &ctx.sema, &ctx.tu, &ctx.prog)) {
        fflush(fe_f);
        fprintf(stderr, "lockck e2e sema/mir failed:\n%s\nsource:\n%s\n", fe_buf ? fe_buf : "", src);
        REQUIRE(false);
    }
    REQUIRE(fclose(fe_f) == 0);
    free(fe_buf);

    compare_lock_program(&ctx.prog, &ctx.srcmgr, expect_ok, expect_errors, expect_substr, comparisons);

    sc_mir_program_destroy(&ctx.prog);
    sc_sema_destroy(&ctx.sema);
    sc_tokvec_destroy(&ctx.tokens);
    sc_srcmgr_destroy(&ctx.srcmgr);
    sc_intern_destroy(&ctx.intern);
    sc_arena_destroy(&ctx.arena);
}

/* ---- Synthetic MIR helper utilities ------------------------------------- */

static ScSpan make_span(ScFileId fid, uint32_t off, uint32_t len) {
    return (ScSpan){ .file_id = fid, .offset = off, .len = len };
}

static void link_steps(ScMirBlock *bb, ScMirLockStep *steps, size_t n) {
    bb->locks = n > 0U ? &steps[0] : nullptr;
    bb->last_lock = n > 0U ? &steps[n - 1U] : nullptr;
    for (size_t i = 0U; i < n; ++i) {
        steps[i].next = (i + 1U < n) ? &steps[i + 1U] : nullptr;
    }
}

/* ---- Harness query emitters --------------------------------------------- */

static void emit_local_desc(FILE *f, struct LockLocalDesc l) {
    fprintf(f, "%u %u %u %u %u %u %u %u %" PRIu32,
            l.has_type ? 1U : 0U, (unsigned)l.type_kind,
            l.is_array_view ? 1U : 0U, l.is_guard ? 1U : 0U,
            l.contains_ref ? 1U : 0U, l.reaches_dtor ? 1U : 0U,
            l.has_inner ? 1U : 0U, (unsigned)l.inner_kind, l.inner_record_id);
}

static void emit_place_desc(FILE *f, struct LockPlaceDesc p) {
    fprintf(f, "%" PRIu32 " %u %u %u %u",
            p.local, (unsigned)p.field_depth,
            p.has_deref ? 1U : 0U, p.has_index ? 1U : 0U, p.has_ref_path ? 1U : 0U);
}

static void emit_step_desc(FILE *f, struct LockStepDesc s) {
    fprintf(f, "%u %zu %" PRIu32 " %" PRIu32 " %" PRIu32,
            (unsigned)s.kind, s.before, s.local, s.mutex_bit, s.span_id);
}

static void emit_arg_desc(FILE *f, struct LockCallArgDesc a) {
    fprintf(f, "%" PRIu32 " %" PRIu32 " %u %u",
            a.call_local, a.ref_local, a.stores_ref ? 1U : 0U, a.is_noescape_ptr ? 1U : 0U);
}

static void emit_stmt_desc(FILE *f, struct LockStmtDesc s) {
    fprintf(f, "%u ", (unsigned)s.kind);
    emit_place_desc(f, s.dst);
    fputc(' ', f);
    emit_place_desc(f, s.src);
    fprintf(f, " %u %u %u %" PRIu32 " %zu %zu %zu %zu",
            s.is_mut ? 1U : 0U, (unsigned)s.ref_kind, (unsigned)s.drop_phase,
            s.span_id, s.req_start, s.req_count, s.arg_start, s.arg_count);
}

static void emit_block_desc(FILE *f, struct LockBlockDesc b) {
    fprintf(f, "%zu %zu %zu %zu %u %" PRIu32 " %" PRIu32 " %" PRIu32,
            b.stmt_start, b.stmt_count, b.step_start, b.step_count,
            (unsigned)b.term_kind, b.target, b.false_target, b.term_span_id);
}

static void emit_diag_event(FILE *f, struct LockDiagEvent ev) {
    fprintf(f, "%u:%u:%" PRIu32 ":%" PRIu32 ":%" PRIu32,
            (unsigned)ev.kind, (unsigned)ev.site_kind,
            ev.span_id, ev.block_idx, ev.site_idx);
}

static void q_bitset(FILE *q, FILE *a, size_t words, const uint64_t *init,
                     uint32_t bit_add, uint32_t bit_rem, uint32_t bit_q1, uint32_t bit_q2,
                     size_t *qc) {
    REQUIRE(words >= 1U && words <= 4U);
    uint64_t set[4] = {};
    for (size_t w = 0U; w < words; ++w) set[w] = init[w];
    fprintf(q, "B %zu", words);
    for (size_t w = 0U; w < words; ++w) fprintf(q, " %" PRIu64, init[w]);
    fprintf(q, " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 "\n",
            bit_add, bit_rem, bit_q1, bit_q2);

    lock_set_add((sc_slice_uint64_t){ .ptr = set, .len = words }, bit_add);
    const bool h1 = lock_set_has((sc_slice_c_uint64_t){ .ptr = set, .len = words }, bit_q1);
    lock_set_remove((sc_slice_uint64_t){ .ptr = set, .len = words }, bit_rem);
    const bool h2 = lock_set_has((sc_slice_c_uint64_t){ .ptr = set, .len = words }, bit_q2);

    fprintf(a, "%u %u", h1 ? 1U : 0U, h2 ? 1U : 0U);
    for (size_t w = 0U; w < words; ++w) fprintf(a, " %" PRIu64, set[w]);
    fputc('\n', a);
    ++*qc;
}

static void q_held(FILE *q, FILE *a, size_t words, uint32_t tracked_count,
                   enum LockSetKind set_kind, const uint64_t *entry, const uint64_t *state,
                   size_t *qc) {
    const size_t sw = (1U + (size_t)tracked_count) * 4U * words;
    REQUIRE(words >= 1U && words <= 4U && sw <= 256U);
    uint64_t held[4] = {};
    lock_compute_held(words, tracked_count,
                      (sc_slice_c_uint64_t){ .ptr = entry, .len = words },
                      (sc_slice_c_uint64_t){ .ptr = state, .len = sw },
                      set_kind, (sc_slice_uint64_t){ .ptr = held, .len = words });
    fprintf(q, "H %zu %" PRIu32 " %u", words, tracked_count, (unsigned)set_kind);
    for (size_t w = 0U; w < words; ++w) fprintf(q, " %" PRIu64, entry[w]);
    for (size_t w = 0U; w < sw; ++w) fprintf(q, " %" PRIu64, state[w]);
    fputc('\n', q);
    for (size_t w = 0U; w < words; ++w) {
        if (w > 0U) fputc(' ', a);
        fprintf(a, "%" PRIu64, held[w]);
    }
    fputc('\n', a);
    ++*qc;
}

static void q_join(FILE *q, FILE *a, size_t words, size_t state_words,
                   const uint64_t *into_init, const uint64_t *from, size_t *qc) {
    REQUIRE(state_words <= 256U);
    uint64_t into[256] = {};
    for (size_t w = 0U; w < state_words; ++w) into[w] = into_init[w];
    const bool ch = lock_join_state(words,
                                    (sc_slice_uint64_t){ .ptr = into, .len = state_words },
                                    (sc_slice_c_uint64_t){ .ptr = from, .len = state_words });
    fprintf(q, "J %zu %zu", words, state_words);
    for (size_t w = 0U; w < state_words; ++w) fprintf(q, " %" PRIu64, into_init[w]);
    for (size_t w = 0U; w < state_words; ++w) fprintf(q, " %" PRIu64, from[w]);
    fputc('\n', q);
    fprintf(a, "%u", ch ? 1U : 0U);
    for (size_t w = 0U; w < state_words; ++w) fprintf(a, " %" PRIu64, into[w]);
    fputc('\n', a);
    ++*qc;
}

static void q_whole(FILE *q, FILE *a, struct LockPlaceDesc p, size_t *qc) {
    const bool r = lock_place_is_whole(p);
    fputs("W ", q);
    emit_place_desc(q, p);
    fputc('\n', q);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_may_hold(FILE *q, FILE *a, struct LockLocalDesc local, bool has_val,
                       struct LockLocalDesc val, size_t *qc) {
    const bool r = lock_may_hold(local, has_val, val);
    fputs("M ", q);
    emit_local_desc(q, local);
    fprintf(q, " %u ", has_val ? 1U : 0U);
    emit_local_desc(q, val);
    fputc('\n', q);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_prepare(FILE *q, FILE *a, const struct LockLocalDesc *locals, size_t n_locals,
                      const struct LockStmtDesc *stmts, size_t n_stmts, size_t *qc) {
    REQUIRE(n_locals <= 16U && n_stmts <= 64U);
    uint32_t tracked[16] = {};
    uint8_t exposed[16] = {};
    const uint32_t tc = lock_prepare_locals(
        (sc_slice_c_struct_LockLocalDesc){ .ptr = locals, .len = n_locals },
        (sc_slice_c_struct_LockStmtDesc){ .ptr = stmts, .len = n_stmts },
        (sc_slice_uint32_t){ .ptr = tracked, .len = n_locals },
        (sc_slice_uint8_t){ .ptr = exposed, .len = n_locals });
    fprintf(q, "P %zu %zu", n_locals, n_stmts);
    for (size_t i = 0U; i < n_locals; ++i) { fputc(' ', q); emit_local_desc(q, locals[i]); }
    for (size_t i = 0U; i < n_stmts; ++i) { fputc(' ', q); emit_stmt_desc(q, stmts[i]); }
    fputc('\n', q);
    fprintf(a, "%" PRIu32, tc);
    for (size_t i = 0U; i < n_locals; ++i) fprintf(a, " %" PRIu32, tracked[i]);
    for (uint32_t r = 0U; r < tc; ++r) fprintf(a, " %u", (unsigned)exposed[r]);
    fputc('\n', a);
    ++*qc;
}

typedef struct HarnessFuncSpec {
    size_t words;
    size_t n_locals;
    size_t n_blocks;
    size_t n_steps;
    size_t n_stmts;
    size_t n_reqs;
    size_t n_args;
    size_t n_spans;
    bool report;
    const uint64_t *entry;
    const struct LockLocalDesc *locals;
    const struct LockBlockDesc *blocks;
    const struct LockStepDesc *steps;
    const struct LockStmtDesc *stmts;
    const uint32_t *reqs;
    const struct LockCallArgDesc *args;
} HarnessFuncSpec;

static void emit_func_prefix(FILE *q, char tag, const HarnessFuncSpec *spec) {
    fprintf(q, "%c %zu %zu %zu %zu %zu %zu %zu %zu %u",
            tag, spec->words, spec->n_locals, spec->n_blocks,
            spec->n_steps, spec->n_stmts, spec->n_reqs, spec->n_args,
            spec->n_spans, spec->report ? 1U : 0U);
    for (size_t w = 0U; w < spec->words; ++w) fprintf(q, " %" PRIu64, spec->entry[w]);
    for (size_t i = 0U; i < spec->n_locals; ++i) { fputc(' ', q); emit_local_desc(q, spec->locals[i]); }
    for (size_t i = 0U; i < spec->n_blocks; ++i) { fputc(' ', q); emit_block_desc(q, spec->blocks[i]); }
    for (size_t i = 0U; i < spec->n_steps; ++i) { fputc(' ', q); emit_step_desc(q, spec->steps[i]); }
    for (size_t i = 0U; i < spec->n_stmts; ++i) { fputc(' ', q); emit_stmt_desc(q, spec->stmts[i]); }
    for (size_t i = 0U; i < spec->n_reqs; ++i) fprintf(q, " %" PRIu32, spec->reqs[i]);
    for (size_t i = 0U; i < spec->n_args; ++i) { fputc(' ', q); emit_arg_desc(q, spec->args[i]); }
}

static void q_func_op(FILE *q, FILE *a, char tag, const HarnessFuncSpec *spec,
                      const uint64_t *init_state, const struct LockStepDesc *step_arg,
                      const struct LockStmtDesc *stmt_arg, uint32_t block_arg,
                      size_t *qc) {
    uint32_t tracked[16] = {};
    uint8_t exposed[16] = {};
    const uint32_t tc = lock_prepare_locals(
        (sc_slice_c_struct_LockLocalDesc){ .ptr = spec->locals, .len = spec->n_locals },
        (sc_slice_c_struct_LockStmtDesc){ .ptr = spec->stmts, .len = spec->n_stmts },
        (sc_slice_uint32_t){ .ptr = tracked, .len = spec->n_locals },
        (sc_slice_uint8_t){ .ptr = exposed, .len = spec->n_locals });
    const size_t state_words = (1U + (size_t)tc) * 4U * spec->words;
    const size_t block_in_words = spec->n_blocks * state_words;
    REQUIRE(spec->words <= 4U && state_words <= 256U && block_in_words <= 2048U && spec->n_spans <= 64U);

    const struct LockFuncDesc fn = {
        .words = spec->words,
        .tracked_count = tc,
        .locals = { .ptr = spec->locals, .len = spec->n_locals },
        .tracked = { .ptr = tracked, .len = spec->n_locals },
        .exposed = { .ptr = exposed, .len = (size_t)tc },
        .entry = { .ptr = spec->entry, .len = spec->words },
        .blocks = { .ptr = spec->blocks, .len = spec->n_blocks },
        .steps = { .ptr = spec->steps, .len = spec->n_steps },
        .stmts = { .ptr = spec->stmts, .len = spec->n_stmts },
        .req_locks = { .ptr = spec->reqs, .len = spec->n_reqs },
        .call_args = { .ptr = spec->args, .len = spec->n_args },
    };

    uint64_t state[256] = {};
    uint64_t held[4] = {};
    uint64_t lent[8] = {};
    uint64_t block_in[2048] = {};
    uint8_t reached[16] = {};
    uint32_t work[16] = {};
    uint8_t waits[16] = {};
    uint8_t reported[64] = {};
    struct LockDiagEvent diags[64] = {};
    struct LockScratch sc = {
        .state = { .ptr = state, .len = state_words },
        .held = { .ptr = held, .len = spec->words },
        .lent = { .ptr = lent, .len = 2U * spec->words },
        .block_in = { .ptr = block_in, .len = block_in_words },
        .reached = { .ptr = reached, .len = spec->n_blocks },
        .work = { .ptr = work, .len = spec->n_blocks },
        .waits = { .ptr = waits, .len = spec->n_blocks },
        .reported_span = { .ptr = reported, .len = spec->n_spans },
        .diags = { .ptr = diags, .len = 64U },
        .diag_count = 0U,
        .report = spec->report,
    };

    emit_func_prefix(q, tag, spec);
    if (tag == 'E') {
        for (size_t w = 0U; w < state_words; ++w) {
            state[w] = init_state ? init_state[w] : 0ULL;
            fprintf(q, " %" PRIu64, state[w]);
        }
        fputc(' ', q);
        emit_step_desc(q, *step_arg);
        fputc('\n', q);
        lock_transfer_step(&fn, &sc, *step_arg, 0U, 0U);
        fprintf(a, "%zu", sc.diag_count);
        for (size_t i = 0U; i < sc.diag_count; ++i) { fputc(' ', a); emit_diag_event(a, diags[i]); }
        for (size_t w = 0U; w < state_words; ++w) fprintf(a, " %" PRIu64, state[w]);
        fputc('\n', a);
    } else if (tag == 'T') {
        for (size_t w = 0U; w < state_words; ++w) {
            state[w] = init_state ? init_state[w] : 0ULL;
            fprintf(q, " %" PRIu64, state[w]);
        }
        fputc(' ', q);
        emit_stmt_desc(q, *stmt_arg);
        fputc('\n', q);
        lock_transfer_stmt(&fn, &sc, *stmt_arg, 0U, 0U);
        fprintf(a, "%zu", sc.diag_count);
        for (size_t i = 0U; i < sc.diag_count; ++i) { fputc(' ', a); emit_diag_event(a, diags[i]); }
        for (size_t w = 0U; w < state_words; ++w) fprintf(a, " %" PRIu64, state[w]);
        fputc('\n', a);
    } else if (tag == 'K') {
        for (size_t w = 0U; w < state_words; ++w) {
            state[w] = init_state ? init_state[w] : 0ULL;
            fprintf(q, " %" PRIu64, state[w]);
        }
        fprintf(q, " %" PRIu32 "\n", block_arg);
        lock_transfer_block(&fn, &sc, block_arg);
        fprintf(a, "%zu", sc.diag_count);
        for (size_t i = 0U; i < sc.diag_count; ++i) { fputc(' ', a); emit_diag_event(a, diags[i]); }
        for (size_t w = 0U; w < state_words; ++w) fprintf(a, " %" PRIu64, state[w]);
        fputc('\n', a);
    } else {
        fputc('\n', q);
        const size_t emitted = lock_solve_func(&fn, &sc, spec->report);
        fprintf(a, "%zu", emitted);
        for (size_t i = 0U; i < emitted; ++i) { fputc(' ', a); emit_diag_event(a, diags[i]); }
        for (size_t b = 0U; b < spec->n_blocks; ++b) fprintf(a, " %u", (unsigned)reached[b]);
        for (size_t w = 0U; w < block_in_words; ++w) fprintf(a, " %" PRIu64, block_in[w]);
        fputc('\n', a);
    }
    ++*qc;
}

/* ---- Main qualification entry point ------------------------------------- */

void selfhost_lockck_cases(FILE *queries, FILE *answers, LockckCounts *out) {
    *out = (LockckCounts){};
    size_t families = 0U, comparisons = 0U, faults = 0U, qc = 0U;

    ScSourceManager sm = {};
    sc_srcmgr_init(&sm);
    const char *src_stub = "int lockck_synthetic_source_buffer_with_many_offsets_0123456789abcdef;\n"
                           "int second_line_with_more_offsets_for_unique_spans_0123456789abcdef;\n"
                           "int third_line_with_even_more_offsets_0123456789abcdef0123456789;\n";
    const ScFileId fid = sc_srcmgr_add_buffer(&sm, "lockck_synth.sc", src_stub, strlen(src_stub));
    REQUIRE(fid != SC_FILE_NONE);

    /* Shared synthetic ScType fixtures */
    ScStructInfo rec_guard = { .is_lock_guard = true };
    ScStructInfo rec_a = { .has_reference_fields = true };
    ScStructInfo rec_b = { .has_reference_fields = true };
    ScStructInfo rec_dtor = { .has_reference_fields = true, .drop_fn = 77U, .reaches_destructor = true };
    ScStructInfo rec_plain = {};

    ScType ty_i32 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
    ScType ty_const_i32 = { .kind = SC_TY_PRIM, .is_const = true, .prim = SC_PRIM_I32 };
    ScType ty_guard = { .kind = SC_TY_STRUCT, .record = &rec_guard };
    ScType ty_struct_a = { .kind = SC_TY_STRUCT, .record = &rec_a };
    ScType ty_struct_b = { .kind = SC_TY_STRUCT, .record = &rec_b };
    ScType ty_struct_dtor = { .kind = SC_TY_STRUCT, .record = &rec_dtor };
    ScType ty_struct_plain = { .kind = SC_TY_STRUCT, .record = &rec_plain };

    ScType ty_ptr_i32 = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_i32 } };
    ScType ty_ptr_const_i32 = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_const_i32 } };
    ScType ty_ptr_noescape = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_i32, .is_noescape = true } };
    ScType ty_ptr_ptr_i32 = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_ptr_i32 } };
    ScType ty_ptr_const_ptr_i32 = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_ptr_const_i32 } };
    ScType ty_const_ptr_i32 = { .kind = SC_TY_PTR, .is_const = true, .ptr = { .inner = &ty_i32 } };
    ScType ty_ptr_to_const_ptr = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_const_ptr_i32 } };
    ScType ty_ptr_a = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_struct_a } };
    ScType ty_ptr_b = { .kind = SC_TY_PTR, .ptr = { .inner = &ty_struct_b } };
    ScType ty_slice_i32 = { .kind = SC_TY_SLICE, .slice = { .elem = &ty_i32 } };
    ScType ty_slice_ptr_i32 = { .kind = SC_TY_SLICE, .slice = { .elem = &ty_ptr_i32 } };
    ScType ty_const_slice_ptr_i32 = { .kind = SC_TY_SLICE, .slice = { .elem = &ty_ptr_i32, .is_const_elem = true } };
    ScType ty_arr_ptr = { .kind = SC_TY_ARRAY, .array = { .elem = &ty_ptr_i32, .len = 4U } };

    /* =====================================================================
     * Family 1: Imperative lock/unlock & exit leaks
     * ===================================================================== */
    ++families;
    {
        /* 1a: TAKE + NEED + RETURN clean (with local_count == 0!) */
        ScMirLockStep steps[3] = {
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 0U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 5U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 10U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
        };
        ScMirBlock bb = { .id = 0U, .term = { .kind = SC_TERM_RETURN, .span = make_span(fid, 15U, 4U) } };
        link_steps(&bb, steps, 3U);
        ScMirFunc fn = { .blocks = &bb, .block_count = 1U };
        ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
        compare_lock_program(&prog, &sm, true, 0U, nullptr, &comparisons);

        /* 1b: TAKE double-lock + RETURN + exit clean -> 1 error */
        ScMirLockStep dsteps[3] = {
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 0U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 5U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 10U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
        };
        link_steps(&bb, dsteps, 3U);
        compare_lock_program(&prog, &sm, false, 1U, "cannot lock mutex that may already be held", &comparisons);

        /* 1c: RETURN unheld -> 1 error */
        ScMirLockStep usteps[1] = {
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 0U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
        };
        link_steps(&bb, usteps, 1U);
        compare_lock_program(&prog, &sm, false, 1U, "cannot unlock mutex that is not held on all paths", &comparisons);

        /* 1d: RETURN on guard-owned mutex -> 1 error */
        ScMirLocal loc_g = { .id = 0U, .type = &ty_guard };
        ScMirLockStep gsteps[2] = {
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 0U, 4U), .before = 0U, .local = 0U, .mutex = 10U },
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 5U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
        };
        fn.locals = &loc_g;
        fn.local_count = 1U;
        link_steps(&bb, gsteps, 2U);
        compare_lock_program(&prog, &sm, false, 1U, "owned by an active ScLockGuard or caller contract", &comparisons);

        /* 1e: RETURN on caller-contract requires_lock mutex -> 1 error */
        ScSymId req1[1] = { 10U };
        fn.locals = nullptr;
        fn.local_count = 0U;
        fn.requires_locks = req1;
        fn.requires_lock_count = 1U;
        link_steps(&bb, usteps, 1U);
        compare_lock_program(&prog, &sm, false, 1U, "owned by an active ScLockGuard or caller contract", &comparisons);
        fn.requires_locks = nullptr;
        fn.requires_lock_count = 0U;

        /* 1f: TAKE without RETURN -> exit leak */
        ScMirLockStep lsteps[1] = {
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 0U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
        };
        link_steps(&bb, lsteps, 1U);
        compare_lock_program(&prog, &sm, false, 1U, "is not released on all exit paths", &comparisons);

        /* 1g: Unreachable block with leak & unheld NEED -> 0 errors */
        ScMirLockStep dead_steps[2] = {
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 20U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 25U, 4U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 10U },
        };
        ScMirBlock bbs[2] = {
            { .id = 0U, .term = { .kind = SC_TERM_RETURN, .span = make_span(fid, 0U, 4U) } },
            { .id = 1U, .term = { .kind = SC_TERM_RETURN, .span = make_span(fid, 30U, 4U) } },
        };
        link_steps(&bbs[1], dead_steps, 2U);
        fn.blocks = bbs;
        fn.block_count = 2U;
        compare_lock_program(&prog, &sm, true, 0U, nullptr, &comparisons);
    }

    /* =====================================================================
     * Family 2: RAII ScLockGuard lifecycle & moves
     * ===================================================================== */
    ++families;
    {
        /* 2a: GUARD -> self-MOVE (no-op) -> MOVE to g2 -> WRITE_PLACE to g1 -> NEED -> DROP g1 -> NEED fails */
        ScMirLocal locals[3] = {
            { .id = 0U, .type = &ty_guard },
            { .id = 1U, .type = &ty_guard },
            { .id = 2U, .type = &ty_i32 },
        };
        ScMirStmt stmts[4] = {
            { .kind = SC_MIR_MOVE, .dst = sc_place_local(0U), .src = sc_place_local(0U), .span = make_span(fid, 1U, 2U) },
            { .kind = SC_MIR_MOVE, .dst = sc_place_local(1U), .src = sc_place_local(0U), .span = make_span(fid, 3U, 2U) },
            { .kind = SC_MIR_WRITE_PLACE, .dst = sc_place_local(0U), .src = sc_place_local(1U), .span = make_span(fid, 5U, 2U) },
            { .kind = SC_MIR_DROP, .dst = sc_place_local(0U), .drop_phase = SC_MIR_DROP_COMPLETE, .span = make_span(fid, 7U, 2U) },
        };
        ScMirLockStep steps[3] = {
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 0U, 2U), .before = 0U, .local = 0U, .mutex = 20U },
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 6U, 2U), .before = 3U, .local = SC_LOCAL_NONE, .mutex = 20U },
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 9U, 2U), .before = 4U, .local = SC_LOCAL_NONE, .mutex = 20U },
        };
        ScMirBlock bb = { .id = 0U, .stmts = stmts, .stmt_count = 4U, .term = { .kind = SC_TERM_RETURN } };
        link_steps(&bb, steps, 3U);
        ScMirFunc fn = { .locals = locals, .local_count = 3U, .blocks = &bb, .block_count = 1U };
        ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
        compare_lock_program(&prog, &sm, false, 1U, "requires holding its mutex", &comparisons);

        /* 2b: GUARD reacquire on same mutex -> 1 error */
        ScMirLockStep re_steps[2] = {
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 0U, 2U), .before = 0U, .local = 0U, .mutex = 20U },
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 4U, 2U), .before = 0U, .local = 1U, .mutex = 20U },
        };
        bb.stmts = nullptr;
        bb.stmt_count = 0U;
        link_steps(&bb, re_steps, 2U);
        compare_lock_program(&prog, &sm, false, 1U, "cannot acquire mutex that may already be held", &comparisons);

        /* 2c: Overwrite guard with UNTRACKED/non-guard + GIVE + mut BORROW + shared BORROW + RETURN_VAL */
        ScMirFieldPath fp = { .parent = nullptr, .field = 0U };
        ScMirPlace partial_dst = { .local = 1U, .ref_path = &fp };
        ScMirStmt gstmts[5] = {
            /* Shared borrow of g0 preserves guard */
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(2U), .src = sc_place_local(0U), .is_mut = false, .span = make_span(fid, 2U, 2U) },
            /* Move into non-whole ref_path place ends g0 */
            { .kind = SC_MIR_INIT, .dst = partial_dst, .src = sc_place_local(0U), .span = make_span(fid, 4U, 2U) },
            /* Mut borrow of g1 ends g1 */
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(2U), .src = sc_place_local(1U), .is_mut = true, .span = make_span(fid, 10U, 2U) },
            /* Return val of g0 ends g0 */
            { .kind = SC_MIR_RETURN_VAL, .src = sc_place_local(0U), .span = make_span(fid, 16U, 2U) },
            /* Overwrite g1 from non-guard local 2 ends g1 */
            { .kind = SC_MIR_INIT, .dst = sc_place_local(1U), .src = sc_place_local(2U), .span = make_span(fid, 22U, 2U) },
        };
        ScMirLockStep gsteps[8] = {
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 0U, 2U), .before = 0U, .local = 0U, .mutex = 20U },
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 3U, 2U), .before = 1U, .local = SC_LOCAL_NONE, .mutex = 20U }, /* still held */
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 6U, 2U), .before = 2U, .local = SC_LOCAL_NONE, .mutex = 20U }, /* ERR 1 */
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 8U, 2U), .before = 2U, .local = 1U, .mutex = 21U },
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 12U, 2U), .before = 3U, .local = SC_LOCAL_NONE, .mutex = 21U }, /* ERR 2 */
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 14U, 2U), .before = 3U, .local = 0U, .mutex = 22U },
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 18U, 2U), .before = 4U, .local = 1U, .mutex = 23U },
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 24U, 2U), .before = 5U, .local = SC_LOCAL_NONE, .mutex = 23U }, /* ERR 3 */
        };
        bb.stmts = gstmts;
        bb.stmt_count = 5U;
        link_steps(&bb, gsteps, 8U);
        compare_lock_program(&prog, &sm, false, 3U, "SC0703", &comparisons);

        /* 2d: SC_LOCK_GIVE ends guard cleanly */
        ScMirLockStep give_steps[3] = {
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 0U, 2U), .before = 0U, .local = 0U, .mutex = 20U },
            { .kind = SC_LOCK_GIVE, .span = make_span(fid, 2U, 2U), .before = 0U, .local = 0U, .mutex = SC_SYM_NONE },
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 4U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 20U },
        };
        bb.stmts = nullptr;
        bb.stmt_count = 0U;
        link_steps(&bb, give_steps, 3U);
        compare_lock_program(&prog, &sm, false, 1U, "requires holding its mutex", &comparisons);
    }

    /* =====================================================================
     * Family 3: Guarded data & stale-reference propagation
     * ===================================================================== */
    ++families;
    {
        /* 3a: LEND while held -> DEREF_READ ok -> RETURN unlocks -> DEREF_READ/WRITE/READ_PLACE/BORROW/RETURN_VAL fail */
        ScMirLocal locals[4] = {
            { .id = 0U, .type = &ty_ptr_i32 },
            { .id = 1U, .type = &ty_ptr_i32 },
            { .id = 2U, .type = &ty_struct_dtor },
            { .id = 3U, .type = &ty_struct_dtor },
        };
        ScMirPlace deref_p0 = { .local = 0U, .has_deref = true };
        ScMirStmt stmts[13] = {
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(0U), .span = make_span(fid, 4U, 2U) },  /* ok */
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(0U), .span = make_span(fid, 8U, 2U) },  /* ERR 1 */
            { .kind = SC_MIR_DEREF_WRITE, .dst = sc_place_local(1U), .src = deref_p0, .span = make_span(fid, 10U, 2U) }, /* ERR 2 (src.has_deref) */
            { .kind = SC_MIR_READ_PLACE, .src = deref_p0, .span = make_span(fid, 12U, 2U) },           /* ERR 3 */
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(1U), .src = deref_p0, .span = make_span(fid, 14U, 2U) }, /* ERR 4 */
            { .kind = SC_MIR_RETURN_VAL, .src = sc_place_local(0U), .span = make_span(fid, 16U, 2U) }, /* ERR 5 */
            /* Flow stale loan into dtor locals 2 and 3 */
            { .kind = SC_MIR_INIT, .dst = sc_place_local(2U), .src = sc_place_local(0U), .span = make_span(fid, 18U, 2U) },
            { .kind = SC_MIR_INIT, .dst = sc_place_local(3U), .src = sc_place_local(0U), .span = make_span(fid, 19U, 2U) },
            /* DROP CHECK_OLD skips sc_use! */
            { .kind = SC_MIR_DROP, .dst = sc_place_local(2U), .drop_phase = SC_MIR_DROP_CHECK_OLD, .span = make_span(fid, 20U, 2U) },
            /* DROP CAPTURED checks src.local (local 3)! */
            { .kind = SC_MIR_DROP, .dst = sc_place_local(1U), .src = sc_place_local(3U), .drop_phase = SC_MIR_DROP_CAPTURED, .span = make_span(fid, 22U, 2U) }, /* ERR 6 */
            /* DROP COMPLETE checks dst.local (local 2)! */
            { .kind = SC_MIR_DROP, .dst = sc_place_local(2U), .drop_phase = SC_MIR_DROP_COMPLETE, .span = make_span(fid, 24U, 2U) }, /* ERR 7 */
            /* No-op statements */
            { .kind = SC_MIR_NULL_CHECK, .src = sc_place_local(0U), .span = make_span(fid, 26U, 2U) },
            { .kind = SC_MIR_NONNULL_STORE, .src = sc_place_local(0U), .span = make_span(fid, 28U, 2U) },
        };
        ScMirLockStep steps[3] = {
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 0U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 30U },
            { .kind = SC_LOCK_LEND, .span = make_span(fid, 2U, 2U), .before = 0U, .local = 0U, .mutex = 30U },
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 6U, 2U), .before = 1U, .local = SC_LOCAL_NONE, .mutex = 30U },
        };
        ScMirBlock bb = { .id = 0U, .stmts = stmts, .stmt_count = 13U, .term = { .kind = SC_TERM_RETURN } };
        link_steps(&bb, steps, 3U);
        ScMirFunc fn = { .locals = locals, .local_count = 4U, .blocks = &bb, .block_count = 1U };
        ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
        compare_lock_program(&prog, &sm, false, 7U, "after its protecting mutex was released", &comparisons);

        /* 3b: LEND while unheld -> immediately STALE -> even after TAKE, DEREF_READ fails! */
        ScMirStmt st_one[1] = {
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(0U), .span = make_span(fid, 6U, 2U) },
        };
        ScMirLockStep unheld_lend[3] = {
            { .kind = SC_LOCK_LEND, .span = make_span(fid, 0U, 2U), .before = 0U, .local = 0U, .mutex = 30U },
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 2U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 30U },
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 8U, 2U), .before = 1U, .local = SC_LOCAL_NONE, .mutex = 30U },
        };
        bb.stmts = st_one;
        bb.stmt_count = 1U;
        link_steps(&bb, unheld_lend, 3U);
        compare_lock_program(&prog, &sm, false, 1U, "after its protecting mutex was released", &comparisons);

        /* 3c: All 12 no-op MIR stmt kinds do not emit or corrupt state */
        ScMirStmt noops[12] = {
            { .kind = SC_MIR_NULL_CHECK }, { .kind = SC_MIR_ASSUME_NONNULL },
            { .kind = SC_MIR_ASSUME_NULL }, { .kind = SC_MIR_TAG_CHECK },
            { .kind = SC_MIR_ASSUME_TAG }, { .kind = SC_MIR_RESET_TAG },
            { .kind = SC_MIR_ARENA_ENTER }, { .kind = SC_MIR_ARENA_EXIT },
            { .kind = SC_MIR_ARENA_RESET }, { .kind = SC_MIR_ARENA_FREE },
            { .kind = SC_MIR_BOUNDS_CHECK }, { .kind = SC_MIR_NONNULL_STORE },
        };
        ScMirLockStep noop_steps[2] = {
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 0U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 30U },
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 2U, 2U), .before = 12U, .local = SC_LOCAL_NONE, .mutex = 30U },
        };
        bb.stmts = noops;
        bb.stmt_count = 12U;
        link_steps(&bb, noop_steps, 2U);
        compare_lock_program(&prog, &sm, true, 0U, nullptr, &comparisons);
    }

    /* =====================================================================
     * Family 4: Reference flow, exposure & aliasing
     * ===================================================================== */
    ++families;
    {
        /* Exposed ptr_a (0), exposed ptr_b (1), exposed struct_a (2), exposed array_ptr (3),
         * exposed slice_i32 (4), source ptr_a (5), loaded ptr_a (6), loaded ptr_b (7),
         * array_view local (8), tmp ptr (9). */
        ScMirLocal locals[10] = {
            { .id = 0U, .type = &ty_ptr_a },
            { .id = 1U, .type = &ty_ptr_b },
            { .id = 2U, .type = &ty_struct_a },
            { .id = 3U, .type = &ty_arr_ptr },
            { .id = 4U, .type = &ty_slice_i32 },
            { .id = 5U, .type = &ty_ptr_a },
            { .id = 6U, .type = &ty_ptr_a },
            { .id = 7U, .type = &ty_ptr_b },
            { .id = 8U, .type = &ty_struct_plain, .is_array_view = true },
            { .id = 9U, .type = &ty_ptr_i32 },
        };
        ScMirPlace deref_9 = { .local = 9U, .has_deref = true };
        ScMirStmt stmts[16] = {
            /* Expose locals 0..4 via BORROW !has_deref */
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(9U), .src = sc_place_local(0U) },
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(9U), .src = sc_place_local(1U) },
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(9U), .src = sc_place_local(2U) },
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(9U), .src = sc_place_local(3U) },
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(9U), .src = sc_place_local(4U) },
            /* Store ptr_a (5) through deref_9: must expose to 0 (matching ptr_a), 2 (STRUCT), 3 (ARRAY),
             * NOT to 1 (distinct record ptr_b) and NOT to 4 (SLICE != PTR)! */
            { .kind = SC_MIR_REF, .ref_kind = SC_REF_STORE, .dst = deref_9, .src = sc_place_local(5U) },
            /* Load ptr_a (6) through deref_9 -> picks up exposed matching loans */
            { .kind = SC_MIR_REF, .ref_kind = SC_REF_LOAD, .dst = sc_place_local(6U), .src = deref_9 },
            /* Copy into array_view 8 via TAKE, COPY_BORROW into 7, then ZERO 6 */
            { .kind = SC_MIR_TAKE, .dst = sc_place_local(8U), .src = sc_place_local(5U) },
            { .kind = SC_MIR_REF, .ref_kind = SC_REF_COPY, .dst = sc_place_local(7U), .src = sc_place_local(1U) },
            { .kind = SC_MIR_REF, .ref_kind = SC_REF_ZERO, .dst = sc_place_local(6U), .src = sc_place_local(SC_LOCAL_NONE) },
            { .kind = SC_MIR_REF, .ref_kind = SC_REF_USE, .dst = sc_place_local(SC_LOCAL_NONE), .src = sc_place_local(5U) },
            /* After RETURN releases mutex 40:
             * local 0 (exposed ptr_a) -> STALE (ERR 1)
             * local 1 (exposed ptr_b) -> FRESH (no err!)
             * local 2 (exposed struct) -> STALE (ERR 2)
             * local 3 (exposed array) -> STALE (ERR 3)
             * local 4 (exposed slice) -> FRESH (no err!)
             * local 6 (zeroed!) -> FRESH (no err!)
             * local 8 (array_view!) -> STALE (ERR 4) */
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(0U), .span = make_span(fid, 10U, 2U) },
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(1U), .span = make_span(fid, 12U, 2U) },
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(2U), .span = make_span(fid, 14U, 2U) },
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(3U), .span = make_span(fid, 16U, 2U) },
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(8U), .span = make_span(fid, 18U, 2U) },
        };
        ScMirLockStep steps[3] = {
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 0U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 40U },
            { .kind = SC_LOCK_LEND, .span = make_span(fid, 2U, 2U), .before = 5U, .local = 5U, .mutex = 40U },
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 8U, 2U), .before = 11U, .local = SC_LOCAL_NONE, .mutex = 40U },
        };
        ScMirBlock bb = { .id = 0U, .stmts = stmts, .stmt_count = 16U, .term = { .kind = SC_TERM_RETURN } };
        link_steps(&bb, steps, 3U);
        ScMirFunc fn = { .locals = locals, .local_count = 10U, .blocks = &bb, .block_count = 1U };
        ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
        compare_lock_program(&prog, &sm, false, 4U, "after its protecting mutex was released", &comparisons);
    }

    /* =====================================================================
     * Family 5: Call semantics (5-phase order, requires_locks 0..8, stores, noescape)
     * ===================================================================== */
    ++families;
    {
        /* 5a: 8 requires_locks all held vs 7/8 held */
        ScType ty_fn8 = {
            .kind = SC_TY_FUNC,
            .func = {
                .requires_locks = { 101U, 102U, 103U, 104U, 105U, 106U, 107U, 108U },
                .requires_lock_count = 8U,
            },
        };
        ScMirStmt call8 = { .kind = SC_MIR_CALL, .callee_type = &ty_fn8, .dst = sc_place_local(SC_LOCAL_NONE), .span = make_span(fid, 10U, 4U) };
        ScMirBlock bb = { .id = 0U, .stmts = &call8, .stmt_count = 1U, .term = { .kind = SC_TERM_RETURN } };
        ScSymId all8[8] = { 101U, 102U, 103U, 104U, 105U, 106U, 107U, 108U };
        ScMirFunc fn = { .requires_locks = all8, .requires_lock_count = 8U, .blocks = &bb, .block_count = 1U };
        ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
        compare_lock_program(&prog, &sm, true, 0U, nullptr, &comparisons);

        fn.requires_lock_count = 7U;
        compare_lock_program(&prog, &sm, false, 1U, "calling [[sc::requires_lock]] function", &comparisons);

        /* 5b: Phase 2 (ref_args use) BEFORE Phase 3 (call_args end_guard) + Phase 5b noescape filtering */
        ScMirLocal locals[5] = {
            { .id = 0U, .type = &ty_guard },
            { .id = 1U, .type = &ty_ptr_i32 },
            { .id = 2U, .type = &ty_ptr_i32 },
            { .id = 3U, .type = &ty_ptr_i32 },
            { .id = 4U, .type = &ty_ptr_ptr_i32 },
        };
        ScType *params_ne[2] = { &ty_ptr_noescape, &ty_guard };
        ScType ty_fn_ne = { .kind = SC_TY_FUNC, .func = { .params = params_ne, .param_count = 2U } };
        uint32_t c_args[2] = { 1U, 0U };
        uint32_t r_args[2] = { 1U, 0U };
        ScMirStmt cstmts[3] = {
            /* Call passes ref (1, noescape) and guard (0):
             * Phase 2 uses 1 while guard 0 is STILL held (valid!),
             * Phase 3 ends guard 0,
             * Phase 5b skips noescape param 0 so dst (2) stays FRESH! */
            { .kind = SC_MIR_CALL, .callee_type = &ty_fn_ne, .dst = sc_place_local(2U),
              .call_args = c_args, .ref_args = r_args, .call_arg_count = 2U, .span = make_span(fid, 4U, 4U) },
            /* Using dst (2) after guard ended must SUCCEED because param 0 was is_noescape! */
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(2U), .span = make_span(fid, 8U, 4U) },
            /* Using original ref (1) after guard ended must FAIL! */
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(1U), .span = make_span(fid, 12U, 4U) },
        };
        ScMirLockStep csteps[2] = {
            { .kind = SC_LOCK_GUARD, .span = make_span(fid, 0U, 2U), .before = 0U, .local = 0U, .mutex = 50U },
            { .kind = SC_LOCK_LEND, .span = make_span(fid, 2U, 2U), .before = 0U, .local = 1U, .mutex = 50U },
        };
        bb.stmts = cstmts;
        bb.stmt_count = 3U;
        link_steps(&bb, csteps, 2U);
        fn.requires_locks = nullptr;
        fn.requires_lock_count = 0U;
        fn.locals = locals;
        fn.local_count = 5U;
        compare_lock_program(&prog, &sm, false, 1U, "after its protecting mutex was released", &comparisons);

        /* 5c: Phase 5a stores_reference exposure (mut ptr-to-ref vs const ptr-to-ref, slice-of-ref vs const-slice-of-ref) */
        ScType *params_store[2] = { &ty_ptr_ptr_i32, &ty_ptr_i32 };
        ScType ty_fn_store = { .kind = SC_TY_FUNC, .func = { .params = params_store, .param_count = 2U } };
        uint32_t s_cargs[2] = { 4U, 1U };
        uint32_t s_rargs[2] = { 4U, 1U };
        ScMirStmt sstmts[4] = {
            /* Expose local 3 via borrow */
            { .kind = SC_MIR_BORROW, .dst = sc_place_local(2U), .src = sc_place_local(3U) },
            /* Call with stores_ref param 0 -> exposes loan from local 1 into exposed local 3 and ref_arg 4 */
            { .kind = SC_MIR_CALL, .callee_type = &ty_fn_store, .dst = sc_place_local(SC_LOCAL_NONE),
              .call_args = s_cargs, .ref_args = s_rargs, .call_arg_count = 2U, .span = make_span(fid, 6U, 4U) },
            /* After unlock, both local 3 (exposed) and local 4 (ref_arg) are stale! */
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(3U), .span = make_span(fid, 12U, 4U) },
            { .kind = SC_MIR_DEREF_READ, .src = sc_place_local(4U), .span = make_span(fid, 16U, 4U) },
        };
        ScMirLockStep ssteps[3] = {
            { .kind = SC_LOCK_TAKE, .span = make_span(fid, 0U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 51U },
            { .kind = SC_LOCK_LEND, .span = make_span(fid, 2U, 2U), .before = 1U, .local = 1U, .mutex = 51U },
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 10U, 2U), .before = 2U, .local = SC_LOCAL_NONE, .mutex = 51U },
        };
        bb.stmts = sstmts;
        bb.stmt_count = 4U;
        link_steps(&bb, ssteps, 3U);
        compare_lock_program(&prog, &sm, false, 2U, "after its protecting mutex was released", &comparisons);

        /* Same call with const-pointer and const-slice params -> NOT stores_ref -> local 3 stays fresh! */
        ScType *params_nostore[2] = { &ty_ptr_to_const_ptr, &ty_const_slice_ptr_i32 };
        ScType ty_fn_nostore = { .kind = SC_TY_FUNC, .func = { .params = params_nostore, .param_count = 2U } };
        sstmts[1].callee_type = &ty_fn_nostore;
        compare_lock_program(&prog, &sm, true, 0U, nullptr, &comparisons);
        /* Suppress unused fixture warnings */
        (void)ty_ptr_const_ptr_i32;
        (void)ty_slice_ptr_i32;
    }

    /* =====================================================================
     * Family 6: CFG joins, loops & diamond lattices
     * ===================================================================== */
    ++families;
    {
        /* 6a: Diamond: both branches lock m60 -> post-merge NEED passes, RETURN passes */
        ScMirLockStep s_b1[1] = { { .kind = SC_LOCK_TAKE, .span = make_span(fid, 0U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 60U } };
        ScMirLockStep s_b2[1] = { { .kind = SC_LOCK_TAKE, .span = make_span(fid, 2U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 60U } };
        ScMirLockStep s_b3[2] = {
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 4U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 60U },
            { .kind = SC_LOCK_RETURN, .span = make_span(fid, 6U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 60U },
        };
        ScMirBlock bbs[4] = {
            { .id = 0U, .term = { .kind = SC_TERM_BRANCH, .target = 1U, .false_target = 2U } },
            { .id = 1U, .term = { .kind = SC_TERM_GOTO, .target = 3U } },
            { .id = 2U, .term = { .kind = SC_TERM_GOTO, .target = 3U } },
            { .id = 3U, .term = { .kind = SC_TERM_RETURN, .span = make_span(fid, 8U, 2U) } },
        };
        link_steps(&bbs[1], s_b1, 1U);
        link_steps(&bbs[2], s_b2, 1U);
        link_steps(&bbs[3], s_b3, 2U);
        ScMirFunc fn = { .blocks = bbs, .block_count = 4U };
        ScMirProgram prog = { .funcs = &fn, .func_count = 1U };
        compare_lock_program(&prog, &sm, true, 0U, nullptr, &comparisons);

        /* 6b: Diamond: only branch 1 locks m60 -> post-merge NEED fails (MUST=0) AND exit leaks (MAY=1) */
        bbs[2].locks = nullptr;
        bbs[2].last_lock = nullptr;
        ScMirLockStep s_b3_leak[1] = {
            { .kind = SC_LOCK_NEED, .span = make_span(fid, 4U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 60U },
        };
        link_steps(&bbs[3], s_b3_leak, 1U);
        compare_lock_program(&prog, &sm, false, 2U, "SC0703", &comparisons);

        /* 6c: Loop back-edge: b0 locks -> b1 NEED -> b2 unlocks & branches back to b1, exit b3 */
        ScMirLockStep l_b0[1] = { { .kind = SC_LOCK_TAKE, .span = make_span(fid, 0U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 61U } };
        ScMirLockStep l_b1[1] = { { .kind = SC_LOCK_NEED, .span = make_span(fid, 2U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 61U } };
        ScMirLockStep l_b2[1] = { { .kind = SC_LOCK_RETURN, .span = make_span(fid, 4U, 2U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = 61U } };
        ScMirBlock lbbs[4] = {
            { .id = 0U, .term = { .kind = SC_TERM_GOTO, .target = 1U } },
            { .id = 1U, .term = { .kind = SC_TERM_BRANCH, .target = 2U, .false_target = 3U } },
            { .id = 2U, .term = { .kind = SC_TERM_GOTO, .target = 1U } },
            { .id = 3U, .term = { .kind = SC_TERM_RETURN, .span = make_span(fid, 6U, 2U) } },
        };
        link_steps(&lbbs[0], l_b0, 1U);
        link_steps(&lbbs[1], l_b1, 1U);
        link_steps(&lbbs[2], l_b2, 1U);
        fn.blocks = lbbs;
        fn.block_count = 4U;
        /* Back-edge makes b1 lose MUST (ERR on NEED), b2 RETURN unheld (ERR on RETURN), b3 exit MAY leak (ERR on RETURN) = 3 errors! */
        compare_lock_program(&prog, &sm, false, 3U, "SC0703", &comparisons);
    }

    /* =====================================================================
     * Family 7: Multi-word bitsets (> 64 mutexes: 65, 130, 260) & span dedup
     * ===================================================================== */
    ++families;
    {
        /* 7a: 65 mutexes (words = 2) and 260 mutexes (words = 5 > STACK_WORDS = 4 -> heap fallback!) */
        static constexpr size_t N_MUT = 260U;
        ScMirLockStep *msteps = calloc(N_MUT * 3U, sizeof(*msteps));
        REQUIRE(msteps != nullptr);
        size_t pos = 0U;
        for (size_t i = 0U; i < N_MUT; ++i) {
            const ScSymId sym = (ScSymId)(1000U + i);
            msteps[pos++] = (ScMirLockStep){ .kind = SC_LOCK_TAKE, .span = make_span(fid, (uint32_t)(i % 60U), 1U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = sym };
            msteps[pos++] = (ScMirLockStep){ .kind = SC_LOCK_NEED, .span = make_span(fid, (uint32_t)(i % 60U), 1U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = sym };
            msteps[pos++] = (ScMirLockStep){ .kind = SC_LOCK_RETURN, .span = make_span(fid, (uint32_t)(i % 60U), 1U), .before = 0U, .local = SC_LOCAL_NONE, .mutex = sym };
        }
        /* Leave boundary mutexes 63, 64, 127, 128, 129, 255, 259 clean first -> 0 errors */
        ScMirBlock mbb = { .id = 0U, .term = { .kind = SC_TERM_RETURN, .span = make_span(fid, 62U, 2U) } };
        link_steps(&mbb, msteps, pos);
        ScMirFunc mfn = { .blocks = &mbb, .block_count = 1U };
        ScMirProgram mprog = { .funcs = &mfn, .func_count = 1U };
        compare_lock_program(&mprog, &sm, true, 0U, nullptr, &comparisons);

        /* Now convert mutex 64 (word 1 bit 0), 129 (word 2 bit 1), 259 (word 4 bit 3) RETURN -> NEED after removing TAKE */
        msteps[64U * 3U].kind = SC_LOCK_NEED;
        msteps[64U * 3U].span = make_span(fid, 0U, 2U);
        msteps[64U * 3U + 1U].span = make_span(fid, 0U, 2U); /* Duplicate span -> deduped! */
        msteps[64U * 3U + 2U].kind = SC_LOCK_NEED;
        msteps[64U * 3U + 2U].span = make_span(fid, 0U, 2U); /* Duplicate span -> deduped! */
        msteps[129U * 3U].kind = SC_LOCK_NEED;
        msteps[129U * 3U].span = make_span(fid, 4U, 2U);
        msteps[129U * 3U + 1U].span = make_span(fid, 4U, 2U);
        msteps[129U * 3U + 2U].kind = SC_LOCK_NEED;
        msteps[129U * 3U + 2U].span = make_span(fid, 4U, 2U);
        msteps[259U * 3U].kind = SC_LOCK_NEED;
        msteps[259U * 3U].span = make_span(fid, 8U, 2U);
        msteps[259U * 3U + 1U].span = make_span(fid, 8U, 2U);
        msteps[259U * 3U + 2U].kind = SC_LOCK_NEED;
        msteps[259U * 3U + 2U].span = make_span(fid, 8U, 2U);
        compare_lock_program(&mprog, &sm, false, 3U, "SC0703", &comparisons);

        /* 7b: > 64 unique error spans (72 distinct spans) forcing LockSpanTable rehash + heap growth */
        static constexpr size_t N_SPANS = 72U;
        for (size_t i = 0U; i < N_SPANS; ++i) {
            msteps[i * 3U].kind = SC_LOCK_NEED;
            msteps[i * 3U].span = make_span(fid, (uint32_t)i, 1U);
            msteps[i * 3U + 1U].kind = SC_LOCK_NEED;
            msteps[i * 3U + 1U].span = make_span(fid, (uint32_t)i, 1U); /* Same span -> deduped! */
            msteps[i * 3U + 2U].kind = SC_LOCK_NEED;
            msteps[i * 3U + 2U].span = make_span(fid, (uint32_t)i, 1U);
        }
        /* Re-run with 72 unique errors + 129 & 259 (whose spans 4,2 and 8,2 are distinct len=2) = 74 errors */
        compare_lock_program(&mprog, &sm, false, 74U, "SC0703", &comparisons);
        free(msteps);
    }

    /* =====================================================================
     * Family 8: End-to-end Safe C23 snippets + null/empty fast paths
     * ===================================================================== */
    ++families;
    {
        /* Null / empty fast paths */
        REQUIRE(sc_check_locks(nullptr, nullptr));
        {
            char *eb = nullptr;
            size_t el = 0U;
            FILE *ef = open_memstream(&eb, &el);
            REQUIRE(ef != nullptr);
            ScDiagEngine ed = {};
            sc_diag_init(&ed, &sm, ef);
            REQUIRE(sc_check_locks(&ed, nullptr));
            REQUIRE(ed.error_count == 0U);
            REQUIRE(fclose(ef) == 0);
            free(eb);
            ++comparisons;
        }
        {
            /* block_count == 0 and mutex_count == 0 */
            ScMirBlock empty_bb = { .id = 0U, .term = { .kind = SC_TERM_RETURN } };
            ScMirFunc fns[2] = {
                { .block_count = 0U, .blocks = nullptr },
                { .block_count = 1U, .blocks = &empty_bb },
            };
            ScMirProgram eprog = { .funcs = fns, .func_count = 2U };
            compare_lock_program(&eprog, &sm, true, 0U, nullptr, &comparisons);
        }

        /* End-to-end Safe C23 snippets compiled through lex/parse/typeck/MIR */
        compare_lock_source(
            "static ScMutex m = {};\n"
            "[[sc::guarded_by(m)]] static int g = 0;\n"
            "int ok(void) { ScLockGuard lg = sc_lock_acquire(&m); g += 1; int v = g; sc_lock_unlock(lg); return v; }\n",
            true, 0U, nullptr, &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "[[sc::guarded_by(m)]] static int g = 0;\n"
            "int bad(void) { return g; }\n",
            false, 1U, "SC0703", &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "[[sc::guarded_by(m)]] static int g = 0;\n"
            "int ok_imp(void) { sc_mutex_lock(&m); g += 1; int v = g; sc_mutex_unlock(&m); return v; }\n",
            true, 0U, nullptr, &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "void leak(void) { sc_mutex_lock(&m); }\n",
            false, 1U, "is not released on all exit paths", &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "void double_take(void) { sc_mutex_lock(&m); sc_mutex_lock(&m); sc_mutex_unlock(&m); }\n",
            false, 1U, "cannot lock mutex that may already be held", &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "void double_guard(void) { ScLockGuard g1 = sc_lock_acquire(&m); ScLockGuard g2 = sc_lock_acquire(&m); sc_lock_unlock(g2); sc_lock_unlock(g1); }\n",
            false, 1U, "cannot acquire mutex that may already be held", &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "void unlock_unheld(void) { sc_mutex_unlock(&m); }\n",
            false, 1U, "cannot unlock mutex that is not held on all paths", &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "void unlock_guard(void) { ScLockGuard g = sc_lock_acquire(&m); sc_mutex_unlock(&m); sc_lock_unlock(g); }\n",
            false, 1U, "owned by an active ScLockGuard or caller contract", &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "[[sc::guarded_by(m)]] static int g = 5;\n"
            "int stale_use(void) {\n"
            "    ScLockGuard lg = sc_lock_acquire(&m);\n"
            "    const int *p = &g;\n"
            "    sc_lock_unlock(lg);\n"
            "    return *p;\n"
            "}\n",
            false, 1U, "after its protecting mutex was released", &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "[[sc::guarded_by(m)]] static int g = 5;\n"
            "[[sc::requires_lock(m)]] static int helper(void) { return g; }\n"
            "int caller_bad(int cond) {\n"
            "    if (cond) { sc_mutex_lock(&m); }\n"
            "    int v = helper();\n"
            "    if (cond) { sc_mutex_unlock(&m); }\n"
            "    return v;\n"
            "}\n",
            false, 3U, "SC0703", &comparisons);

        compare_lock_source(
            "static ScMutex m = {};\n"
            "[[sc::guarded_by(m)]] static int g = 1;\n"
            "int diamond_ok(int cond) {\n"
            "    if (cond) { sc_mutex_lock(&m); g = 2; } else { sc_mutex_lock(&m); g = 3; }\n"
            "    int v = g;\n"
            "    sc_mutex_unlock(&m);\n"
            "    return v;\n"
            "}\n",
            true, 0U, nullptr, &comparisons);

        compare_lock_source(
            "static ScMutex m1 = {};\n"
            "static ScMutex m2 = {};\n"
            "[[sc::guarded_by(m1)]] static int g1 = 1;\n"
            "int overwrite_guard(void) {\n"
            "    ScLockGuard lg = sc_lock_acquire(&m1);\n"
            "    lg = sc_lock_acquire(&m2);\n"
            "    int v = g1;\n"
            "    sc_lock_unlock(lg);\n"
            "    return v;\n"
            "}\n",
            false, 1U, "requires holding its mutex", &comparisons);
    }

    /* =====================================================================
     * 14 Planted-Fault Detectors directly against exported lockck.sc API
     * ===================================================================== */
    {
        /* Fault 1: 32-bit shift truncation at bits 32, 63, 64, 65, 127, 128, 129 */
        uint64_t bset[3] = { 0ULL, 0ULL, 0ULL };
        const uint32_t hi_bits[7] = { 32U, 63U, 64U, 65U, 127U, 128U, 129U };
        for (size_t i = 0U; i < 7U; ++i) {
            lock_set_add((sc_slice_uint64_t){ .ptr = bset, .len = 3U }, hi_bits[i]);
            REQUIRE(lock_set_has((sc_slice_c_uint64_t){ .ptr = bset, .len = 3U }, hi_bits[i]));
        }
        REQUIRE(!lock_set_has((sc_slice_c_uint64_t){ .ptr = bset, .len = 3U }, 0U));
        REQUIRE(!lock_set_has((sc_slice_c_uint64_t){ .ptr = bset, .len = 3U }, 1U));
        REQUIRE(bset[0] == ((1ULL << 32U) | (1ULL << 63U)));
        REQUIRE(bset[1] == (1ULL | (1ULL << 1U) | (1ULL << 63U)));
        REQUIRE(bset[2] == (1ULL | (1ULL << 1U)));
        lock_set_remove((sc_slice_uint64_t){ .ptr = bset, .len = 3U }, 63U);
        lock_set_remove((sc_slice_uint64_t){ .ptr = bset, .len = 3U }, 129U);
        REQUIRE(!lock_set_has((sc_slice_c_uint64_t){ .ptr = bset, .len = 3U }, 63U));
        REQUIRE(!lock_set_has((sc_slice_c_uint64_t){ .ptr = bset, .len = 3U }, 129U));
        REQUIRE(lock_set_has((sc_slice_c_uint64_t){ .ptr = bset, .len = 3U }, 128U));
        ++faults;

        /* Fault 2: lock_join_state MUST=intersection, MAY/LOANS/STALE=union across words=2 */
        uint64_t j_into[8] = { 0x3ULL, 0x5ULL, 0x1ULL, 0x2ULL, 0x4ULL, 0x8ULL, 0x10ULL, 0x20ULL };
        const uint64_t j_from[8] = { 0x2ULL, 0x1ULL, 0x2ULL, 0x4ULL, 0x8ULL, 0x10ULL, 0x20ULL, 0x40ULL };
        REQUIRE(lock_join_state(2U, (sc_slice_uint64_t){ .ptr = j_into, .len = 8U },
                                (sc_slice_c_uint64_t){ .ptr = j_from, .len = 8U }));
        REQUIRE(j_into[0] == 0x2ULL && j_into[1] == 0x1ULL);   /* MUST intersected */
        REQUIRE(j_into[2] == 0x3ULL && j_into[3] == 0x6ULL);   /* MAY unioned */
        REQUIRE(j_into[4] == 0xCULL && j_into[5] == 0x18ULL);  /* LOANS unioned */
        REQUIRE(j_into[6] == 0x30ULL && j_into[7] == 0x60ULL); /* STALE unioned */
        REQUIRE(!lock_join_state(2U, (sc_slice_uint64_t){ .ptr = j_into, .len = 8U },
                                 (sc_slice_c_uint64_t){ .ptr = j_into, .len = 8U }));
        ++faults;

        /* Fault 3: LOCK_STEP_RETURN distinguishes UNLOCK_UNHELD vs UNLOCK_OWNED (entry/guard) */
        const uint64_t f3_entry[1] = { 1ULL << 1U };
        const struct LockLocalDesc f3_loc[1] = { { .has_type = true, .type_kind = LOCK_TY_STRUCT, .is_guard = true } };
        const uint32_t f3_tr[1] = { 0U };
        const uint8_t f3_ex[1] = { 0U };
        const struct LockFuncDesc f3_fn = {
            .words = 1U, .tracked_count = 1U,
            .locals = { f3_loc, 1U }, .tracked = { f3_tr, 1U }, .exposed = { f3_ex, 1U },
            .entry = { f3_entry, 1U },
        };
        uint64_t f3_st[8] = {}, f3_held[1] = {}, f3_lent[2] = {};
        uint8_t f3_rep[4] = {};
        struct LockDiagEvent f3_diags[4] = {};
        struct LockScratch f3_sc = {
            .state = { f3_st, 8U }, .held = { f3_held, 1U }, .lent = { f3_lent, 2U },
            .reported_span = { f3_rep, 4U }, .diags = { f3_diags, 4U }, .report = true,
        };
        lock_transfer_step(&f3_fn, &f3_sc, (struct LockStepDesc){ .kind = LOCK_STEP_RETURN, .mutex_bit = 0U, .span_id = 0U }, 0U, 0U);
        lock_transfer_step(&f3_fn, &f3_sc, (struct LockStepDesc){ .kind = LOCK_STEP_RETURN, .mutex_bit = 1U, .span_id = 1U }, 0U, 1U);
        REQUIRE(f3_sc.diag_count == 2U);
        REQUIRE(f3_diags[0].kind == LOCK_DIAG_UNLOCK_UNHELD);
        REQUIRE(f3_diags[1].kind == LOCK_DIAG_UNLOCK_OWNED);
        ++faults;

        /* Fault 4: LOCK_STEP_RETURN marks LOANS stale ONLY when no other holder (entry/guard) remains */
        uint64_t f4_st[8] = {};
        /* fn_set MUST & MAY hold bit 0 and bit 1; row 0 LOANS bit 0 and bit 1; entry holds bit 1 */
        f4_st[0] = 3ULL; f4_st[1] = 3ULL; f4_st[6] = 3ULL;
        f3_sc.state.ptr = f4_st;
        f3_sc.diag_count = 0U;
        f3_sc.report = false;
        lock_transfer_step(&f3_fn, &f3_sc, (struct LockStepDesc){ .kind = LOCK_STEP_RETURN, .mutex_bit = 0U }, 0U, 0U);
        lock_transfer_step(&f3_fn, &f3_sc, (struct LockStepDesc){ .kind = LOCK_STEP_RETURN, .mutex_bit = 1U }, 0U, 1U);
        /* Bit 0 is no longer held -> STALE bit 0 set; bit 1 still held by entry -> STALE bit 1 clear! */
        REQUIRE(f4_st[7] == 1ULL);
        ++faults;

        /* Fault 5: SC_TERM_RETURN checks fn_set(MAY) rather than fn_set(MUST) */
        const struct LockBlockDesc f5_blk[1] = { { .term_kind = LOCK_TERM_RETURN, .term_span_id = 0U } };
        const struct LockFuncDesc f5_fn = { .words = 1U, .tracked_count = 0U, .entry = { f3_held, 1U }, .blocks = { f5_blk, 1U } };
        uint64_t f5_st[4] = { 0ULL, 1ULL, 0ULL, 0ULL }; /* MUST=0, MAY=1 */
        f3_rep[0] = 0U;
        struct LockScratch f5_sc = {
            .state = { f5_st, 4U }, .held = { f3_held, 1U }, .lent = { f3_lent, 2U },
            .reported_span = { f3_rep, 1U }, .diags = { f3_diags, 4U }, .report = true,
        };
        lock_transfer_block(&f5_fn, &f5_sc, 0U);
        REQUIRE(f5_sc.diag_count == 1U && f3_diags[0].kind == LOCK_DIAG_EXIT_LEAK);
        ++faults;

        /* Fault 6: Self-move guard preserves bits; move into different guard transfers and zeroes src */
        const struct LockLocalDesc f6_locs[2] = {
            { .has_type = true, .type_kind = LOCK_TY_STRUCT, .is_guard = true },
            { .has_type = true, .type_kind = LOCK_TY_STRUCT, .is_guard = true },
        };
        const uint32_t f6_tr[2] = { 0U, 1U };
        const uint8_t f6_ex[2] = { 0U, 0U };
        const uint64_t f6_zero[1] = { 0ULL };
        const struct LockFuncDesc f6_fn = {
            .words = 1U, .tracked_count = 2U,
            .locals = { f6_locs, 2U }, .tracked = { f6_tr, 2U }, .exposed = { f6_ex, 2U },
            .entry = { f6_zero, 1U },
        };
        uint64_t f6_st[12] = {};
        f6_st[4] = 1ULL; f6_st[5] = 1ULL; /* guard 0 holds bit 0 */
        struct LockScratch f6_sc = { .state = { f6_st, 12U }, .held = { f3_held, 1U }, .lent = { f3_lent, 2U } };
        lock_transfer_stmt(&f6_fn, &f6_sc, (struct LockStmtDesc){ .kind = LOCK_MIR_MOVE, .dst = { .local = 0U }, .src = { .local = 0U } }, 0U, 0U);
        REQUIRE(f6_st[4] == 1ULL && f6_st[5] == 1ULL);
        lock_transfer_stmt(&f6_fn, &f6_sc, (struct LockStmtDesc){ .kind = LOCK_MIR_MOVE, .dst = { .local = 1U }, .src = { .local = 0U } }, 0U, 1U);
        REQUIRE(f6_st[4] == 0ULL && f6_st[5] == 0ULL && f6_st[8] == 1ULL && f6_st[9] == 1ULL);
        ++faults;

        /* Fault 7: lock_place_is_whole checks all 4 fields including has_ref_path */
        REQUIRE(lock_place_is_whole((struct LockPlaceDesc){ .local = 0U }));
        REQUIRE(!lock_place_is_whole((struct LockPlaceDesc){ .local = 0U, .field_depth = 1U }));
        REQUIRE(!lock_place_is_whole((struct LockPlaceDesc){ .local = 0U, .has_deref = true }));
        REQUIRE(!lock_place_is_whole((struct LockPlaceDesc){ .local = 0U, .has_index = true }));
        REQUIRE(!lock_place_is_whole((struct LockPlaceDesc){ .local = 0U, .has_ref_path = true }));
        ++faults;

        /* Fault 8: LOCK_STEP_LEND sets STALE immediately if mutex not in held(MUST) */
        const struct LockLocalDesc f8_loc[1] = { { .has_type = true, .type_kind = LOCK_TY_PTR, .contains_ref = true } };
        const struct LockFuncDesc f8_fn = {
            .words = 1U, .tracked_count = 1U,
            .locals = { f8_loc, 1U }, .tracked = { f3_tr, 1U }, .exposed = { f3_ex, 1U },
            .entry = { f6_zero, 1U },
        };
        uint64_t f8_st[8] = {};
        struct LockScratch f8_sc = { .state = { f8_st, 8U }, .held = { f3_held, 1U }, .lent = { f3_lent, 2U } };
        lock_transfer_step(&f8_fn, &f8_sc, (struct LockStepDesc){ .kind = LOCK_STEP_LEND, .local = 0U, .mutex_bit = 5U }, 0U, 0U);
        REQUIRE(f8_st[6] == (1ULL << 5U) && f8_st[7] == (1ULL << 5U));
        ++faults;

        /* Fault 9: LOCK_MIR_BORROW is_mut=true ends guard while is_mut=false preserves guard */
        uint64_t f9_st[12] = {};
        f9_st[4] = 1ULL; f9_st[5] = 1ULL;
        struct LockScratch f9_sc = { .state = { f9_st, 12U }, .held = { f3_held, 1U }, .lent = { f3_lent, 2U } };
        lock_transfer_stmt(&f6_fn, &f9_sc, (struct LockStmtDesc){ .kind = LOCK_MIR_BORROW, .dst = { .local = TEST_UNTRACKED }, .src = { .local = 0U }, .is_mut = false }, 0U, 0U);
        REQUIRE(f9_st[4] == 1ULL);
        lock_transfer_stmt(&f6_fn, &f9_sc, (struct LockStmtDesc){ .kind = LOCK_MIR_BORROW, .dst = { .local = TEST_UNTRACKED }, .src = { .local = 0U }, .is_mut = true }, 0U, 1U);
        REQUIRE(f9_st[4] == 0ULL && f9_st[5] == 0ULL);
        ++faults;

        /* Fault 10: LOCK_MIR_DROP phases (CHECK_OLD skips, CAPTURED checks src, COMPLETE checks dst) */
        const struct LockLocalDesc f10_locs[2] = {
            { .has_type = true, .type_kind = LOCK_TY_STRUCT, .contains_ref = true, .reaches_dtor = true },
            { .has_type = true, .type_kind = LOCK_TY_STRUCT, .contains_ref = true, .reaches_dtor = true },
        };
        const struct LockFuncDesc f10_fn = {
            .words = 1U, .tracked_count = 2U,
            .locals = { f10_locs, 2U }, .tracked = { f6_tr, 2U }, .exposed = { f6_ex, 2U },
            .entry = { f6_zero, 1U },
        };
        uint64_t f10_st[12] = {};
        f10_st[6] = 1ULL; f10_st[7] = 1ULL;   /* local 0 stale */
        f10_st[10] = 2ULL; f10_st[11] = 2ULL; /* local 1 stale */
        memset(f3_rep, 0, sizeof(f3_rep));
        struct LockScratch f10_sc = {
            .state = { f10_st, 12U }, .held = { f3_held, 1U }, .lent = { f3_lent, 2U },
            .reported_span = { f3_rep, 4U }, .diags = { f3_diags, 4U }, .report = true,
        };
        lock_transfer_stmt(&f10_fn, &f10_sc, (struct LockStmtDesc){ .kind = LOCK_MIR_DROP, .dst = { .local = 0U }, .drop_phase = LOCK_DROP_CHECK_OLD, .span_id = 0U }, 0U, 0U);
        REQUIRE(f10_sc.diag_count == 0U);
        lock_transfer_stmt(&f10_fn, &f10_sc, (struct LockStmtDesc){ .kind = LOCK_MIR_DROP, .dst = { .local = TEST_UNTRACKED }, .src = { .local = 1U }, .drop_phase = LOCK_DROP_CAPTURED, .span_id = 1U }, 0U, 1U);
        REQUIRE(f10_sc.diag_count == 1U && f3_diags[0].span_id == 1U);
        lock_transfer_stmt(&f10_fn, &f10_sc, (struct LockStmtDesc){ .kind = LOCK_MIR_DROP, .dst = { .local = 0U }, .drop_phase = LOCK_DROP_COMPLETE, .span_id = 2U }, 0U, 2U);
        REQUIRE(f10_sc.diag_count == 2U && f3_diags[1].span_id == 2U);
        ++faults;

        /* Fault 11: lock_may_hold distinguishes inner_record_id and handles nullptr/STRUCT/ARRAY/SLICE */
        const struct LockLocalDesc l_pa = { .has_type = true, .type_kind = LOCK_TY_PTR, .has_inner = true, .inner_kind = LOCK_TY_STRUCT, .inner_record_id = 1U };
        const struct LockLocalDesc l_pb = { .has_type = true, .type_kind = LOCK_TY_PTR, .has_inner = true, .inner_kind = LOCK_TY_STRUCT, .inner_record_id = 2U };
        const struct LockLocalDesc l_sa = { .has_type = true, .type_kind = LOCK_TY_SLICE, .has_inner = true, .inner_kind = LOCK_TY_STRUCT, .inner_record_id = 1U };
        const struct LockLocalDesc l_st = { .has_type = true, .type_kind = LOCK_TY_STRUCT };
        const struct LockLocalDesc l_ar = { .has_type = true, .type_kind = LOCK_TY_ARRAY };
        REQUIRE(lock_may_hold(l_pa, true, l_pa));
        REQUIRE(!lock_may_hold(l_pa, true, l_pb));
        REQUIRE(!lock_may_hold(l_pa, true, l_sa));
        REQUIRE(lock_may_hold(l_pa, false, l_pb));
        REQUIRE(lock_may_hold(l_st, true, l_pb));
        REQUIRE(lock_may_hold(l_ar, true, l_pb));
        ++faults;

        /* Fault 12: LOCK_MIR_CALL filters is_noescape_ptr on return flow while propagating non-noescape */
        const struct LockLocalDesc f12_locs[3] = {
            { .has_type = true, .type_kind = LOCK_TY_PTR, .contains_ref = true },
            { .has_type = true, .type_kind = LOCK_TY_PTR, .contains_ref = true },
            { .has_type = true, .type_kind = LOCK_TY_PTR, .contains_ref = true },
        };
        const uint32_t f12_tr[3] = { 0U, 1U, 2U };
        const uint8_t f12_ex[3] = { 0U, 0U, 0U };
        const struct LockCallArgDesc f12_args[2] = {
            { .call_local = 0U, .ref_local = 0U, .stores_ref = false, .is_noescape_ptr = true },
            { .call_local = 1U, .ref_local = 1U, .stores_ref = false, .is_noescape_ptr = false },
        };
        const struct LockFuncDesc f12_fn = {
            .words = 1U, .tracked_count = 3U,
            .locals = { f12_locs, 3U }, .tracked = { f12_tr, 3U }, .exposed = { f12_ex, 3U },
            .entry = { f6_zero, 1U }, .call_args = { f12_args, 2U },
        };
        uint64_t f12_st[16] = {};
        f12_st[6] = 1ULL;  /* local 0 loan bit 0 (noescape) */
        f12_st[10] = 2ULL; /* local 1 loan bit 1 (escaping) */
        struct LockScratch f12_sc = { .state = { f12_st, 16U }, .held = { f3_held, 1U }, .lent = { f3_lent, 2U } };
        lock_transfer_stmt(&f12_fn, &f12_sc, (struct LockStmtDesc){
            .kind = LOCK_MIR_CALL, .dst = { .local = 2U }, .arg_start = 0U, .arg_count = 2U,
        }, 0U, 0U);
        REQUIRE(f12_st[14] == 2ULL); /* ONLY bit 1 propagated; noescape bit 0 excluded! */
        ++faults;

        /* Fault 13: Unreachable block skipped AND identical span_id deduplicated to 1 diagnostic */
        const struct LockStepDesc f13_steps[3] = {
            { .kind = LOCK_STEP_NEED, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 0U, .span_id = 0U },
            { .kind = LOCK_STEP_NEED, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 1U, .span_id = 0U },
            { .kind = LOCK_STEP_NEED, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 2U, .span_id = 1U },
        };
        const struct LockBlockDesc f13_blks[2] = {
            { .step_start = 0U, .step_count = 2U, .term_kind = LOCK_TERM_RETURN, .target = TEST_UNTRACKED, .false_target = TEST_UNTRACKED },
            { .step_start = 2U, .step_count = 1U, .term_kind = LOCK_TERM_RETURN, .target = TEST_UNTRACKED, .false_target = TEST_UNTRACKED },
        };
        const struct LockFuncDesc f13_fn = {
            .words = 1U, .tracked_count = 0U, .entry = { f6_zero, 1U },
            .blocks = { f13_blks, 2U }, .steps = { f13_steps, 3U },
        };
        uint64_t f13_st[4] = {}, f13_in[8] = {};
        uint8_t f13_reach[2] = {}, f13_waits[2] = {}, f13_rep[2] = {};
        uint32_t f13_work[2] = {};
        struct LockScratch f13_sc = {
            .state = { f13_st, 4U }, .held = { f3_held, 1U }, .lent = { f3_lent, 2U },
            .block_in = { f13_in, 8U }, .reached = { f13_reach, 2U }, .work = { f13_work, 2U },
            .waits = { f13_waits, 2U }, .reported_span = { f13_rep, 2U }, .diags = { f3_diags, 4U },
        };
        const size_t f13_n = lock_solve_func(&f13_fn, &f13_sc, true);
        REQUIRE(f13_n == 1U && f13_reach[0] == 1U && f13_reach[1] == 0U && f3_diags[0].span_id == 0U);
        ++faults;

        /* Fault 14: Loop back-edge invalidates MUST at loop header */
        const struct LockStepDesc f14_steps[3] = {
            { .kind = LOCK_STEP_TAKE, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 0U, .span_id = 0U },
            { .kind = LOCK_STEP_NEED, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 0U, .span_id = 1U },
            { .kind = LOCK_STEP_RETURN, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 0U, .span_id = 2U },
        };
        const struct LockBlockDesc f14_blks[3] = {
            { .step_start = 0U, .step_count = 1U, .term_kind = LOCK_TERM_GOTO, .target = 1U, .false_target = TEST_UNTRACKED },
            { .step_start = 1U, .step_count = 1U, .term_kind = LOCK_TERM_BRANCH, .target = 2U, .false_target = TEST_UNTRACKED },
            { .step_start = 2U, .step_count = 1U, .term_kind = LOCK_TERM_GOTO, .target = 1U, .false_target = TEST_UNTRACKED },
        };
        const struct LockFuncDesc f14_fn = {
            .words = 1U, .tracked_count = 0U, .entry = { f6_zero, 1U },
            .blocks = { f14_blks, 3U }, .steps = { f14_steps, 3U },
        };
        uint64_t f14_in[12] = {};
        uint8_t f14_reach[3] = {}, f14_waits[3] = {}, f14_rep[3] = {};
        uint32_t f14_work[3] = {};
        struct LockScratch f14_sc = {
            .state = { f13_st, 4U }, .held = { f3_held, 1U }, .lent = { f3_lent, 2U },
            .block_in = { f14_in, 12U }, .reached = { f14_reach, 3U }, .work = { f14_work, 3U },
            .waits = { f14_waits, 3U }, .reported_span = { f14_rep, 3U }, .diags = { f3_diags, 4U },
        };
        const size_t f14_n = lock_solve_func(&f14_fn, &f14_sc, true);
        REQUIRE(f14_n == 2U && f3_diags[0].kind == LOCK_DIAG_NEED_UNHELD && f3_diags[1].kind == LOCK_DIAG_UNLOCK_UNHELD);
        ++faults;
    }

    /* =====================================================================
     * Dual-backend Harness Queries (all 12 exports, words = 1, 2, 3)
     * ===================================================================== */
    {
        /* B: words = 1, 2, 3 across boundary bits 0, 31, 32, 63, 64, 65, 127, 128, 129 */
        const uint64_t b1[1] = { 0ULL };
        const uint64_t b2[2] = { 1ULL << 63U, 0ULL };
        const uint64_t b3[3] = { 1ULL, 1ULL << 63U, 0ULL };
        q_bitset(queries, answers, 1U, b1, 63U, 0U, 63U, 63U, &qc);
        q_bitset(queries, answers, 1U, b1, 32U, 32U, 32U, 32U, &qc);
        q_bitset(queries, answers, 2U, b2, 64U, 63U, 64U, 63U, &qc);
        q_bitset(queries, answers, 2U, b2, 127U, 127U, 127U, 63U, &qc);
        q_bitset(queries, answers, 3U, b3, 129U, 127U, 129U, 127U, &qc);
        q_bitset(queries, answers, 3U, b3, 128U, 0U, 128U, 0U, &qc);

        /* H: lock_compute_held for words = 1, 2, 3 */
        const uint64_t h_entry1[1] = { 1ULL };
        const uint64_t h_st1[8] = { 2ULL, 4ULL, 0ULL, 0ULL, 8ULL, 16ULL, 0ULL, 0ULL };
        q_held(queries, answers, 1U, 1U, LOCK_SET_MUST, h_entry1, h_st1, &qc);
        q_held(queries, answers, 1U, 1U, LOCK_SET_MAY, h_entry1, h_st1, &qc);

        const uint64_t h_entry2[2] = { 1ULL, 1ULL << 1U };
        const uint64_t h_st2[16] = {
            1ULL << 63U, 1ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL,
            1ULL << 2U, 1ULL << 63U, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL,
        };
        q_held(queries, answers, 2U, 1U, LOCK_SET_MUST, h_entry2, h_st2, &qc);

        const uint64_t h_entry3[3] = { 1ULL, 2ULL, 4ULL };
        const uint64_t h_st3[24] = {
            8ULL, 16ULL, 32ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL,
            64ULL, 128ULL, 256ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL,
        };
        q_held(queries, answers, 3U, 1U, LOCK_SET_MUST, h_entry3, h_st3, &qc);

        /* J: lock_join_state for words = 1, 2, 3 */
        const uint64_t ji1[4] = { 3ULL, 1ULL, 4ULL, 8ULL };
        const uint64_t jf1[4] = { 2ULL, 2ULL, 8ULL, 16ULL };
        q_join(queries, answers, 1U, 4U, ji1, jf1, &qc);
        q_join(queries, answers, 1U, 4U, ji1, ji1, &qc);
        const uint64_t ji2[8] = { 0xFULL, 0x3ULL, 1ULL, 2ULL, 4ULL, 8ULL, 16ULL, 32ULL };
        const uint64_t jf2[8] = { 0x5ULL, 0x6ULL, 2ULL, 4ULL, 8ULL, 16ULL, 32ULL, 64ULL };
        q_join(queries, answers, 2U, 8U, ji2, jf2, &qc);
        const uint64_t ji3[12] = { 7ULL, 15ULL, 31ULL, 1ULL, 2ULL, 4ULL, 8ULL, 16ULL, 32ULL, 64ULL, 128ULL, 256ULL };
        const uint64_t jf3[12] = { 3ULL, 5ULL, 9ULL, 2ULL, 4ULL, 8ULL, 16ULL, 32ULL, 64ULL, 128ULL, 256ULL, 512ULL };
        q_join(queries, answers, 3U, 12U, ji3, jf3, &qc);

        /* W: lock_place_is_whole */
        q_whole(queries, answers, (struct LockPlaceDesc){ .local = 0U }, &qc);
        q_whole(queries, answers, (struct LockPlaceDesc){ .local = 0U, .field_depth = 1U }, &qc);
        q_whole(queries, answers, (struct LockPlaceDesc){ .local = 0U, .has_deref = true }, &qc);
        q_whole(queries, answers, (struct LockPlaceDesc){ .local = 0U, .has_index = true }, &qc);
        q_whole(queries, answers, (struct LockPlaceDesc){ .local = 0U, .has_ref_path = true }, &qc);

        /* M: lock_may_hold */
        const struct LockLocalDesc ma = { .has_type = true, .type_kind = LOCK_TY_PTR, .has_inner = true, .inner_kind = LOCK_TY_STRUCT, .inner_record_id = 1U };
        const struct LockLocalDesc mb = { .has_type = true, .type_kind = LOCK_TY_PTR, .has_inner = true, .inner_kind = LOCK_TY_STRUCT, .inner_record_id = 2U };
        const struct LockLocalDesc ms = { .has_type = true, .type_kind = LOCK_TY_SLICE, .has_inner = true, .inner_kind = LOCK_TY_STRUCT, .inner_record_id = 1U };
        const struct LockLocalDesc mst = { .has_type = true, .type_kind = LOCK_TY_STRUCT };
        const struct LockLocalDesc mar = { .has_type = true, .type_kind = LOCK_TY_ARRAY };
        q_may_hold(queries, answers, ma, true, ma, &qc);
        q_may_hold(queries, answers, ma, true, mb, &qc);
        q_may_hold(queries, answers, ma, true, ms, &qc);
        q_may_hold(queries, answers, ma, false, mb, &qc);
        q_may_hold(queries, answers, mst, true, mb, &qc);
        q_may_hold(queries, answers, mar, true, ms, &qc);

        /* P: lock_prepare_locals */
        const struct LockLocalDesc plocs[4] = {
            { .has_type = true, .type_kind = LOCK_TY_PRIM },
            { .has_type = true, .type_kind = LOCK_TY_STRUCT, .is_guard = true },
            { .has_type = true, .type_kind = LOCK_TY_PTR, .contains_ref = true },
            { .has_type = true, .type_kind = LOCK_TY_STRUCT, .is_array_view = true },
        };
        const struct LockStmtDesc pstmts[2] = {
            { .kind = LOCK_MIR_BORROW, .src = { .local = 2U, .has_deref = false } },
            { .kind = LOCK_MIR_BORROW, .src = { .local = 3U, .has_deref = true } },
        };
        q_prepare(queries, answers, plocs, 4U, pstmts, 2U, &qc);

        /* E / T / K / S: Multi-word step, stmt, block, and full CFG solver queries */
        const uint64_t e2_entry[2] = { 1ULL, 0ULL };
        const struct LockLocalDesc e2_locs[3] = {
            { .has_type = true, .type_kind = LOCK_TY_STRUCT, .is_guard = true },
            { .has_type = true, .type_kind = LOCK_TY_PTR, .contains_ref = true },
            { .has_type = true, .type_kind = LOCK_TY_PTR, .contains_ref = true },
        };
        const struct LockCallArgDesc e2_args[2] = {
            { .call_local = 0U, .ref_local = 0U, .stores_ref = false, .is_noescape_ptr = false },
            { .call_local = 1U, .ref_local = 1U, .stores_ref = false, .is_noescape_ptr = true },
        };
        const uint32_t e2_reqs[1] = { 65U };
        const HarnessFuncSpec e2_spec = {
            .words = 2U, .n_locals = 3U, .n_blocks = 0U, .n_steps = 0U, .n_stmts = 0U,
            .n_reqs = 1U, .n_args = 2U, .n_spans = 4U, .report = true,
            .entry = e2_entry, .locals = e2_locs, .reqs = e2_reqs, .args = e2_args,
        };
        uint64_t init_st2[32] = {};
        /* E: GUARD bit 65 on local 0 (words = 2) */
        const struct LockStepDesc e2_step = { .kind = LOCK_STEP_GUARD, .local = 0U, .mutex_bit = 65U, .span_id = 0U };
        q_func_op(queries, answers, 'E', &e2_spec, init_st2, &e2_step, nullptr, 0U, &qc);
        /* E: RETURN bit 0 (owned by entry) -> LOCK_DIAG_UNLOCK_OWNED */
        const struct LockStepDesc e2_ret = { .kind = LOCK_STEP_RETURN, .local = TEST_UNTRACKED, .mutex_bit = 0U, .span_id = 1U };
        q_func_op(queries, answers, 'E', &e2_spec, init_st2, &e2_ret, nullptr, 0U, &qc);
        /* T: CALL with req bit 65 unheld + guard arg 0 + noescape ref arg 1 */
        init_st2[8] = 0ULL; init_st2[9] = 2ULL; /* guard 0 holds bit 65 */
        init_st2[20] = 0ULL; init_st2[21] = 2ULL; /* local 1 loans bit 65 */
        const struct LockStmtDesc e2_call = {
            .kind = LOCK_MIR_CALL, .dst = { .local = 2U }, .span_id = 2U,
            .req_start = 0U, .req_count = 1U, .arg_start = 0U, .arg_count = 2U,
        };
        q_func_op(queries, answers, 'T', &e2_spec, init_st2, nullptr, &e2_call, 0U, &qc);

        /* K: Single block transfer with interleaved steps & exit leak (words = 3, bit 129!) */
        const uint64_t k3_entry[3] = { 0ULL, 0ULL, 0ULL };
        const struct LockStepDesc k3_steps[2] = {
            { .kind = LOCK_STEP_TAKE, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 129U, .span_id = 0U },
            { .kind = LOCK_STEP_NEED, .before = 1U, .local = TEST_UNTRACKED, .mutex_bit = 129U, .span_id = 1U },
        };
        const struct LockStmtDesc k3_stmts[1] = {
            { .kind = LOCK_MIR_NULL_CHECK, .span_id = 2U },
        };
        const struct LockBlockDesc k3_blks[1] = {
            { .stmt_start = 0U, .stmt_count = 1U, .step_start = 0U, .step_count = 2U,
              .term_kind = LOCK_TERM_RETURN, .target = TEST_UNTRACKED, .false_target = TEST_UNTRACKED, .term_span_id = 3U },
        };
        const HarnessFuncSpec k3_spec = {
            .words = 3U, .n_locals = 0U, .n_blocks = 1U, .n_steps = 2U, .n_stmts = 1U,
            .n_reqs = 0U, .n_args = 0U, .n_spans = 4U, .report = true,
            .entry = k3_entry, .blocks = k3_blks, .steps = k3_steps, .stmts = k3_stmts,
        };
        uint64_t k3_init[12] = {};
        q_func_op(queries, answers, 'K', &k3_spec, k3_init, nullptr, nullptr, 0U, &qc);

        /* S1: Diamond CFG with words = 2 (bit 64 taken on branch 1 only -> post-merge NEED fails + exit leak) */
        const uint64_t s2_entry[2] = { 0ULL, 0ULL };
        const struct LockStepDesc s2_steps[2] = {
            { .kind = LOCK_STEP_TAKE, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 64U, .span_id = 0U },
            { .kind = LOCK_STEP_NEED, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 64U, .span_id = 1U },
        };
        const struct LockBlockDesc s2_blks[4] = {
            { .term_kind = LOCK_TERM_BRANCH, .target = 1U, .false_target = 2U },
            { .step_start = 0U, .step_count = 1U, .term_kind = LOCK_TERM_GOTO, .target = 3U, .false_target = TEST_UNTRACKED },
            { .term_kind = LOCK_TERM_GOTO, .target = 3U, .false_target = TEST_UNTRACKED },
            { .step_start = 1U, .step_count = 1U, .term_kind = LOCK_TERM_RETURN, .target = TEST_UNTRACKED, .false_target = TEST_UNTRACKED, .term_span_id = 2U },
        };
        const HarnessFuncSpec s2_spec = {
            .words = 2U, .n_locals = 0U, .n_blocks = 4U, .n_steps = 2U, .n_stmts = 0U,
            .n_reqs = 0U, .n_args = 0U, .n_spans = 4U, .report = true,
            .entry = s2_entry, .blocks = s2_blks, .steps = s2_steps,
        };
        q_func_op(queries, answers, 'S', &s2_spec, nullptr, nullptr, nullptr, 0U, &qc);

        /* S2: Loop back-edge with guard + stale ref + unreachable dead block (words = 3, bit 128) */
        const struct LockLocalDesc s3_locs[2] = {
            { .has_type = true, .type_kind = LOCK_TY_STRUCT, .is_guard = true },
            { .has_type = true, .type_kind = LOCK_TY_PTR, .contains_ref = true },
        };
        const struct LockStepDesc s3_steps[3] = {
            { .kind = LOCK_STEP_GUARD, .before = 0U, .local = 0U, .mutex_bit = 128U, .span_id = 0U },
            { .kind = LOCK_STEP_LEND, .before = 0U, .local = 1U, .mutex_bit = 128U, .span_id = 0U },
            { .kind = LOCK_STEP_NEED, .before = 0U, .local = TEST_UNTRACKED, .mutex_bit = 128U, .span_id = 3U }, /* dead block */
        };
        const struct LockStmtDesc s3_stmts[2] = {
            { .kind = LOCK_MIR_DEREF_READ, .src = { .local = 1U }, .span_id = 1U },
            { .kind = LOCK_MIR_DROP, .dst = { .local = 0U }, .drop_phase = LOCK_DROP_COMPLETE, .span_id = 2U },
        };
        const struct LockBlockDesc s3_blks[4] = {
            { .step_start = 0U, .step_count = 2U, .term_kind = LOCK_TERM_GOTO, .target = 1U, .false_target = TEST_UNTRACKED },
            { .stmt_start = 0U, .stmt_count = 1U, .term_kind = LOCK_TERM_BRANCH, .target = 2U, .false_target = TEST_UNTRACKED },
            { .stmt_start = 1U, .stmt_count = 1U, .term_kind = LOCK_TERM_GOTO, .target = 1U, .false_target = TEST_UNTRACKED },
            { .step_start = 2U, .step_count = 1U, .term_kind = LOCK_TERM_RETURN, .target = TEST_UNTRACKED, .false_target = TEST_UNTRACKED },
        };
        const HarnessFuncSpec s3_spec = {
            .words = 3U, .n_locals = 2U, .n_blocks = 4U, .n_steps = 3U, .n_stmts = 2U,
            .n_reqs = 0U, .n_args = 0U, .n_spans = 4U, .report = true,
            .entry = k3_entry, .locals = s3_locs, .blocks = s3_blks, .steps = s3_steps, .stmts = s3_stmts,
        };
        q_func_op(queries, answers, 'S', &s3_spec, nullptr, nullptr, nullptr, 0U, &qc);
    }

    sc_srcmgr_destroy(&sm);

    *out = (LockckCounts){
        .families = families,
        .comparisons = comparisons,
        .faults = faults,
        .queries = qc,
    };
}
