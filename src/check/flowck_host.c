/*
 * The C API of check.h (`sc_check_flow`) over the Safe C23 nullability and
 * tagged-union dataflow solver in src/check/flowck.sc.
 *
 * build/safec23 links this file with selfhost/flowck_sc.o. Stage 0 links
 * src/check/flowck.c.
 */

#include "check/check.h"
#include "flowck_sc.h" /* Generated from flowck.sc by the bootstrap. */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

static_assert((unsigned)FLOW_NULL_UNREACHABLE == 0U);
static_assert((unsigned)FLOW_NULL_NONNULL == 1U);
static_assert((unsigned)FLOW_NULL_NULLABLE == 2U);
static_assert((unsigned)FLOW_NULL_NULL == 3U);

static_assert((unsigned)FLOW_DIAG_NONE == 0U);
static_assert((unsigned)FLOW_DIAG_SC0501 == 1U);
static_assert((unsigned)FLOW_DIAG_SC0504 == 2U);
static_assert((unsigned)FLOW_DIAG_SC0505 == 3U);

static_assert((unsigned)SC_TY_ERROR == (unsigned)FLOW_TY_ERROR);
static_assert((unsigned)SC_TY_PRIM == (unsigned)FLOW_TY_PRIM);
static_assert((unsigned)SC_TY_STRUCT == (unsigned)FLOW_TY_STRUCT);
static_assert((unsigned)SC_TY_ENUM == (unsigned)FLOW_TY_ENUM);
static_assert((unsigned)SC_TY_PTR == (unsigned)FLOW_TY_PTR);
static_assert((unsigned)SC_TY_ARRAY == (unsigned)FLOW_TY_ARRAY);
static_assert((unsigned)SC_TY_SLICE == (unsigned)FLOW_TY_SLICE);
static_assert((unsigned)SC_TY_BITINT == (unsigned)FLOW_TY_BITINT);
static_assert((unsigned)SC_TY_NULLPTR == (unsigned)FLOW_TY_NULLPTR);
static_assert((unsigned)SC_TY_FUNC == (unsigned)FLOW_TY_FUNC);

static_assert((unsigned)SC_MIR_INIT == (unsigned)FLOW_MIR_INIT);
static_assert((unsigned)SC_MIR_MOVE == (unsigned)FLOW_MIR_MOVE);
static_assert((unsigned)SC_MIR_TAKE == (unsigned)FLOW_MIR_TAKE);
static_assert((unsigned)SC_MIR_BORROW == (unsigned)FLOW_MIR_BORROW);
static_assert((unsigned)SC_MIR_COPY_BORROW == (unsigned)FLOW_MIR_COPY_BORROW);
static_assert((unsigned)SC_MIR_READ_PLACE == (unsigned)FLOW_MIR_READ_PLACE);
static_assert((unsigned)SC_MIR_WRITE_PLACE == (unsigned)FLOW_MIR_WRITE_PLACE);
static_assert((unsigned)SC_MIR_DEREF_READ == (unsigned)FLOW_MIR_DEREF_READ);
static_assert((unsigned)SC_MIR_DEREF_WRITE == (unsigned)FLOW_MIR_DEREF_WRITE);
static_assert((unsigned)SC_MIR_NULL_CHECK == (unsigned)FLOW_MIR_NULL_CHECK);
static_assert((unsigned)SC_MIR_ASSUME_NONNULL == (unsigned)FLOW_MIR_ASSUME_NONNULL);
static_assert((unsigned)SC_MIR_ASSUME_NULL == (unsigned)FLOW_MIR_ASSUME_NULL);
static_assert((unsigned)SC_MIR_TAG_CHECK == (unsigned)FLOW_MIR_TAG_CHECK);
static_assert((unsigned)SC_MIR_ASSUME_TAG == (unsigned)FLOW_MIR_ASSUME_TAG);
static_assert((unsigned)SC_MIR_RESET_TAG == (unsigned)FLOW_MIR_RESET_TAG);
static_assert((unsigned)SC_MIR_ARENA_ENTER == (unsigned)FLOW_MIR_ARENA_ENTER);
static_assert((unsigned)SC_MIR_ARENA_EXIT == (unsigned)FLOW_MIR_ARENA_EXIT);
static_assert((unsigned)SC_MIR_ARENA_RESET == (unsigned)FLOW_MIR_ARENA_RESET);
static_assert((unsigned)SC_MIR_ARENA_FREE == (unsigned)FLOW_MIR_ARENA_FREE);
static_assert((unsigned)SC_MIR_BOUNDS_CHECK == (unsigned)FLOW_MIR_BOUNDS_CHECK);
static_assert((unsigned)SC_MIR_CALL == (unsigned)FLOW_MIR_CALL);
static_assert((unsigned)SC_MIR_DROP == (unsigned)FLOW_MIR_DROP);
static_assert((unsigned)SC_MIR_RETURN_VAL == (unsigned)FLOW_MIR_RETURN_VAL);
static_assert((unsigned)SC_MIR_REF == (unsigned)FLOW_MIR_REF);
static_assert((unsigned)SC_MIR_NONNULL_STORE == (unsigned)FLOW_MIR_NONNULL_STORE);

static void sc_flow_emit_event(ScDiagEngine *diag, ScSpan span, enum FlowDiagKind kind) {
    switch (kind) {
        case FLOW_DIAG_SC0501:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0501", span,
                         "cannot dereference _Nullable pointer without null check",
                         nullptr, 0,
                         "pointer may be nullptr on this control-flow path",
                         "guard the dereference with `if (p != nullptr) { ... }`");
            break;
        case FLOW_DIAG_SC0504:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0504", span,
                         "cannot access tagged-union variant without proving its active tag",
                         nullptr, 0,
                         "active tag is not statically narrowed to this variant on this path",
                         "guard variant access with `switch (u.tag)` or `if (u.tag == ...)`");
            break;
        case FLOW_DIAG_SC0505:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0505", span,
                         "a _Nullable value cannot be stored in a non-nullable pointer slot",
                         nullptr, 0,
                         "the value may be nullptr on this control-flow path",
                         "test it first with `if (p != nullptr) { ... }`, or declare the slot _Nullable");
            break;
        default:
            break;
    }
}

static void sc_check_flow_func(ScDiagEngine *diag, const ScMirFunc *fn) {
    if (fn->block_count == 0U || fn->local_count == 0U) {
        return;
    }

    const size_t n_blocks = (size_t)fn->block_count;
    const size_t n_locals = (size_t)fn->local_count;
    if (n_blocks > SIZE_MAX / n_locals) {
        abort();
    }
    const size_t total_slots = n_blocks * n_locals;

    size_t total_preds = 0U;
    size_t total_stmts = 0U;
    for (size_t b = 0U; b < n_blocks; ++b) {
        const ScMirBlock *bb = &fn->blocks[b];
        if (bb->pred_count > SIZE_MAX - total_preds || bb->stmt_count > SIZE_MAX - total_stmts) {
            abort();
        }
        total_preds += bb->pred_count;
        total_stmts += bb->stmt_count;
    }

    static constexpr size_t STACK_LOCALS = 64U;
    static constexpr size_t STACK_BLOCKS = 64U;
    static constexpr size_t STACK_PREDS = 64U;
    static constexpr size_t STACK_STMTS = 64U;
    static constexpr size_t STACK_SLOTS = 256U;
    static constexpr size_t STACK_DIAGS = 64U;

    struct FlowLocalDesc stack_locals[STACK_LOCALS];
    struct FlowBlockDesc stack_blocks[STACK_BLOCKS];
    uint32_t stack_preds[STACK_PREDS];
    struct FlowStmtDesc stack_stmts[STACK_STMTS];
    struct FlowSlot stack_in[STACK_SLOTS];
    struct FlowSlot stack_out[STACK_SLOTS];
    struct FlowSlot stack_tmp[STACK_LOCALS];
    struct FlowDiagEvent stack_diags[STACK_DIAGS];

    struct FlowLocalDesc *locals_buf = stack_locals;
    struct FlowBlockDesc *blocks_buf = stack_blocks;
    uint32_t *preds_buf = stack_preds;
    struct FlowStmtDesc *stmts_buf = stack_stmts;
    struct FlowSlot *in_buf = stack_in;
    struct FlowSlot *out_buf = stack_out;
    struct FlowSlot *tmp_buf = stack_tmp;
    struct FlowDiagEvent *diags_buf = stack_diags;

    if (n_locals > STACK_LOCALS) {
        locals_buf = calloc(n_locals, sizeof(*locals_buf));
        tmp_buf = calloc(n_locals, sizeof(*tmp_buf));
    }
    if (n_blocks > STACK_BLOCKS) {
        blocks_buf = calloc(n_blocks, sizeof(*blocks_buf));
    }
    if (total_preds > STACK_PREDS) {
        preds_buf = calloc(total_preds, sizeof(*preds_buf));
    }
    if (total_stmts > STACK_STMTS) {
        stmts_buf = calloc(total_stmts, sizeof(*stmts_buf));
    }
    if (total_slots > STACK_SLOTS) {
        in_buf = calloc(total_slots, sizeof(*in_buf));
        out_buf = calloc(total_slots, sizeof(*out_buf));
    }
    const size_t diag_cap = (diag != nullptr) ? total_stmts : 0U;
    if (diag_cap > STACK_DIAGS) {
        diags_buf = calloc(diag_cap, sizeof(*diags_buf));
    }

    if (locals_buf == nullptr || blocks_buf == nullptr || preds_buf == nullptr ||
        stmts_buf == nullptr || in_buf == nullptr || out_buf == nullptr ||
        tmp_buf == nullptr || diags_buf == nullptr) {
        abort();
    }

    for (size_t l = 0U; l < n_locals; ++l) {
        const ScType *t = fn->locals[l].type;
        const bool has_type = (t != nullptr);
        const bool is_ptr = has_type && t->kind == SC_TY_PTR;
        const ScType *inner = is_ptr ? t->ptr.inner : nullptr;
        locals_buf[l] = (struct FlowLocalDesc){
            .has_type = has_type,
            .type_kind = has_type ? (enum FlowTypeKind)t->kind : FLOW_TY_ERROR,
            .ptr_is_nullable = is_ptr && t->ptr.is_nullable,
            .ptr_has_inner = (inner != nullptr),
            .ptr_inner_is_const = (inner != nullptr && inner->is_const),
            .ptr_inner_is_interior_mutable = (inner != nullptr && sc_type_is_interior_mutable(inner)),
        };
    }

    size_t pred_pos = 0U;
    size_t stmt_pos = 0U;
    for (size_t b = 0U; b < n_blocks; ++b) {
        const ScMirBlock *bb = &fn->blocks[b];
        blocks_buf[b] = (struct FlowBlockDesc){
            .stmt_start = stmt_pos,
            .stmt_count = bb->stmt_count,
            .pred_start = pred_pos,
            .pred_count = bb->pred_count,
        };
        for (size_t p = 0U; p < bb->pred_count; ++p) {
            preds_buf[pred_pos++] = bb->preds[p];
        }
        for (size_t i = 0U; i < bb->stmt_count; ++i) {
            const ScMirStmt *s = &bb->stmts[i];
            stmts_buf[stmt_pos++] = (struct FlowStmtDesc){
                .kind = (enum FlowStmtKind)s->kind,
                .dst = {
                    .local = s->dst.local,
                    .field_depth = s->dst.field_depth,
                    .has_deref = s->dst.has_deref,
                    .has_index = s->dst.has_index,
                },
                .src = {
                    .local = s->src.local,
                    .field_depth = s->src.field_depth,
                    .has_deref = s->src.has_deref,
                    .has_index = s->src.has_index,
                },
                .is_mut = s->is_mut,
                .in_unsafe = s->in_unsafe,
                .tag_val = s->tag_val,
            };
        }
    }

    const size_t emitted = flow_solve_func(
        (sc_slice_c_struct_FlowLocalDesc){ .ptr = locals_buf, .len = n_locals },
        (sc_slice_c_struct_FlowBlockDesc){ .ptr = blocks_buf, .len = n_blocks },
        (sc_slice_c_uint32_t){ .ptr = preds_buf, .len = total_preds },
        (sc_slice_c_struct_FlowStmtDesc){ .ptr = stmts_buf, .len = total_stmts },
        (sc_slice_struct_FlowSlot){ .ptr = in_buf, .len = total_slots },
        (sc_slice_struct_FlowSlot){ .ptr = out_buf, .len = total_slots },
        (sc_slice_struct_FlowSlot){ .ptr = tmp_buf, .len = n_locals },
        diag != nullptr,
        (sc_slice_struct_FlowDiagEvent){ .ptr = diags_buf, .len = diag_cap });

    if (diag != nullptr) {
        for (size_t i = 0U; i < emitted; ++i) {
            const struct FlowDiagEvent ev = diags_buf[i];
            const ScSpan span = fn->blocks[ev.block_idx].stmts[ev.stmt_idx].span;
            sc_flow_emit_event(diag, span, ev.kind);
        }
    }

    if (locals_buf != stack_locals) free(locals_buf);
    if (tmp_buf != stack_tmp) free(tmp_buf);
    if (blocks_buf != stack_blocks) free(blocks_buf);
    if (preds_buf != stack_preds) free(preds_buf);
    if (stmts_buf != stack_stmts) free(stmts_buf);
    if (in_buf != stack_in) free(in_buf);
    if (out_buf != stack_out) free(out_buf);
    if (diags_buf != stack_diags) free(diags_buf);
}

bool sc_check_flow(ScDiagEngine *diag, const ScMirProgram *prog) {
    if (prog == nullptr) {
        return diag != nullptr ? !sc_diag_has_errors(diag) : true;
    }
    for (size_t i = 0U; i < prog->func_count; ++i) {
        sc_check_flow_func(diag, &prog->funcs[i]);
    }
    return diag != nullptr ? !sc_diag_has_errors(diag) : true;
}
