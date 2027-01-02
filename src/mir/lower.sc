/*
 * Pure Safe C23 MIR lowerer core (Stage 18a):
 *   - CFG reachability BFS for switch fallthrough checking (sc_check_fallthrough)
 *   - Null-comparison and tagged-union narrowing plans, enum discriminant lookup,
 *     and tagged-union variant lookup (sc_match_null_cmp, sc_tag_test_subject,
 *     sc_match_tag_cmp, sc_variant_of, sc_check_variant)
 *   - Owned move rejection classifier (SC0306 indexed array element vs SC0307
 *     behind pointer)
 *   - Span equality, computed place, and borrow-through field-path & overlap
 *     projection (sc_same_span, sc_computed_place, sc_borrow_through)
 *   - Lock-step classification, guarded-root checks, and compound-assignment
 *     predicates (sc_is_compound_assign, sc_guarded_root, sc_lock_assign,
 *     sc_lock_call, sc_lock_steps)
 *   - Selection mutability & rewrite plans (sc_expect_selects, sc_rewrites_place)
 *   - Checked Safe C23 mirrors of src/mir/mir.h inline helpers
 *     (sc_place_conflicts, sc_loan_object)
 *
 * Emitted as a standalone library unit (`lower_sc.{c,h}`) by Stage 0 and
 * wrapped by `src/mir/lower_host.c` to preserve the exact `src/mir/lower.h`
 * ABI and all live proof anchors (all 12 check_validator_input modes and
 * GD19 whole-file scope invariants). Zero `__unsafe`, zero heap allocation,
 * `<stddef.h>` and `<stdint.h>` only, zero `<stdckdint.h>`, zero `<math.h>`,
 * zero recursion, explicit unsigned numeric literals, and zero `sync.h` leakage.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t MIR_NONE_VAL = 4294967295U;
static constexpr uint8_t MIR_PLACE_DEPTH_MAX = 8U;

/* Matches ScMirTermKind in src/mir/mir.h. */
enum MirTermKind : uint8_t {
    MIR_TERM_NONE = 0U,
    MIR_TERM_GOTO = 1U,
    MIR_TERM_BRANCH = 2U,
    MIR_TERM_RETURN = 3U,
};

/* Matches ScMirLockKind in src/mir/mir.h. */
enum MirLockKind : uint8_t {
    MIR_LOCK_NEED = 0U,
    MIR_LOCK_LEND = 1U,
    MIR_LOCK_GUARD = 2U,
    MIR_LOCK_TAKE = 3U,
    MIR_LOCK_RETURN = 4U,
    MIR_LOCK_GIVE = 5U,
};

/* Matches ScExprKind in src/front/ast.h. */
enum MirExprKind : uint8_t {
    MIR_EXPR_INT = 0U,
    MIR_EXPR_FLOAT = 1U,
    MIR_EXPR_BOOL = 2U,
    MIR_EXPR_CHAR = 3U,
    MIR_EXPR_STR = 4U,
    MIR_EXPR_NULLPTR = 5U,
    MIR_EXPR_IDENT = 6U,
    MIR_EXPR_UNARY = 7U,
    MIR_EXPR_BINARY = 8U,
    MIR_EXPR_TERNARY = 9U,
    MIR_EXPR_CALL = 10U,
    MIR_EXPR_MEMBER = 11U,
    MIR_EXPR_INDEX = 12U,
    MIR_EXPR_SUBSLICE = 13U,
    MIR_EXPR_TAKE = 14U,
    MIR_EXPR_BIT_CAST = 15U,
    MIR_EXPR_CAST = 16U,
    MIR_EXPR_TYPE_QUERY = 17U,
    MIR_EXPR_SIZEOF_EXPR = 18U,
    MIR_EXPR_INIT_LIST = 19U,
    MIR_EXPR_ARENA_ALLOC = 20U,
    MIR_EXPR_DROP_FREE = 21U,
    MIR_EXPR_GENERIC = 22U,
};

/* Matches ScTypeKind in src/sema/type.h. */
enum MirTypeKind : uint8_t {
    MIR_TY_ERROR = 0U,
    MIR_TY_PRIM = 1U,
    MIR_TY_STRUCT = 2U,
    MIR_TY_ENUM = 3U,
    MIR_TY_PTR = 4U,
    MIR_TY_ARRAY = 5U,
    MIR_TY_SLICE = 6U,
    MIR_TY_BITINT = 7U,
    MIR_TY_NULLPTR = 8U,
    MIR_TY_FUNC = 9U,
};

/* Exact ScTokKind numeric values from src/front/token.h. */
enum MirTokKind : uint16_t {
    MIR_TOK_EOF = 0U,
    MIR_TOK_PLUSPLUS = 86U,
    MIR_TOK_PLUS_EQ = 87U,
    MIR_TOK_MINUSMINUS = 89U,
    MIR_TOK_MINUS_EQ = 90U,
    MIR_TOK_STAR = 91U,
    MIR_TOK_STAR_EQ = 92U,
    MIR_TOK_SLASH_EQ = 94U,
    MIR_TOK_PERCENT_EQ = 96U,
    MIR_TOK_AMP = 97U,
    MIR_TOK_AMP_EQ = 99U,
    MIR_TOK_PIPE_EQ = 102U,
    MIR_TOK_CARET_EQ = 104U,
    MIR_TOK_BANG_EQ = 107U,
    MIR_TOK_EQ = 108U,
    MIR_TOK_EQEQ = 109U,
    MIR_TOK_LSHIFT_EQ = 113U,
    MIR_TOK_RSHIFT_EQ = 117U,
};

/* Exact ScBuiltinId numeric values from src/sema/builtins.h. */
enum MirBuiltinKind : uint8_t {
    MIR_BI_LOCK_ACQUIRE = 20U,
    MIR_BI_MUTEX_LOCK = 28U,
    MIR_BI_MUTEX_UNLOCK = 29U,
    MIR_BI_NONE = 58U,
};

enum MirMoveReject : uint8_t {
    MIR_MOVE_OK = 0U,
    MIR_MOVE_INDEXED = 1U,    /* SC0306 */
    MIR_MOVE_BEHIND_PTR = 2U, /* SC0307 */
};

enum MirExpectAction : uint8_t {
    MIR_EXPECT_NONE = 0U,
    MIR_EXPECT_UNARY_OPERAND = 1U,
    MIR_EXPECT_TAKE_PLACE = 2U,
    MIR_EXPECT_SUBSLICE_BASE = 3U,
    MIR_EXPECT_CALL_ARGS = 4U,
};

enum MirLockAction : uint8_t {
    MIR_LOCK_ACT_NONE = 0U,
    MIR_LOCK_ACT_NEED_SELF = 1U,
    MIR_LOCK_ACT_NEED_TAKE = 2U,
    MIR_LOCK_ACT_LEND_SUBSLICE = 3U,
    MIR_LOCK_ACT_ASSIGN = 4U,
    MIR_LOCK_ACT_CALL = 5U,
    MIR_LOCK_ACT_LEND_UNARY = 6U,
    MIR_LOCK_ACT_NEED_UNARY = 7U,
};

/* ---- CFG reachability & switch fallthrough ------------------------------ */

struct MirTermDesc {
    enum MirTermKind kind;
    uint32_t target;
    uint32_t false_target;
};

/* Iterative worklist BFS over flat block terminators.
 * Returns reachable block count (0 when terms.len == 0 or entry_bb >= terms.len).
 * Zeroes seen[0..terms.len] and sets seen[b] = 1 for every block b reachable
 * from entry_bb. Undersized seen or queue slices trap via checked slice bounds. */
size_t mir_check_fallthrough_bfs(const struct MirTermDesc[_Slice] terms,
                                 uint32_t entry_bb,
                                 uint8_t[_Slice] seen,
                                 uint32_t[_Slice] queue) {
    if (terms.len == 0U || (size_t)entry_bb >= terms.len) return 0U;
    for (size_t i = 0U; i < terms.len; ++i) {
        seen[i] = 0U;
    }
    seen[(size_t)entry_bb] = 1U;
    queue[0U] = entry_bb;
    size_t length = 1U;
    for (size_t i = 0U; i < length; ++i) {
        const uint32_t cur = queue[i];
        const struct MirTermDesc term = terms[(size_t)cur];
        if (term.kind != MIR_TERM_GOTO && term.kind != MIR_TERM_BRANCH) continue;
        if ((size_t)term.target < terms.len && seen[(size_t)term.target] == 0U) {
            seen[(size_t)term.target] = 1U;
            queue[length] = term.target;
            ++length;
        }
        if (term.kind == MIR_TERM_BRANCH && (size_t)term.false_target < terms.len &&
            seen[(size_t)term.false_target] == 0U) {
            seen[(size_t)term.false_target] = 1U;
            queue[length] = term.false_target;
            ++length;
        }
    }
    return length;
}

/* ---- Null / tag narrowing & variant lookup ------------------------------ */

struct MirNullCmpIn {
    bool has_cond;
    enum MirExprKind cond_kind;
    enum MirTokKind op;
    enum MirExprKind lhs_kind;
    uint32_t lhs_local;
    enum MirExprKind rhs_kind;
    uint32_t rhs_local;
};

struct MirNullCmpOut {
    bool matched;
    uint32_t local;
    bool is_neq;
};

struct MirNullCmpOut mir_match_null_cmp_plan(struct MirNullCmpIn in) {
    if (!in.has_cond || in.cond_kind != MIR_EXPR_BINARY) {
        return (struct MirNullCmpOut){ .matched = false, .local = MIR_NONE_VAL, .is_neq = false };
    }
    if (in.op != MIR_TOK_BANG_EQ && in.op != MIR_TOK_EQEQ) {
        return (struct MirNullCmpOut){ .matched = false, .local = MIR_NONE_VAL, .is_neq = false };
    }
    const bool is_neq = (in.op == MIR_TOK_BANG_EQ);
    if (in.lhs_kind == MIR_EXPR_IDENT && in.rhs_kind == MIR_EXPR_NULLPTR && in.lhs_local != MIR_NONE_VAL) {
        return (struct MirNullCmpOut){ .matched = true, .local = in.lhs_local, .is_neq = is_neq };
    }
    if (in.rhs_kind == MIR_EXPR_IDENT && in.lhs_kind == MIR_EXPR_NULLPTR && in.rhs_local != MIR_NONE_VAL) {
        return (struct MirNullCmpOut){ .matched = true, .local = in.rhs_local, .is_neq = is_neq };
    }
    return (struct MirNullCmpOut){ .matched = false, .local = MIR_NONE_VAL, .is_neq = false };
}

struct MirTagSubjectIn {
    enum MirExprKind expr_kind;
    enum MirExprKind base_kind;
    bool is_arrow;
    bool has_base_type;
    enum MirTypeKind base_type_kind;
    bool has_deref_type;
    enum MirTypeKind deref_type_kind;
    bool is_tagged_union;
    uint32_t field_sym;
    uint32_t tagged_by_sym;
};

bool mir_tag_test_subject_ok(struct MirTagSubjectIn in) {
    if (in.expr_kind != MIR_EXPR_MEMBER || in.base_kind != MIR_EXPR_IDENT) return false;
    if (!in.has_base_type) return false;
    enum MirTypeKind rec_kind = in.base_type_kind;
    if (in.is_arrow && in.base_type_kind == MIR_TY_PTR) {
        if (!in.has_deref_type) return false;
        rec_kind = in.deref_type_kind;
    }
    if (rec_kind != MIR_TY_STRUCT || !in.is_tagged_union) return false;
    return in.field_sym == in.tagged_by_sym;
}

struct MirEnumValDesc {
    uint32_t name_sym;
    int64_t value;
};

struct MirEnumLookupOut {
    bool found;
    int64_t value;
};

struct MirEnumLookupOut mir_lookup_enum_val(const struct MirEnumValDesc[_Slice] vals,
                                            size_t count,
                                            uint32_t sym) {
    for (size_t i = 0U; i < count; ++i) {
        if (vals[i].name_sym == sym) {
            return (struct MirEnumLookupOut){ .found = true, .value = vals[i].value };
        }
    }
    return (struct MirEnumLookupOut){ .found = false, .value = 0 };
}

struct MirTagCmpIn {
    bool has_cond;
    enum MirExprKind cond_kind;
    enum MirTokKind op;
    uint32_t subject_local;
    enum MirExprKind rhs_kind;
    uint64_t rhs_int_bits;
    uint32_t rhs_ident_sym;
};

struct MirTagCmpOut {
    bool matched;
    uint32_t local;
    int64_t tag_val;
};

struct MirTagCmpOut mir_match_tag_cmp_plan(struct MirTagCmpIn in,
                                           const struct MirEnumValDesc[_Slice] enum_vals,
                                           size_t enum_count) {
    if (!in.has_cond || in.cond_kind != MIR_EXPR_BINARY || in.op != MIR_TOK_EQEQ) {
        return (struct MirTagCmpOut){ .matched = false, .local = MIR_NONE_VAL, .tag_val = 0 };
    }
    if (in.subject_local == MIR_NONE_VAL) {
        return (struct MirTagCmpOut){ .matched = false, .local = MIR_NONE_VAL, .tag_val = 0 };
    }
    if (in.rhs_kind == MIR_EXPR_INT) {
        return (struct MirTagCmpOut){
            .matched = true,
            .local = in.subject_local,
            .tag_val = (int64_t)in.rhs_int_bits,
        };
    }
    if (in.rhs_kind == MIR_EXPR_IDENT) {
        const struct MirEnumLookupOut hit = mir_lookup_enum_val(enum_vals, enum_count, in.rhs_ident_sym);
        if (hit.found) {
            return (struct MirTagCmpOut){
                .matched = true,
                .local = in.subject_local,
                .tag_val = hit.value,
            };
        }
    }
    return (struct MirTagCmpOut){ .matched = false, .local = MIR_NONE_VAL, .tag_val = 0 };
}

struct MirVariantDesc {
    uint32_t name_sym;
    bool is_union_variant;
};

bool mir_variant_owner_ok(bool is_arrow,
                          bool has_base_type,
                          enum MirTypeKind base_type_kind,
                          bool has_deref_type,
                          enum MirTypeKind deref_type_kind,
                          bool is_tagged_union) {
    if (!has_base_type) return false;
    enum MirTypeKind rec_kind = base_type_kind;
    if (is_arrow && base_type_kind == MIR_TY_PTR) {
        if (!has_deref_type) return false;
        rec_kind = deref_type_kind;
    }
    return rec_kind == MIR_TY_STRUCT && is_tagged_union;
}

uint32_t mir_find_variant_idx(const struct MirVariantDesc[_Slice] fields,
                              size_t count,
                              uint32_t name_sym) {
    for (size_t i = 0U; i < count; ++i) {
        if (fields[i].name_sym == name_sym && fields[i].is_union_variant) {
            return (uint32_t)i;
        }
    }
    return MIR_NONE_VAL;
}

struct MirCheckVariantOut {
    bool emit;
    uint32_t subject;
};

struct MirCheckVariantOut mir_check_variant_plan(bool has_variant,
                                                 bool skip_variant_checks,
                                                 enum MirExprKind base_kind,
                                                 uint32_t base_local) {
    if (!has_variant || skip_variant_checks) {
        return (struct MirCheckVariantOut){ .emit = false, .subject = MIR_NONE_VAL };
    }
    const uint32_t subject = (base_kind == MIR_EXPR_IDENT) ? base_local : MIR_NONE_VAL;
    return (struct MirCheckVariantOut){ .emit = true, .subject = subject };
}

/* ---- Move rejection (SC0306 vs SC0307) ---------------------------------- */

struct MirPlaceStep {
    enum MirExprKind kind;
    bool is_array_param;
    bool is_arrow;
    enum MirTokKind unary_op;
    enum MirTypeKind index_base_ty_kind;
};

enum MirMoveReject mir_reject_move_behind_ptr_plan(bool allow_move,
                                                   bool in_unsafe,
                                                   bool is_owned) {
    if (allow_move && !in_unsafe && is_owned) return MIR_MOVE_BEHIND_PTR;
    return MIR_MOVE_OK;
}

enum MirMoveReject mir_reject_move_plan(bool allow_move,
                                        bool in_unsafe,
                                        bool is_owned,
                                        bool has_index,
                                        const struct MirPlaceStep[_Slice] steps,
                                        size_t step_count) {
    if (!allow_move || !is_owned || !has_index) return MIR_MOVE_OK;
    for (size_t i = 0U; i < step_count; ++i) {
        const struct MirPlaceStep s = steps[i];
        const bool behind_ptr = s.is_array_param ||
            (s.kind == MIR_EXPR_MEMBER && s.is_arrow) ||
            (s.kind == MIR_EXPR_UNARY && s.unary_op == MIR_TOK_STAR) ||
            (s.kind == MIR_EXPR_INDEX && s.index_base_ty_kind != MIR_TY_ARRAY);
        if (behind_ptr) {
            return mir_reject_move_behind_ptr_plan(true, in_unsafe, true);
        }
    }
    return MIR_MOVE_INDEXED;
}

/* ---- Span equality, computed place & borrow-through projection ---------- */

struct MirSpanCore {
    uint32_t file_id;
    uint32_t offset;
    uint32_t len;
};

bool mir_same_span(struct MirSpanCore a, struct MirSpanCore b) {
    return a.file_id == b.file_id && a.offset == b.offset && a.len == b.len;
}

struct MirPlaceCore {
    uint32_t local;
    uint32_t fields[8];
    uint8_t field_depth;
    uint8_t overlap_at;
    bool has_deref;
    bool has_index;
};

struct MirPlaceCore mir_computed_place(struct MirPlaceCore storage) {
    return (struct MirPlaceCore){
        .local = storage.local,
        .field_depth = 0U,
        .overlap_at = 0U,
        .has_deref = storage.has_deref,
        .has_index = storage.has_index,
    };
}

struct MirBorrowThroughIn {
    uint32_t local_count;
    uint32_t storage_local;
    bool storage_has_deref;
    uint32_t place_local;
    uint8_t place_field_depth;
    uint8_t place_overlap_at;
    bool place_has_index;
    bool has_holder;
    enum MirExprKind holder_kind;
    bool holder_extracted;
    uint8_t holder_field_depth;
};

struct MirBorrowThroughOut {
    bool valid;
    uint32_t local;
    uint8_t field_depth;
    uint8_t overlap_at;
    bool has_deref;
    bool has_index;
};

struct MirBorrowThroughOut mir_borrow_through_project(struct MirBorrowThroughIn in,
                                                      const uint32_t[_Slice] place_fields,
                                                      uint32_t[_Slice] out_fields) {
    if (!in.storage_has_deref || in.storage_local >= in.local_count || in.storage_local == in.place_local) {
        return (struct MirBorrowThroughOut){ .valid = false, .local = MIR_NONE_VAL };
    }
    if (!in.has_holder || in.holder_kind == MIR_EXPR_IDENT || !in.holder_extracted) {
        return (struct MirBorrowThroughOut){ .valid = false, .local = MIR_NONE_VAL };
    }
    uint8_t depth = 0U;
    if (in.holder_field_depth < in.place_field_depth) {
        const uint8_t end_depth = in.place_field_depth <= MIR_PLACE_DEPTH_MAX
            ? in.place_field_depth : MIR_PLACE_DEPTH_MAX;
        for (uint8_t i = in.holder_field_depth; i < end_depth; ++i) {
            if (depth >= MIR_PLACE_DEPTH_MAX) break;
            out_fields[(size_t)depth] = place_fields[(size_t)i];
            ++depth;
        }
    }
    const uint8_t overlap = in.place_overlap_at > in.holder_field_depth
        ? (uint8_t)(in.place_overlap_at - in.holder_field_depth) : 0U;
    return (struct MirBorrowThroughOut){
        .valid = true,
        .local = in.storage_local,
        .field_depth = depth,
        .overlap_at = overlap,
        .has_deref = true,
        .has_index = in.place_has_index,
    };
}

/* ---- Lock-step classification & compound-assignment predicates ---------- */

static bool mir_is_assign_op(enum MirTokKind op) {
    switch (op) {
        case MIR_TOK_EQ:
        case MIR_TOK_PLUS_EQ:
        case MIR_TOK_MINUS_EQ:
        case MIR_TOK_STAR_EQ:
        case MIR_TOK_SLASH_EQ:
        case MIR_TOK_PERCENT_EQ:
        case MIR_TOK_AMP_EQ:
        case MIR_TOK_PIPE_EQ:
        case MIR_TOK_CARET_EQ:
        case MIR_TOK_LSHIFT_EQ:
        case MIR_TOK_RSHIFT_EQ:
            return true;
        default:
            return false;
    }
}

bool mir_is_compound_assign(enum MirTokKind op) {
    return op != MIR_TOK_EQ && mir_is_assign_op(op);
}

bool mir_guarded_root_peel(enum MirExprKind kind, bool is_arrow, enum MirTypeKind base_ty_kind) {
    if (kind == MIR_EXPR_MEMBER && !is_arrow && base_ty_kind != MIR_TY_SLICE) return true;
    if (kind == MIR_EXPR_INDEX && base_ty_kind == MIR_TY_ARRAY) return true;
    return false;
}

bool mir_guarded_root_ok(enum MirExprKind root_kind, uint32_t required_guard, uint32_t local_id) {
    return root_kind == MIR_EXPR_IDENT && required_guard != 0U && local_id == MIR_NONE_VAL;
}

struct MirLockCallIn {
    enum MirBuiltinKind builtin;
    bool has_arg0;
    enum MirExprKind arg0_kind;
    enum MirTokKind arg0_unary_op;
    bool has_mutex_expr;
    enum MirExprKind mutex_kind;
    uint32_t mutex_sym;
    uint32_t mutex_local;
};

struct MirLockCallOut {
    bool emit;
    enum MirLockKind kind;
    uint32_t mutex_sym;
};

struct MirLockCallOut mir_lock_call_plan(struct MirLockCallIn in) {
    enum MirLockKind kind = MIR_LOCK_NEED;
    if (in.builtin == MIR_BI_LOCK_ACQUIRE) {
        kind = MIR_LOCK_GUARD;
    } else if (in.builtin == MIR_BI_MUTEX_LOCK) {
        kind = MIR_LOCK_TAKE;
    } else if (in.builtin == MIR_BI_MUTEX_UNLOCK) {
        kind = MIR_LOCK_RETURN;
    } else {
        return (struct MirLockCallOut){ .emit = false, .kind = MIR_LOCK_NEED, .mutex_sym = 0U };
    }
    if (!in.has_arg0 || in.arg0_kind != MIR_EXPR_UNARY || in.arg0_unary_op != MIR_TOK_AMP) {
        return (struct MirLockCallOut){ .emit = false, .kind = MIR_LOCK_NEED, .mutex_sym = 0U };
    }
    if (!in.has_mutex_expr || in.mutex_kind != MIR_EXPR_IDENT || in.mutex_local != MIR_NONE_VAL) {
        return (struct MirLockCallOut){ .emit = false, .kind = MIR_LOCK_NEED, .mutex_sym = 0U };
    }
    return (struct MirLockCallOut){ .emit = true, .kind = kind, .mutex_sym = in.mutex_sym };
}

struct MirLockStepsIn {
    enum MirExprKind expr_kind;
    enum MirTokKind op;
    enum MirExprKind lhs_kind;
    uint32_t lhs_local;
};

struct MirLockStepsOut {
    enum MirLockAction action;
    bool assign_needs_give;
    bool is_compound_assign;
    bool compound_pre_need_ident;
};

struct MirLockStepsOut mir_lock_steps_plan(struct MirLockStepsIn in) {
    enum MirLockAction action = MIR_LOCK_ACT_NONE;
    bool assign_needs_give = false;
    bool is_compound = false;
    bool compound_pre = false;
    if (in.expr_kind == MIR_EXPR_IDENT || in.expr_kind == MIR_EXPR_MEMBER || in.expr_kind == MIR_EXPR_INDEX) {
        action = MIR_LOCK_ACT_NEED_SELF;
    } else if (in.expr_kind == MIR_EXPR_TAKE) {
        action = MIR_LOCK_ACT_NEED_TAKE;
    } else if (in.expr_kind == MIR_EXPR_SUBSLICE) {
        action = MIR_LOCK_ACT_LEND_SUBSLICE;
    } else if (in.expr_kind == MIR_EXPR_BINARY && mir_is_assign_op(in.op)) {
        action = MIR_LOCK_ACT_ASSIGN;
        const bool is_local = (in.lhs_kind == MIR_EXPR_IDENT && in.lhs_local != MIR_NONE_VAL);
        assign_needs_give = !is_local;
        is_compound = mir_is_compound_assign(in.op);
        compound_pre = is_compound && in.lhs_kind == MIR_EXPR_IDENT;
    } else if (in.expr_kind == MIR_EXPR_CALL) {
        action = MIR_LOCK_ACT_CALL;
    } else if (in.expr_kind == MIR_EXPR_UNARY) {
        if (in.op == MIR_TOK_AMP) {
            action = MIR_LOCK_ACT_LEND_UNARY;
        } else if (in.op == MIR_TOK_PLUSPLUS || in.op == MIR_TOK_MINUSMINUS) {
            action = MIR_LOCK_ACT_NEED_UNARY;
        }
    }
    return (struct MirLockStepsOut){
        .action = action,
        .assign_needs_give = assign_needs_give,
        .is_compound_assign = is_compound,
        .compound_pre_need_ident = compound_pre,
    };
}

/* ---- Mutability / rewrite plans & checked mir.h inline mirrors ---------- */

struct MirExpectSelectsIn {
    enum MirExprKind expr_kind;
    enum MirTokKind unary_op;
    enum MirTypeKind expr_ty_kind;
    bool expr_ptr_inner_const;
    bool expr_slice_const_elem;
    bool has_expected_ty;
    enum MirTypeKind expected_ty_kind;
    bool expected_ptr_inner_const;
    bool expected_slice_const_elem;
};

enum MirExpectAction mir_expect_selects_plan(struct MirExpectSelectsIn in) {
    if (in.expr_kind == MIR_EXPR_UNARY) {
        bool is_mut = (in.unary_op == MIR_TOK_PLUSPLUS || in.unary_op == MIR_TOK_MINUSMINUS);
        if (in.unary_op == MIR_TOK_AMP) {
            is_mut = !(in.expr_ty_kind == MIR_TY_PTR && in.expr_ptr_inner_const) &&
                     !(in.has_expected_ty && in.expected_ty_kind == MIR_TY_PTR && in.expected_ptr_inner_const);
        }
        return is_mut ? MIR_EXPECT_UNARY_OPERAND : MIR_EXPECT_NONE;
    }
    if (in.expr_kind == MIR_EXPR_TAKE) return MIR_EXPECT_TAKE_PLACE;
    if (in.expr_kind == MIR_EXPR_SUBSLICE) {
        const bool is_const = in.has_expected_ty && in.expected_ty_kind == MIR_TY_SLICE &&
            in.expected_slice_const_elem;
        return (!in.expr_slice_const_elem && !is_const) ? MIR_EXPECT_SUBSLICE_BASE : MIR_EXPECT_NONE;
    }
    if (in.expr_kind == MIR_EXPR_CALL) return MIR_EXPECT_CALL_ARGS;
    return MIR_EXPECT_NONE;
}

bool mir_rewrites_place_plan(enum MirExprKind place_kind,
                             uint32_t place_ident_sym,
                             uint32_t root_var_sym,
                             uint32_t target_root_sym,
                             bool whole) {
    if (whole) return place_kind == MIR_EXPR_IDENT && place_ident_sym == target_root_sym;
    return root_var_sym == target_root_sym;
}

bool mir_place_conflicts_core(struct MirPlaceCore a, struct MirPlaceCore b) {
    if (a.local == MIR_NONE_VAL || b.local == MIR_NONE_VAL) return false;
    if (a.local != b.local) return false;
    const uint8_t ad = a.field_depth <= MIR_PLACE_DEPTH_MAX ? a.field_depth : MIR_PLACE_DEPTH_MAX;
    const uint8_t bd = b.field_depth <= MIR_PLACE_DEPTH_MAX ? b.field_depth : MIR_PLACE_DEPTH_MAX;
    const uint8_t min_d = ad < bd ? ad : bd;
    for (uint8_t i = 0U; i < min_d; ++i) {
        if (a.overlap_at == (uint8_t)(i + 1U) || b.overlap_at == (uint8_t)(i + 1U)) return true;
        if (a.fields[(size_t)i] != b.fields[(size_t)i]) return false;
    }
    return true;
}

uint32_t mir_loan_object_core(uint32_t local, bool earlier) {
    return 1U + 2U * local + (earlier ? 1U : 0U);
}
