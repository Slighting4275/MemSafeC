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

static void q_root_var(FILE *q, FILE *a, const struct MirRewriteNode *nodes,
                       size_t ncount, uint32_t start, size_t *qc) {
    REQUIRE(ncount <= 128U);
    const uint32_t r = mir_root_variable_idx(
        (sc_slice_c_struct_MirRewriteNode){ .ptr = nodes, .len = ncount }, start);
    fprintf(q, "r %zu %" PRIu32, ncount, start);
    for (size_t i = 0U; i < ncount; ++i) {
        fprintf(q, " %u %" PRIu32 " %" PRIu32,
                (unsigned)nodes[i].kind, nodes[i].ident_sym, nodes[i].place_base_idx);
    }
    fputc('\n', q);
    fprintf(a, "%" PRIu32 "\n", r);
    ++*qc;
}

static void q_may_rewrite(FILE *q, FILE *a, const struct MirRewriteNode *nodes, size_t ncount,
                          const struct MirRewriteArg *args, size_t acount,
                          uint32_t root, uint32_t target, bool whole, size_t *qc) {
    REQUIRE(ncount <= 128U && acount <= 128U);
    uint32_t wl[128] = {};
    uint8_t vis[128] = {};
    const bool r = mir_may_rewrite_worklist(
        (sc_slice_c_struct_MirRewriteNode){ .ptr = nodes, .len = ncount },
        (sc_slice_c_struct_MirRewriteArg){ .ptr = args, .len = acount },
        root, target, whole,
        (sc_slice_uint32_t){ .ptr = wl, .len = ncount },
        (sc_slice_uint8_t){ .ptr = vis, .len = ncount });
    fprintf(q, "m %zu %zu %" PRIu32 " %" PRIu32 " %u",
            ncount, acount, root, target, whole ? 1U : 0U);
    for (size_t i = 0U; i < ncount; ++i) {
        fprintf(q, " %u %u %" PRIu32 " %u %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32,
                (unsigned)nodes[i].kind, (unsigned)nodes[i].op, nodes[i].ident_sym,
                nodes[i].amp_inner_const ? 1U : 0U, nodes[i].place_base_idx,
                nodes[i].child_start, nodes[i].child_count, nodes[i].aux_idx);
    }
    for (size_t i = 0U; i < acount; ++i) {
        fprintf(q, " %" PRIu32 " %u %u", args[i].node_idx,
                args[i].is_mut_borrow ? 1U : 0U, args[i].is_shared_borrow ? 1U : 0U);
    }
    fputc('\n', q);
    fprintf(a, "%u\n", r ? 1U : 0U);
    ++*qc;
}

static void q_selected_owner(FILE *q, FILE *a, const struct MirOwnerNode *nodes,
                             size_t ncount, uint32_t root, size_t *qc) {
    REQUIRE(ncount <= 128U);
    uint32_t stack[128] = {};
    const uint32_t r = mir_selected_owner_idx(
        (sc_slice_c_struct_MirOwnerNode){ .ptr = nodes, .len = ncount },
        root, (sc_slice_uint32_t){ .ptr = stack, .len = ncount });
    fprintf(q, "o %zu %" PRIu32, ncount, root);
    for (size_t i = 0U; i < ncount; ++i) {
        fprintf(q, " %u %u %" PRIu32 " %" PRIu32, (unsigned)nodes[i].kind,
                nodes[i].has_temporary ? 1U : 0U, nodes[i].first_idx, nodes[i].second_idx);
    }
    fputc('\n', q);
    fprintf(a, "%" PRIu32 "\n", r);
    ++*qc;
}

static void q_keep_owner(FILE *q, FILE *a, uint32_t loc, bool ht, bool io, bool hp, size_t *qc) {
    fprintf(q, "k %" PRIu32 " %u %u %u\n", loc, ht ? 1U : 0U, io ? 1U : 0U, hp ? 1U : 0U);
    fprintf(a, "%u\n", mir_keep_owner_ok(loc, ht, io, hp) ? 1U : 0U);
    ++*qc;
}

static void q_drop_beside(FILE *q, FILE *a, const struct MirDropLevel *levels, size_t lcount,
                          const struct MirDropField *fields, size_t fcount, size_t *qc) {
    REQUIRE(lcount <= 16U && fcount <= 128U);
    struct MirDropStep steps[128] = {};
    const size_t n = mir_drop_beside_plan(
        (sc_slice_c_struct_MirDropLevel){ .ptr = levels, .len = lcount },
        (sc_slice_c_struct_MirDropField){ .ptr = fields, .len = fcount },
        (sc_slice_struct_MirDropStep){ .ptr = steps, .len = fcount });
    fprintf(q, "d %zu %zu", lcount, fcount);
    for (size_t i = 0U; i < lcount; ++i) {
        fprintf(q, " %" PRIu32 " %" PRIu32 " %" PRIu32,
                levels[i].field_start, levels[i].field_count, levels[i].moved_sym);
    }
    for (size_t i = 0U; i < fcount; ++i) {
        fprintf(q, " %" PRIu32 " %u", fields[i].name_sym, fields[i].is_owned ? 1U : 0U);
    }
    fputc('\n', q);
    fprintf(a, "%zu", n);
    for (size_t i = 0U; i < n; ++i) {
        fprintf(a, " %u:%" PRIu32 ":%" PRIu32,
                (unsigned)steps[i].level, steps[i].field_idx, steps[i].flat_idx);
    }
    fputc('\n', a);
    ++*qc;
}

static void q_place_select(FILE *q, FILE *a, const struct MirSelectNode *nodes,
                           size_t ncount, uint32_t start, size_t *qc) {
    REQUIRE(ncount <= 128U);
    const uint32_t r = mir_place_select_idx(
        (sc_slice_c_struct_MirSelectNode){ .ptr = nodes, .len = ncount }, start);
    fprintf(q, "p %zu %" PRIu32, ncount, start);
    for (size_t i = 0U; i < ncount; ++i) {
        fprintf(q, " %u %u %u %u %" PRIu32 " %" PRIu32 " %" PRIu32,
                (unsigned)nodes[i].kind, nodes[i].is_arrow ? 1U : 0U,
                (unsigned)nodes[i].expr_ty_kind, (unsigned)nodes[i].base_ty_kind,
                nodes[i].base_idx, nodes[i].then_idx, nodes[i].else_idx);
    }
    fputc('\n', q);
    fprintf(a, "%" PRIu32 "\n", r);
    ++*qc;
}

static void q_collect_selects(FILE *q, FILE *a, const struct MirSelectNode *nodes,
                              size_t ncount, uint32_t root, size_t *qc) {
    REQUIRE(ncount <= 128U);
    uint32_t wl[128] = {};
    uint32_t sel[128] = {};
    const size_t n = mir_collect_selects_plan(
        (sc_slice_c_struct_MirSelectNode){ .ptr = nodes, .len = ncount },
        root,
        (sc_slice_uint32_t){ .ptr = wl, .len = ncount },
        (sc_slice_uint32_t){ .ptr = sel, .len = ncount });
    fprintf(q, "c %zu %" PRIu32, ncount, root);
    for (size_t i = 0U; i < ncount; ++i) {
        fprintf(q, " %u %u %u %u %" PRIu32 " %" PRIu32 " %" PRIu32,
                (unsigned)nodes[i].kind, nodes[i].is_arrow ? 1U : 0U,
                (unsigned)nodes[i].expr_ty_kind, (unsigned)nodes[i].base_ty_kind,
                nodes[i].base_idx, nodes[i].then_idx, nodes[i].else_idx);
    }
    fputc('\n', q);
    fprintf(a, "%zu", n);
    for (size_t i = 0U; i < n; ++i) fprintf(a, " %" PRIu32, sel[i]);
    fputc('\n', a);
    ++*qc;
}

static void q_borrow_selected(FILE *q, FILE *a, const struct MirBorrowBlockDesc *blks, size_t bcount,
                              const struct MirBorrowStmtDesc *stmts, size_t scount,
                              uint32_t res_loc, uint32_t loc_cnt,
                              struct MirSpanCore ts, struct MirSpanCore es, size_t *qc) {
    REQUIRE(bcount <= 128U && scount <= 128U);
    struct MirBorrowEmitPlan emits[128] = {};
    const size_t n = mir_borrow_selected_plan(
        (sc_slice_c_struct_MirBorrowBlockDesc){ .ptr = blks, .len = bcount },
        (sc_slice_c_struct_MirBorrowStmtDesc){ .ptr = stmts, .len = scount },
        res_loc, loc_cnt, ts, es,
        (sc_slice_struct_MirBorrowEmitPlan){ .ptr = emits, .len = bcount });
    fprintf(q, "b %zu %zu %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32,
            bcount, scount, res_loc, loc_cnt,
            ts.file_id, ts.offset, ts.len, es.file_id, es.offset, es.len);
    for (size_t i = 0U; i < bcount; ++i) {
        fprintf(q, " %" PRIu32 " %" PRIu32 " %" PRIu32,
                blks[i].block_id, blks[i].stmt_start, blks[i].stmt_count);
    }
    for (size_t i = 0U; i < scount; ++i) {
        fprintf(q, " %u %" PRIu32 " %" PRIu32 " %u %u %" PRIu32 " %" PRIu32 " %" PRIu32,
                stmts[i].is_ref_address ? 1U : 0U, stmts[i].dst_local, stmts[i].src_local,
                stmts[i].src_has_deref ? 1U : 0U, stmts[i].src_has_index ? 1U : 0U,
                stmts[i].span.file_id, stmts[i].span.offset, stmts[i].span.len);
    }
    fputc('\n', q);
    fprintf(a, "%zu", n);
    for (size_t i = 0U; i < n; ++i) {
        fprintf(a, " %" PRIu32 ":%" PRIu32 ":%u%u%u%u",
                emits[i].block_id, emits[i].storage_local,
                emits[i].storage_has_deref ? 1U : 0U, emits[i].storage_has_index ? 1U : 0U,
                emits[i].known_arm ? 1U : 0U, emits[i].is_then ? 1U : 0U);
    }
    fputc('\n', a);
    ++*qc;
}

static void q_hold_owners(FILE *q, FILE *a, const struct MirHoldOwnerCand *cands,
                          size_t ccount, size_t *qc) {
    REQUIRE(ccount <= 64U);
    uint32_t out_idx[64] = {};
    const size_t n = mir_hold_owners_plan(
        (sc_slice_c_struct_MirHoldOwnerCand){ .ptr = cands, .len = ccount },
        (sc_slice_uint32_t){ .ptr = out_idx, .len = ccount });
    fprintf(q, "h %zu", ccount);
    for (size_t i = 0U; i < ccount; ++i) {
        fprintf(q, " %u %u %u %u", (unsigned)cands[i].ty_kind,
                cands[i].is_owned ? 1U : 0U, cands[i].value_may_rewrite ? 1U : 0U,
                cands[i].place_extracted ? 1U : 0U);
    }
    fputc('\n', q);
    fprintf(a, "%zu", n);
    for (size_t i = 0U; i < n; ++i) fprintf(a, " %" PRIu32, out_idx[i]);
    fputc('\n', a);
    ++*qc;
}

static void q_finish_value(FILE *q, FILE *a, bool retarget, bool rhs_rew,
                           const struct MirFinishMemberCand *chain, size_t ccount, size_t *qc) {
    REQUIRE(ccount <= 64U);
    uint32_t checks[64] = {};
    const struct MirFinishValueOut r = mir_finish_value_plan(
        retarget, rhs_rew,
        (sc_slice_c_struct_MirFinishMemberCand){ .ptr = chain, .len = ccount },
        (sc_slice_uint32_t){ .ptr = checks, .len = ccount });
    fprintf(q, "f %u %u %zu", retarget ? 1U : 0U, rhs_rew ? 1U : 0U, ccount);
    for (size_t i = 0U; i < ccount; ++i) {
        fprintf(q, " %u %u", (unsigned)chain[i].kind, chain[i].rhs_may_rewrite_root ? 1U : 0U);
    }
    fputc('\n', q);
    fprintf(a, "%u %u %zu", r.retarget ? 1U : 0U, r.skip_variant_checks ? 1U : 0U, r.check_count);
    for (size_t i = 0U; i < r.check_count; ++i) fprintf(a, " %" PRIu32, checks[i]);
    fputc('\n', a);
    ++*qc;
}

static void q_check_evaluated(FILE *q, FILE *a, struct MirCheckEvalIn in, size_t *qc) {
    const struct MirCheckEvalOut r = mir_check_evaluated_plan(in);
    fprintf(q, "e %u %u %u %u %u %u\n", (unsigned)in.expr_kind, (unsigned)in.base_ty_kind,
            in.index_has_effects ? 1U : 0U, in.base_place_extracted ? 1U : 0U,
            in.has_select ? 1U : 0U, in.select_place_extracted ? 1U : 0U);
    fprintf(a, "%u %u\n", r.emit_read_place ? 1U : 0U, (unsigned)r.select_emit);
    ++*qc;
}

static void q_expr_entry(FILE *q, FILE *a, struct MirLowerExprEntryIn in, size_t *qc) {
    const struct MirLowerExprEntryOut r = mir_lower_expr_entry_plan(in);
    fprintf(q, "n %u %u %u %u %u %u %u %u %u %u %u %u\n",
            in.is_value ? 1U : 0U, in.outer_retarget ? 1U : 0U,
            (unsigned)in.outer_expr_kind, (unsigned)in.outer_op,
            (unsigned)in.expr_kind, (unsigned)in.op, (unsigned)in.lhs_kind,
            in.call_through_pointer ? 1U : 0U, in.has_overwrite ? 1U : 0U,
            in.lhs_has_select ? 1U : 0U, in.lhs_has_effects ? 1U : 0U,
            in.assign_value_first ? 1U : 0U);
    fprintf(a, "%u%u%u %u %u%u%u\n",
            r.hold_outer_owners ? 1U : 0U, r.lock_need_outer_lhs ? 1U : 0U,
            r.lock_need_self_lhs ? 1U : 0U, (unsigned)r.mode,
            r.set_assign ? 1U : 0U, r.assign_retarget ? 1U : 0U, r.expect_lhs_mut ? 1U : 0U);
    ++*qc;
}

static void q_expr_exit(FILE *q, FILE *a, struct MirLowerExprExitIn in, size_t *qc) {
    const struct MirLowerExprExitOut r = mir_lower_expr_exit_plan(in);
    fprintf(q, "x %u %u %u %u %u %" PRIu32 " %u %u %u %u %" PRIu32 "\n",
            (unsigned)in.expr_kind, (unsigned)in.op, in.has_type ? 1U : 0U,
            (unsigned)in.ty_kind, in.is_callee ? 1U : 0U, in.result_local,
            in.is_value ? 1U : 0U, in.assign_retarget ? 1U : 0U,
            in.lhs_contains_ref ? 1U : 0U, in.index_has_crt_argc ? 1U : 0U,
            in.expr_depth_after);
    fprintf(a, "%u%u%u%u%u%u%u\n",
            r.borrow_selected ? 1U : 0U, r.emit_callee_null_check ? 1U : 0U,
            r.finish_outer_value ? 1U : 0U, r.emit_retarget_ref_store ? 1U : 0U,
            r.clear_selects ? 1U : 0U, r.emit_argv_ref_addr ? 1U : 0U, r.end_full_expr ? 1U : 0U);
    ++*qc;
}

static void q_plan_tu(FILE *q, FILE *a, const struct MirDeclDesc *decls, size_t dcount, size_t *qc) {
    REQUIRE(dcount <= 128U);
    struct MirFuncPlanOut plans[128] = {};
    const struct MirTuPlanSummary s = mir_plan_tu_funcs(
        (sc_slice_c_struct_MirDeclDesc){ .ptr = decls, .len = dcount },
        (sc_slice_struct_MirFuncPlanOut){ .ptr = plans, .len = dcount });
    fprintf(q, "t %zu", dcount);
    for (size_t i = 0U; i < dcount; ++i) {
        fprintf(q, " %u %u %u %u %u %" PRIu32, (unsigned)decls[i].kind,
                decls[i].has_body ? 1U : 0U, decls[i].is_static ? 1U : 0U,
                decls[i].is_main_name ? 1U : 0U, decls[i].sig_address_taken ? 1U : 0U,
                decls[i].emitted_name);
    }
    fputc('\n', q);
    fprintf(a, "%zu %u", s.func_count, s.is_complete ? 1U : 0U);
    for (size_t i = 0U; i < s.func_count; ++i) {
        fprintf(a, " %" PRIu32 ":%" PRIu32 ":%u",
                plans[i].decl_index, plans[i].emitted_name, plans[i].address_taken ? 1U : 0U);
    }
    fputc('\n', a);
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
            /* Stage 18b Rank #1 + #4: sc_may_rewrite (mut/shared call, _Take, nested calls),
             * sc_hold_owners, sc_finish_value (retarget + tagged-union variant re-check) */
            { "int read_ro(const int *p) { return *p; }\n"
              "int bump(int *p) { *p += 1; return *p; }\n"
              "int use_node(int *_Owned _Nullable *pp) { int *_Owned _Nullable t = _Take(*pp); *pp = t; return 1; }\n"
              "struct Box { int v; int *_Owned p; };\n"
              "int f(struct Box *_Owned b, int *_Owned _Nullable slot, int k) {\n"
              "  b->v = read_ro(&b->v) + (k ? 1 : 2);\n"
              "  b->v += read_ro(&b->v) + bump(&k);\n"
              "  *b->p = use_node(&slot) + read_ro(&b->v);\n"
              "  return b->v;\n"
              "}\n", true, nullptr },
            /* Stage 18b Rank #2: sc_selected_owner, sc_keep_owner, sc_drop_beside (multi-level) */
            { "struct Leaf { int *_Owned a; int *_Owned b; int c; };\n"
              "struct Mid { int *_Owned m0; struct Leaf leaf; int *_Owned m1; };\n"
              "struct Outer { int *_Owned o0; struct Mid mid; int *_Owned o1; };\n"
              "struct Outer mk(int *_Owned p0, int *_Owned p1, int *_Owned p2, int *_Owned p3, int *_Owned p4, int *_Owned p5) {\n"
              "  return (struct Outer){ .o0 = p0, .mid = { .m0 = p1, .leaf = { .a = p2, .b = p3, .c = 7 }, .m1 = p4 }, .o1 = p5 };\n"
              "}\n"
              "int *_Owned mk1(int *_Owned x) { return x; }\n"
              "int f(int k, int *_Owned p0, int *_Owned p1, int *_Owned p2, int *_Owned p3, int *_Owned p4, int *_Owned p5) {\n"
              "  int *_Owned moved = mk(p0, p1, p2, p3, p4, p5).mid.leaf.b;\n"
              "  int *_Owned _Nullable sel = k ? mk1(moved) : nullptr;\n"
              "  if (sel != nullptr) return *sel;\n"
              "  return 0;\n"
              "}\n", true, nullptr },
            /* Stage 18b Rank #3 + #4: nested ternary array selects, mut/shared borrows,
             * effectful index check_evaluated, subslice copy_borrow */
            { "size_t step(size_t *i) { *i += 1; return 0; }\n"
              "int take_mut(int *p) { *p = 9; return *p; }\n"
              "int f(int k1, int k2, int k3, int a[3], int b[3], int c[3], int d[3]) {\n"
              "  size_t i = 0;\n"
              "  int v1 = (k1 ? (k2 ? a : b) : (k3 ? c : d))[step(&i)];\n"
              "  int[_Slice] s1 = (k1 ? (k2 ? a : b) : c)[0..2];\n"
              "  int v1b = s1[0];\n"
              "  (k1 ? a : b)[0] = 5;\n"
              "  int v2 = take_mut(k1 ? (k2 ? a : b) : c);\n"
              "  return v1 + v1b + v2;\n"
              "}\n", true, nullptr },
            /* Stage 18b Rank #5 + #6: indirect call callee null check, argv slice ref addr,
             * retarget ref store, forward decl address_taken, static main vs main */
            { "int target_fn(int x);\n"
              "int use_fp(int (*fp)(int), int v) { return fp(v); }\n"
              "int target_fn(int x) { return x + 1; }\n"
              "static int helper_addr(void) { int (*fp)(int) = target_fn; return use_fp(fp, 3); }\n"
              "int main(int argc, char *argv[]) {\n"
              "  int n = helper_addr();\n"
              "  if (argc > 0) { const uint8_t[_Slice] arg0 = sc_bytes(argv[0]); n += (int)arg0.len; }\n"
              "  return n;\n"
              "}\n", true, nullptr },
            /* Stage 18b Rank #4/#5: tagged union retarget variant re-check */
            { "enum K { KA = 0, KB = 1 };\n"
              "[[sc::tagged_by(tag)]] struct U { enum K tag; union { [[sc::when(KA)]] int a; [[sc::when(KB)]] int b; }; };\n"
              "int mutate_u(struct U *u) { *u = (struct U){ .tag = KB, .b = 4 }; return 1; }\n"
              "int f(struct U u) {\n"
              "  if (u.tag == KA) { u.a = mutate_u(&u); return u.a; }\n"
              "  return 0;\n"
              "}\n", true, nullptr },
        };
        for (size_t i = 0U; i < sizeof PROGS / sizeof *PROGS; ++i) {
            compare_lower_source(PROGS[i].src, PROGS[i].ok, PROGS[i].code, &comparisons);
        }

        /* Heap-fallback differential case A: >64-node expression tree in sc_may_rewrite */
        {
            char *big_expr = nullptr;
            size_t big_len = 0U;
            FILE *mf = open_memstream(&big_expr, &big_len);
            REQUIRE(mf != nullptr);
            fprintf(mf, "int id(const int *p) { return *p; }\n"
                        "int f(int *_Owned p, int x) {\n"
                        "  *p = ");
            for (int k = 0; k < 40; ++k) fprintf(mf, "id(&x) + ");
            fprintf(mf, "x;\n  return *p;\n}\n");
            REQUIRE(fclose(mf) == 0);
            compare_lower_source(big_expr, true, nullptr, &comparisons);
            free(big_expr);
        }

        /* Heap-fallback differential case B: >64-owned-field struct for sc_drop_beside */
        {
            char *big_drop = nullptr;
            size_t big_len = 0U;
            FILE *mf = open_memstream(&big_drop, &big_len);
            REQUIRE(mf != nullptr);
            fprintf(mf, "struct Wide {");
            for (int k = 0; k < 70; ++k) fprintf(mf, " int *_Owned _Nullable f%d;", k);
            fprintf(mf, " };\n"
                        "struct Wide mk_wide(int *_Owned p) { return (struct Wide){ .f35 = p }; }\n"
                        "int f(int *_Owned p) { int *_Owned _Nullable q = mk_wide(p).f35; if (q != nullptr) return *q; return 0; }\n");
            REQUIRE(fclose(mf) == 0);
            compare_lower_source(big_drop, true, nullptr, &comparisons);
            free(big_drop);
        }

        /* Heap-fallback differential case C: >64-decl TU for sc_lower_to_mir (mir_plan_tu_funcs) */
        {
            char *big_tu = nullptr;
            size_t big_len = 0U;
            FILE *mf = open_memstream(&big_tu, &big_len);
            REQUIRE(mf != nullptr);
            for (int k = 0; k < 40; ++k) fprintf(mf, "int fn_%d(int x);\n", k);
            for (int k = 0; k < 40; ++k) fprintf(mf, "int fn_%d(int x) { return x + %d; }\n", k, k);
            fprintf(mf, "static int main_helper(void) { int (*fp)(int) = fn_12; return fp(3); }\n"
                        "int main(void) { return main_helper() + fn_39(1); }\n");
            REQUIRE(fclose(mf) == 0);
            compare_lower_source(big_tu, true, nullptr, &comparisons);
            free(big_tu);
        }
    }

    /* =====================================================================
     * Family 10: Rank #1 — mir_root_variable_idx & mir_may_rewrite_worklist
     * ===================================================================== */
    ++families;
    {
        /* 10a. mir_root_variable_idx: ident, deep chain, missing root, cycle guard, OOR start */
        const struct MirRewriteNode rnodes[5] = {
            { .kind = MIR_EXPR_MEMBER, .place_base_idx = 1U },
            { .kind = MIR_EXPR_INDEX, .place_base_idx = 2U },
            { .kind = MIR_EXPR_UNARY, .place_base_idx = 3U },
            { .kind = MIR_EXPR_IDENT, .ident_sym = 77U, .place_base_idx = SC_LOCAL_NONE },
            { .kind = MIR_EXPR_INT, .place_base_idx = SC_LOCAL_NONE },
        };
        REQUIRE(mir_root_variable_idx((sc_slice_c_struct_MirRewriteNode){ .ptr = rnodes, .len = 5U }, 0U) == 3U);
        REQUIRE(mir_root_variable_idx((sc_slice_c_struct_MirRewriteNode){ .ptr = rnodes, .len = 5U }, 3U) == 3U);
        REQUIRE(mir_root_variable_idx((sc_slice_c_struct_MirRewriteNode){ .ptr = rnodes, .len = 5U }, 4U) == SC_LOCAL_NONE);
        REQUIRE(mir_root_variable_idx((sc_slice_c_struct_MirRewriteNode){ .ptr = rnodes, .len = 5U }, 99U) == SC_LOCAL_NONE);
        q_root_var(queries, answers, rnodes, 5U, 0U, &qc);
        q_root_var(queries, answers, rnodes, 5U, 3U, &qc);
        q_root_var(queries, answers, rnodes, 5U, 4U, &qc);
        q_root_var(queries, answers, rnodes, 5U, 99U, &qc);

        const struct MirRewriteNode cyc[2] = {
            { .kind = MIR_EXPR_MEMBER, .place_base_idx = 1U },
            { .kind = MIR_EXPR_MEMBER, .place_base_idx = 0U },
        };
        REQUIRE(mir_root_variable_idx((sc_slice_c_struct_MirRewriteNode){ .ptr = cyc, .len = 2U }, 0U) == SC_LOCAL_NONE);
        q_root_var(queries, answers, cyc, 2U, 0U, &qc);

        /* 10b. mir_may_rewrite_worklist:
         * call(mut_borrow(&x), shared_borrow(&y)) where callee is ident */
        const struct MirRewriteNode wnodes[7] = {
            /* 0: CALL (args 0..2, callee = 6) */
            { .kind = MIR_EXPR_CALL, .op = MIR_TOK_EOF, .place_base_idx = SC_LOCAL_NONE,
              .child_start = 0U, .child_count = 2U, .aux_idx = 6U },
            /* 1: member x.f (arg 0, mut borrow) */
            { .kind = MIR_EXPR_MEMBER, .op = MIR_TOK_EOF, .place_base_idx = 2U,
              .child_start = 2U, .child_count = 1U, .aux_idx = SC_LOCAL_NONE },
            /* 2: ident x (sym 10) */
            { .kind = MIR_EXPR_IDENT, .op = MIR_TOK_EOF, .ident_sym = 10U,
              .place_base_idx = SC_LOCAL_NONE, .aux_idx = SC_LOCAL_NONE },
            /* 3: &y (arg 1, shared borrow -> skips &y and visits y!) */
            { .kind = MIR_EXPR_UNARY, .op = MIR_TOK_AMP, .amp_inner_const = false,
              .place_base_idx = SC_LOCAL_NONE, .child_start = 3U, .child_count = 1U, .aux_idx = 4U },
            /* 4: ident y (sym 20) */
            { .kind = MIR_EXPR_IDENT, .op = MIR_TOK_EOF, .ident_sym = 20U,
              .place_base_idx = SC_LOCAL_NONE, .aux_idx = SC_LOCAL_NONE },
            /* 5: _Take(z) (sym 30) */
            { .kind = MIR_EXPR_TAKE, .op = MIR_TOK_EOF, .place_base_idx = SC_LOCAL_NONE,
              .child_start = 4U, .child_count = 1U, .aux_idx = 6U },
            /* 6: ident z (sym 30) */
            { .kind = MIR_EXPR_IDENT, .op = MIR_TOK_EOF, .ident_sym = 30U,
              .place_base_idx = SC_LOCAL_NONE, .aux_idx = SC_LOCAL_NONE },
        };
        const struct MirRewriteArg wargs[5] = {
            { .node_idx = 1U, .is_mut_borrow = true, .is_shared_borrow = false },
            { .node_idx = 3U, .is_mut_borrow = false, .is_shared_borrow = true },
            { .node_idx = 2U },
            { .node_idx = 4U },
            { .node_idx = 6U },
        };
        uint32_t wl7[7] = {};
        uint8_t vis7[7] = {};
        /* mut borrow rewrites sym 10 when whole == false, NOT when whole == true */
        REQUIRE(mir_may_rewrite_worklist(
            (sc_slice_c_struct_MirRewriteNode){ .ptr = wnodes, .len = 7U },
            (sc_slice_c_struct_MirRewriteArg){ .ptr = wargs, .len = 5U },
            0U, 10U, false, (sc_slice_uint32_t){ .ptr = wl7, .len = 7U },
            (sc_slice_uint8_t){ .ptr = vis7, .len = 7U }));
        REQUIRE(!mir_may_rewrite_worklist(
            (sc_slice_c_struct_MirRewriteNode){ .ptr = wnodes, .len = 7U },
            (sc_slice_c_struct_MirRewriteArg){ .ptr = wargs, .len = 5U },
            0U, 10U, true, (sc_slice_uint32_t){ .ptr = wl7, .len = 7U },
            (sc_slice_uint8_t){ .ptr = vis7, .len = 7U }));
        /* shared borrow skips &y so sym 20 is NOT rewritten */
        REQUIRE(!mir_may_rewrite_worklist(
            (sc_slice_c_struct_MirRewriteNode){ .ptr = wnodes, .len = 7U },
            (sc_slice_c_struct_MirRewriteArg){ .ptr = wargs, .len = 5U },
            0U, 20U, false, (sc_slice_uint32_t){ .ptr = wl7, .len = 7U },
            (sc_slice_uint8_t){ .ptr = vis7, .len = 7U }));
        /* Direct &y (root 3) DOES rewrite sym 20; _Take(z) (root 5) rewrites sym 30 */
        REQUIRE(mir_may_rewrite_worklist(
            (sc_slice_c_struct_MirRewriteNode){ .ptr = wnodes, .len = 7U },
            (sc_slice_c_struct_MirRewriteArg){ .ptr = wargs, .len = 5U },
            3U, 20U, true, (sc_slice_uint32_t){ .ptr = wl7, .len = 7U },
            (sc_slice_uint8_t){ .ptr = vis7, .len = 7U }));
        REQUIRE(mir_may_rewrite_worklist(
            (sc_slice_c_struct_MirRewriteNode){ .ptr = wnodes, .len = 7U },
            (sc_slice_c_struct_MirRewriteArg){ .ptr = wargs, .len = 5U },
            5U, 30U, true, (sc_slice_uint32_t){ .ptr = wl7, .len = 7U },
            (sc_slice_uint8_t){ .ptr = vis7, .len = 7U }));
        q_may_rewrite(queries, answers, wnodes, 7U, wargs, 5U, 0U, 10U, false, &qc);
        q_may_rewrite(queries, answers, wnodes, 7U, wargs, 5U, 0U, 10U, true, &qc);
        q_may_rewrite(queries, answers, wnodes, 7U, wargs, 5U, 0U, 20U, false, &qc);
        q_may_rewrite(queries, answers, wnodes, 7U, wargs, 5U, 3U, 20U, true, &qc);
        q_may_rewrite(queries, answers, wnodes, 7U, wargs, 5U, 5U, 30U, true, &qc);

        /* Deep 80-node chain ending in assignment to sym 55 */
        struct MirRewriteNode deep_n[80] = {};
        struct MirRewriteArg deep_a[80] = {};
        for (uint32_t i = 0U; i < 78U; ++i) {
            deep_n[i] = (struct MirRewriteNode){
                .kind = MIR_EXPR_UNARY, .op = MIR_TOK_EOF, .place_base_idx = SC_LOCAL_NONE,
                .child_start = i, .child_count = 1U, .aux_idx = i + 1U,
            };
            deep_a[i] = (struct MirRewriteArg){ .node_idx = i + 1U };
        }
        deep_n[78] = (struct MirRewriteNode){
            .kind = MIR_EXPR_BINARY, .op = MIR_TOK_PLUS_EQ, .place_base_idx = SC_LOCAL_NONE,
            .child_start = 78U, .child_count = 1U, .aux_idx = 79U,
        };
        deep_a[78] = (struct MirRewriteArg){ .node_idx = 79U };
        deep_n[79] = (struct MirRewriteNode){
            .kind = MIR_EXPR_IDENT, .ident_sym = 55U, .place_base_idx = SC_LOCAL_NONE, .aux_idx = SC_LOCAL_NONE,
        };
        q_may_rewrite(queries, answers, deep_n, 80U, deep_a, 79U, 0U, 55U, true, &qc);
        q_may_rewrite(queries, answers, deep_n, 80U, deep_a, 79U, 0U, 56U, false, &qc);
        comparisons += 12U;
    }

    /* =====================================================================
     * Family 11: Rank #2 — mir_selected_owner_idx, mir_keep_owner_ok, mir_drop_beside_plan
     * ===================================================================== */
    ++families;
    {
        /* 11a. mir_selected_owner_idx: cast + ternary (then wins over else), else fallback, none */
        const struct MirOwnerNode onodes[6] = {
            { .kind = MIR_EXPR_CAST, .has_temporary = false, .first_idx = 1U, .second_idx = SC_LOCAL_NONE },
            { .kind = MIR_EXPR_TERNARY, .has_temporary = false, .first_idx = 2U, .second_idx = 4U },
            { .kind = MIR_EXPR_BIT_CAST, .has_temporary = false, .first_idx = 3U, .second_idx = SC_LOCAL_NONE },
            { .kind = MIR_EXPR_CALL, .has_temporary = true, .first_idx = SC_LOCAL_NONE, .second_idx = SC_LOCAL_NONE },
            { .kind = MIR_EXPR_TERNARY, .has_temporary = false, .first_idx = 5U, .second_idx = SC_LOCAL_NONE },
            { .kind = MIR_EXPR_CALL, .has_temporary = true, .first_idx = SC_LOCAL_NONE, .second_idx = SC_LOCAL_NONE },
        };
        uint32_t ostk[6] = {};
        REQUIRE(mir_selected_owner_idx((sc_slice_c_struct_MirOwnerNode){ .ptr = onodes, .len = 6U },
                                       0U, (sc_slice_uint32_t){ .ptr = ostk, .len = 6U }) == 3U);
        REQUIRE(mir_selected_owner_idx((sc_slice_c_struct_MirOwnerNode){ .ptr = onodes, .len = 6U },
                                       4U, (sc_slice_uint32_t){ .ptr = ostk, .len = 6U }) == 5U);
        q_selected_owner(queries, answers, onodes, 6U, 0U, &qc);
        q_selected_owner(queries, answers, onodes, 6U, 4U, &qc);

        struct MirOwnerNode onodes2[6];
        memcpy(onodes2, onodes, sizeof onodes2);
        onodes2[3].has_temporary = false; /* now falls through to else -> 5 */
        REQUIRE(mir_selected_owner_idx((sc_slice_c_struct_MirOwnerNode){ .ptr = onodes2, .len = 6U },
                                       0U, (sc_slice_uint32_t){ .ptr = ostk, .len = 6U }) == 5U);
        q_selected_owner(queries, answers, onodes2, 6U, 0U, &qc);
        onodes2[5].has_temporary = false; /* none */
        REQUIRE(mir_selected_owner_idx((sc_slice_c_struct_MirOwnerNode){ .ptr = onodes2, .len = 6U },
                                       0U, (sc_slice_uint32_t){ .ptr = ostk, .len = 6U }) == SC_LOCAL_NONE);
        q_selected_owner(queries, answers, onodes2, 6U, 0U, &qc);

        /* 11b. mir_keep_owner_ok truth table */
        for (unsigned m = 0U; m < 16U; ++m) {
            const uint32_t loc = (m & 1U) ? 2U : SC_LOCAL_NONE;
            const bool ht = (m & 2U) != 0U;
            const bool io = (m & 4U) != 0U;
            const bool hp = (m & 8U) != 0U;
            REQUIRE(mir_keep_owner_ok(loc, ht, io, hp) == (m == 15U));
            q_keep_owner(queries, answers, loc, ht, io, hp, &qc);
            ++comparisons;
        }

        /* 11c. mir_drop_beside_plan: 2-level nested struct reverse order + non-owned skipped */
        const struct MirDropLevel dlvl[2] = {
            { .field_start = 0U, .field_count = 4U, .moved_sym = 11U },
            { .field_start = 4U, .field_count = 3U, .moved_sym = 21U },
        };
        const struct MirDropField dfld[7] = {
            { .name_sym = 10U, .is_owned = true },  /* lvl0 f0 */
            { .name_sym = 11U, .is_owned = true },  /* lvl0 f1 -> descend lvl1 */
            { .name_sym = 12U, .is_owned = false }, /* lvl0 f2 -> skip */
            { .name_sym = 13U, .is_owned = true },  /* lvl0 f3 */
            { .name_sym = 20U, .is_owned = true },  /* lvl1 f0 */
            { .name_sym = 21U, .is_owned = true },  /* lvl1 f1 -> moved leaf */
            { .name_sym = 22U, .is_owned = true },  /* lvl1 f2 */
        };
        struct MirDropStep dsteps[7] = {};
        const size_t dn = mir_drop_beside_plan(
            (sc_slice_c_struct_MirDropLevel){ .ptr = dlvl, .len = 2U },
            (sc_slice_c_struct_MirDropField){ .ptr = dfld, .len = 7U },
            (sc_slice_struct_MirDropStep){ .ptr = dsteps, .len = 7U });
        REQUIRE(dn == 4U &&
                dsteps[0].level == 0U && dsteps[0].field_idx == 3U && dsteps[0].flat_idx == 3U &&
                dsteps[1].level == 1U && dsteps[1].field_idx == 2U && dsteps[1].flat_idx == 6U &&
                dsteps[2].level == 1U && dsteps[2].field_idx == 0U && dsteps[2].flat_idx == 4U &&
                dsteps[3].level == 0U && dsteps[3].field_idx == 0U && dsteps[3].flat_idx == 0U);
        q_drop_beside(queries, answers, dlvl, 2U, dfld, 7U, &qc);
        comparisons += 5U;
    }

    /* =====================================================================
     * Family 12: Rank #3 — mir_place_select_idx, mir_collect_selects_plan, mir_borrow_selected_plan
     * ===================================================================== */
    ++families;
    {
        const struct MirSelectNode snodes[6] = {
            /* 0: member (non-arrow) of 1 */
            { .kind = MIR_EXPR_MEMBER, .is_arrow = false, .expr_ty_kind = MIR_TY_PRIM,
              .base_ty_kind = MIR_TY_STRUCT, .base_idx = 1U, .then_idx = SC_LOCAL_NONE, .else_idx = SC_LOCAL_NONE },
            /* 1: index on ARRAY of 2 */
            { .kind = MIR_EXPR_INDEX, .is_arrow = false, .expr_ty_kind = MIR_TY_STRUCT,
              .base_ty_kind = MIR_TY_ARRAY, .base_idx = 2U, .then_idx = SC_LOCAL_NONE, .else_idx = SC_LOCAL_NONE },
            /* 2: outer array ternary (then=3, else=4) */
            { .kind = MIR_EXPR_TERNARY, .expr_ty_kind = MIR_TY_ARRAY,
              .base_idx = SC_LOCAL_NONE, .then_idx = 3U, .else_idx = 4U },
            /* 3: inner array ternary (then=5, else=5) */
            { .kind = MIR_EXPR_TERNARY, .expr_ty_kind = MIR_TY_ARRAY,
              .base_idx = SC_LOCAL_NONE, .then_idx = 5U, .else_idx = 5U },
            /* 4: arrow member stops peeling */
            { .kind = MIR_EXPR_MEMBER, .is_arrow = true, .expr_ty_kind = MIR_TY_ARRAY,
              .base_idx = 3U, .then_idx = SC_LOCAL_NONE, .else_idx = SC_LOCAL_NONE },
            /* 5: ident */
            { .kind = MIR_EXPR_IDENT, .expr_ty_kind = MIR_TY_ARRAY,
              .base_idx = SC_LOCAL_NONE, .then_idx = SC_LOCAL_NONE, .else_idx = SC_LOCAL_NONE },
        };
        REQUIRE(mir_place_select_idx((sc_slice_c_struct_MirSelectNode){ .ptr = snodes, .len = 6U }, 0U) == 2U);
        REQUIRE(mir_place_select_idx((sc_slice_c_struct_MirSelectNode){ .ptr = snodes, .len = 6U }, 4U) == SC_LOCAL_NONE);
        q_place_select(queries, answers, snodes, 6U, 0U, &qc);
        q_place_select(queries, answers, snodes, 6U, 4U, &qc);

        uint32_t swl[6] = {};
        uint32_t ssel[6] = {};
        const size_t sn = mir_collect_selects_plan(
            (sc_slice_c_struct_MirSelectNode){ .ptr = snodes, .len = 6U }, 0U,
            (sc_slice_uint32_t){ .ptr = swl, .len = 6U },
            (sc_slice_uint32_t){ .ptr = ssel, .len = 6U });
        REQUIRE(sn == 2U && ssel[0] == 2U && ssel[1] == 3U);
        q_collect_selects(queries, answers, snodes, 6U, 0U, &qc);

        /* mir_borrow_selected_plan: last matching ref_address wins, unknown storage skipped,
         * known_arm true vs false when then_span == else_span */
        const struct MirBorrowBlockDesc bblks[3] = {
            { .block_id = 4U, .stmt_start = 0U, .stmt_count = 2U },
            { .block_id = 5U, .stmt_start = 2U, .stmt_count = 1U },
            { .block_id = 6U, .stmt_start = 3U, .stmt_count = 1U },
        };
        const struct MirSpanCore ts = { 1U, 100U, 3U };
        const struct MirSpanCore es = { 1U, 200U, 3U };
        const struct MirBorrowStmtDesc bstmts[4] = {
            { .is_ref_address = true, .dst_local = 7U, .src_local = 1U, .span = { 1U, 50U, 1U } },
            { .is_ref_address = true, .dst_local = 7U, .src_local = 2U, .src_has_deref = true, .span = ts },
            { .is_ref_address = true, .dst_local = 7U, .src_local = SC_STORAGE_UNKNOWN, .span = es },
            { .is_ref_address = true, .dst_local = 7U, .src_local = 3U, .src_has_index = true, .span = es },
        };
        struct MirBorrowEmitPlan bemits[3] = {};
        const size_t bn = mir_borrow_selected_plan(
            (sc_slice_c_struct_MirBorrowBlockDesc){ .ptr = bblks, .len = 3U },
            (sc_slice_c_struct_MirBorrowStmtDesc){ .ptr = bstmts, .len = 4U },
            7U, 10U, ts, es,
            (sc_slice_struct_MirBorrowEmitPlan){ .ptr = bemits, .len = 3U });
        REQUIRE(bn == 2U &&
                bemits[0].block_id == 4U && bemits[0].storage_local == 2U &&
                bemits[0].storage_has_deref && bemits[0].known_arm && bemits[0].is_then &&
                bemits[1].block_id == 6U && bemits[1].storage_local == 3U &&
                bemits[1].storage_has_index && bemits[1].known_arm && !bemits[1].is_then);
        q_borrow_selected(queries, answers, bblks, 3U, bstmts, 4U, 7U, 10U, ts, es, &qc);
        q_borrow_selected(queries, answers, bblks, 3U, bstmts, 4U, 7U, 10U, ts, ts, &qc);
        comparisons += 5U;
    }

    /* =====================================================================
     * Family 13: Rank #4 — mir_hold_owners_plan, mir_finish_value_plan, mir_check_evaluated_plan
     * ===================================================================== */
    ++families;
    {
        const struct MirHoldOwnerCand hcands[6] = {
            { .ty_kind = MIR_TY_PTR, .is_owned = true, .value_may_rewrite = true, .place_extracted = true },
            { .ty_kind = MIR_TY_STRUCT, .is_owned = true, .value_may_rewrite = true, .place_extracted = true },
            { .ty_kind = MIR_TY_SLICE, .is_owned = true, .value_may_rewrite = true, .place_extracted = true },
            { .ty_kind = MIR_TY_PTR, .is_owned = false, .value_may_rewrite = true, .place_extracted = true },
            { .ty_kind = MIR_TY_PTR, .is_owned = true, .value_may_rewrite = false, .place_extracted = true },
            { .ty_kind = MIR_TY_SLICE, .is_owned = true, .value_may_rewrite = true, .place_extracted = false },
        };
        uint32_t hout[6] = {};
        const size_t hn = mir_hold_owners_plan(
            (sc_slice_c_struct_MirHoldOwnerCand){ .ptr = hcands, .len = 6U },
            (sc_slice_uint32_t){ .ptr = hout, .len = 6U });
        REQUIRE(hn == 2U && hout[0] == 0U && hout[1] == 2U);
        q_hold_owners(queries, answers, hcands, 6U, &qc);

        const struct MirFinishMemberCand fchain[4] = {
            { .kind = MIR_EXPR_MEMBER, .rhs_may_rewrite_root = true },
            { .kind = MIR_EXPR_INDEX, .rhs_may_rewrite_root = true },
            { .kind = MIR_EXPR_MEMBER, .rhs_may_rewrite_root = false },
            { .kind = MIR_EXPR_MEMBER, .rhs_may_rewrite_root = true },
        };
        uint32_t fchk[4] = {};
        const struct MirFinishValueOut fv0 = mir_finish_value_plan(
            true, false, (sc_slice_c_struct_MirFinishMemberCand){ .ptr = fchain, .len = 4U },
            (sc_slice_uint32_t){ .ptr = fchk, .len = 4U });
        const struct MirFinishValueOut fv1 = mir_finish_value_plan(
            true, true, (sc_slice_c_struct_MirFinishMemberCand){ .ptr = fchain, .len = 4U },
            (sc_slice_uint32_t){ .ptr = fchk, .len = 4U });
        const struct MirFinishValueOut fv2 = mir_finish_value_plan(
            false, false, (sc_slice_c_struct_MirFinishMemberCand){ .ptr = fchain, .len = 4U },
            (sc_slice_uint32_t){ .ptr = fchk, .len = 4U });
        REQUIRE(fv0.retarget && fv0.skip_variant_checks && fv0.check_count == 0U);
        REQUIRE(fv1.retarget && !fv1.skip_variant_checks && fv1.check_count == 0U);
        REQUIRE(!fv2.retarget && !fv2.skip_variant_checks && fv2.check_count == 2U &&
                fchk[0] == 0U && fchk[1] == 3U);
        q_finish_value(queries, answers, true, false, fchain, 4U, &qc);
        q_finish_value(queries, answers, true, true, fchain, 4U, &qc);
        q_finish_value(queries, answers, false, false, fchain, 4U, &qc);

        static const struct { struct MirCheckEvalIn in; bool rp; enum MirEvalSelectKind sel; } EVALS[] = {
            { { MIR_EXPR_INDEX, MIR_TY_ARRAY, true, true, true, true }, true, MIR_EVAL_SEL_DEREF_READ },
            { { MIR_EXPR_INDEX, MIR_TY_ARRAY, true, true, false, false }, true, MIR_EVAL_SEL_NONE },
            { { MIR_EXPR_INDEX, MIR_TY_SLICE, true, true, true, true }, false, MIR_EVAL_SEL_DEREF_READ },
            { { MIR_EXPR_MEMBER, MIR_TY_STRUCT, false, false, true, true }, false, MIR_EVAL_SEL_DEREF_READ },
            { { MIR_EXPR_SUBSLICE, MIR_TY_ARRAY, false, false, true, true }, false, MIR_EVAL_SEL_COPY_BORROW },
            { { MIR_EXPR_SUBSLICE, MIR_TY_SLICE, false, false, true, true }, false, MIR_EVAL_SEL_NONE },
            { { MIR_EXPR_SUBSLICE, MIR_TY_ARRAY, false, false, true, false }, false, MIR_EVAL_SEL_NONE },
        };
        for (size_t i = 0U; i < sizeof EVALS / sizeof *EVALS; ++i) {
            const struct MirCheckEvalOut r = mir_check_evaluated_plan(EVALS[i].in);
            REQUIRE(r.emit_read_place == EVALS[i].rp && r.select_emit == EVALS[i].sel);
            q_check_evaluated(queries, answers, EVALS[i].in, &qc);
            ++comparisons;
        }
        comparisons += 4U;
    }

    /* =====================================================================
     * Family 14: Rank #5 — mir_lower_expr_entry_plan & mir_lower_expr_exit_plan
     * ===================================================================== */
    ++families;
    {
        static const struct {
            struct MirLowerExprEntryIn in;
            struct MirLowerExprEntryOut exp;
        } ENTRIES[] = {
            /* Value of non-retarget compound assign + indirect call */
            { { true, false, MIR_EXPR_BINARY, MIR_TOK_PLUS_EQ, MIR_EXPR_CALL, MIR_TOK_EOF,
                MIR_EXPR_INT, true, false, false, false, false },
              { true, true, false, MIR_ENTRY_CALL_PTR, false, false, false } },
            /* Value of retarget assign -> skip hold_outer_owners */
            { { true, true, MIR_EXPR_BINARY, MIR_TOK_PLUS_EQ, MIR_EXPR_INT, MIR_TOK_EOF,
                MIR_EXPR_INT, false, false, false, false, false },
              { false, false, false, MIR_ENTRY_SELECTS, false, false, false } },
            /* Compound assign to ident -> lock_need_self_lhs, no set_assign */
            { { false, false, MIR_EXPR_INT, MIR_TOK_EOF, MIR_EXPR_BINARY, MIR_TOK_PLUS_EQ,
                MIR_EXPR_IDENT, false, false, false, false, false },
              { false, false, true, MIR_ENTRY_ASSIGN, false, false, true } },
            /* Non-ident assign with select & no effects -> retarget = true, expect_lhs_mut = false */
            { { false, false, MIR_EXPR_INT, MIR_TOK_EOF, MIR_EXPR_BINARY, MIR_TOK_EQ,
                MIR_EXPR_INDEX, false, false, true, false, false },
              { false, false, false, MIR_ENTRY_ASSIGN, true, true, false } },
            /* Non-ident assign with select WITH effects -> retarget = false, expect_lhs_mut = true */
            { { false, false, MIR_EXPR_INT, MIR_TOK_EOF, MIR_EXPR_BINARY, MIR_TOK_EQ,
                MIR_EXPR_INDEX, false, false, true, true, false },
              { false, false, false, MIR_ENTRY_ASSIGN, true, false, true } },
            /* Non-ident assign with overwrite -> no set_assign */
            { { false, false, MIR_EXPR_INT, MIR_TOK_EOF, MIR_EXPR_BINARY, MIR_TOK_EQ,
                MIR_EXPR_MEMBER, false, true, false, false, true },
              { false, false, false, MIR_ENTRY_ASSIGN, false, false, true } },
        };
        for (size_t i = 0U; i < sizeof ENTRIES / sizeof *ENTRIES; ++i) {
            const struct MirLowerExprEntryOut r = mir_lower_expr_entry_plan(ENTRIES[i].in);
            REQUIRE(r.hold_outer_owners == ENTRIES[i].exp.hold_outer_owners &&
                    r.lock_need_outer_lhs == ENTRIES[i].exp.lock_need_outer_lhs &&
                    r.lock_need_self_lhs == ENTRIES[i].exp.lock_need_self_lhs &&
                    r.mode == ENTRIES[i].exp.mode &&
                    r.set_assign == ENTRIES[i].exp.set_assign &&
                    r.assign_retarget == ENTRIES[i].exp.assign_retarget &&
                    r.expect_lhs_mut == ENTRIES[i].exp.expect_lhs_mut);
            q_expr_entry(queries, answers, ENTRIES[i].in, &qc);
            ++comparisons;
        }

        static const struct {
            struct MirLowerExprExitIn in;
            struct MirLowerExprExitOut exp;
        } EXITS[] = {
            /* Root-level ternary array + callee + value */
            { { MIR_EXPR_TERNARY, MIR_TOK_EOF, true, MIR_TY_ARRAY, true, 3U, true, false, false, false, 0U },
              { true, true, true, false, true, false, true } },
            /* Retarget '=' with ref at nested depth 1 */
            { { MIR_EXPR_BINARY, MIR_TOK_EQ, true, MIR_TY_PTR, false, 4U, false, true, true, false, 1U },
              { false, false, false, true, false, false, false } },
            /* argv[i] slice at root depth 0 */
            { { MIR_EXPR_INDEX, MIR_TOK_EOF, true, MIR_TY_SLICE, false, 5U, false, false, false, true, 0U },
              { false, false, false, false, true, true, true } },
            /* Callee with SC_LOCAL_NONE -> no null check */
            { { MIR_EXPR_CALL, MIR_TOK_EOF, false, MIR_TY_ERROR, true, SC_LOCAL_NONE, false, false, false, false, 2U },
              { false, false, false, false, false, false, false } },
        };
        for (size_t i = 0U; i < sizeof EXITS / sizeof *EXITS; ++i) {
            const struct MirLowerExprExitOut r = mir_lower_expr_exit_plan(EXITS[i].in);
            REQUIRE(r.borrow_selected == EXITS[i].exp.borrow_selected &&
                    r.emit_callee_null_check == EXITS[i].exp.emit_callee_null_check &&
                    r.finish_outer_value == EXITS[i].exp.finish_outer_value &&
                    r.emit_retarget_ref_store == EXITS[i].exp.emit_retarget_ref_store &&
                    r.clear_selects == EXITS[i].exp.clear_selects &&
                    r.emit_argv_ref_addr == EXITS[i].exp.emit_argv_ref_addr &&
                    r.end_full_expr == EXITS[i].exp.end_full_expr);
            q_expr_exit(queries, answers, EXITS[i].in, &qc);
            ++comparisons;
        }
    }

    /* =====================================================================
     * Family 15: Rank #6 — mir_plan_tu_funcs
     * ===================================================================== */
    ++families;
    {
        const struct MirDeclDesc decls[6] = {
            /* 0: forward decl of sym 10 with address_taken */
            { .kind = MIR_DECL_FUNC, .has_body = false, .sig_address_taken = true, .emitted_name = 10U },
            /* 1: struct decl (ignored) */
            { .kind = MIR_DECL_STRUCT, .has_body = true, .emitted_name = 11U },
            /* 2: body of sym 10 (inherits address_taken from decl 0!) */
            { .kind = MIR_DECL_FUNC, .has_body = true, .sig_address_taken = false, .emitted_name = 10U },
            /* 3: static main (does NOT set is_complete) */
            { .kind = MIR_DECL_FUNC, .has_body = true, .is_static = true, .is_main_name = true, .emitted_name = 12U },
            /* 4: non-static main (sets is_complete) */
            { .kind = MIR_DECL_FUNC, .has_body = true, .is_static = false, .is_main_name = true, .emitted_name = 13U },
            /* 5: global decl */
            { .kind = MIR_DECL_GLOBAL, .emitted_name = 14U },
        };
        struct MirFuncPlanOut plans[6] = {};
        const struct MirTuPlanSummary s = mir_plan_tu_funcs(
            (sc_slice_c_struct_MirDeclDesc){ .ptr = decls, .len = 6U },
            (sc_slice_struct_MirFuncPlanOut){ .ptr = plans, .len = 6U });
        REQUIRE(s.func_count == 3U && s.is_complete);
        REQUIRE(plans[0].decl_index == 2U && plans[0].emitted_name == 10U && plans[0].address_taken);
        REQUIRE(plans[1].decl_index == 3U && plans[1].emitted_name == 12U && !plans[1].address_taken);
        REQUIRE(plans[2].decl_index == 4U && plans[2].emitted_name == 13U && !plans[2].address_taken);
        q_plan_tu(queries, answers, decls, 6U, &qc);

        /* Static-only main -> is_complete == false */
        const struct MirTuPlanSummary s2 = mir_plan_tu_funcs(
            (sc_slice_c_struct_MirDeclDesc){ .ptr = decls, .len = 4U },
            (sc_slice_struct_MirFuncPlanOut){ .ptr = plans, .len = 4U });
        REQUIRE(s2.func_count == 2U && !s2.is_complete);
        q_plan_tu(queries, answers, decls, 4U, &qc);

        /* Empty TU */
        const struct MirTuPlanSummary s0 = mir_plan_tu_funcs(
            (sc_slice_c_struct_MirDeclDesc){ .ptr = decls, .len = 0U },
            (sc_slice_struct_MirFuncPlanOut){ .ptr = plans, .len = 0U });
        REQUIRE(s0.func_count == 0U && !s0.is_complete);
        q_plan_tu(queries, answers, decls, 0U, &qc);
        comparisons += 3U;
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

        /* Fault 17 (Rank #1): mir_root_variable_idx failing on cycle or stopping before ident */
        const struct MirRewriteNode f17_n[2] = {
            { .kind = MIR_EXPR_MEMBER, .place_base_idx = 1U },
            { .kind = MIR_EXPR_IDENT, .ident_sym = 8U, .place_base_idx = SC_LOCAL_NONE },
        };
        REQUIRE(mir_root_variable_idx((sc_slice_c_struct_MirRewriteNode){ .ptr = f17_n, .len = 2U }, 0U) == 1U);
        ++faults;

        /* Fault 18 (Rank #1): mir_may_rewrite_worklist failing to skip &x for shared borrow param */
        const struct MirRewriteNode f18_n[3] = {
            { .kind = MIR_EXPR_CALL, .place_base_idx = SC_LOCAL_NONE, .child_start = 0U, .child_count = 1U, .aux_idx = SC_LOCAL_NONE },
            { .kind = MIR_EXPR_UNARY, .op = MIR_TOK_AMP, .amp_inner_const = false, .place_base_idx = SC_LOCAL_NONE, .aux_idx = 2U },
            { .kind = MIR_EXPR_IDENT, .ident_sym = 42U, .place_base_idx = SC_LOCAL_NONE, .aux_idx = SC_LOCAL_NONE },
        };
        const struct MirRewriteArg f18_a[1] = { { .node_idx = 1U, .is_shared_borrow = true } };
        uint32_t f18_wl[3] = {};
        uint8_t f18_vis[3] = {};
        REQUIRE(!mir_may_rewrite_worklist(
            (sc_slice_c_struct_MirRewriteNode){ .ptr = f18_n, .len = 3U },
            (sc_slice_c_struct_MirRewriteArg){ .ptr = f18_a, .len = 1U },
            0U, 42U, false, (sc_slice_uint32_t){ .ptr = f18_wl, .len = 3U },
            (sc_slice_uint8_t){ .ptr = f18_vis, .len = 3U }));
        ++faults;

        /* Fault 19 (Rank #2): mir_selected_owner_idx searching else before then */
        const struct MirOwnerNode f19_n[3] = {
            { .kind = MIR_EXPR_TERNARY, .has_temporary = false, .first_idx = 1U, .second_idx = 2U },
            { .kind = MIR_EXPR_CALL, .has_temporary = true, .first_idx = SC_LOCAL_NONE, .second_idx = SC_LOCAL_NONE },
            { .kind = MIR_EXPR_CALL, .has_temporary = true, .first_idx = SC_LOCAL_NONE, .second_idx = SC_LOCAL_NONE },
        };
        uint32_t f19_s[3] = {};
        REQUIRE(mir_selected_owner_idx((sc_slice_c_struct_MirOwnerNode){ .ptr = f19_n, .len = 3U },
                                       0U, (sc_slice_uint32_t){ .ptr = f19_s, .len = 3U }) == 1U);
        ++faults;

        /* Fault 20 (Rank #2): mir_keep_owner_ok accepting SC_LOCAL_NONE */
        REQUIRE(!mir_keep_owner_ok(SC_LOCAL_NONE, true, true, true) && mir_keep_owner_ok(0U, true, true, true));
        ++faults;

        /* Fault 21 (Rank #2): mir_drop_beside_plan emitting forward instead of reverse order */
        const struct MirDropLevel f21_l[1] = { { .field_start = 0U, .field_count = 3U, .moved_sym = 2U } };
        const struct MirDropField f21_f[3] = {
            { .name_sym = 1U, .is_owned = true },
            { .name_sym = 2U, .is_owned = true },
            { .name_sym = 3U, .is_owned = true },
        };
        struct MirDropStep f21_st[3] = {};
        const size_t f21_n = mir_drop_beside_plan(
            (sc_slice_c_struct_MirDropLevel){ .ptr = f21_l, .len = 1U },
            (sc_slice_c_struct_MirDropField){ .ptr = f21_f, .len = 3U },
            (sc_slice_struct_MirDropStep){ .ptr = f21_st, .len = 3U });
        REQUIRE(f21_n == 2U && f21_st[0].field_idx == 2U && f21_st[1].field_idx == 0U);
        ++faults;

        /* Fault 22 (Rank #3): mir_place_select_idx peeling through arrow member */
        const struct MirSelectNode f22_n[2] = {
            { .kind = MIR_EXPR_MEMBER, .is_arrow = true, .base_idx = 1U, .then_idx = SC_LOCAL_NONE, .else_idx = SC_LOCAL_NONE },
            { .kind = MIR_EXPR_TERNARY, .expr_ty_kind = MIR_TY_ARRAY, .base_idx = SC_LOCAL_NONE, .then_idx = SC_LOCAL_NONE, .else_idx = SC_LOCAL_NONE },
        };
        REQUIRE(mir_place_select_idx((sc_slice_c_struct_MirSelectNode){ .ptr = f22_n, .len = 2U }, 0U) == SC_LOCAL_NONE);
        ++faults;

        /* Fault 23 (Rank #3): mir_collect_selects_plan reversing then/else pre-order */
        const struct MirSelectNode f23_n[3] = {
            { .kind = MIR_EXPR_TERNARY, .expr_ty_kind = MIR_TY_ARRAY, .base_idx = SC_LOCAL_NONE, .then_idx = 1U, .else_idx = 2U },
            { .kind = MIR_EXPR_TERNARY, .expr_ty_kind = MIR_TY_ARRAY, .base_idx = SC_LOCAL_NONE, .then_idx = SC_LOCAL_NONE, .else_idx = SC_LOCAL_NONE },
            { .kind = MIR_EXPR_TERNARY, .expr_ty_kind = MIR_TY_ARRAY, .base_idx = SC_LOCAL_NONE, .then_idx = SC_LOCAL_NONE, .else_idx = SC_LOCAL_NONE },
        };
        uint32_t f23_wl[3] = {}, f23_sel[3] = {};
        const size_t f23_cnt = mir_collect_selects_plan(
            (sc_slice_c_struct_MirSelectNode){ .ptr = f23_n, .len = 3U }, 0U,
            (sc_slice_uint32_t){ .ptr = f23_wl, .len = 3U },
            (sc_slice_uint32_t){ .ptr = f23_sel, .len = 3U });
        REQUIRE(f23_cnt == 3U && f23_sel[0] == 0U && f23_sel[1] == 1U && f23_sel[2] == 2U);
        ++faults;

        /* Fault 24 (Rank #3): mir_borrow_selected_plan claiming known_arm when spans match */
        const struct MirBorrowBlockDesc f24_b[1] = { { .block_id = 1U, .stmt_start = 0U, .stmt_count = 1U } };
        const struct MirSpanCore f24_sp = { 1U, 10U, 2U };
        const struct MirBorrowStmtDesc f24_s[1] = {
            { .is_ref_address = true, .dst_local = 3U, .src_local = 1U, .span = f24_sp },
        };
        struct MirBorrowEmitPlan f24_e[1] = {};
        const size_t f24_n = mir_borrow_selected_plan(
            (sc_slice_c_struct_MirBorrowBlockDesc){ .ptr = f24_b, .len = 1U },
            (sc_slice_c_struct_MirBorrowStmtDesc){ .ptr = f24_s, .len = 1U },
            3U, 5U, f24_sp, f24_sp,
            (sc_slice_struct_MirBorrowEmitPlan){ .ptr = f24_e, .len = 1U });
        REQUIRE(f24_n == 1U && !f24_e[0].known_arm);
        ++faults;

        /* Fault 25 (Rank #4): mir_hold_owners_plan accepting owned struct (not ptr/slice) */
        const struct MirHoldOwnerCand f25_c[1] = {
            { .ty_kind = MIR_TY_STRUCT, .is_owned = true, .value_may_rewrite = true, .place_extracted = true },
        };
        uint32_t f25_o[1] = {};
        REQUIRE(mir_hold_owners_plan((sc_slice_c_struct_MirHoldOwnerCand){ .ptr = f25_c, .len = 1U },
                                     (sc_slice_uint32_t){ .ptr = f25_o, .len = 1U }) == 0U);
        ++faults;

        /* Fault 26 (Rank #4): mir_finish_value_plan inverting skip_variant_checks polarity */
        const struct MirFinishMemberCand f26_c[1] = { { .kind = MIR_EXPR_MEMBER, .rhs_may_rewrite_root = true } };
        uint32_t f26_o[1] = {};
        const struct MirFinishValueOut f26_r = mir_finish_value_plan(
            true, true, (sc_slice_c_struct_MirFinishMemberCand){ .ptr = f26_c, .len = 1U },
            (sc_slice_uint32_t){ .ptr = f26_o, .len = 1U });
        REQUIRE(f26_r.retarget && !f26_r.skip_variant_checks);
        ++faults;

        /* Fault 27 (Rank #4): mir_check_evaluated_plan dropping READ_PLACE when select also fires */
        const struct MirCheckEvalOut f27_r = mir_check_evaluated_plan((struct MirCheckEvalIn){
            .expr_kind = MIR_EXPR_INDEX, .base_ty_kind = MIR_TY_ARRAY,
            .index_has_effects = true, .base_place_extracted = true,
            .has_select = true, .select_place_extracted = true,
        });
        REQUIRE(f27_r.emit_read_place && f27_r.select_emit == MIR_EVAL_SEL_DEREF_READ);
        ++faults;

        /* Fault 28 (Rank #5): mir_lower_expr_entry_plan retargeting when lhs has effects */
        const struct MirLowerExprEntryOut f28_r = mir_lower_expr_entry_plan((struct MirLowerExprEntryIn){
            .expr_kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQ, .lhs_kind = MIR_EXPR_INDEX,
            .lhs_has_select = true, .lhs_has_effects = true,
        });
        REQUIRE(f28_r.set_assign && !f28_r.assign_retarget && f28_r.expect_lhs_mut);
        ++faults;

        /* Fault 29 (Rank #5): mir_lower_expr_exit_plan emitting retarget ref store on compound += */
        const struct MirLowerExprExitOut f29_r = mir_lower_expr_exit_plan((struct MirLowerExprExitIn){
            .expr_kind = MIR_EXPR_BINARY, .op = MIR_TOK_PLUS_EQ,
            .assign_retarget = true, .lhs_contains_ref = true, .expr_depth_after = 1U,
        });
        REQUIRE(!f29_r.emit_retarget_ref_store && !f29_r.end_full_expr);
        ++faults;

        /* Fault 30 (Rank #6): mir_plan_tu_funcs marking static main as is_complete or missing forward address_taken */
        const struct MirDeclDesc f30_d[3] = {
            { .kind = MIR_DECL_FUNC, .has_body = false, .sig_address_taken = true, .emitted_name = 5U },
            { .kind = MIR_DECL_FUNC, .has_body = true, .sig_address_taken = false, .emitted_name = 5U },
            { .kind = MIR_DECL_FUNC, .has_body = true, .is_static = true, .is_main_name = true, .emitted_name = 6U },
        };
        struct MirFuncPlanOut f30_p[3] = {};
        const struct MirTuPlanSummary f30_s = mir_plan_tu_funcs(
            (sc_slice_c_struct_MirDeclDesc){ .ptr = f30_d, .len = 3U },
            (sc_slice_struct_MirFuncPlanOut){ .ptr = f30_p, .len = 3U });
        REQUIRE(f30_s.func_count == 2U && !f30_s.is_complete && f30_p[0].address_taken);
        ++faults;
    }

    *out = (LowerCounts){
        .families = families,
        .comparisons = comparisons,
        .faults = faults,
        .queries = qc,
    };
}
