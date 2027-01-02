/*
 * Pure Safe C23 nullability & tagged-union dataflow core (Stage 19a):
 *   - 4x4 ScNullState + tagged-union active-tag lattice join (flow_join)
 *   - Initial nullability state & whole-local predicates
 *     (flow_initial_null_state, flow_whole_local)
 *   - Interior-mutable / non-const pointer-tag invalidation
 *     (flow_local_forgets_tag, flow_forget_pointer_tags)
 *   - MIR basic-block transfer across all ScMirStmtKind variants with exact
 *     in_unsafe gating and structured diagnostic-event recording
 *     (flow_transfer_block)
 *   - Iterative CFG fixpoint solver and post-convergence diagnostic pass
 *     (flow_solve_func)
 *
 * Emitted as the 22nd standalone library unit (`flowck_sc.{c,h}`) by Stage 0
 * and wrapped by `src/check/flowck_host.c` to preserve the exact
 * `src/check/check.h` ABI (`sc_check_flow`). Zero `__unsafe`, zero heap
 * allocation, `<stddef.h>` and `<stdint.h>` only, zero `<stdckdint.h>`,
 * zero `<math.h>`, zero recursion, explicit unsigned numeric literals, and
 * zero `sync.h` leakage.
 */

#include <stddef.h>
#include <stdint.h>

/* Matches ScNullState in src/check/flowck.c. */
enum FlowNullState : uint8_t {
    FLOW_NULL_UNREACHABLE = 0U,
    FLOW_NULL_NONNULL = 1U,
    FLOW_NULL_NULLABLE = 2U,
    FLOW_NULL_NULL = 3U,
};

/* Matches ScMirStmtKind in src/mir/mir.h. */
enum FlowStmtKind : uint8_t {
    FLOW_MIR_INIT = 0U,
    FLOW_MIR_MOVE = 1U,
    FLOW_MIR_TAKE = 2U,
    FLOW_MIR_BORROW = 3U,
    FLOW_MIR_COPY_BORROW = 4U,
    FLOW_MIR_READ_PLACE = 5U,
    FLOW_MIR_WRITE_PLACE = 6U,
    FLOW_MIR_DEREF_READ = 7U,
    FLOW_MIR_DEREF_WRITE = 8U,
    FLOW_MIR_NULL_CHECK = 9U,
    FLOW_MIR_ASSUME_NONNULL = 10U,
    FLOW_MIR_ASSUME_NULL = 11U,
    FLOW_MIR_TAG_CHECK = 12U,
    FLOW_MIR_ASSUME_TAG = 13U,
    FLOW_MIR_RESET_TAG = 14U,
    FLOW_MIR_ARENA_ENTER = 15U,
    FLOW_MIR_ARENA_EXIT = 16U,
    FLOW_MIR_ARENA_RESET = 17U,
    FLOW_MIR_ARENA_FREE = 18U,
    FLOW_MIR_BOUNDS_CHECK = 19U,
    FLOW_MIR_CALL = 20U,
    FLOW_MIR_DROP = 21U,
    FLOW_MIR_RETURN_VAL = 22U,
    FLOW_MIR_REF = 23U,
    FLOW_MIR_NONNULL_STORE = 24U,
};

/* Matches ScTypeKind in src/sema/type.h. */
enum FlowTypeKind : uint8_t {
    FLOW_TY_ERROR = 0U,
    FLOW_TY_PRIM = 1U,
    FLOW_TY_STRUCT = 2U,
    FLOW_TY_ENUM = 3U,
    FLOW_TY_PTR = 4U,
    FLOW_TY_ARRAY = 5U,
    FLOW_TY_SLICE = 6U,
    FLOW_TY_BITINT = 7U,
    FLOW_TY_NULLPTR = 8U,
    FLOW_TY_FUNC = 9U,
};

enum FlowDiagKind : uint8_t {
    FLOW_DIAG_NONE = 0U,
    FLOW_DIAG_SC0501 = 1U,
    FLOW_DIAG_SC0504 = 2U,
    FLOW_DIAG_SC0505 = 3U,
};

struct FlowSlot {
    enum FlowNullState null_st;
    bool has_tag;
    bool tag_unreachable;
    int64_t known_tag;
};

struct FlowLocalDesc {
    bool has_type;
    enum FlowTypeKind type_kind;
    bool ptr_is_nullable;
    bool ptr_has_inner;
    bool ptr_inner_is_const;
    bool ptr_inner_is_interior_mutable;
};

struct FlowPlaceDesc {
    uint32_t local;
    uint8_t field_depth;
    bool has_deref;
    bool has_index;
};

struct FlowStmtDesc {
    enum FlowStmtKind kind;
    struct FlowPlaceDesc dst;
    struct FlowPlaceDesc src;
    bool is_mut;
    bool in_unsafe;
    int64_t tag_val;
};

struct FlowBlockDesc {
    size_t stmt_start;
    size_t stmt_count;
    size_t pred_start;
    size_t pred_count;
};

struct FlowDiagEvent {
    enum FlowDiagKind kind;
    uint32_t block_idx;
    uint32_t stmt_idx;
};

static bool flow_slot_equal(struct FlowSlot a, struct FlowSlot b) {
    return a.null_st == b.null_st &&
           a.has_tag == b.has_tag &&
           a.tag_unreachable == b.tag_unreachable &&
           a.known_tag == b.known_tag;
}

struct FlowSlot flow_join(struct FlowSlot a, struct FlowSlot b) {
    struct FlowSlot out = {
        .null_st = FLOW_NULL_UNREACHABLE,
        .has_tag = false,
        .tag_unreachable = false,
        .known_tag = 0,
    };

    /* Nullability join */
    if (a.null_st == FLOW_NULL_UNREACHABLE) {
        out.null_st = b.null_st;
    } else if (b.null_st == FLOW_NULL_UNREACHABLE) {
        out.null_st = a.null_st;
    } else if (a.null_st == b.null_st) {
        out.null_st = a.null_st;
    } else {
        out.null_st = FLOW_NULL_NULLABLE;
    }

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

enum FlowNullState flow_initial_null_state(struct FlowLocalDesc desc) {
    if (desc.has_type && desc.type_kind == FLOW_TY_PTR && desc.ptr_is_nullable) {
        return FLOW_NULL_NULLABLE;
    }
    if (desc.has_type && desc.type_kind == FLOW_TY_NULLPTR) {
        return FLOW_NULL_NULL;
    }
    return FLOW_NULL_NONNULL;
}

bool flow_whole_local(size_t local_count, struct FlowPlaceDesc place) {
    return (size_t)place.local < local_count &&
           place.field_depth == 0U &&
           !place.has_deref &&
           !place.has_index;
}

bool flow_local_forgets_tag(struct FlowLocalDesc desc) {
    return desc.has_type &&
           desc.type_kind == FLOW_TY_PTR &&
           (!desc.ptr_has_inner || !desc.ptr_inner_is_const || desc.ptr_inner_is_interior_mutable);
}

void flow_forget_pointer_tags(const struct FlowLocalDesc[_Slice] locals,
                              struct FlowSlot[_Slice] st) {
    for (size_t l = 0U; l < locals.len; ++l) {
        if (flow_local_forgets_tag(locals[l])) {
            st[l].has_tag = false;
        }
    }
}

size_t flow_transfer_block(const struct FlowLocalDesc[_Slice] locals,
                           const struct FlowStmtDesc[_Slice] stmts,
                           size_t stmt_start,
                           size_t stmt_count,
                           uint32_t block_idx,
                           struct FlowSlot[_Slice] st,
                           bool emit_diags,
                           struct FlowDiagEvent[_Slice] diags,
                           size_t diag_offset) {
    const size_t n_locals = locals.len;
    size_t emitted = 0U;
    for (size_t i = 0U; i < stmt_count; ++i) {
        const struct FlowStmtDesc s = stmts[stmt_start + i];
        switch (s.kind) {
            case FLOW_MIR_INIT:
                if ((size_t)s.dst.local < n_locals) {
                    const size_t dst = (size_t)s.dst.local;
                    if ((size_t)s.src.local < n_locals) {
                        st[dst].null_st = st[(size_t)s.src.local].null_st;
                    } else {
                        st[dst].null_st = flow_initial_null_state(locals[dst]);
                    }
                    st[dst].has_tag = false;
                    st[dst].tag_unreachable = false;
                }
                break;
            case FLOW_MIR_MOVE:
                if ((size_t)s.dst.local < n_locals && (size_t)s.src.local < n_locals) {
                    st[(size_t)s.dst.local] = st[(size_t)s.src.local];
                }
                break;
            case FLOW_MIR_TAKE:
                if (flow_whole_local(n_locals, s.src)) {
                    st[(size_t)s.src.local].null_st = FLOW_NULL_NULL;
                }
                if ((size_t)s.dst.local < n_locals) {
                    const size_t dst = (size_t)s.dst.local;
                    st[dst].null_st = flow_initial_null_state(locals[dst]);
                }
                break;
            case FLOW_MIR_BORROW:
                if ((size_t)s.dst.local < n_locals) {
                    st[(size_t)s.dst.local].null_st = FLOW_NULL_NONNULL;
                }
                if (s.is_mut && (size_t)s.src.local < n_locals &&
                    s.src.field_depth == 0U && !s.src.has_deref) {
                    st[(size_t)s.src.local].has_tag = false;
                }
                if (s.is_mut && flow_whole_local(n_locals, s.src)) {
                    const size_t src = (size_t)s.src.local;
                    st[src].null_st = flow_initial_null_state(locals[src]);
                }
                break;
            case FLOW_MIR_WRITE_PLACE:
                if (flow_whole_local(n_locals, s.dst)) {
                    const size_t dst = (size_t)s.dst.local;
                    if ((size_t)s.src.local < n_locals) {
                        st[dst].null_st = st[(size_t)s.src.local].null_st;
                    } else {
                        st[dst].null_st = flow_initial_null_state(locals[dst]);
                    }
                }
                break;
            case FLOW_MIR_NONNULL_STORE:
                if (emit_diags && !s.in_unsafe && (size_t)s.src.local < n_locals) {
                    const enum FlowNullState ns = st[(size_t)s.src.local].null_st;
                    if (ns == FLOW_NULL_NULLABLE || ns == FLOW_NULL_NULL) {
                        diags[diag_offset + emitted] = (struct FlowDiagEvent){
                            .kind = FLOW_DIAG_SC0505,
                            .block_idx = block_idx,
                            .stmt_idx = (uint32_t)i,
                        };
                        ++emitted;
                    }
                }
                break;
            case FLOW_MIR_CALL:
                flow_forget_pointer_tags(locals, st);
                break;
            case FLOW_MIR_COPY_BORROW:
                if ((size_t)s.dst.local < n_locals && (size_t)s.src.local < n_locals) {
                    st[(size_t)s.dst.local].null_st = st[(size_t)s.src.local].null_st;
                }
                break;
            case FLOW_MIR_ASSUME_NONNULL:
                if ((size_t)s.src.local < n_locals) {
                    st[(size_t)s.src.local].null_st = FLOW_NULL_NONNULL;
                }
                break;
            case FLOW_MIR_ASSUME_NULL:
                if ((size_t)s.src.local < n_locals) {
                    st[(size_t)s.src.local].null_st = FLOW_NULL_NULL;
                }
                break;
            case FLOW_MIR_ASSUME_TAG:
                if ((size_t)s.src.local < n_locals) {
                    const size_t src = (size_t)s.src.local;
                    st[src].has_tag = true;
                    st[src].tag_unreachable = false;
                    st[src].known_tag = s.tag_val;
                }
                break;
            case FLOW_MIR_RESET_TAG:
                if ((size_t)s.dst.local < n_locals) {
                    st[(size_t)s.dst.local].has_tag = false;
                } else {
                    flow_forget_pointer_tags(locals, st);
                }
                break;
            case FLOW_MIR_NULL_CHECK:
                if (emit_diags && !s.in_unsafe && (size_t)s.src.local < n_locals) {
                    if (st[(size_t)s.src.local].null_st != FLOW_NULL_NONNULL) {
                        diags[diag_offset + emitted] = (struct FlowDiagEvent){
                            .kind = FLOW_DIAG_SC0501,
                            .block_idx = block_idx,
                            .stmt_idx = (uint32_t)i,
                        };
                        ++emitted;
                    }
                }
                break;
            case FLOW_MIR_TAG_CHECK:
                if (emit_diags && !s.in_unsafe) {
                    const bool ok = (size_t)s.src.local < n_locals &&
                                    st[(size_t)s.src.local].has_tag &&
                                    st[(size_t)s.src.local].known_tag == s.tag_val;
                    if (!ok) {
                        diags[diag_offset + emitted] = (struct FlowDiagEvent){
                            .kind = FLOW_DIAG_SC0504,
                            .block_idx = block_idx,
                            .stmt_idx = (uint32_t)i,
                        };
                        ++emitted;
                    }
                }
                break;
            default:
                break;
        }
    }
    return emitted;
}

size_t flow_solve_func(const struct FlowLocalDesc[_Slice] locals,
                       const struct FlowBlockDesc[_Slice] blocks,
                       const uint32_t[_Slice] preds,
                       const struct FlowStmtDesc[_Slice] stmts,
                       struct FlowSlot[_Slice] in_st,
                       struct FlowSlot[_Slice] out_st,
                       struct FlowSlot[_Slice] tmp,
                       bool emit_diags,
                       struct FlowDiagEvent[_Slice] diags) {
    const size_t n_blocks = blocks.len;
    const size_t n_locals = locals.len;
    if (n_blocks == 0U || n_locals == 0U) {
        return 0U;
    }

    const size_t total_slots = n_blocks * n_locals;
    const struct FlowSlot zero_slot = {
        .null_st = FLOW_NULL_UNREACHABLE,
        .has_tag = false,
        .tag_unreachable = false,
        .known_tag = 0,
    };
    for (size_t i = 0U; i < total_slots; ++i) {
        in_st[i] = zero_slot;
        out_st[i] = zero_slot;
    }

    for (size_t l = 0U; l < n_locals; ++l) {
        in_st[l] = (struct FlowSlot){
            .null_st = flow_initial_null_state(locals[l]),
            .has_tag = false,
            .tag_unreachable = false,
            .known_tag = 0,
        };
    }

    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t b = 0U; b < n_blocks; ++b) {
            const struct FlowBlockDesc bb = blocks[b];
            const size_t row = b * n_locals;
            if (b > 0U) {
                for (size_t l = 0U; l < n_locals; ++l) {
                    tmp[l] = (struct FlowSlot){
                        .null_st = FLOW_NULL_UNREACHABLE,
                        .has_tag = false,
                        .tag_unreachable = true,
                        .known_tag = 0,
                    };
                }
                for (size_t p = 0U; p < bb.pred_count; ++p) {
                    const size_t pid = (size_t)preds[bb.pred_start + p];
                    const size_t pred_row = pid * n_locals;
                    for (size_t l = 0U; l < n_locals; ++l) {
                        tmp[l] = flow_join(tmp[l], out_st[pred_row + l]);
                    }
                }
                for (size_t l = 0U; l < n_locals; ++l) {
                    in_st[row + l] = tmp[l];
                }
            } else {
                for (size_t l = 0U; l < n_locals; ++l) {
                    tmp[l] = in_st[l];
                }
            }

            (void)flow_transfer_block(locals, stmts, bb.stmt_start, bb.stmt_count,
                                      (uint32_t)b, tmp, false, diags, 0U);

            bool diff = false;
            for (size_t l = 0U; l < n_locals; ++l) {
                if (!flow_slot_equal(out_st[row + l], tmp[l])) {
                    diff = true;
                    break;
                }
            }
            if (diff) {
                for (size_t l = 0U; l < n_locals; ++l) {
                    out_st[row + l] = tmp[l];
                }
                changed = true;
            }
        }
    }

    if (!emit_diags) {
        return 0U;
    }

    size_t emitted = 0U;
    for (size_t b = 0U; b < n_blocks; ++b) {
        const struct FlowBlockDesc bb = blocks[b];
        const size_t row = b * n_locals;
        for (size_t l = 0U; l < n_locals; ++l) {
            tmp[l] = in_st[row + l];
        }
        emitted += flow_transfer_block(locals, stmts, bb.stmt_start, bb.stmt_count,
                                       (uint32_t)b, tmp, true, diags, emitted);
    }
    return emitted;
}
