/* See selfhost_lower.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_lower.h"
#include "common/target.h"
#include "front/lex.h"
#include "front/parse.h"
#include "front/pp.h"
#include "lower_sc.h"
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

/* Forward declarations for Stage 0's src/mir/lower.c twin. */
[[nodiscard]] bool stage0_lower_to_mir(ScArena *arena,
                                       ScInterner *intern,
                                       ScDiagEngine *diag,
                                       const ScSemaContext *sema,
                                       const ScTranslationUnit *tu,
                                       ScMirProgram *out_prog);
void stage0_mir_program_destroy(ScMirProgram *prog);

#define sc_lower_to_mir stage0_lower_to_mir
#define sc_mir_program_destroy stage0_mir_program_destroy
#include "mir/lower.c"
#undef sc_lower_to_mir
#undef sc_mir_program_destroy

/* ---- Harness query emitters --------------------------------------------- */

static void emit_place_query(FILE *q, struct MirPlaceCore p) {
    fprintf(q, " %" PRIu32 " %u %u %u %u",
            p.local, (unsigned)p.field_depth, (unsigned)p.overlap_at,
            p.has_deref ? 1U : 0U, p.has_index ? 1U : 0U);
    for (size_t i = 0U; i < 8U; ++i) fprintf(q, " %" PRIu32, p.fields[i]);
}

static void q_bfs(FILE *q, FILE *a, const struct MirTermDesc *terms, size_t count,
                  uint32_t entry, size_t *qc) {
    uint8_t seen[128] = {};
    uint32_t queue[128] = {};
    REQUIRE(count <= 128U);
    const size_t reach = mir_check_fallthrough_bfs(
        (sc_slice_c_struct_MirTermDesc){ .ptr = terms, .len = count },
        entry,
        (sc_slice_uint8_t){ .ptr = seen, .len = count },
        (sc_slice_uint32_t){ .ptr = queue, .len = count });
    fprintf(q, "B %zu %" PRIu32, count, entry);
    for (size_t i = 0U; i < count; ++i) {
        fprintf(q, " %u %" PRIu32 " %" PRIu32, (unsigned)terms[i].kind,
                terms[i].target, terms[i].false_target);
    }
    fputc('\n', q);
    fprintf(a, "%zu", reach);
    for (size_t i = 0U; i < count; ++i) fprintf(a, " %u", (unsigned)seen[i]);
    fputc('\n', a);
    ++*qc;
}

static void q_null_cmp(FILE *q, FILE *a, struct MirNullCmpIn in, size_t *qc) {
    const struct MirNullCmpOut r = mir_match_null_cmp_plan(in);
    fprintf(q, "N %u %u %u %u %" PRIu32 " %u %" PRIu32 "\n",
            in.has_cond ? 1U : 0U, (unsigned)in.cond_kind, (unsigned)in.op,
            (unsigned)in.lhs_kind, in.lhs_local, (unsigned)in.rhs_kind, in.rhs_local);
    fprintf(a, "%u %" PRIu32 " %u\n", r.matched ? 1U : 0U, r.local, r.is_neq ? 1U : 0U);
    ++*qc;
}

static void q_tag_subject(FILE *q, FILE *a, struct MirTagSubjectIn in, size_t *qc) {
    const bool r = mir_tag_test_subject_ok(in);
    fprintf(q, "S %u %u %u %u %u %u %u %u %" PRIu32 " %" PRIu32 "\n",
            (unsigned)in.expr_kind, (unsigned)in.base_kind, in.is_arrow ? 1U : 0U,
            in.has_base_type ? 1U : 0U, (unsigned)in.base_type_kind,
            in.has_deref_type ? 1U : 0U, (unsigned)in.deref_type_kind,
            in.is_tagged_union ? 1U : 0U, in.field_sym, in.tagged_by_sym);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_enum_lookup(FILE *q, FILE *a, const struct MirEnumValDesc *vals,
                          size_t count, uint32_t sym, size_t *qc) {
    const struct MirEnumLookupOut r = mir_lookup_enum_val(
        (sc_slice_c_struct_MirEnumValDesc){ .ptr = vals, .len = count }, count, sym);
    fprintf(q, "E %zu %" PRIu32, count, sym);
    for (size_t i = 0U; i < count; ++i) {
        fprintf(q, " %" PRIu32 " %" PRIu64, vals[i].name_sym, (uint64_t)vals[i].value);
    }
    fputc('\n', q);
    fprintf(a, "%u %" PRIu64 "\n", r.found ? 1U : 0U, (uint64_t)r.value);
    ++*qc;
}

static void q_tag_cmp(FILE *q, FILE *a, struct MirTagCmpIn in,
                      const struct MirEnumValDesc *vals, size_t count, size_t *qc) {
    const struct MirTagCmpOut r = mir_match_tag_cmp_plan(
        in, (sc_slice_c_struct_MirEnumValDesc){ .ptr = vals, .len = count }, count);
    fprintf(q, "T %u %u %u %" PRIu32 " %u %" PRIu64 " %" PRIu32 " %zu",
            in.has_cond ? 1U : 0U, (unsigned)in.cond_kind, (unsigned)in.op,
            in.subject_local, (unsigned)in.rhs_kind, in.rhs_int_bits,
            in.rhs_ident_sym, count);
    for (size_t i = 0U; i < count; ++i) {
        fprintf(q, " %" PRIu32 " %" PRIu64, vals[i].name_sym, (uint64_t)vals[i].value);
    }
    fputc('\n', q);
    fprintf(a, "%u %" PRIu32 " %" PRIu64 "\n",
            r.matched ? 1U : 0U, r.local, (uint64_t)r.tag_val);
    ++*qc;
}

static void q_variant_owner(FILE *q, FILE *a, bool is_arrow, bool has_base,
                            enum MirTypeKind bk, bool has_deref, enum MirTypeKind dk,
                            bool tagged, size_t *qc) {
    const bool r = mir_variant_owner_ok(is_arrow, has_base, bk, has_deref, dk, tagged);
    fprintf(q, "O %u %u %u %u %u %u\n", is_arrow ? 1U : 0U, has_base ? 1U : 0U,
            (unsigned)bk, has_deref ? 1U : 0U, (unsigned)dk, tagged ? 1U : 0U);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_find_variant(FILE *q, FILE *a, const struct MirVariantDesc *fields,
                           size_t count, uint32_t name_sym, size_t *qc) {
    const uint32_t r = mir_find_variant_idx(
        (sc_slice_c_struct_MirVariantDesc){ .ptr = fields, .len = count }, count, name_sym);
    fprintf(q, "V %zu %" PRIu32, count, name_sym);
    for (size_t i = 0U; i < count; ++i) {
        fprintf(q, " %" PRIu32 " %u", fields[i].name_sym, fields[i].is_union_variant ? 1U : 0U);
    }
    fputc('\n', q);
    fprintf(a, "%" PRIu32 "\n", r);
    ++*qc;
}

static void q_check_variant(FILE *q, FILE *a, bool has_var, bool skip,
                            enum MirExprKind bk, uint32_t bl, size_t *qc) {
    const struct MirCheckVariantOut r = mir_check_variant_plan(has_var, skip, bk, bl);
    fprintf(q, "K %u %u %u %" PRIu32 "\n", has_var ? 1U : 0U, skip ? 1U : 0U, (unsigned)bk, bl);
    fprintf(a, "%u %" PRIu32 "\n", r.emit ? 1U : 0U, r.subject);
    ++*qc;
}

static void q_move_behind_ptr(FILE *q, FILE *a, bool am, bool iu, bool io, size_t *qc) {
    const enum MirMoveReject r = mir_reject_move_behind_ptr_plan(am, iu, io);
    fprintf(q, "P %u %u %u\n", am ? 1U : 0U, iu ? 1U : 0U, io ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)r);
    ++*qc;
}

static void q_move_plan(FILE *q, FILE *a, bool am, bool iu, bool io, bool hi,
                        const struct MirPlaceStep *steps, size_t count, size_t *qc) {
    const enum MirMoveReject r = mir_reject_move_plan(
        am, iu, io, hi, (sc_slice_c_struct_MirPlaceStep){ .ptr = steps, .len = count }, count);
    fprintf(q, "M %u %u %u %u %zu", am ? 1U : 0U, iu ? 1U : 0U, io ? 1U : 0U, hi ? 1U : 0U, count);
    for (size_t i = 0U; i < count; ++i) {
        fprintf(q, " %u %u %u %u %u", (unsigned)steps[i].kind,
                steps[i].is_array_param ? 1U : 0U, steps[i].is_arrow ? 1U : 0U,
                (unsigned)steps[i].unary_op, (unsigned)steps[i].index_base_ty_kind);
    }
    fputc('\n', q);
    fprintf(a, "%u\n", (unsigned)r);
    ++*qc;
}

static void q_same_span(FILE *q, FILE *a, struct MirSpanCore x, struct MirSpanCore y, size_t *qc) {
    const bool r = mir_same_span(x, y);
    fprintf(q, "A %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 "\n",
            x.file_id, x.offset, x.len, y.file_id, y.offset, y.len);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_computed_place(FILE *q, FILE *a, struct MirPlaceCore s, size_t *qc) {
    const struct MirPlaceCore r = mir_computed_place(s);
    fputc('C', q);
    emit_place_query(q, s);
    fputc('\n', q);
    fprintf(a, "%" PRIu32 " %u %u %u %u\n",
            r.local, (unsigned)r.field_depth, (unsigned)r.overlap_at,
            r.has_deref ? 1U : 0U, r.has_index ? 1U : 0U);
    ++*qc;
}

static void q_borrow_through(FILE *q, FILE *a, struct MirBorrowThroughIn in,
                             const uint32_t pf[static 8], size_t *qc) {
    uint32_t of[8] = {};
    const struct MirBorrowThroughOut r = mir_borrow_through_project(
        in, (sc_slice_c_uint32_t){ .ptr = pf, .len = 8U },
        (sc_slice_uint32_t){ .ptr = of, .len = 8U });
    fprintf(q, "R %" PRIu32 " %" PRIu32 " %u %" PRIu32 " %u %u %u %u %u %u %u",
            in.local_count, in.storage_local, in.storage_has_deref ? 1U : 0U,
            in.place_local, (unsigned)in.place_field_depth, (unsigned)in.place_overlap_at,
            in.place_has_index ? 1U : 0U, in.has_holder ? 1U : 0U,
            (unsigned)in.holder_kind, in.holder_extracted ? 1U : 0U,
            (unsigned)in.holder_field_depth);
    for (size_t i = 0U; i < 8U; ++i) fprintf(q, " %" PRIu32, pf[i]);
    fputc('\n', q);
    fprintf(a, "%u %" PRIu32 " %u %u %u %u", r.valid ? 1U : 0U, r.local,
            (unsigned)r.field_depth, (unsigned)r.overlap_at,
            r.has_deref ? 1U : 0U, r.has_index ? 1U : 0U);
    for (size_t i = 0U; i < (size_t)r.field_depth; ++i) fprintf(a, " %" PRIu32, of[i]);
    fputc('\n', a);
    ++*qc;
}

static void q_compound_assign(FILE *q, FILE *a, enum MirTokKind op, size_t *qc) {
    fprintf(q, "I %u\n", (unsigned)op);
    fprintf(a, "%u\n", mir_is_compound_assign(op) ? 1U : 0U);
    ++*qc;
}

static void q_guarded_peel(FILE *q, FILE *a, enum MirExprKind ek, bool arrow,
                           enum MirTypeKind bk, size_t *qc) {
    fprintf(q, "G %u %u %u\n", (unsigned)ek, arrow ? 1U : 0U, (unsigned)bk);
    fprintf(a, "%u\n", mir_guarded_root_peel(ek, arrow, bk) ? 1U : 0U);
    ++*qc;
}

static void q_guarded_ok(FILE *q, FILE *a, enum MirExprKind rk, uint32_t rg,
                         uint32_t lid, size_t *qc) {
    fprintf(q, "H %u %" PRIu32 " %" PRIu32 "\n", (unsigned)rk, rg, lid);
    fprintf(a, "%u\n", mir_guarded_root_ok(rk, rg, lid) ? 1U : 0U);
    ++*qc;
}

static void q_lock_call(FILE *q, FILE *a, struct MirLockCallIn in, size_t *qc) {
    const struct MirLockCallOut r = mir_lock_call_plan(in);
    fprintf(q, "L %u %u %u %u %u %u %" PRIu32 " %" PRIu32 "\n",
            (unsigned)in.builtin, in.has_arg0 ? 1U : 0U, (unsigned)in.arg0_kind,
            (unsigned)in.arg0_unary_op, in.has_mutex_expr ? 1U : 0U,
            (unsigned)in.mutex_kind, in.mutex_sym, in.mutex_local);
    fprintf(a, "%u %u %" PRIu32 "\n", r.emit ? 1U : 0U, (unsigned)r.kind, r.mutex_sym);
    ++*qc;
}

static void q_lock_steps(FILE *q, FILE *a, struct MirLockStepsIn in, size_t *qc) {
    const struct MirLockStepsOut r = mir_lock_steps_plan(in);
    fprintf(q, "D %u %u %u %" PRIu32 "\n",
            (unsigned)in.expr_kind, (unsigned)in.op, (unsigned)in.lhs_kind, in.lhs_local);
    fprintf(a, "%u %u %u %u\n", (unsigned)r.action, r.assign_needs_give ? 1U : 0U,
            r.is_compound_assign ? 1U : 0U, r.compound_pre_need_ident ? 1U : 0U);
    ++*qc;
}

static void q_expect_selects(FILE *q, FILE *a, struct MirExpectSelectsIn in, size_t *qc) {
    const enum MirExpectAction r = mir_expect_selects_plan(in);
    fprintf(q, "X %u %u %u %u %u %u %u %u %u\n",
            (unsigned)in.expr_kind, (unsigned)in.unary_op, (unsigned)in.expr_ty_kind,
            in.expr_ptr_inner_const ? 1U : 0U, in.expr_slice_const_elem ? 1U : 0U,
            in.has_expected_ty ? 1U : 0U, (unsigned)in.expected_ty_kind,
            in.expected_ptr_inner_const ? 1U : 0U, in.expected_slice_const_elem ? 1U : 0U);
    fprintf(a, "%u\n", (unsigned)r);
    ++*qc;
}

static void q_rewrites_place(FILE *q, FILE *a, enum MirExprKind pk, uint32_t pi,
                             uint32_t rv, uint32_t tr, bool whole, size_t *qc) {
    const bool r = mir_rewrites_place_plan(pk, pi, rv, tr, whole);
    fprintf(q, "W %u %" PRIu32 " %" PRIu32 " %" PRIu32 " %u\n",
            (unsigned)pk, pi, rv, tr, whole ? 1U : 0U);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_place_conflicts(FILE *q, FILE *a, struct MirPlaceCore x,
                              struct MirPlaceCore y, size_t *qc) {
    const bool r = mir_place_conflicts_core(x, y);
    fputc('F', q);
    emit_place_query(q, x);
    emit_place_query(q, y);
    fputc('\n', q);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_loan_object(FILE *q, FILE *a, uint32_t loc, bool earlier, size_t *qc) {
    fprintf(q, "J %" PRIu32 " %u\n", loc, earlier ? 1U : 0U);
    fprintf(a, "%" PRIu32 "\n", mir_loan_object_core(loc, earlier));
    ++*qc;
}

/* ---- End-to-end MIR lowering differential comparison -------------------- */

static bool same_mir_place(ScMirPlace a, ScMirPlace b) {
    if (a.local != b.local || a.field_depth != b.field_depth || a.overlap_at != b.overlap_at ||
        a.has_deref != b.has_deref || a.has_index != b.has_index) {
        return false;
    }
    for (uint8_t i = 0; i < a.field_depth; ++i) {
        if (a.fields[i] != b.fields[i]) return false;
    }
    const ScMirFieldPath *pa = a.ref_path;
    const ScMirFieldPath *pb = b.ref_path;
    while (pa != nullptr && pb != nullptr) {
        if (pa->field != pb->field) return false;
        pa = pa->parent;
        pb = pb->parent;
    }
    return pa == nullptr && pb == nullptr;
}

typedef struct LowerOutcome {
    bool ok;
    uint32_t error_count;
    char *diag_buf;
    size_t diag_len;
    ScArena arena;
    ScSourceManager srcmgr;
    ScInterner intern;
    ScTokenVec tokens;
    ScTranslationUnit tu;
    ScSemaContext sema;
    ScMirProgram prog;
    bool use_stage0;
} LowerOutcome;

static void lower_outcome_free(LowerOutcome *o) {
    if (o->use_stage0) stage0_mir_program_destroy(&o->prog);
    else sc_mir_program_destroy(&o->prog);
    sc_sema_destroy(&o->sema);
    free(o->diag_buf);
    sc_tokvec_destroy(&o->tokens);
    sc_srcmgr_destroy(&o->srcmgr);
    sc_intern_destroy(&o->intern);
    sc_arena_destroy(&o->arena);
}

static void run_lower_prog(const char *src, bool use_stage0, LowerOutcome *o) {
    *o = (LowerOutcome){ .use_stage0 = use_stage0 };
    sc_arena_init(&o->arena, 32768);
    sc_srcmgr_init(&o->srcmgr);
    sc_intern_init(&o->intern, &o->arena, 256);
    sc_tokvec_init(&o->tokens);

    FILE *df = open_memstream(&o->diag_buf, &o->diag_len);
    REQUIRE(df != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &o->srcmgr, df);

    const ScFileId fid = sc_srcmgr_add_buffer(&o->srcmgr, "lower_diff.sc", src, strlen(src));
    REQUIRE(sc_lex_file(&o->srcmgr, &o->intern, &diag, fid, &o->tokens));
    REQUIRE(sc_parse(&o->arena, &o->intern, &diag, &o->tokens, &o->tu));

    const ScTargetInfo target = sc_target_default();
    REQUIRE(sc_typecheck(&o->arena, &o->intern, &diag, &target, &o->tu, &o->sema));

    if (use_stage0) {
        o->ok = stage0_lower_to_mir(&o->arena, &o->intern, &diag, &o->sema, &o->tu, &o->prog);
    } else {
        o->ok = sc_lower_to_mir(&o->arena, &o->intern, &diag, &o->sema, &o->tu, &o->prog);
    }
    o->error_count = diag.error_count;
    REQUIRE(fclose(df) == 0);
}

static void compare_lower_source(const char *src, bool expect_ok, const char *expect_code,
                                 size_t *comparisons) {
    LowerOutcome a, b;
    run_lower_prog(src, true, &a);
    run_lower_prog(src, false, &b);

    REQUIRE(a.ok == expect_ok);
    REQUIRE(b.ok == expect_ok);
    REQUIRE(a.error_count == b.error_count);
    REQUIRE(a.diag_len == b.diag_len && (a.diag_len == 0U || memcmp(a.diag_buf, b.diag_buf, a.diag_len) == 0));
    if (expect_code != nullptr) {
        REQUIRE(strstr(a.diag_buf, expect_code) != nullptr);
        REQUIRE(strstr(b.diag_buf, expect_code) != nullptr);
    }

    REQUIRE(a.prog.func_count == b.prog.func_count);
    REQUIRE(a.prog.is_complete == b.prog.is_complete);
    for (size_t fi = 0U; fi < a.prog.func_count; ++fi) {
        const ScMirFunc *f0 = &a.prog.funcs[fi];
        const ScMirFunc *f1 = &b.prog.funcs[fi];
        REQUIRE(strcmp(sc_intern_str(&a.intern, f0->name), sc_intern_str(&b.intern, f1->name)) == 0);
        REQUIRE(f0->local_count == f1->local_count);
        REQUIRE(f0->block_count == f1->block_count);
        REQUIRE(f0->is_unsafe == f1->is_unsafe);
        REQUIRE(f0->has_unsafe == f1->has_unsafe);
        REQUIRE(f0->is_static == f1->is_static);
        REQUIRE(f0->address_taken == f1->address_taken);
        for (uint32_t li = 0U; li < f0->local_count; ++li) {
            REQUIRE(f0->locals[li].id == f1->locals[li].id);
            REQUIRE(f0->locals[li].is_param == f1->locals[li].is_param);
            REQUIRE(f0->locals[li].is_temp == f1->locals[li].is_temp);
            REQUIRE(f0->locals[li].is_static == f1->locals[li].is_static);
            REQUIRE(f0->locals[li].is_array_view == f1->locals[li].is_array_view);
        }
        for (uint32_t bi = 0U; bi < f0->block_count; ++bi) {
            const ScMirBlock *b0 = &f0->blocks[bi];
            const ScMirBlock *b1 = &f1->blocks[bi];
            REQUIRE(b0->stmt_count == b1->stmt_count);
            REQUIRE(b0->term.kind == b1->term.kind);
            REQUIRE(b0->term.target == b1->term.target);
            REQUIRE(b0->term.false_target == b1->term.false_target);
            REQUIRE(b0->pred_count == b1->pred_count);
            for (size_t pi = 0U; pi < b0->pred_count; ++pi) {
                REQUIRE(b0->preds[pi] == b1->preds[pi]);
            }
            for (size_t si = 0U; si < b0->stmt_count; ++si) {
                const ScMirStmt *s0 = &b0->stmts[si];
                const ScMirStmt *s1 = &b1->stmts[si];
                REQUIRE(s0->kind == s1->kind);
                REQUIRE(same_mir_place(s0->dst, s1->dst));
                REQUIRE(same_mir_place(s0->src, s1->src));
                REQUIRE(s0->is_mut == s1->is_mut);
                REQUIRE(s0->is_two_phase == s1->is_two_phase);
                REQUIRE((s0->through == nullptr) == (s1->through == nullptr));
                if (s0->through != nullptr) {
                    REQUIRE(same_mir_place(*s0->through, *s1->through));
                }
                REQUIRE(s0->in_unsafe == s1->in_unsafe);
                REQUIRE(s0->tag_val == s1->tag_val);
                REQUIRE(s0->call_arg_count == s1->call_arg_count);
                REQUIRE(s0->ref_kind == s1->ref_kind);
                REQUIRE(s0->drop_phase == s1->drop_phase);
                ++*comparisons;
            }
            const ScMirLockStep *l0 = b0->locks;
            const ScMirLockStep *l1 = b1->locks;
            while (l0 != nullptr && l1 != nullptr) {
                REQUIRE(l0->kind == l1->kind);
                REQUIRE(l0->before == l1->before);
                REQUIRE(l0->local == l1->local);
                REQUIRE((l0->mutex == SC_SYM_NONE) == (l1->mutex == SC_SYM_NONE));
                if (l0->mutex != SC_SYM_NONE) {
                    REQUIRE(strcmp(sc_intern_str(&a.intern, l0->mutex),
                                   sc_intern_str(&b.intern, l1->mutex)) == 0);
                }
                l0 = l0->next;
                l1 = l1->next;
                ++*comparisons;
            }
            REQUIRE(l0 == nullptr && l1 == nullptr);
            ++*comparisons;
        }
    }

    lower_outcome_free(&a);
    lower_outcome_free(&b);
}

/* ---- Main qualification entry point ------------------------------------- */

void selfhost_lower_cases(FILE *queries, FILE *answers, LowerCounts *out) {
    *out = (LowerCounts){};
    size_t families = 0U, comparisons = 0U, faults = 0U, qc = 0U;

    /* =====================================================================
     * Family 1: CFG reachability BFS (mir_check_fallthrough_bfs)
     * ===================================================================== */
    ++families;
    {
        /* 1a. Empty CFG (block_count == 0) */
        const struct MirTermDesc dummy[1] = { { .kind = MIR_TERM_RETURN } };
        uint8_t seen0[1] = { 9U };
        uint32_t queue0[1] = { 9U };
        REQUIRE(mir_check_fallthrough_bfs(
            (sc_slice_c_struct_MirTermDesc){ .ptr = dummy, .len = 0U }, 0U,
            (sc_slice_uint8_t){ .ptr = seen0, .len = 0U },
            (sc_slice_uint32_t){ .ptr = queue0, .len = 0U }) == 0U);
        q_bfs(queries, answers, dummy, 0U, 0U, &qc);
        ++comparisons;

        /* 1b. Single block (block_count == 1) + out-of-range entry_bb */
        const struct MirTermDesc one[1] = { { .kind = MIR_TERM_RETURN } };
        uint8_t seen1[1] = { 5U };
        uint32_t queue1[1] = {};
        REQUIRE(mir_check_fallthrough_bfs(
            (sc_slice_c_struct_MirTermDesc){ .ptr = one, .len = 1U }, 0U,
            (sc_slice_uint8_t){ .ptr = seen1, .len = 1U },
            (sc_slice_uint32_t){ .ptr = queue1, .len = 1U }) == 1U && seen1[0] == 1U);
        REQUIRE(mir_check_fallthrough_bfs(
            (sc_slice_c_struct_MirTermDesc){ .ptr = one, .len = 1U }, 1U,
            (sc_slice_uint8_t){ .ptr = seen1, .len = 1U },
            (sc_slice_uint32_t){ .ptr = queue1, .len = 1U }) == 0U);
        q_bfs(queries, answers, one, 1U, 0U, &qc);
        q_bfs(queries, answers, one, 1U, 1U, &qc);
        comparisons += 2U;

        /* 1c. Self-loop, duplicate branch targets (target == false_target),
         * unreachable 2-cycle (blocks 3 <-> 4), out-of-range target (99, UINT32_MAX) */
        const struct MirTermDesc cfg[6] = {
            { .kind = MIR_TERM_BRANCH, .target = 1U, .false_target = 1U }, /* duplicate arm */
            { .kind = MIR_TERM_BRANCH, .target = 1U, .false_target = 2U }, /* self-loop + fwd */
            { .kind = MIR_TERM_BRANCH, .target = 99U, .false_target = UINT32_MAX }, /* OOR targets */
            { .kind = MIR_TERM_GOTO, .target = 4U, .false_target = 0U },   /* dead cycle */
            { .kind = MIR_TERM_GOTO, .target = 3U, .false_target = 0U },   /* dead cycle */
            { .kind = MIR_TERM_NONE, .target = 3U, .false_target = 4U },   /* TERM_NONE ignored */
        };
        uint8_t seen6[6] = { 1U, 1U, 1U, 1U, 1U, 1U };
        uint32_t queue6[6] = {};
        const size_t reach6 = mir_check_fallthrough_bfs(
            (sc_slice_c_struct_MirTermDesc){ .ptr = cfg, .len = 6U }, 0U,
            (sc_slice_uint8_t){ .ptr = seen6, .len = 6U },
            (sc_slice_uint32_t){ .ptr = queue6, .len = 6U });
        REQUIRE(reach6 == 3U && seen6[0] == 1U && seen6[1] == 1U && seen6[2] == 1U &&
                seen6[3] == 0U && seen6[4] == 0U && seen6[5] == 0U);
        q_bfs(queries, answers, cfg, 6U, 0U, &qc);
        q_bfs(queries, answers, cfg, 6U, 3U, &qc);
        comparisons += 2U;

        /* 1d. Large 80-block chain (>64 stack threshold in lower_host.c) */
        struct MirTermDesc big[80] = {};
        uint8_t bseen[80] = {};
        uint32_t bq[80] = {};
        for (uint32_t i = 0U; i < 79U; ++i) {
            big[i] = (struct MirTermDesc){ .kind = MIR_TERM_GOTO, .target = i + 1U };
        }
        big[79] = (struct MirTermDesc){ .kind = MIR_TERM_RETURN };
        REQUIRE(mir_check_fallthrough_bfs(
            (sc_slice_c_struct_MirTermDesc){ .ptr = big, .len = 80U }, 0U,
            (sc_slice_uint8_t){ .ptr = bseen, .len = 80U },
            (sc_slice_uint32_t){ .ptr = bq, .len = 80U }) == 80U);
        for (size_t i = 0U; i < 80U; ++i) REQUIRE(bseen[i] == 1U);
        q_bfs(queries, answers, big, 80U, 0U, &qc);
        comparisons += 80U;
    }

    /* =====================================================================
     * Family 2: Null-comparison narrowing (mir_match_null_cmp_plan)
     * ===================================================================== */
    ++families;
    {
        static const struct {
            struct MirNullCmpIn in;
            bool matched;
            uint32_t local;
            bool is_neq;
        } CASES[] = {
            { { true, MIR_EXPR_BINARY, MIR_TOK_BANG_EQ, MIR_EXPR_IDENT, 3U, MIR_EXPR_NULLPTR, SC_LOCAL_NONE }, true, 3U, true },
            { { true, MIR_EXPR_BINARY, MIR_TOK_BANG_EQ, MIR_EXPR_NULLPTR, SC_LOCAL_NONE, MIR_EXPR_IDENT, 4U }, true, 4U, true },
            { { true, MIR_EXPR_BINARY, MIR_TOK_EQEQ, MIR_EXPR_IDENT, 5U, MIR_EXPR_NULLPTR, SC_LOCAL_NONE }, true, 5U, false },
            { { true, MIR_EXPR_BINARY, MIR_TOK_EQEQ, MIR_EXPR_NULLPTR, SC_LOCAL_NONE, MIR_EXPR_IDENT, 6U }, true, 6U, false },
            { { true, MIR_EXPR_BINARY, MIR_TOK_BANG_EQ, MIR_EXPR_IDENT, SC_LOCAL_NONE, MIR_EXPR_NULLPTR, SC_LOCAL_NONE }, false, SC_LOCAL_NONE, false },
            { { true, MIR_EXPR_BINARY, MIR_TOK_EQEQ, MIR_EXPR_NULLPTR, SC_LOCAL_NONE, MIR_EXPR_IDENT, SC_LOCAL_NONE }, false, SC_LOCAL_NONE, false },
            { { true, MIR_EXPR_BINARY, MIR_TOK_EQ, MIR_EXPR_IDENT, 1U, MIR_EXPR_NULLPTR, SC_LOCAL_NONE }, false, SC_LOCAL_NONE, false },
            { { true, MIR_EXPR_BINARY, MIR_TOK_BANG_EQ, MIR_EXPR_IDENT, 1U, MIR_EXPR_IDENT, 2U }, false, SC_LOCAL_NONE, false },
            { { true, MIR_EXPR_BINARY, MIR_TOK_EQEQ, MIR_EXPR_NULLPTR, SC_LOCAL_NONE, MIR_EXPR_NULLPTR, SC_LOCAL_NONE }, false, SC_LOCAL_NONE, false },
            { { false, MIR_EXPR_BINARY, MIR_TOK_BANG_EQ, MIR_EXPR_IDENT, 1U, MIR_EXPR_NULLPTR, SC_LOCAL_NONE }, false, SC_LOCAL_NONE, false },
            { { true, MIR_EXPR_UNARY, MIR_TOK_BANG_EQ, MIR_EXPR_IDENT, 1U, MIR_EXPR_NULLPTR, SC_LOCAL_NONE }, false, SC_LOCAL_NONE, false },
        };
        for (size_t i = 0U; i < sizeof CASES / sizeof *CASES; ++i) {
            const struct MirNullCmpOut r = mir_match_null_cmp_plan(CASES[i].in);
            REQUIRE(r.matched == CASES[i].matched && r.local == CASES[i].local && r.is_neq == CASES[i].is_neq);
            q_null_cmp(queries, answers, CASES[i].in, &qc);
            ++comparisons;
        }
    }

    /* =====================================================================
     * Family 3: Tag narrowing & variant lookup
     * ===================================================================== */
    ++families;
    {
        /* 3a. mir_tag_test_subject_ok */
        static const struct { struct MirTagSubjectIn in; bool ok; } SUBJS[] = {
            { { MIR_EXPR_MEMBER, MIR_EXPR_IDENT, false, true, MIR_TY_STRUCT, false, MIR_TY_ERROR, true, 10U, 10U }, true },
            { { MIR_EXPR_MEMBER, MIR_EXPR_IDENT, true, true, MIR_TY_PTR, true, MIR_TY_STRUCT, true, 10U, 10U }, true },
            { { MIR_EXPR_MEMBER, MIR_EXPR_IDENT, false, true, MIR_TY_STRUCT, false, MIR_TY_ERROR, true, 11U, 10U }, false },
            { { MIR_EXPR_MEMBER, MIR_EXPR_IDENT, false, true, MIR_TY_STRUCT, false, MIR_TY_ERROR, false, 10U, 10U }, false },
            { { MIR_EXPR_MEMBER, MIR_EXPR_IDENT, true, true, MIR_TY_PTR, false, MIR_TY_ERROR, true, 10U, 10U }, false },
            { { MIR_EXPR_MEMBER, MIR_EXPR_MEMBER, false, true, MIR_TY_STRUCT, false, MIR_TY_ERROR, true, 10U, 10U }, false },
            { { MIR_EXPR_IDENT, MIR_EXPR_IDENT, false, true, MIR_TY_STRUCT, false, MIR_TY_ERROR, true, 10U, 10U }, false },
            { { MIR_EXPR_MEMBER, MIR_EXPR_IDENT, false, false, MIR_TY_ERROR, false, MIR_TY_ERROR, true, 10U, 10U }, false },
        };
        for (size_t i = 0U; i < sizeof SUBJS / sizeof *SUBJS; ++i) {
            REQUIRE(mir_tag_test_subject_ok(SUBJS[i].in) == SUBJS[i].ok);
            q_tag_subject(queries, answers, SUBJS[i].in, &qc);
            ++comparisons;
        }

        /* 3b. mir_lookup_enum_val & mir_match_tag_cmp_plan (negative & full 64-bit discriminants) */
        const struct MirEnumValDesc evals[5] = {
            { .name_sym = 100U, .value = 0 },
            { .name_sym = 101U, .value = -1 },
            { .name_sym = 102U, .value = INT64_MIN },
            { .name_sym = 103U, .value = INT64_MAX },
            { .name_sym = 104U, .value = 0x123456789ABCDEF0LL },
        };
        for (size_t i = 0U; i < 5U; ++i) {
            const struct MirEnumLookupOut hit = mir_lookup_enum_val(
                (sc_slice_c_struct_MirEnumValDesc){ .ptr = evals, .len = 5U }, 5U, evals[i].name_sym);
            REQUIRE(hit.found && hit.value == evals[i].value);
            q_enum_lookup(queries, answers, evals, 5U, evals[i].name_sym, &qc);

            const struct MirTagCmpIn tin = {
                .has_cond = true, .cond_kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQEQ,
                .subject_local = 7U, .rhs_kind = MIR_EXPR_IDENT,
                .rhs_int_bits = 0ULL, .rhs_ident_sym = evals[i].name_sym,
            };
            const struct MirTagCmpOut tout = mir_match_tag_cmp_plan(
                tin, (sc_slice_c_struct_MirEnumValDesc){ .ptr = evals, .len = 5U }, 5U);
            REQUIRE(tout.matched && tout.local == 7U && tout.tag_val == evals[i].value);
            q_tag_cmp(queries, answers, tin, evals, 5U, &qc);
            comparisons += 2U;
        }
        /* Enum miss + integer literal (negative/64-bit) + invalid conds */
        REQUIRE(!mir_lookup_enum_val(
            (sc_slice_c_struct_MirEnumValDesc){ .ptr = evals, .len = 5U }, 5U, 999U).found);
        q_enum_lookup(queries, answers, evals, 5U, 999U, &qc);
        const struct MirTagCmpIn t_int = {
            .has_cond = true, .cond_kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQEQ,
            .subject_local = 2U, .rhs_kind = MIR_EXPR_INT,
            .rhs_int_bits = (uint64_t)INT64_MIN, .rhs_ident_sym = 0U,
        };
        const struct MirTagCmpOut r_int = mir_match_tag_cmp_plan(
            t_int, (sc_slice_c_struct_MirEnumValDesc){ .ptr = evals, .len = 0U }, 0U);
        REQUIRE(r_int.matched && r_int.local == 2U && r_int.tag_val == INT64_MIN);
        q_tag_cmp(queries, answers, t_int, evals, 0U, &qc);

        const struct MirTagCmpIn t_neq = {
            .has_cond = true, .cond_kind = MIR_EXPR_BINARY, .op = MIR_TOK_BANG_EQ,
            .subject_local = 2U, .rhs_kind = MIR_EXPR_INT, .rhs_int_bits = 1ULL,
        };
        REQUIRE(!mir_match_tag_cmp_plan(
            t_neq, (sc_slice_c_struct_MirEnumValDesc){ .ptr = evals, .len = 0U }, 0U).matched);
        q_tag_cmp(queries, answers, t_neq, evals, 0U, &qc);

        const struct MirTagCmpIn t_noloc = {
            .has_cond = true, .cond_kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQEQ,
            .subject_local = SC_LOCAL_NONE, .rhs_kind = MIR_EXPR_INT, .rhs_int_bits = 1ULL,
        };
        REQUIRE(!mir_match_tag_cmp_plan(
            t_noloc, (sc_slice_c_struct_MirEnumValDesc){ .ptr = evals, .len = 0U }, 0U).matched);
        q_tag_cmp(queries, answers, t_noloc, evals, 0U, &qc);
        comparisons += 4U;

        /* 3c. mir_variant_owner_ok, mir_find_variant_idx, mir_check_variant_plan */
        REQUIRE(mir_variant_owner_ok(false, true, MIR_TY_STRUCT, false, MIR_TY_ERROR, true));
        REQUIRE(mir_variant_owner_ok(true, true, MIR_TY_PTR, true, MIR_TY_STRUCT, true));
        REQUIRE(!mir_variant_owner_ok(false, true, MIR_TY_STRUCT, false, MIR_TY_ERROR, false));
        REQUIRE(!mir_variant_owner_ok(true, true, MIR_TY_PTR, false, MIR_TY_ERROR, true));
        q_variant_owner(queries, answers, false, true, MIR_TY_STRUCT, false, MIR_TY_ERROR, true, &qc);
        q_variant_owner(queries, answers, true, true, MIR_TY_PTR, true, MIR_TY_STRUCT, true, &qc);
        q_variant_owner(queries, answers, false, true, MIR_TY_STRUCT, false, MIR_TY_ERROR, false, &qc);
        q_variant_owner(queries, answers, true, true, MIR_TY_PTR, false, MIR_TY_ERROR, true, &qc);

        const struct MirVariantDesc vfields[4] = {
            { .name_sym = 10U, .is_union_variant = false }, /* tag field */
            { .name_sym = 20U, .is_union_variant = true },
            { .name_sym = 30U, .is_union_variant = true },
            { .name_sym = 40U, .is_union_variant = false },
        };
        REQUIRE(mir_find_variant_idx(
            (sc_slice_c_struct_MirVariantDesc){ .ptr = vfields, .len = 4U }, 4U, 10U) == SC_LOCAL_NONE);
        REQUIRE(mir_find_variant_idx(
            (sc_slice_c_struct_MirVariantDesc){ .ptr = vfields, .len = 4U }, 4U, 20U) == 1U);
        REQUIRE(mir_find_variant_idx(
            (sc_slice_c_struct_MirVariantDesc){ .ptr = vfields, .len = 4U }, 4U, 30U) == 2U);
        REQUIRE(mir_find_variant_idx(
            (sc_slice_c_struct_MirVariantDesc){ .ptr = vfields, .len = 4U }, 4U, 99U) == SC_LOCAL_NONE);
        q_find_variant(queries, answers, vfields, 4U, 10U, &qc);
        q_find_variant(queries, answers, vfields, 4U, 20U, &qc);
        q_find_variant(queries, answers, vfields, 4U, 30U, &qc);
        q_find_variant(queries, answers, vfields, 4U, 99U, &qc);

        const struct MirCheckVariantOut cv0 = mir_check_variant_plan(true, false, MIR_EXPR_IDENT, 5U);
        const struct MirCheckVariantOut cv1 = mir_check_variant_plan(true, false, MIR_EXPR_MEMBER, 5U);
        const struct MirCheckVariantOut cv2 = mir_check_variant_plan(true, true, MIR_EXPR_IDENT, 5U);
        const struct MirCheckVariantOut cv3 = mir_check_variant_plan(false, false, MIR_EXPR_IDENT, 5U);
        REQUIRE(cv0.emit && cv0.subject == 5U);
        REQUIRE(cv1.emit && cv1.subject == SC_LOCAL_NONE);
        REQUIRE(!cv2.emit && !cv3.emit);
        q_check_variant(queries, answers, true, false, MIR_EXPR_IDENT, 5U, &qc);
        q_check_variant(queries, answers, true, false, MIR_EXPR_MEMBER, 5U, &qc);
        q_check_variant(queries, answers, true, true, MIR_EXPR_IDENT, 5U, &qc);
        q_check_variant(queries, answers, false, false, MIR_EXPR_IDENT, 5U, &qc);
        comparisons += 12U;
    }

    /* =====================================================================
     * Family 4: Move rejection (SC0306 vs SC0307)
     * ===================================================================== */
    ++families;
    {
        for (unsigned am = 0U; am < 2U; ++am) {
            for (unsigned iu = 0U; iu < 2U; ++iu) {
                for (unsigned io = 0U; io < 2U; ++io) {
                    const enum MirMoveReject r = mir_reject_move_behind_ptr_plan(am != 0U, iu != 0U, io != 0U);
                    const enum MirMoveReject exp = (am && !iu && io) ? MIR_MOVE_BEHIND_PTR : MIR_MOVE_OK;
                    REQUIRE(r == exp);
                    q_move_behind_ptr(queries, answers, am != 0U, iu != 0U, io != 0U, &qc);
                    ++comparisons;
                }
            }
        }
        /* Direct fixed-array element move -> SC0306 (even when in_unsafe == true) */
        const struct MirPlaceStep direct_arr[2] = {
            { .kind = MIR_EXPR_INDEX, .index_base_ty_kind = MIR_TY_ARRAY },
            { .kind = MIR_EXPR_IDENT },
        };
        REQUIRE(mir_reject_move_plan(true, false, true, true,
            (sc_slice_c_struct_MirPlaceStep){ .ptr = direct_arr, .len = 2U }, 2U) == MIR_MOVE_INDEXED);
        REQUIRE(mir_reject_move_plan(true, true, true, true,
            (sc_slice_c_struct_MirPlaceStep){ .ptr = direct_arr, .len = 2U }, 2U) == MIR_MOVE_INDEXED);
        REQUIRE(mir_reject_move_plan(false, false, true, true,
            (sc_slice_c_struct_MirPlaceStep){ .ptr = direct_arr, .len = 2U }, 2U) == MIR_MOVE_OK);
        REQUIRE(mir_reject_move_plan(true, false, false, true,
            (sc_slice_c_struct_MirPlaceStep){ .ptr = direct_arr, .len = 2U }, 2U) == MIR_MOVE_OK);
        REQUIRE(mir_reject_move_plan(true, false, true, false,
            (sc_slice_c_struct_MirPlaceStep){ .ptr = direct_arr, .len = 2U }, 2U) == MIR_MOVE_OK);
        q_move_plan(queries, answers, true, false, true, true, direct_arr, 2U, &qc);
        q_move_plan(queries, answers, true, true, true, true, direct_arr, 2U, &qc);
        q_move_plan(queries, answers, false, false, true, true, direct_arr, 2U, &qc);

        /* Behind-pointer cases -> SC0307 (unless in_unsafe == true -> OK) */
        const struct MirPlaceStep arr_param[2] = {
            { .kind = MIR_EXPR_INDEX, .index_base_ty_kind = MIR_TY_ARRAY },
            { .kind = MIR_EXPR_IDENT, .is_array_param = true },
        };
        const struct MirPlaceStep arrow_step[2] = {
            { .kind = MIR_EXPR_INDEX, .index_base_ty_kind = MIR_TY_ARRAY },
            { .kind = MIR_EXPR_MEMBER, .is_arrow = true },
        };
        const struct MirPlaceStep deref_step[2] = {
            { .kind = MIR_EXPR_INDEX, .index_base_ty_kind = MIR_TY_ARRAY },
            { .kind = MIR_EXPR_UNARY, .unary_op = MIR_TOK_STAR },
        };
        const struct MirPlaceStep slice_step[1] = {
            { .kind = MIR_EXPR_INDEX, .index_base_ty_kind = MIR_TY_SLICE },
        };
        const struct MirPlaceStep *ptrs[4] = { arr_param, arrow_step, deref_step, slice_step };
        const size_t ptr_lens[4] = { 2U, 2U, 2U, 1U };
        for (size_t i = 0U; i < 4U; ++i) {
            REQUIRE(mir_reject_move_plan(true, false, true, true,
                (sc_slice_c_struct_MirPlaceStep){ .ptr = ptrs[i], .len = ptr_lens[i] },
                ptr_lens[i]) == MIR_MOVE_BEHIND_PTR);
            REQUIRE(mir_reject_move_plan(true, true, true, true,
                (sc_slice_c_struct_MirPlaceStep){ .ptr = ptrs[i], .len = ptr_lens[i] },
                ptr_lens[i]) == MIR_MOVE_OK);
            q_move_plan(queries, answers, true, false, true, true, ptrs[i], ptr_lens[i], &qc);
            q_move_plan(queries, answers, true, true, true, true, ptrs[i], ptr_lens[i], &qc);
            comparisons += 2U;
        }
        comparisons += 5U;
    }

    /* =====================================================================
     * Family 5: Span equality, computed place & borrow-through projection
     * ===================================================================== */
    ++families;
    {
        const struct MirSpanCore s0 = { 1U, 10U, 5U };
        const struct MirSpanCore s1 = { 1U, 10U, 5U };
        const struct MirSpanCore s2 = { 2U, 10U, 5U };
        const struct MirSpanCore s3 = { 1U, 11U, 5U };
        const struct MirSpanCore s4 = { 1U, 10U, 6U };
        REQUIRE(mir_same_span(s0, s1) && !mir_same_span(s0, s2) &&
                !mir_same_span(s0, s3) && !mir_same_span(s0, s4));
        q_same_span(queries, answers, s0, s1, &qc);
        q_same_span(queries, answers, s0, s2, &qc);
        q_same_span(queries, answers, s0, s3, &qc);
        q_same_span(queries, answers, s0, s4, &qc);

        const struct MirPlaceCore st = {
            .local = 9U, .fields = { 1U, 2U, 3U, 0U, 0U, 0U, 0U, 0U },
            .field_depth = 3U, .overlap_at = 2U, .has_deref = true, .has_index = true,
        };
        const struct MirPlaceCore cp = mir_computed_place(st);
        REQUIRE(cp.local == 9U && cp.field_depth == 0U && cp.overlap_at == 0U &&
                cp.has_deref && cp.has_index);
        q_computed_place(queries, answers, st, &qc);

        const uint32_t pf[8] = { 10U, 20U, 30U, 40U, 50U, 60U, 70U, 80U };
        uint32_t of[8] = {};
        /* Valid suffix copy + overlap rebase */
        const struct MirBorrowThroughIn bt0 = {
            .local_count = 8U, .storage_local = 3U, .storage_has_deref = true,
            .place_local = 1U, .place_field_depth = 6U, .place_overlap_at = 5U,
            .place_has_index = true, .has_holder = true, .holder_kind = MIR_EXPR_MEMBER,
            .holder_extracted = true, .holder_field_depth = 2U,
        };
        const struct MirBorrowThroughOut bo0 = mir_borrow_through_project(
            bt0, (sc_slice_c_uint32_t){ .ptr = pf, .len = 8U },
            (sc_slice_uint32_t){ .ptr = of, .len = 8U });
        REQUIRE(bo0.valid && bo0.local == 3U && bo0.field_depth == 4U && bo0.overlap_at == 3U &&
                bo0.has_deref && bo0.has_index &&
                of[0] == 30U && of[1] == 40U && of[2] == 50U && of[3] == 60U);
        q_borrow_through(queries, answers, bt0, pf, &qc);

        /* holder.field_depth >= place.field_depth + overlap_at <= holder.field_depth */
        const struct MirBorrowThroughIn bt1 = {
            .local_count = 8U, .storage_local = 3U, .storage_has_deref = true,
            .place_local = 1U, .place_field_depth = 3U, .place_overlap_at = 3U,
            .place_has_index = false, .has_holder = true, .holder_kind = MIR_EXPR_MEMBER,
            .holder_extracted = true, .holder_field_depth = 4U,
        };
        const struct MirBorrowThroughOut bo1 = mir_borrow_through_project(
            bt1, (sc_slice_c_uint32_t){ .ptr = pf, .len = 8U },
            (sc_slice_uint32_t){ .ptr = of, .len = 8U });
        REQUIRE(bo1.valid && bo1.field_depth == 0U && bo1.overlap_at == 0U);
        q_borrow_through(queries, answers, bt1, pf, &qc);

        /* SC_MAX_PLACE_DEPTH = 8 full copy & clamping (> 8 clamped to 8) */
        const struct MirBorrowThroughIn bt2 = {
            .local_count = 8U, .storage_local = 2U, .storage_has_deref = true,
            .place_local = 0U, .place_field_depth = 10U, .place_overlap_at = 8U,
            .place_has_index = false, .has_holder = true, .holder_kind = MIR_EXPR_INDEX,
            .holder_extracted = true, .holder_field_depth = 0U,
        };
        const struct MirBorrowThroughOut bo2 = mir_borrow_through_project(
            bt2, (sc_slice_c_uint32_t){ .ptr = pf, .len = 8U },
            (sc_slice_uint32_t){ .ptr = of, .len = 8U });
        REQUIRE(bo2.valid && bo2.field_depth == 8U && bo2.overlap_at == 8U && of[7] == 80U);
        q_borrow_through(queries, answers, bt2, pf, &qc);

        /* Rejection gates */
        struct MirBorrowThroughIn bads[5] = { bt0, bt0, bt0, bt0, bt0 };
        bads[0].storage_has_deref = false;
        bads[1].storage_local = 8U; /* >= local_count */
        bads[2].storage_local = 1U; /* == place_local */
        bads[3].holder_kind = MIR_EXPR_IDENT;
        bads[4].holder_extracted = false;
        for (size_t i = 0U; i < 5U; ++i) {
            REQUIRE(!mir_borrow_through_project(
                bads[i], (sc_slice_c_uint32_t){ .ptr = pf, .len = 8U },
                (sc_slice_uint32_t){ .ptr = of, .len = 8U }).valid);
            q_borrow_through(queries, answers, bads[i], pf, &qc);
            ++comparisons;
        }
        comparisons += 8U;
    }

    /* =====================================================================
     * Family 6: Lock-step classification & compound-assignment predicates
     * ===================================================================== */
    ++families;
    {
        static const enum MirTokKind ALL_TOKS[] = {
            MIR_TOK_EOF, MIR_TOK_PLUSPLUS, MIR_TOK_PLUS_EQ, MIR_TOK_MINUSMINUS, MIR_TOK_MINUS_EQ,
            MIR_TOK_STAR, MIR_TOK_STAR_EQ, MIR_TOK_SLASH_EQ, MIR_TOK_PERCENT_EQ, MIR_TOK_AMP,
            MIR_TOK_AMP_EQ, MIR_TOK_PIPE_EQ, MIR_TOK_CARET_EQ, MIR_TOK_BANG_EQ, MIR_TOK_EQ,
            MIR_TOK_EQEQ, MIR_TOK_LSHIFT_EQ, MIR_TOK_RSHIFT_EQ,
        };
        for (size_t i = 0U; i < sizeof ALL_TOKS / sizeof *ALL_TOKS; ++i) {
            const enum MirTokKind t = ALL_TOKS[i];
            const bool exp = sc_is_assign_tok((ScTokKind)t) && t != MIR_TOK_EQ;
            REQUIRE(mir_is_compound_assign(t) == exp);
            q_compound_assign(queries, answers, t, &qc);
            ++comparisons;
        }

        /* Guarded root peel & ok */
        REQUIRE(mir_guarded_root_peel(MIR_EXPR_MEMBER, false, MIR_TY_STRUCT));
        REQUIRE(!mir_guarded_root_peel(MIR_EXPR_MEMBER, true, MIR_TY_PTR));
        REQUIRE(!mir_guarded_root_peel(MIR_EXPR_MEMBER, false, MIR_TY_SLICE));
        REQUIRE(mir_guarded_root_peel(MIR_EXPR_INDEX, false, MIR_TY_ARRAY));
        REQUIRE(!mir_guarded_root_peel(MIR_EXPR_INDEX, false, MIR_TY_SLICE));
        q_guarded_peel(queries, answers, MIR_EXPR_MEMBER, false, MIR_TY_STRUCT, &qc);
        q_guarded_peel(queries, answers, MIR_EXPR_MEMBER, true, MIR_TY_PTR, &qc);
        q_guarded_peel(queries, answers, MIR_EXPR_MEMBER, false, MIR_TY_SLICE, &qc);
        q_guarded_peel(queries, answers, MIR_EXPR_INDEX, false, MIR_TY_ARRAY, &qc);
        q_guarded_peel(queries, answers, MIR_EXPR_INDEX, false, MIR_TY_SLICE, &qc);

        REQUIRE(mir_guarded_root_ok(MIR_EXPR_IDENT, 42U, SC_LOCAL_NONE));
        REQUIRE(!mir_guarded_root_ok(MIR_EXPR_IDENT, 0U, SC_LOCAL_NONE));
        REQUIRE(!mir_guarded_root_ok(MIR_EXPR_IDENT, 42U, 0U));
        REQUIRE(!mir_guarded_root_ok(MIR_EXPR_MEMBER, 42U, SC_LOCAL_NONE));
        q_guarded_ok(queries, answers, MIR_EXPR_IDENT, 42U, SC_LOCAL_NONE, &qc);
        q_guarded_ok(queries, answers, MIR_EXPR_IDENT, 0U, SC_LOCAL_NONE, &qc);
        q_guarded_ok(queries, answers, MIR_EXPR_IDENT, 42U, 0U, &qc);
        q_guarded_ok(queries, answers, MIR_EXPR_MEMBER, 42U, SC_LOCAL_NONE, &qc);

        /* Lock call plan */
        static const struct {
            struct MirLockCallIn in;
            bool emit;
            enum MirLockKind kind;
            uint32_t sym;
        } LCALLS[] = {
            { { MIR_BI_LOCK_ACQUIRE, true, MIR_EXPR_UNARY, MIR_TOK_AMP, true, MIR_EXPR_IDENT, 7U, SC_LOCAL_NONE }, true, MIR_LOCK_GUARD, 7U },
            { { MIR_BI_MUTEX_LOCK, true, MIR_EXPR_UNARY, MIR_TOK_AMP, true, MIR_EXPR_IDENT, 8U, SC_LOCAL_NONE }, true, MIR_LOCK_TAKE, 8U },
            { { MIR_BI_MUTEX_UNLOCK, true, MIR_EXPR_UNARY, MIR_TOK_AMP, true, MIR_EXPR_IDENT, 9U, SC_LOCAL_NONE }, true, MIR_LOCK_RETURN, 9U },
            { { MIR_BI_NONE, true, MIR_EXPR_UNARY, MIR_TOK_AMP, true, MIR_EXPR_IDENT, 7U, SC_LOCAL_NONE }, false, MIR_LOCK_NEED, 0U },
            { { MIR_BI_LOCK_ACQUIRE, true, MIR_EXPR_IDENT, MIR_TOK_EOF, true, MIR_EXPR_IDENT, 7U, SC_LOCAL_NONE }, false, MIR_LOCK_NEED, 0U },
            { { MIR_BI_LOCK_ACQUIRE, true, MIR_EXPR_UNARY, MIR_TOK_STAR, true, MIR_EXPR_IDENT, 7U, SC_LOCAL_NONE }, false, MIR_LOCK_NEED, 0U },
            { { MIR_BI_MUTEX_LOCK, true, MIR_EXPR_UNARY, MIR_TOK_AMP, true, MIR_EXPR_MEMBER, 7U, SC_LOCAL_NONE }, false, MIR_LOCK_NEED, 0U },
            { { MIR_BI_MUTEX_UNLOCK, true, MIR_EXPR_UNARY, MIR_TOK_AMP, true, MIR_EXPR_IDENT, 7U, 2U }, false, MIR_LOCK_NEED, 0U },
        };
        for (size_t i = 0U; i < sizeof LCALLS / sizeof *LCALLS; ++i) {
            const struct MirLockCallOut r = mir_lock_call_plan(LCALLS[i].in);
            REQUIRE(r.emit == LCALLS[i].emit && r.kind == LCALLS[i].kind && r.mutex_sym == LCALLS[i].sym);
            q_lock_call(queries, answers, LCALLS[i].in, &qc);
            ++comparisons;
        }

        /* Lock steps plan */
        static const struct {
            struct MirLockStepsIn in;
            enum MirLockAction act;
            bool give;
            bool cmpd;
            bool pre;
        } LSTEPS[] = {
            { { MIR_EXPR_IDENT, MIR_TOK_EOF, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_NEED_SELF, false, false, false },
            { { MIR_EXPR_MEMBER, MIR_TOK_EOF, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_NEED_SELF, false, false, false },
            { { MIR_EXPR_INDEX, MIR_TOK_EOF, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_NEED_SELF, false, false, false },
            { { MIR_EXPR_TAKE, MIR_TOK_EOF, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_NEED_TAKE, false, false, false },
            { { MIR_EXPR_SUBSLICE, MIR_TOK_EOF, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_LEND_SUBSLICE, false, false, false },
            { { MIR_EXPR_BINARY, MIR_TOK_EQ, MIR_EXPR_IDENT, 3U }, MIR_LOCK_ACT_ASSIGN, false, false, false },
            { { MIR_EXPR_BINARY, MIR_TOK_EQ, MIR_EXPR_IDENT, SC_LOCAL_NONE }, MIR_LOCK_ACT_ASSIGN, true, false, false },
            { { MIR_EXPR_BINARY, MIR_TOK_EQ, MIR_EXPR_MEMBER, 3U }, MIR_LOCK_ACT_ASSIGN, true, false, false },
            { { MIR_EXPR_BINARY, MIR_TOK_PLUS_EQ, MIR_EXPR_IDENT, SC_LOCAL_NONE }, MIR_LOCK_ACT_ASSIGN, true, true, true },
            { { MIR_EXPR_BINARY, MIR_TOK_PLUS_EQ, MIR_EXPR_MEMBER, SC_LOCAL_NONE }, MIR_LOCK_ACT_ASSIGN, true, true, false },
            { { MIR_EXPR_BINARY, MIR_TOK_EQEQ, MIR_EXPR_IDENT, SC_LOCAL_NONE }, MIR_LOCK_ACT_NONE, false, false, false },
            { { MIR_EXPR_CALL, MIR_TOK_EOF, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_CALL, false, false, false },
            { { MIR_EXPR_UNARY, MIR_TOK_AMP, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_LEND_UNARY, false, false, false },
            { { MIR_EXPR_UNARY, MIR_TOK_PLUSPLUS, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_NEED_UNARY, false, false, false },
            { { MIR_EXPR_UNARY, MIR_TOK_MINUSMINUS, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_NEED_UNARY, false, false, false },
            { { MIR_EXPR_UNARY, MIR_TOK_STAR, MIR_EXPR_INT, SC_LOCAL_NONE }, MIR_LOCK_ACT_NONE, false, false, false },
        };
        for (size_t i = 0U; i < sizeof LSTEPS / sizeof *LSTEPS; ++i) {
            const struct MirLockStepsOut r = mir_lock_steps_plan(LSTEPS[i].in);
            REQUIRE(r.action == LSTEPS[i].act && r.assign_needs_give == LSTEPS[i].give &&
                    r.is_compound_assign == LSTEPS[i].cmpd && r.compound_pre_need_ident == LSTEPS[i].pre);
            q_lock_steps(queries, answers, LSTEPS[i].in, &qc);
            ++comparisons;
        }
        comparisons += 9U;
    }

    /* =====================================================================
     * Family 7: Mutability & rewrite plans
     * ===================================================================== */
    ++families;
    {
        static const struct { struct MirExpectSelectsIn in; enum MirExpectAction act; } EXP[] = {
            { { MIR_EXPR_UNARY, MIR_TOK_PLUSPLUS, MIR_TY_PRIM, false, false, false, MIR_TY_ERROR, false, false }, MIR_EXPECT_UNARY_OPERAND },
            { { MIR_EXPR_UNARY, MIR_TOK_MINUSMINUS, MIR_TY_PRIM, false, false, false, MIR_TY_ERROR, false, false }, MIR_EXPECT_UNARY_OPERAND },
            { { MIR_EXPR_UNARY, MIR_TOK_AMP, MIR_TY_PTR, false, false, false, MIR_TY_ERROR, false, false }, MIR_EXPECT_UNARY_OPERAND },
            { { MIR_EXPR_UNARY, MIR_TOK_AMP, MIR_TY_PTR, true, false, false, MIR_TY_ERROR, false, false }, MIR_EXPECT_NONE },
            { { MIR_EXPR_UNARY, MIR_TOK_AMP, MIR_TY_PTR, false, false, true, MIR_TY_PTR, true, false }, MIR_EXPECT_NONE },
            { { MIR_EXPR_TAKE, MIR_TOK_EOF, MIR_TY_PTR, false, false, false, MIR_TY_ERROR, false, false }, MIR_EXPECT_TAKE_PLACE },
            { { MIR_EXPR_SUBSLICE, MIR_TOK_EOF, MIR_TY_SLICE, false, false, false, MIR_TY_ERROR, false, false }, MIR_EXPECT_SUBSLICE_BASE },
            { { MIR_EXPR_SUBSLICE, MIR_TOK_EOF, MIR_TY_SLICE, false, true, false, MIR_TY_ERROR, false, false }, MIR_EXPECT_NONE },
            { { MIR_EXPR_SUBSLICE, MIR_TOK_EOF, MIR_TY_SLICE, false, false, true, MIR_TY_SLICE, false, true }, MIR_EXPECT_NONE },
            { { MIR_EXPR_CALL, MIR_TOK_EOF, MIR_TY_PRIM, false, false, false, MIR_TY_ERROR, false, false }, MIR_EXPECT_CALL_ARGS },
            { { MIR_EXPR_INT, MIR_TOK_EOF, MIR_TY_PRIM, false, false, false, MIR_TY_ERROR, false, false }, MIR_EXPECT_NONE },
        };
        for (size_t i = 0U; i < sizeof EXP / sizeof *EXP; ++i) {
            REQUIRE(mir_expect_selects_plan(EXP[i].in) == EXP[i].act);
            q_expect_selects(queries, answers, EXP[i].in, &qc);
            ++comparisons;
        }
        REQUIRE(mir_rewrites_place_plan(MIR_EXPR_IDENT, 5U, 99U, 5U, true));
        REQUIRE(!mir_rewrites_place_plan(MIR_EXPR_MEMBER, 5U, 5U, 5U, true));
        REQUIRE(mir_rewrites_place_plan(MIR_EXPR_MEMBER, 0U, 5U, 5U, false));
        REQUIRE(!mir_rewrites_place_plan(MIR_EXPR_MEMBER, 0U, 6U, 5U, false));
        q_rewrites_place(queries, answers, MIR_EXPR_IDENT, 5U, 99U, 5U, true, &qc);
        q_rewrites_place(queries, answers, MIR_EXPR_MEMBER, 5U, 5U, 5U, true, &qc);
        q_rewrites_place(queries, answers, MIR_EXPR_MEMBER, 0U, 5U, 5U, false, &qc);
        q_rewrites_place(queries, answers, MIR_EXPR_MEMBER, 0U, 6U, 5U, false, &qc);
        comparisons += 4U;
    }

    /* =====================================================================
     * Family 8: Checked mir.h inline mirrors (sc_place_conflicts & sc_loan_object)
     * ===================================================================== */
    ++families;
    {
        static const struct MirPlaceCore PLACES[] = {
            { .local = SC_LOCAL_NONE, .field_depth = 0U },
            { .local = 0U, .field_depth = 0U },
            { .local = 1U, .field_depth = 0U },
            { .local = 0U, .fields = { 1U }, .field_depth = 1U },
            { .local = 0U, .fields = { 2U }, .field_depth = 1U },
            { .local = 0U, .fields = { 1U, 3U }, .field_depth = 2U },
            { .local = 0U, .fields = { 1U, 4U }, .field_depth = 2U },
            { .local = 0U, .fields = { 1U, 3U }, .field_depth = 2U, .overlap_at = 2U },
            { .local = 0U, .fields = { 2U, 5U }, .field_depth = 2U, .overlap_at = 1U },
            { .local = 0U, .fields = { 1U, 3U, 5U, 7U, 9U, 11U, 13U, 15U }, .field_depth = 8U },
            { .local = 0U, .fields = { 1U, 3U, 5U, 7U, 9U, 11U, 13U, 16U }, .field_depth = 8U },
            { .local = 0U, .fields = { 1U, 3U, 5U, 7U, 9U, 11U, 13U, 16U }, .field_depth = 8U, .overlap_at = 8U },
        };
        const size_t np = sizeof PLACES / sizeof *PLACES;
        for (size_t i = 0U; i < np; ++i) {
            for (size_t j = 0U; j < np; ++j) {
                ScMirPlace sa = { .local = PLACES[i].local, .field_depth = PLACES[i].field_depth,
                                  .overlap_at = PLACES[i].overlap_at };
                ScMirPlace sb = { .local = PLACES[j].local, .field_depth = PLACES[j].field_depth,
                                  .overlap_at = PLACES[j].overlap_at };
                memcpy(sa.fields, PLACES[i].fields, sizeof sa.fields);
                memcpy(sb.fields, PLACES[j].fields, sizeof sb.fields);
                const bool ref = sc_place_conflicts(sa, sb);
                const bool got = mir_place_conflicts_core(PLACES[i], PLACES[j]);
                REQUIRE(ref == got);
                if (i <= j && (i < 4U || j >= 7U)) {
                    q_place_conflicts(queries, answers, PLACES[i], PLACES[j], &qc);
                }
                ++comparisons;
            }
        }
        static const uint32_t LOCALS[] = { 0U, 1U, 2U, 7U, 42U, 1024U, 0x7FFFFFFEU };
        for (size_t i = 0U; i < sizeof LOCALS / sizeof *LOCALS; ++i) {
            for (unsigned e = 0U; e < 2U; ++e) {
                const uint32_t ref = sc_loan_object(LOCALS[i], e != 0U);
                const uint32_t got = mir_loan_object_core(LOCALS[i], e != 0U);
                REQUIRE(ref == got);
                q_loan_object(queries, answers, LOCALS[i], e != 0U, &qc);
                ++comparisons;
            }
        }
    }

    /* =====================================================================
     * Family 9: End-to-end sc_lower_to_mir differential comparisons
     * ===================================================================== */
    ++families;
    {
        static const struct {
            const char *src;
            bool ok;
            const char *code;
        } PROGS[] = {
            /* Null narrowing (both orders, == and !=) */
            { "int f(int *_Nullable p) { if (p != nullptr) { return *p; } if (nullptr != p) { return *p; } if (p == nullptr) { return 0; } if (nullptr == p) { return 1; } return 2; }\n",
              true, nullptr },
            /* Switch fallthrough: empty, [[fallthrough]], dead after return/break/goto */
            { "int f(int x) {\n"
              "  switch (x) {\n"
              "    case 0:\n"
              "    case 1: x += 1; [[fallthrough]];\n"
              "    case 2: return x;\n"
              "    case 3: break;\n"
              "    case 4: goto done;\n"
              "    default: return -1;\n"
              "  }\n"
              "done: return x;\n"
              "}\n", true, nullptr },
            /* Unmarked nonempty switch fallthrough -> SC0124 */
            { "int f(int x) { switch (x) { case 0: x = 1; case 1: return x; default: return 0; } }\n",
              false, "SC0124" },
            /* Tagged union with negative and large 64-bit discriminants + switch + if narrowing */
            { "enum Kind : int64_t { K_NEG = -5, K_BIG = 1000000000000, K_ZERO = 0 };\n"
              "[[sc::tagged_by(tag)]] struct Msg { enum Kind tag; union { [[sc::when(K_NEG)]] int a; [[sc::when(K_BIG)]] int b; }; };\n"
              "int f(struct Msg m, struct Msg *pm) {\n"
              "  if (m.tag == K_NEG) return m.a;\n"
              "  if (pm->tag == K_BIG) return pm->b;\n"
              "  switch (m.tag) { case K_NEG: return m.a; case K_BIG: return m.b; default: return 0; }\n"
              "}\n", true, nullptr },
            /* Fixed-array element move -> SC0306 */
            { "int f(int *_Owned a, int *_Owned b) { int *_Owned arr[2] = { a, b }; int *_Owned x = arr[0]; return *x; }\n",
              false, "SC0306" },
            /* Behind-pointer move -> SC0307 (arrow, deref, array param, slice) */
            { "struct Box { int *_Owned p; };\n"
              "int f(struct Box *b) { int *_Owned x = b->p; return *x; }\n",
              false, "SC0307" },
            { "int f(int *_Owned *pp) { int *_Owned x = *pp; return *x; }\n",
              false, "SC0307" },
            { "int f(int *_Owned arr[2], int *_Owned s[_Slice]) { int *_Owned x = s[0]; int *_Owned y = arr[0]; return *x + *y; }\n",
              false, "SC0307" },
            /* Borrow-through projection + ternary array select + mutability selects */
            { "struct Inner { int x; int y; };\n"
              "struct Holder { struct Inner *p; };\n"
              "int f(struct Holder h, int k, int a[3], int b[3]) {\n"
              "  int *px = &h.p->x;\n"
              "  int *e = &(k ? a : b)[0];\n"
              "  const int *ce = &(k ? a : b)[1];\n"
              "  int[_Slice] sl = (k ? a : b)[0..2];\n"
              "  return *px + *e + *ce + sl[0];\n"
              "}\n", true, nullptr },
            /* Guarded globals, mutex lock/unlock/acquire, compound assign vs = */
            { "static ScMutex g_mu = {};\n"
              "[[sc::guarded_by(g_mu)]] static int g_val = 0;\n"
              "[[sc::guarded_by(g_mu)]] static int g_arr[4] = {};\n"
              "void f(void) {\n"
              "  ScLockGuard g = sc_lock_acquire(&g_mu);\n"
              "  g_val += 2;\n"
              "  g_val = g_arr[1] + 1;\n"
              "  int *p = &g_val;\n"
              "  *p = 3;\n"
              "  sc_lock_release(&g);\n"
              "}\n"
              "void g_raw(void) {\n"
              "  sc_mutex_lock(&g_mu);\n"
              "  g_val++;\n"
              "  sc_mutex_unlock(&g_mu);\n"
              "}\n", true, nullptr },
            /* Loops, arena, defer, nested scopes */
            { "int f(int n) {\n"
              "  int sum = 0;\n"
              "  for (int i = 0; i < n; ++i) { sum += i; }\n"
              "  int j = 0;\n"
              "  while (j < n) { sum += j; ++j; }\n"
              "  do { sum += 1; } while (0);\n"
              "  return sum;\n"
              "}\n", true, nullptr },
        };
        for (size_t i = 0U; i < sizeof PROGS / sizeof *PROGS; ++i) {
            compare_lower_source(PROGS[i].src, PROGS[i].ok, PROGS[i].code, &comparisons);
        }
    }

    /* =====================================================================
     * Planted-fault detectors (16 distinct regressions)
     * ===================================================================== */
    {
        /* Fault 1: BFS ignoring false_target */
        const struct MirTermDesc f1_cfg[3] = {
            { .kind = MIR_TERM_BRANCH, .target = 1U, .false_target = 2U },
            { .kind = MIR_TERM_RETURN },
            { .kind = MIR_TERM_RETURN },
        };
        uint8_t s1[3] = {};
        uint32_t q1[3] = {};
        const size_t r1 = mir_check_fallthrough_bfs(
            (sc_slice_c_struct_MirTermDesc){ .ptr = f1_cfg, .len = 3U }, 0U,
            (sc_slice_uint8_t){ .ptr = s1, .len = 3U },
            (sc_slice_uint32_t){ .ptr = q1, .len = 3U });
        REQUIRE(r1 == 3U && s1[2] == 1U);
        const size_t r1_fault = 2U; /* what missing false_target yields */
        REQUIRE(r1 != r1_fault);
        ++faults;

        /* Fault 2: SC0124 dead fallthrough (block 2 unreachable after return) */
        const struct MirTermDesc f2_cfg[3] = {
            { .kind = MIR_TERM_GOTO, .target = 1U },
            { .kind = MIR_TERM_RETURN },
            { .kind = MIR_TERM_GOTO, .target = 1U },
        };
        uint8_t s2[3] = { 1U, 1U, 1U };
        uint32_t q2[3] = {};
        (void)mir_check_fallthrough_bfs(
            (sc_slice_c_struct_MirTermDesc){ .ptr = f2_cfg, .len = 3U }, 0U,
            (sc_slice_uint8_t){ .ptr = s2, .len = 3U },
            (sc_slice_uint32_t){ .ptr = q2, .len = 3U });
        REQUIRE(s2[2] == 0U); /* fault would leave s2[2] == 1 */
        ++faults;

        /* Fault 3: Null-cmp symmetry broken (nullptr != p dropped) */
        const struct MirNullCmpOut f3 = mir_match_null_cmp_plan((struct MirNullCmpIn){
            .has_cond = true, .cond_kind = MIR_EXPR_BINARY, .op = MIR_TOK_BANG_EQ,
            .lhs_kind = MIR_EXPR_NULLPTR, .lhs_local = SC_LOCAL_NONE,
            .rhs_kind = MIR_EXPR_IDENT, .rhs_local = 4U,
        });
        REQUIRE(f3.matched && f3.local == 4U && f3.is_neq);
        ++faults;

        /* Fault 4: Null-cmp == vs != polarity inverted */
        const struct MirNullCmpOut f4 = mir_match_null_cmp_plan((struct MirNullCmpIn){
            .has_cond = true, .cond_kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQEQ,
            .lhs_kind = MIR_EXPR_IDENT, .lhs_local = 4U,
            .rhs_kind = MIR_EXPR_NULLPTR, .rhs_local = SC_LOCAL_NONE,
        });
        REQUIRE(f4.matched && !f4.is_neq);
        ++faults;

        /* Fault 5: Tag-cmp 64-bit discriminant truncated to 32-bit */
        const struct MirEnumValDesc f5_ev[1] = { { .name_sym = 1U, .value = 0x100000005LL } };
        const struct MirTagCmpOut f5 = mir_match_tag_cmp_plan((struct MirTagCmpIn){
            .has_cond = true, .cond_kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQEQ,
            .subject_local = 1U, .rhs_kind = MIR_EXPR_IDENT, .rhs_ident_sym = 1U,
        }, (sc_slice_c_struct_MirEnumValDesc){ .ptr = f5_ev, .len = 1U }, 1U);
        REQUIRE(f5.matched && f5.tag_val == 0x100000005LL && f5.tag_val != (int64_t)(int32_t)f5.tag_val);
        ++faults;

        /* Fault 6: Tag-cmp negative discriminant rejected or sign-corrupted */
        const struct MirEnumValDesc f6_ev[1] = { { .name_sym = 2U, .value = -42LL } };
        const struct MirTagCmpOut f6 = mir_match_tag_cmp_plan((struct MirTagCmpIn){
            .has_cond = true, .cond_kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQEQ,
            .subject_local = 1U, .rhs_kind = MIR_EXPR_IDENT, .rhs_ident_sym = 2U,
        }, (sc_slice_c_struct_MirEnumValDesc){ .ptr = f6_ev, .len = 1U }, 1U);
        REQUIRE(f6.matched && f6.tag_val == -42LL);
        ++faults;

        /* Fault 7: Variant lookup returning non-variant field */
        const struct MirVariantDesc f7_vd[2] = {
            { .name_sym = 10U, .is_union_variant = false },
            { .name_sym = 20U, .is_union_variant = true },
        };
        REQUIRE(mir_find_variant_idx(
            (sc_slice_c_struct_MirVariantDesc){ .ptr = f7_vd, .len = 2U }, 2U, 10U) == SC_LOCAL_NONE);
        ++faults;

        /* Fault 8: SC0306 / SC0307 swap between fixed array and pointer */
        const struct MirPlaceStep f8_arr[1] = { { .kind = MIR_EXPR_INDEX, .index_base_ty_kind = MIR_TY_ARRAY } };
        const struct MirPlaceStep f8_ptr[1] = { { .kind = MIR_EXPR_INDEX, .index_base_ty_kind = MIR_TY_PTR } };
        REQUIRE(mir_reject_move_plan(true, false, true, true,
            (sc_slice_c_struct_MirPlaceStep){ .ptr = f8_arr, .len = 1U }, 1U) == MIR_MOVE_INDEXED);
        REQUIRE(mir_reject_move_plan(true, false, true, true,
            (sc_slice_c_struct_MirPlaceStep){ .ptr = f8_ptr, .len = 1U }, 1U) == MIR_MOVE_BEHIND_PTR);
        ++faults;

        /* Fault 9: in_unsafe gating difference (SC0307 suppressed, SC0306 retained) */
        REQUIRE(mir_reject_move_plan(true, true, true, true,
            (sc_slice_c_struct_MirPlaceStep){ .ptr = f8_ptr, .len = 1U }, 1U) == MIR_MOVE_OK);
        REQUIRE(mir_reject_move_plan(true, true, true, true,
            (sc_slice_c_struct_MirPlaceStep){ .ptr = f8_arr, .len = 1U }, 1U) == MIR_MOVE_INDEXED);
        ++faults;

        /* Fault 10: Borrow-through overlap_at rebase omitted */
        const uint32_t pf10[8] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U };
        uint32_t of10[8] = {};
        const struct MirBorrowThroughOut f10 = mir_borrow_through_project((struct MirBorrowThroughIn){
            .local_count = 5U, .storage_local = 2U, .storage_has_deref = true,
            .place_local = 0U, .place_field_depth = 5U, .place_overlap_at = 4U,
            .has_holder = true, .holder_kind = MIR_EXPR_MEMBER, .holder_extracted = true,
            .holder_field_depth = 2U,
        }, (sc_slice_c_uint32_t){ .ptr = pf10, .len = 8U },
           (sc_slice_uint32_t){ .ptr = of10, .len = 8U });
        REQUIRE(f10.valid && f10.overlap_at == 2U && f10.overlap_at != 4U);
        ++faults;

        /* Fault 11: Borrow-through holder_field_depth >= place_field_depth underflow */
        const struct MirBorrowThroughOut f11 = mir_borrow_through_project((struct MirBorrowThroughIn){
            .local_count = 5U, .storage_local = 2U, .storage_has_deref = true,
            .place_local = 0U, .place_field_depth = 2U, .place_overlap_at = 1U,
            .has_holder = true, .holder_kind = MIR_EXPR_MEMBER, .holder_extracted = true,
            .holder_field_depth = 5U,
        }, (sc_slice_c_uint32_t){ .ptr = pf10, .len = 8U },
           (sc_slice_uint32_t){ .ptr = of10, .len = 8U });
        REQUIRE(f11.valid && f11.field_depth == 0U && f11.overlap_at == 0U);
        ++faults;

        /* Fault 12: Lock-call shadowed local mutex accepted */
        const struct MirLockCallOut f12 = mir_lock_call_plan((struct MirLockCallIn){
            .builtin = MIR_BI_LOCK_ACQUIRE, .has_arg0 = true, .arg0_kind = MIR_EXPR_UNARY,
            .arg0_unary_op = MIR_TOK_AMP, .has_mutex_expr = true, .mutex_kind = MIR_EXPR_IDENT,
            .mutex_sym = 5U, .mutex_local = 0U,
        });
        REQUIRE(!f12.emit);
        ++faults;

        /* Fault 13: Lock-call TAKE vs RETURN swap */
        const struct MirLockCallOut f13_t = mir_lock_call_plan((struct MirLockCallIn){
            .builtin = MIR_BI_MUTEX_LOCK, .has_arg0 = true, .arg0_kind = MIR_EXPR_UNARY,
            .arg0_unary_op = MIR_TOK_AMP, .has_mutex_expr = true, .mutex_kind = MIR_EXPR_IDENT,
            .mutex_sym = 5U, .mutex_local = SC_LOCAL_NONE,
        });
        const struct MirLockCallOut f13_r = mir_lock_call_plan((struct MirLockCallIn){
            .builtin = MIR_BI_MUTEX_UNLOCK, .has_arg0 = true, .arg0_kind = MIR_EXPR_UNARY,
            .arg0_unary_op = MIR_TOK_AMP, .has_mutex_expr = true, .mutex_kind = MIR_EXPR_IDENT,
            .mutex_sym = 5U, .mutex_local = SC_LOCAL_NONE,
        });
        REQUIRE(f13_t.emit && f13_t.kind == MIR_LOCK_TAKE &&
                f13_r.emit && f13_r.kind == MIR_LOCK_RETURN);
        ++faults;

        /* Fault 14: Plain '=' misclassified as compound or local LHS triggering LOCK_GIVE */
        const struct MirLockStepsOut f14_eq = mir_lock_steps_plan((struct MirLockStepsIn){
            .expr_kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQ,
            .lhs_kind = MIR_EXPR_IDENT, .lhs_local = 1U,
        });
        const struct MirLockStepsOut f14_pe = mir_lock_steps_plan((struct MirLockStepsIn){
            .expr_kind = MIR_EXPR_BINARY, .op = MIR_TOK_PLUS_EQ,
            .lhs_kind = MIR_EXPR_IDENT, .lhs_local = SC_LOCAL_NONE,
        });
        REQUIRE(!f14_eq.is_compound_assign && !f14_eq.assign_needs_give &&
                f14_pe.is_compound_assign && f14_pe.assign_needs_give && f14_pe.compound_pre_need_ident);
        ++faults;

        /* Fault 15: mir_place_conflicts_core ignoring overlap_at */
        const struct MirPlaceCore pa15 = { .local = 0U, .fields = { 1U, 2U }, .field_depth = 2U, .overlap_at = 2U };
        const struct MirPlaceCore pb15 = { .local = 0U, .fields = { 1U, 9U }, .field_depth = 2U, .overlap_at = 0U };
        const struct MirPlaceCore pc15 = { .local = 0U, .fields = { 1U, 2U }, .field_depth = 2U, .overlap_at = 0U };
        REQUIRE(mir_place_conflicts_core(pa15, pb15) && !mir_place_conflicts_core(pc15, pb15));
        ++faults;

        /* Fault 16: mir_loan_object_core dropping earlier bit */
        REQUIRE(mir_loan_object_core(3U, false) == 7U && mir_loan_object_core(3U, true) == 8U);
        ++faults;
    }

    *out = (LowerCounts){
        .families = families,
        .comparisons = comparisons,
        .faults = faults,
        .queries = qc,
    };
}
