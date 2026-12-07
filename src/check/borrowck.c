#include "check/check.h"
#include "common/bitset.h"

#include <stdlib.h>
#include <string.h>

/*
 * Rule-Based Forward Polonius Borrow Checker (Lazy-Error Kildall Fixed-Point)
 *
 * Each borrow expression creates a Loan { place, is_mut, is_two_phase, origin_span }.
 * Each pointer/slice local tracks:
 *   - loans[local]: ScBitSet of loans it may hold (region loan set)
 *   - invalid[local]: whether any loan in its region has been invalidated by a
 *     conflicting access (mutation, conflicting borrow, move, or drop)
 *   - invalid_span[local] & invalid_reason[local]: exact conflict site
 *
 * Errors are emitted LAZILY only when an invalidated borrow is later dereferenced,
 * passed to a call, or returned — giving full Non-Lexical Lifetimes (NLL) + Polonius
 * precision in a single clean forward dataflow pass.
 */

typedef struct ScLoan {
    uint32_t id;
    ScMirPlace place;
    bool is_mut;
    bool is_two_phase;
    const ScStmt *arena_region;
    ScSpan origin_span;
} ScLoan;

typedef struct ScBorrowState {
    ScBitSet *loans;          /* [n_locals], each bitset has n_loans bits */
    bool *invalid;            /* [n_locals] */
    bool *invalid_is_arena;   /* [n_locals]: true if invalidated by ArenaExit */
    ScSpan *invalid_span;     /* [n_locals] */
    const char **invalid_msg; /* [n_locals] */
} ScBorrowState;

static void sc_bstate_alloc(ScArena *arena, ScBorrowState *bs,
                            uint32_t n_locals, uint32_t n_loans) {
    bs->loans = sc_arena_alloc_array(arena, ScBitSet, n_locals);
    for (uint32_t l = 0; l < n_locals; ++l) {
        bs->loans[l] = sc_bitset_new(arena, n_loans);
    }
    bs->invalid = sc_arena_alloc_array(arena, bool, n_locals);
    bs->invalid_is_arena = sc_arena_alloc_array(arena, bool, n_locals);
    bs->invalid_span = sc_arena_alloc_array(arena, ScSpan, n_locals);
    bs->invalid_msg = sc_arena_alloc_array(arena, const char *, n_locals);
}

static void sc_bstate_copy(ScBorrowState *dst, const ScBorrowState *src, uint32_t n_locals) {
    for (uint32_t l = 0; l < n_locals; ++l) {
        if (dst->loans[l].num_words > 0) {
            memcpy(dst->loans[l].words, src->loans[l].words,
                   dst->loans[l].num_words * sizeof(uint64_t));
        }
        dst->invalid[l] = src->invalid[l];
        dst->invalid_is_arena[l] = src->invalid_is_arena[l];
        dst->invalid_span[l] = src->invalid_span[l];
        dst->invalid_msg[l] = src->invalid_msg[l];
    }
}

static bool sc_bstate_join(ScBorrowState *dst, const ScBorrowState *src, uint32_t n_locals) {
    bool changed = false;
    for (uint32_t l = 0; l < n_locals; ++l) {
        if (sc_bitset_union_with(&dst->loans[l], &src->loans[l])) {
            changed = true;
        }
        if (src->invalid[l] && !dst->invalid[l]) {
            dst->invalid[l] = true;
            dst->invalid_is_arena[l] = src->invalid_is_arena[l];
            dst->invalid_span[l] = src->invalid_span[l];
            dst->invalid_msg[l] = src->invalid_msg[l];
            changed = true;
        }
    }
    return changed;
}

static bool sc_bstate_equals(const ScBorrowState *a, const ScBorrowState *b, uint32_t n_locals) {
    for (uint32_t l = 0; l < n_locals; ++l) {
        if (!sc_bitset_equals(&a->loans[l], &b->loans[l])) return false;
        if (a->invalid[l] != b->invalid[l]) return false;
    }
    return true;
}

static void sc_invalidate_conflicting(ScBorrowState *st,
                                      uint32_t n_locals,
                                      const ScLoan *loans,
                                      uint32_t n_loans,
                                      ScMirPlace access_place,
                                      bool is_write,
                                      uint32_t skip_local,
                                      ScSpan conflict_span,
                                      const char *reason) {
    for (uint32_t l = 0; l < n_locals; ++l) {
        if (l == skip_local || st->invalid[l]) {
            continue;
        }
        for (uint32_t k = 0; k < n_loans; ++k) {
            if (!sc_bitset_test(&st->loans[l], k)) {
                continue;
            }
            const ScLoan *ln = &loans[k];
            if (!sc_place_conflicts(ln->place, access_place)) {
                continue;
            }
            /* Two-phase borrows allow shared reads before activation */
            if (!is_write && ln->is_two_phase) {
                continue;
            }
            /* Conflict if either the access is a write OR the loan is mutable */
            if (is_write || ln->is_mut) {
                st->invalid[l] = true;
                st->invalid_span[l] = conflict_span;
                st->invalid_msg[l] = reason;
                break;
            }
        }
    }
}

static void sc_report_if_invalid(ScDiagEngine *diag,
                                 const ScBorrowState *st,
                                 const ScLoan *loans,
                                 uint32_t n_loans,
                                 uint32_t ptr_local,
                                 uint32_t n_locals,
                                 ScSpan use_span) {
    if (diag == nullptr || ptr_local >= n_locals || !st->invalid[ptr_local]) {
        return;
    }
    ScDiagLabel labels[2] = {};
    size_t lcount = 0;

    for (uint32_t k = 0; k < n_loans; ++k) {
        if (sc_bitset_test(&st->loans[ptr_local], k)) {
            labels[lcount++] = (ScDiagLabel){
                .span = loans[k].origin_span,
                .message = loans[k].is_mut ? "mutable borrow created here" : "shared borrow created here",
                .is_primary = false,
            };
            break;
        }
    }
    if (st->invalid_span[ptr_local].file_id != SC_FILE_NONE) {
        labels[lcount++] = (ScDiagLabel){
            .span = st->invalid_span[ptr_local],
            .message = st->invalid_msg[ptr_local] != nullptr
                           ? st->invalid_msg[ptr_local]
                           : "conflicting access occurs here",
            .is_primary = false,
        };
    }

    if (st->invalid_is_arena[ptr_local]) {
        sc_diag_emit(diag, SC_DIAG_ERROR, "SC0403", use_span,
                     "arena pointer cannot escape its lexical arena scope",
                     labels, lcount,
                     "arena memory is freed when leaving the arena block",
                     "keep arena-allocated pointers strictly within their arena block");
    } else {
        sc_diag_emit(diag, SC_DIAG_ERROR, "SC0401", use_span,
                     "cannot use borrow because it was invalidated by a conflicting access",
                     labels, lcount,
                     "Safe C23 enforces Aliasing XOR Mutability (Polonius NLL)",
                     "finish using the borrow before mutating or re-borrowing the underlying value");
    }
}

static void sc_transfer_borrow_block(const ScMirFunc *fn,
                                     const ScMirBlock *bb,
                                     const ScLoan *loans,
                                     uint32_t n_loans,
                                     const uint32_t *stmt_loan_map,
                                     ScBorrowState *st,
                                     ScDiagEngine *diag) {
    uint32_t n_locals = fn->local_count;
    for (size_t i = 0; i < bb->stmt_count; ++i) {
        const ScMirStmt *s = &bb->stmts[i];
        switch (s->kind) {
            case SC_MIR_BORROW: {
                uint32_t lid = stmt_loan_map[i];
                if (lid >= n_loans) break;
                const ScLoan *ln = &loans[lid];
                if (!ln->is_two_phase) {
                    sc_invalidate_conflicting(
                        st, n_locals, loans, n_loans, ln->place, ln->is_mut,
                        s->dst.local, s->span,
                        ln->is_mut ? "conflicting mutable borrow occurs here"
                                   : "conflicting shared borrow occurs here");
                }
                if (s->dst.local < n_locals) {
                    sc_bitset_clear_all(&st->loans[s->dst.local]);
                    sc_bitset_set(&st->loans[s->dst.local], lid);
                    st->invalid[s->dst.local] = false;
                }
                break;
            }
            case SC_MIR_COPY_BORROW: {
                if (s->dst.local < n_locals && s->src.local < n_locals) {
                    sc_bitset_clear_all(&st->loans[s->dst.local]);
                    (void)sc_bitset_union_with(&st->loans[s->dst.local], &st->loans[s->src.local]);
                    st->invalid[s->dst.local] = st->invalid[s->src.local];
                    st->invalid_is_arena[s->dst.local] = st->invalid_is_arena[s->src.local];
                    st->invalid_span[s->dst.local] = st->invalid_span[s->src.local];
                    st->invalid_msg[s->dst.local] = st->invalid_msg[s->src.local];
                }
                break;
            }
            case SC_MIR_ARENA_EXIT: {
                for (uint32_t l = 0; l < n_locals; ++l) {
                    if (st->invalid[l]) continue;
                    for (uint32_t k = 0; k < n_loans; ++k) {
                        if (sc_bitset_test(&st->loans[l], k) && loans[k].arena_region == s->arena_region) {
                            st->invalid[l] = true;
                            st->invalid_is_arena[l] = true;
                            st->invalid_span[l] = s->span;
                            st->invalid_msg[l] = "arena region exited here";
                            break;
                        }
                    }
                }
                break;
            }
            case SC_MIR_READ_PLACE:
                sc_invalidate_conflicting(
                    st, n_locals, loans, n_loans, s->src, false,
                    SC_LOCAL_NONE, s->span,
                    "value read here while mutably borrowed");
                break;
            case SC_MIR_WRITE_PLACE:
                sc_invalidate_conflicting(
                    st, n_locals, loans, n_loans, s->dst, true,
                    SC_LOCAL_NONE, s->span,
                    "value mutated here while borrowed");
                break;
            case SC_MIR_MOVE:
            case SC_MIR_TAKE:
                sc_invalidate_conflicting(
                    st, n_locals, loans, n_loans, s->src, true,
                    SC_LOCAL_NONE, s->span,
                    "value moved here while borrowed");
                break;
            case SC_MIR_DROP:
                sc_invalidate_conflicting(
                    st, n_locals, loans, n_loans, s->dst, true,
                    SC_LOCAL_NONE, s->span,
                    "value dropped here while borrowed");
                break;
            case SC_MIR_DEREF_READ:
                sc_report_if_invalid(diag, st, loans, n_loans, s->src.local, n_locals, s->span);
                break;
            case SC_MIR_DEREF_WRITE:
                sc_report_if_invalid(diag, st, loans, n_loans, s->dst.local, n_locals, s->span);
                break;
            case SC_MIR_CALL:
                for (size_t a = 0; a < s->call_arg_count; ++a) {
                    uint32_t arg = s->call_args[a];
                    sc_report_if_invalid(diag, st, loans, n_loans, arg, n_locals, s->span);
                    /* Activate any two-phase borrow on call */
                    if (arg < n_locals) {
                        for (uint32_t k = 0; k < n_loans; ++k) {
                            if (sc_bitset_test(&st->loans[arg], k) && loans[k].is_two_phase) {
                                sc_invalidate_conflicting(
                                    st, n_locals, loans, n_loans, loans[k].place, true,
                                    arg, s->span,
                                    "two-phase mutable borrow activated at call");
                            }
                        }
                    }
                }
                break;
            case SC_MIR_RETURN_VAL: {
                uint32_t ret = s->src.local;
                sc_report_if_invalid(diag, st, loans, n_loans, ret, n_locals, s->span);
                if (diag != nullptr && ret < n_locals) {
                    for (uint32_t k = 0; k < n_loans; ++k) {
                        if (!sc_bitset_test(&st->loans[ret], k)) continue;
                        if (loans[k].arena_region != nullptr) {
                            sc_diag_error(diag, "SC0403", s->span,
                                          "cannot return pointer tied to a local arena region");
                            break;
                        }
                        uint32_t owner = loans[k].place.local;
                        if (owner < n_locals && !fn->locals[owner].is_param) {
                            ScDiagLabel lbl = {
                                .span = fn->locals[owner].span,
                                .message = "local variable declared here",
                                .is_primary = false,
                            };
                            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0402", s->span,
                                         "cannot return borrow referencing local variable",
                                         &lbl, 1,
                                         "local variable is destroyed when this function returns",
                                         "return an _Owned value or borrow from a parameter instead");
                            break;
                        }
                    }
                }
                break;
            }
            default:
                break;
        }
    }
}

static void sc_check_borrows_func(ScArena *arena, ScDiagEngine *diag, const ScMirFunc *fn) {
    if (fn->block_count == 0 || fn->local_count == 0) {
        return;
    }

    /* Collect all loans in this function and map (block, stmt) -> loan_id */
    uint32_t n_loans = 0;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
            if (fn->blocks[b].stmts[i].kind == SC_MIR_BORROW) {
                n_loans++;
            }
        }
    }
    if (n_loans == 0) {
        return;
    }

    ScLoan *loans = sc_arena_alloc_array(arena, ScLoan, n_loans);
    uint32_t **stmt_maps = sc_arena_alloc_array(arena, uint32_t *, fn->block_count);
    uint32_t lid = 0;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScMirBlock *bb = &fn->blocks[b];
        stmt_maps[b] = bb->stmt_count > 0
                           ? sc_arena_alloc_array(arena, uint32_t, bb->stmt_count)
                           : nullptr;
        for (size_t i = 0; i < bb->stmt_count; ++i) {
            if (bb->stmts[i].kind == SC_MIR_BORROW) {
                stmt_maps[b][i] = lid;
                loans[lid] = (ScLoan){
                    .id = lid,
                    .place = bb->stmts[i].src,
                    .is_mut = bb->stmts[i].is_mut,
                    .is_two_phase = bb->stmts[i].is_two_phase,
                    .arena_region = bb->stmts[i].arena_region,
                    .origin_span = bb->stmts[i].span,
                };
                lid++;
            } else {
                stmt_maps[b][i] = UINT32_MAX;
            }
        }
    }

    uint32_t n_blocks = fn->block_count;
    uint32_t n_locals = fn->local_count;
    ScBorrowState *in_st = sc_arena_alloc_array(arena, ScBorrowState, n_blocks);
    ScBorrowState *out_st = sc_arena_alloc_array(arena, ScBorrowState, n_blocks);
    ScBorrowState tmp = {};
    sc_bstate_alloc(arena, &tmp, n_locals, n_loans);
    for (uint32_t b = 0; b < n_blocks; ++b) {
        sc_bstate_alloc(arena, &in_st[b], n_locals, n_loans);
        sc_bstate_alloc(arena, &out_st[b], n_locals, n_loans);
    }

    bool changed = true;
    while (changed) {
        changed = false;
        for (uint32_t b = 0; b < n_blocks; ++b) {
            const ScMirBlock *bb = &fn->blocks[b];
            for (size_t p = 0; p < bb->pred_count; ++p) {
                (void)sc_bstate_join(&in_st[b], &out_st[bb->preds[p]], n_locals);
            }
            sc_bstate_copy(&tmp, &in_st[b], n_locals);
            sc_transfer_borrow_block(fn, bb, loans, n_loans, stmt_maps[b], &tmp, nullptr);
            if (!sc_bstate_equals(&out_st[b], &tmp, n_locals)) {
                sc_bstate_copy(&out_st[b], &tmp, n_locals);
                changed = true;
            }
        }
    }

    /* Final diagnostic pass */
    for (uint32_t b = 0; b < n_blocks; ++b) {
        sc_bstate_copy(&tmp, &in_st[b], n_locals);
        sc_transfer_borrow_block(fn, &fn->blocks[b], loans, n_loans, stmt_maps[b], &tmp, diag);
    }
}

bool sc_check_borrows(ScArena *arena, ScDiagEngine *diag, const ScMirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        sc_check_borrows_func(arena, diag, &prog->funcs[i]);
    }
    return !sc_diag_has_errors(diag);
}
