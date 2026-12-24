#include "check/check.h"

#include <stdlib.h>
#include <string.h>

typedef enum ScNullState : uint8_t {
    SC_NULL_UNREACHABLE = 0,
    SC_NULL_NONNULL,
    SC_NULL_NULLABLE,
    SC_NULL_NULL,
} ScNullState;

typedef struct ScFlowSlot {
    ScNullState null_st;
    bool has_tag;
    bool tag_unreachable;
    int64_t known_tag;
} ScFlowSlot;

static ScFlowSlot sc_flow_join(ScFlowSlot a, ScFlowSlot b) {
    ScFlowSlot out = {};

    /* Nullability join */
    if (a.null_st == SC_NULL_UNREACHABLE) out.null_st = b.null_st;
    else if (b.null_st == SC_NULL_UNREACHABLE) out.null_st = a.null_st;
    else if (a.null_st == b.null_st) out.null_st = a.null_st;
    else out.null_st = SC_NULL_NULLABLE;

    /* Tagged-union active tag join */
    if (a.tag_unreachable) {
        out.has_tag = b.has_tag;
        out.known_tag = b.known_tag;
        out.tag_unreachable = b.tag_unreachable;
    } else if (b.tag_unreachable) {
        out.has_tag = a.has_tag;
        out.known_tag = a.known_tag;
        out.tag_unreachable = a.tag_unreachable;
    } else if (a.has_tag && b.has_tag && a.known_tag == b.known_tag) {
        out.has_tag = true;
        out.known_tag = a.known_tag;
    } else {
        out.has_tag = false;
    }
    return out;
}

static ScNullState sc_initial_null_state(const ScType *ty) {
    if (ty != nullptr && ty->kind == SC_TY_PTR && ty->ptr.is_nullable) {
        return SC_NULL_NULLABLE;
    }
    if (ty != nullptr && ty->kind == SC_TY_NULLPTR) return SC_NULL_NULL;
    return SC_NULL_NONNULL;
}

/* A whole pointer variable written in place, `p = v`, holds what was stored;
 * one whose address was taken mutably may hold whatever its type allows. */
static bool sc_whole_local(const ScMirFunc *fn, ScMirPlace p) {
    return p.local < fn->local_count && p.field_depth == 0 && !p.has_deref && !p.has_index;
}

/* Forget every tag a test narrowed through a pointer variable: a call, or a
 * whole value stored through some pointer, may have replaced the pointee.
 * A test through a pointer to const survives only if the pointee contains no
 * interior mutability ([[sc::cell]] or opaque forward records). */
static void sc_forget_pointer_tags(const ScMirFunc *fn, ScFlowSlot *st) {
    for (size_t l = 0; l < fn->local_count; ++l) {
        const ScType *t = fn->locals[l].type;
        if (t != nullptr && t->kind == SC_TY_PTR &&
            (t->ptr.inner == nullptr || !t->ptr.inner->is_const ||
             sc_type_is_interior_mutable(t->ptr.inner))) {
            st[l].has_tag = false;
        }
    }
}

static void sc_transfer_flow_block(const ScMirFunc *fn, const ScMirBlock *bb,
                                   ScFlowSlot *st, ScDiagEngine *diag) {
    for (size_t i = 0; i < bb->stmt_count; ++i) {
        const ScMirStmt *s = &bb->stmts[i];
        switch (s->kind) {
            case SC_MIR_INIT:
                if (s->dst.local < fn->local_count) {
                    if (s->src.local < fn->local_count) {
                        st[s->dst.local].null_st = st[s->src.local].null_st;
                    } else {
                        st[s->dst.local].null_st = sc_initial_null_state(fn->locals[s->dst.local].type);
                    }
                    st[s->dst.local].has_tag = false;
                    st[s->dst.local].tag_unreachable = false;
                }
                break;
            case SC_MIR_MOVE:
                if (s->dst.local < fn->local_count && s->src.local < fn->local_count) {
                    st[s->dst.local] = st[s->src.local];
                }
                break;
            case SC_MIR_TAKE:
                if (s->src.local < fn->local_count && s->src.field_depth == 0 &&
                    !s->src.has_index && !s->src.has_deref) {
                    st[s->src.local].null_st = SC_NULL_NULL;
                }
                if (s->dst.local < fn->local_count) {
                    st[s->dst.local].null_st = sc_initial_null_state(fn->locals[s->dst.local].type);
                }
                break;
            case SC_MIR_BORROW:
                if (s->dst.local < fn->local_count) {
                    st[s->dst.local].null_st = SC_NULL_NONNULL;
                }
                /* Through `&u` a callee or a later store may replace the
                 * whole tagged union, tag included. */
                if (s->is_mut && s->src.local < fn->local_count && s->src.field_depth == 0 && !s->src.has_deref) {
                    st[s->src.local].has_tag = false;
                }
                /* Through `&p` a callee or a later store may set `p` to nullptr. */
                if (s->is_mut && sc_whole_local(fn, s->src)) {
                    st[s->src.local].null_st = sc_initial_null_state(fn->locals[s->src.local].type);
                }
                break;
            case SC_MIR_WRITE_PLACE:
                if (sc_whole_local(fn, s->dst)) {
                    st[s->dst.local].null_st = s->src.local < fn->local_count
                                                   ? st[s->src.local].null_st
                                                   : sc_initial_null_state(fn->locals[s->dst.local].type);
                }
                break;
            case SC_MIR_NONNULL_STORE:
                if (diag != nullptr && !s->in_unsafe && s->src.local < fn->local_count &&
                    (st[s->src.local].null_st == SC_NULL_NULLABLE || st[s->src.local].null_st == SC_NULL_NULL)) {
                    sc_diag_emit(diag, SC_DIAG_ERROR, "SC0505", s->span,
                                 "a _Nullable value cannot be stored in a non-nullable pointer slot",
                                 nullptr, 0,
                                 "the value may be nullptr on this control-flow path",
                                 "test it first with `if (p != nullptr) { ... }`, or declare the slot _Nullable");
                }
                break;
            case SC_MIR_CALL:
                sc_forget_pointer_tags(fn, st);
                break;
            case SC_MIR_COPY_BORROW:
                if (s->dst.local < fn->local_count && s->src.local < fn->local_count) {
                    st[s->dst.local].null_st = st[s->src.local].null_st;
                }
                break;
            case SC_MIR_ASSUME_NONNULL:
                if (s->src.local < fn->local_count) {
                    st[s->src.local].null_st = SC_NULL_NONNULL;
                }
                break;
            case SC_MIR_ASSUME_NULL:
                if (s->src.local < fn->local_count) {
                    st[s->src.local].null_st = SC_NULL_NULL;
                }
                break;
            case SC_MIR_ASSUME_TAG:
                if (s->src.local < fn->local_count) {
                    st[s->src.local].has_tag = true;
                    st[s->src.local].tag_unreachable = false;
                    st[s->src.local].known_tag = s->tag_val;
                }
                break;
            case SC_MIR_RESET_TAG:
                if (s->dst.local < fn->local_count) {
                    st[s->dst.local].has_tag = false;
                } else {
                    sc_forget_pointer_tags(fn, st); /* a store through a pointer */
                }
                break;
            case SC_MIR_NULL_CHECK:
                if (diag != nullptr && !s->in_unsafe && s->src.local < fn->local_count) {
                    if (st[s->src.local].null_st != SC_NULL_NONNULL) {
                        sc_diag_emit(diag, SC_DIAG_ERROR, "SC0501", s->span,
                                     "cannot dereference _Nullable pointer without null check",
                                     nullptr, 0,
                                     "pointer may be nullptr on this control-flow path",
                                     "guard the dereference with `if (p != nullptr) { ... }`");
                    }
                }
                break;
            case SC_MIR_TAG_CHECK:
                /* A check naming no local has a base no tag test can narrow. */
                if (diag != nullptr && !s->in_unsafe) {
                    if (s->src.local >= fn->local_count || !st[s->src.local].has_tag ||
                        st[s->src.local].known_tag != s->tag_val) {
                        sc_diag_emit(diag, SC_DIAG_ERROR, "SC0504", s->span,
                                     "cannot access tagged-union variant without proving its active tag",
                                     nullptr, 0,
                                     "active tag is not statically narrowed to this variant on this path",
                                     "guard variant access with `switch (u.tag)` or `if (u.tag == ...)`");
                    }
                }
                break;
            default:
                break;
        }
    }
}

static void sc_check_flow_func(ScDiagEngine *diag, const ScMirFunc *fn) {
    if (fn->block_count == 0 || fn->local_count == 0) {
        return;
    }
    size_t n_blocks = fn->block_count;
    size_t n_locals = fn->local_count;

    ScFlowSlot *in_st = calloc(n_blocks * n_locals, sizeof(ScFlowSlot));
    ScFlowSlot *out_st = calloc(n_blocks * n_locals, sizeof(ScFlowSlot));
    ScFlowSlot *tmp = calloc(n_locals, sizeof(ScFlowSlot));
    if (in_st == nullptr || out_st == nullptr || tmp == nullptr) {
        abort();
    }

    for (size_t l = 0; l < n_locals; ++l) {
        in_st[l] = (ScFlowSlot){
            .null_st = sc_initial_null_state(fn->locals[l].type),
            .has_tag = false,
            .tag_unreachable = false,
        };
    }

    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t b = 0; b < n_blocks; ++b) {
            const ScMirBlock *bb = &fn->blocks[b];
            if (b > 0) {
                for (size_t l = 0; l < n_locals; ++l) {
                    tmp[l] = (ScFlowSlot){ .null_st = SC_NULL_UNREACHABLE, .tag_unreachable = true };
                }
                for (size_t p = 0; p < bb->pred_count; ++p) {
                    uint32_t pid = bb->preds[p];
                    for (size_t l = 0; l < n_locals; ++l) {
                        tmp[l] = sc_flow_join(tmp[l], out_st[pid * n_locals + l]);
                    }
                }
                memcpy(&in_st[b * n_locals], tmp, n_locals * sizeof(ScFlowSlot));
            } else {
                memcpy(tmp, &in_st[0], n_locals * sizeof(ScFlowSlot));
            }
            sc_transfer_flow_block(fn, bb, tmp, nullptr);
            if (memcmp(&out_st[b * n_locals], tmp, n_locals * sizeof(ScFlowSlot)) != 0) {
                memcpy(&out_st[b * n_locals], tmp, n_locals * sizeof(ScFlowSlot));
                changed = true;
            }
        }
    }

    for (size_t b = 0; b < n_blocks; ++b) {
        memcpy(tmp, &in_st[b * n_locals], n_locals * sizeof(ScFlowSlot));
        sc_transfer_flow_block(fn, &fn->blocks[b], tmp, diag);
    }

    free(in_st);
    free(out_st);
    free(tmp);
}

bool sc_check_flow(ScDiagEngine *diag, const ScMirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        sc_check_flow_func(diag, &prog->funcs[i]);
    }
    return !sc_diag_has_errors(diag);
}
