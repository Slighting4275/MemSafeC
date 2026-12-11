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

/* ADR 0001 decision 2: moves are tracked per variable, so a struct that drops
 * its fields (drop glue or a custom destructor) cannot give one of them away
 * on its own: the drop at its scope end would drop that field a second time.
 * A _Nullable pointer field is emptied with _Take instead. */
static void sc_check_partial_move(ScDiagEngine *diag, const ScMirFunc *fn, const ScMirStmt *s) {
    if (s->src.local >= fn->local_count || s->src.field_depth == 0 || s->src.has_deref) return;
    const ScType *root = fn->locals[s->src.local].type;
    if (root == nullptr || root->kind != SC_TY_STRUCT || !sc_type_is_owned(root)) return;
    sc_diag_error(diag, "SC0306", s->span,
                  "cannot move an owned field out of a struct that drops its fields; empty the field with _Take");
}

/* A statement moving `loc` out whole, preferring one earlier in `bb`, for
 * the secondary label of SC0308. */
static const ScMirStmt *sc_find_move(const ScMirFunc *fn, const ScMirBlock *bb, size_t before, uint32_t loc) {
    for (size_t i = before; i > 0; --i) {
        const ScMirStmt *s = &bb->stmts[i - 1];
        if (s->kind == SC_MIR_MOVE && s->src.local == loc && s->src.field_depth == 0 && !s->src.has_deref) return s;
    }
    for (size_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
            const ScMirStmt *s = &fn->blocks[b].stmts[i];
            if (s->kind == SC_MIR_MOVE && s->src.local == loc && s->src.field_depth == 0 && !s->src.has_deref) return s;
        }
    }
    return nullptr;
}

/* ADR 0002 decisions 1 and 3: an assignment of an owned value decides at the
 * write, after the right-hand side, whether the place still owns a value. A
 * variable that owns one on some paths only would need a drop flag. An owned
 * field written in place needs its whole struct live, or the value it gets
 * would leak with the struct, which is not dropped. A place behind a pointer
 * or an index is not the variable's to judge. */
static void sc_check_overwrite(ScDiagEngine *diag, const ScMirFunc *fn, const ScMirBlock *bb, size_t at,
                               const ScMoveState *must, const ScMoveState *may) {
    const ScMirStmt *s = &bb->stmts[at];
    uint32_t loc = s->dst.local;
    if (loc >= fn->local_count || s->dst.has_deref || s->dst.has_index || !sc_type_is_owned(s->value_type)) return;
    ScMoveState now = must[loc];
    if (now == SC_MV_INIT || now == SC_MV_UNREACHABLE) return;
    if (s->dst.field_depth == 0) {
        if (may[loc] != SC_MV_INIT) return; /* dead on every path: the store re-initializes it */
        const ScMirStmt *mv = sc_find_move(fn, bb, at, loc);
        ScDiagLabel lbl = {
            .span = mv != nullptr ? mv->span : fn->locals[loc].span,
            .message = mv != nullptr ? "moved here on some paths" : "declared here, left without a value on some paths",
            .is_primary = false,
        };
        sc_diag_emit(diag, SC_DIAG_ERROR, "SC0308", s->span,
                     "overwriting an owned variable that is moved on only some paths",
                     &lbl, 1,
                     "on the other paths it still owns a value, and nothing records which",
                     "assign it on every path, or empty it with `_Take` first");
        return;
    }
    bool uninit = now == SC_MV_UNINIT || now == SC_MV_MAYBE_UNINIT;
    sc_diag_emit(diag, SC_DIAG_ERROR, uninit ? "SC0301" : "SC0302", s->span,
                 uninit ? "writing an owned field of a struct that may be uninitialized"
                        : "writing an owned field of a struct that may have been moved",
                 nullptr, 0,
                 "the struct is not dropped, so the value written here would leak",
                 "assign the whole struct instead");
}

static void sc_transfer_stmt(const ScMirFunc *fn, const ScMirStmt *s, ScMoveState *st, ScDiagEngine *diag) {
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
                sc_check_partial_move(diag, fn, s);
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
            /* An overwrite's drop takes the old value; the write that follows
             * leaves the place holding the new one. */
            if (s->exit_action != nullptr && s->exit_action->overwrite) break;
            /* Whatever it held, the variable is gone after its drop. Mapping
             * only INIT to DROPPED kept MOVED as MOVED, which made the transfer
             * non-monotone (DROPPED and MOVED join to MAYBE_UNINIT): a loop
             * after the drop could carry two alternating states round its back
             * edge, and the fixed point never settled. */
            if (s->dst.local < fn->local_count && st[s->dst.local] != SC_MV_UNREACHABLE) {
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
        case SC_MIR_NONNULL_STORE:
            break;
    }
}


static void sc_transfer_block(const ScMirFunc *fn, const ScMirBlock *bb, ScMoveState *st, ScDiagEngine *diag) {
    for (size_t i = 0; i < bb->stmt_count; ++i) sc_transfer_stmt(fn, &bb->stmts[i], st, diag);
}

/* For the may-own pass: a value set on any path counts as set. */
static ScMoveState sc_mv_join_may(ScMoveState a, ScMoveState b) {
    if (a == SC_MV_INIT || b == SC_MV_INIT) return SC_MV_INIT;
    return sc_mv_join(a, b);
}

/* Iterate the block states to a fixed point under `join`. */
static void sc_moves_fixpoint(const ScMirFunc *fn, ScMoveState (*join)(ScMoveState, ScMoveState),
                              ScMoveState *in_st, ScMoveState *out_st, ScMoveState *tmp) {
    size_t n_blocks = fn->block_count;
    size_t n_locals = fn->local_count;
    /* Entry block starts with all locals UNINIT (params get SC_MIR_INIT at
     * block 0), except statics: static storage duration starts zero-filled
     * and outlives every call. */
    for (size_t l = 0; l < n_locals; ++l) in_st[l] = fn->locals[l].is_static ? SC_MV_INIT : SC_MV_UNINIT;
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
                        tmp[l] = join(tmp[l], out_st[pid * n_locals + l]);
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
}

/* Record, for the exit plan, whether the dropped variable owns its value
 * here; an action lowered on several paths (a defer body) keeps what holds
 * on all of them. */
static void sc_record_owns(ScExitAction *a, ScMoveState must, ScMoveState may) {
    if (must == SC_MV_UNREACHABLE) return;
    ScExitOwns now = must == SC_MV_INIT ? SC_OWNS_YES : (may == SC_MV_INIT ? SC_OWNS_MAYBE : SC_OWNS_NO);
    if (a->owns == SC_OWNS_UNKNOWN) a->owns = now;
    else if (a->owns != now) a->owns = SC_OWNS_MAYBE;
}

/* ADR 0004: a variable gets a drop flag when one of its scope-exit drops
 * may or may not find a value (`owns == MAYBE`). The flag is marked on the
 * AST the backends lower: on the declaration, on every identifier that moves
 * the variable out (the flag is cleared there) and on every assignment of the
 * whole variable (it is set there). The drop tests it because its `owns` is
 * MAYBE. */
static void sc_mark_drop_flags(const ScMirFunc *fn) {
    size_t n_locals = fn->local_count;
    bool *flagged = calloc(n_locals, sizeof(bool));
    if (flagged == nullptr) abort();
    bool any = false;
    for (size_t b = 0; b < fn->block_count; ++b) {
        const ScMirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->stmt_count; ++i) {
            const ScMirStmt *s = &bb->stmts[i];
            if (s->kind != SC_MIR_DROP || s->exit_action == nullptr || s->exit_action->overwrite) continue;
            if (s->dst.local >= n_locals || s->exit_action->owns != SC_OWNS_MAYBE) continue;
            if (fn->locals[s->dst.local].decl == nullptr) continue;
            flagged[s->dst.local] = true;
            any = true;
        }
    }
    if (any) {
        for (size_t l = 0; l < n_locals; ++l) {
            if (!flagged[l]) continue;
            /* The declaration is the program's own AST, which the move checker
             * annotates as the type checker annotates it with exit plans. */
            if (fn->locals[l].is_param) ((ScParam *)fn->locals[l].decl)->drop_flag = true;
            else ((ScStmt *)fn->locals[l].decl)->var.drop_flag = true;
        }
        for (size_t b = 0; b < fn->block_count; ++b) {
            const ScMirBlock *bb = &fn->blocks[b];
            for (size_t i = 0; i < bb->stmt_count; ++i) {
                const ScMirStmt *s = &bb->stmts[i];
                if (s->origin == nullptr) continue;
                if (s->kind == SC_MIR_MOVE && s->src.local < n_locals && flagged[s->src.local] &&
                    s->src.field_depth == 0 && !s->src.has_deref && !s->src.has_index) {
                    s->origin->clears_drop_flag = true;
                } else if (s->kind == SC_MIR_WRITE_PLACE && s->dst.local < n_locals && flagged[s->dst.local] &&
                           s->dst.field_depth == 0 && !s->dst.has_deref && !s->dst.has_index) {
                    s->origin->sets_drop_flag = true;
                    ScExitAction *overwrite = s->origin->binary.overwrite;
                    if (overwrite != nullptr && overwrite->overwrite_store != nullptr) {
                        overwrite->overwrite_store->sets_drop_flag = true;
                    }
                }
            }
        }
    }
    free(flagged);
}

static void sc_check_moves_func(ScDiagEngine *diag, const ScMirFunc *fn) {
    if (fn->block_count == 0 || fn->local_count == 0) {
        return;
    }
    size_t n_blocks = fn->block_count;
    size_t n_locals = fn->local_count;

    ScMoveState *in_st = calloc(n_blocks * n_locals, sizeof(ScMoveState));
    ScMoveState *out_st = calloc(n_blocks * n_locals, sizeof(ScMoveState));
    ScMoveState *may_in = calloc(n_blocks * n_locals, sizeof(ScMoveState));
    ScMoveState *tmp = calloc(n_locals, sizeof(ScMoveState));
    ScMoveState *may = calloc(n_locals, sizeof(ScMoveState));
    if (in_st == nullptr || out_st == nullptr || may_in == nullptr || tmp == nullptr || may == nullptr) {
        abort();
    }

    /* "May own" only matters where a dropped variable's must-state is not INIT. */
    sc_moves_fixpoint(fn, sc_mv_join_may, may_in, out_st, tmp);
    memset(out_st, 0, n_blocks * n_locals * sizeof(ScMoveState));
    sc_moves_fixpoint(fn, sc_mv_join, in_st, out_st, tmp);

    /* Final diagnostic pass using converged in_st */
    for (size_t b = 0; b < n_blocks; ++b) {
        const ScMirBlock *bb = &fn->blocks[b];
        memcpy(tmp, &in_st[b * n_locals], n_locals * sizeof(ScMoveState));
        memcpy(may, &may_in[b * n_locals], n_locals * sizeof(ScMoveState));
        for (size_t i = 0; i < bb->stmt_count; ++i) {
            const ScMirStmt *s = &bb->stmts[i];
            if (s->kind == SC_MIR_DROP && s->exit_action != nullptr && s->dst.local < n_locals) {
                sc_record_owns(s->exit_action, tmp[s->dst.local], may[s->dst.local]);
            } else if (s->kind == SC_MIR_DROP && s->exit_action != nullptr && s->exit_action->overwrite) {
                /* ADR 0002 decision 3: safe code empties a place behind a
                 * pointer only with _Take, so it always holds a value or nullptr. */
                sc_record_owns(s->exit_action, SC_MV_INIT, SC_MV_INIT);
            }
            if (s->kind == SC_MIR_DROP && s->exit_action != nullptr && s->exit_action->in_value &&
                s->exit_action->owns != SC_OWNS_NO && s->exit_action->owns != SC_OWNS_UNKNOWN) {
                sc_diag_emit(diag, SC_DIAG_ERROR, "SC0309", s->span,
                             "an assignment that drops the value it overwrites must be a statement of its own",
                             nullptr, 0,
                             "the old value is dropped after the store, which needs a statement to run in",
                             "assign in its own statement, then use the variable");
            }
            if (s->kind == SC_MIR_WRITE_PLACE) sc_check_overwrite(diag, fn, bb, i, tmp, may);
            sc_transfer_stmt(fn, s, tmp, diag);
            sc_transfer_stmt(fn, s, may, nullptr);
        }
    }
    sc_mark_drop_flags(fn);

    free(in_st);
    free(out_st);
    free(may_in);
    free(tmp);
    free(may);
}

bool sc_check_moves(ScDiagEngine *diag, const ScMirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        sc_check_moves_func(diag, &prog->funcs[i]);
    }
    return !sc_diag_has_errors(diag);
}
