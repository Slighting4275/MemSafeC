#include "check/check.h"

#include <stdlib.h>
#include <string.h>

typedef enum ScMoveState : uint8_t {
    SC_MV_UNREACHABLE = 0,
    SC_MV_UNINIT,
    SC_MV_INIT,
    SC_MV_MOVED,
    SC_MV_DROPPED,
    SC_MV_MAYBE_UNINIT,
} ScMoveState;

static ScMoveState sc_mv_join(ScMoveState a, ScMoveState b) {
    if (a == SC_MV_UNREACHABLE) return b;
    if (b == SC_MV_UNREACHABLE) return a;
    if (a == b) return a;
    if ((a == SC_MV_MOVED && b == SC_MV_INIT) || (a == SC_MV_INIT && b == SC_MV_MOVED)) {
        return SC_MV_MOVED;
    }
    return SC_MV_MAYBE_UNINIT;
}

static void sc_check_local_readable(ScDiagEngine *diag, const ScMirFunc *fn,
                                    const ScMoveState *st, uint32_t loc, ScSpan span) {
    if (loc == SC_LOCAL_NONE || loc >= fn->local_count) return;
    if (fn->locals[loc].is_temp) return;
    if (st[loc] == SC_MV_MOVED) {
        ScDiagLabel lbl = {
            .span = fn->locals[loc].span,
            .message = "value declared here",
            .is_primary = false,
        };
        sc_diag_emit(diag, SC_DIAG_ERROR, "SC0302", span,
                     "use of moved _Owned value",
                     &lbl, 1,
                     "ownership of this value was previously transferred",
                     "avoid using the value after moving it, or borrow it instead");
    } else if (st[loc] == SC_MV_UNINIT || st[loc] == SC_MV_MAYBE_UNINIT) {
        sc_diag_error(diag, "SC0301", span, "use of possibly uninitialized variable");
    } else if (st[loc] == SC_MV_DROPPED) {
        sc_diag_error(diag, "SC0303", span, "use of dropped value");
    }
}

static void sc_transfer_block(const ScMirFunc *fn, const ScMirBlock *bb,
                              ScMoveState *st, ScDiagEngine *diag) {
    for (size_t i = 0; i < bb->stmt_count; ++i) {
        const ScMirStmt *s = &bb->stmts[i];
        switch (s->kind) {
            case SC_MIR_INIT:
                if (s->dst.local < fn->local_count) {
                    st[s->dst.local] = SC_MV_INIT;
                }
                break;
            case SC_MIR_WRITE_PLACE:
                if (s->dst.local < fn->local_count && s->dst.field_depth == 0 && !s->dst.has_index) {
                    st[s->dst.local] = SC_MV_INIT;
                }
                break;
            case SC_MIR_READ_PLACE:
                if (diag != nullptr) {
                    sc_check_local_readable(diag, fn, st, s->src.local, s->span);
                }
                break;
            case SC_MIR_MOVE:
                if (diag != nullptr) {
                    sc_check_local_readable(diag, fn, st, s->src.local, s->span);
                }
                if (s->src.local < fn->local_count) {
                    st[s->src.local] = SC_MV_MOVED;
                }
                if (s->dst.local < fn->local_count) {
                    st[s->dst.local] = SC_MV_INIT;
                }
                break;
            case SC_MIR_TAKE:
                if (diag != nullptr) {
                    sc_check_local_readable(diag, fn, st, s->src.local, s->span);
                }
                if (s->dst.local < fn->local_count) {
                    st[s->dst.local] = SC_MV_INIT;
                }
                break;
            case SC_MIR_BORROW:
                if (diag != nullptr) {
                    sc_check_local_readable(diag, fn, st, s->src.local, s->span);
                }
                if (s->dst.local < fn->local_count) {
                    st[s->dst.local] = SC_MV_INIT;
                }
                break;
            case SC_MIR_COPY_BORROW:
                if (s->dst.local < fn->local_count) {
                    st[s->dst.local] = SC_MV_INIT;
                }
                break;
            case SC_MIR_DEREF_READ:
                if (diag != nullptr) {
                    sc_check_local_readable(diag, fn, st, s->src.local, s->span);
                }
                break;
            case SC_MIR_DEREF_WRITE:
                if (diag != nullptr) {
                    sc_check_local_readable(diag, fn, st, s->dst.local, s->span);
                }
                break;
            case SC_MIR_CALL:
                if (s->dst.local < fn->local_count) {
                    st[s->dst.local] = SC_MV_INIT;
                }
                break;
            case SC_MIR_DROP:
                if (s->dst.local < fn->local_count && st[s->dst.local] == SC_MV_INIT) {
                    st[s->dst.local] = SC_MV_DROPPED;
                }
                break;
            case SC_MIR_NULL_CHECK:
            case SC_MIR_ASSUME_NONNULL:
            case SC_MIR_ASSUME_NULL:
            case SC_MIR_TAG_CHECK:
            case SC_MIR_ASSUME_TAG:
            case SC_MIR_RESET_TAG:
            case SC_MIR_ARENA_ENTER:
            case SC_MIR_ARENA_EXIT:
            case SC_MIR_ARENA_RESET:
            case SC_MIR_ARENA_FREE:
            case SC_MIR_BOUNDS_CHECK:
            case SC_MIR_RETURN_VAL:
            case SC_MIR_REF:
                break;
        }
    }
}

static void sc_check_moves_func(ScDiagEngine *diag, const ScMirFunc *fn) {
    if (fn->block_count == 0 || fn->local_count == 0) {
        return;
    }
    size_t n_blocks = fn->block_count;
    size_t n_locals = fn->local_count;

    ScMoveState *in_st = calloc(n_blocks * n_locals, sizeof(ScMoveState));
    ScMoveState *out_st = calloc(n_blocks * n_locals, sizeof(ScMoveState));
    ScMoveState *tmp = calloc(n_locals, sizeof(ScMoveState));
    if (in_st == nullptr || out_st == nullptr || tmp == nullptr) {
        abort();
    }

    /* Entry block starts with all locals UNINIT (params get SC_MIR_INIT at block 0) */
    for (size_t l = 0; l < n_locals; ++l) {
        in_st[l] = SC_MV_UNINIT;
    }

    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t b = 0; b < n_blocks; ++b) {
            const ScMirBlock *bb = &fn->blocks[b];
            if (b > 0) {
                memset(tmp, SC_MV_UNREACHABLE, n_locals * sizeof(ScMoveState));
                for (size_t p = 0; p < bb->pred_count; ++p) {
                    uint32_t pid = bb->preds[p];
                    for (size_t l = 0; l < n_locals; ++l) {
                        tmp[l] = sc_mv_join(tmp[l], out_st[pid * n_locals + l]);
                    }
                }
                memcpy(&in_st[b * n_locals], tmp, n_locals * sizeof(ScMoveState));
            } else {
                memcpy(tmp, &in_st[0], n_locals * sizeof(ScMoveState));
            }

            sc_transfer_block(fn, bb, tmp, nullptr);
            if (memcmp(&out_st[b * n_locals], tmp, n_locals * sizeof(ScMoveState)) != 0) {
                memcpy(&out_st[b * n_locals], tmp, n_locals * sizeof(ScMoveState));
                changed = true;
            }
        }
    }

    /* Final diagnostic pass using converged in_st */
    for (size_t b = 0; b < n_blocks; ++b) {
        memcpy(tmp, &in_st[b * n_locals], n_locals * sizeof(ScMoveState));
        sc_transfer_block(fn, &fn->blocks[b], tmp, diag);
    }

    free(in_st);
    free(out_st);
    free(tmp);
}

bool sc_check_moves(ScDiagEngine *diag, const ScMirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        sc_check_moves_func(diag, &prog->funcs[i]);
    }
    return !sc_diag_has_errors(diag);
}
