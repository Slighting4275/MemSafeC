/*
 * Pure Safe C23 lock-state lattice, transfer & CFG dataflow core (Stage 19b):
 *   - Arbitrarily wide multi-word bitset operations (`lock_set_has`,
 *     `lock_set_add`, `lock_set_remove`, `lock_compute_held`, `lock_join_state`)
 *   - Type-based aliasing & whole-place predicates (`lock_may_hold`,
 *     `lock_place_is_whole`)
 *   - Local tracking & address-exposure pre-pass (`lock_prepare_locals`)
 *   - Lock-step transfer across all 6 ScMirLockKind variants
 *     (`lock_transfer_step`)
 *   - MIR statement transfer across all 25 ScMirStmtKind, 6 ScMirRefKind,
 *     and 3 ScMirDropPhase variants (`lock_transfer_stmt`)
 *   - Basic-block interleaved step/statement transfer & exit-leak check
 *     (`lock_transfer_block`)
 *   - LIFO worklist CFG fixpoint solver & post-convergence O(1)-dedup
 *     diagnostic pass (`lock_solve_func`)
 *
 * Emitted as the 23rd standalone library unit (`lockck_sc.{c,h}`) by Stage 0
 * and wrapped by `src/check/lockck_host.c` to preserve the exact
 * `src/check/check.h` ABI (`sc_check_locks`). Zero `__unsafe`, zero heap
 * allocation, `<stddef.h>` and `<stdint.h>` only, zero `<stdckdint.h>`,
 * zero `<math.h>`, zero recursion, explicit unsigned numeric literals, and
 * zero `sync.h` leakage.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t LOCK_UNTRACKED = 0xFFFFFFFFU;

/* Matches ScLockSet in src/check/lockck.c. */
enum LockSetKind : uint8_t {
    LOCK_SET_MUST = 0U,
    LOCK_SET_MAY = 1U,
    LOCK_SET_LOANS = 2U,
    LOCK_SET_STALE = 3U,
    LOCK_SET_COUNT = 4U,
};

/* Matches ScTypeKind in src/sema/type.h. */
enum LockTypeKind : uint8_t {
    LOCK_TY_ERROR = 0U,
    LOCK_TY_PRIM = 1U,
    LOCK_TY_STRUCT = 2U,
    LOCK_TY_ENUM = 3U,
    LOCK_TY_PTR = 4U,
    LOCK_TY_ARRAY = 5U,
    LOCK_TY_SLICE = 6U,
    LOCK_TY_BITINT = 7U,
    LOCK_TY_NULLPTR = 8U,
    LOCK_TY_FUNC = 9U,
};

/* Matches ScMirStmtKind in src/mir/mir.h. */
enum LockStmtKind : uint8_t {
    LOCK_MIR_INIT = 0U,
    LOCK_MIR_MOVE = 1U,
    LOCK_MIR_TAKE = 2U,
    LOCK_MIR_BORROW = 3U,
    LOCK_MIR_COPY_BORROW = 4U,
    LOCK_MIR_READ_PLACE = 5U,
    LOCK_MIR_WRITE_PLACE = 6U,
    LOCK_MIR_DEREF_READ = 7U,
    LOCK_MIR_DEREF_WRITE = 8U,
    LOCK_MIR_NULL_CHECK = 9U,
    LOCK_MIR_ASSUME_NONNULL = 10U,
    LOCK_MIR_ASSUME_NULL = 11U,
    LOCK_MIR_TAG_CHECK = 12U,
    LOCK_MIR_ASSUME_TAG = 13U,
    LOCK_MIR_RESET_TAG = 14U,
    LOCK_MIR_ARENA_ENTER = 15U,
    LOCK_MIR_ARENA_EXIT = 16U,
    LOCK_MIR_ARENA_RESET = 17U,
    LOCK_MIR_ARENA_FREE = 18U,
    LOCK_MIR_BOUNDS_CHECK = 19U,
    LOCK_MIR_CALL = 20U,
    LOCK_MIR_DROP = 21U,
    LOCK_MIR_RETURN_VAL = 22U,
    LOCK_MIR_REF = 23U,
    LOCK_MIR_NONNULL_STORE = 24U,
};

/* Matches ScMirRefKind in src/mir/mir.h. */
enum LockRefKind : uint8_t {
    LOCK_REF_COPY = 0U,
    LOCK_REF_ADDRESS = 1U,
    LOCK_REF_LOAD = 2U,
    LOCK_REF_STORE = 3U,
    LOCK_REF_USE = 4U,
    LOCK_REF_ZERO = 5U,
};

/* Matches ScMirDropPhase in src/mir/mir.h. */
enum LockDropPhase : uint8_t {
    LOCK_DROP_COMPLETE = 0U,
    LOCK_DROP_CHECK_OLD = 1U,
    LOCK_DROP_CAPTURED = 2U,
};

/* Matches ScMirTermKind in src/mir/mir.h. */
enum LockTermKind : uint8_t {
    LOCK_TERM_NONE = 0U,
    LOCK_TERM_GOTO = 1U,
    LOCK_TERM_BRANCH = 2U,
    LOCK_TERM_RETURN = 3U,
};

/* Matches ScMirLockKind in src/mir/mir.h. */
enum LockStepKind : uint8_t {
    LOCK_STEP_NEED = 0U,
    LOCK_STEP_LEND = 1U,
    LOCK_STEP_GUARD = 2U,
    LOCK_STEP_TAKE = 3U,
    LOCK_STEP_RETURN = 4U,
    LOCK_STEP_GIVE = 5U,
};

/* All 8 distinct SC0703 diagnostic sites in src/check/lockck.c. */
enum LockDiagKind : uint8_t {
    LOCK_DIAG_NONE = 0U,
    LOCK_DIAG_STALE_REF = 1U,
    LOCK_DIAG_NEED_UNHELD = 2U,
    LOCK_DIAG_GUARD_REACQUIRE = 3U,
    LOCK_DIAG_TAKE_RELOCK = 4U,
    LOCK_DIAG_UNLOCK_UNHELD = 5U,
    LOCK_DIAG_UNLOCK_OWNED = 6U,
    LOCK_DIAG_CALL_REQUIRES = 7U,
    LOCK_DIAG_EXIT_LEAK = 8U,
};

enum LockSiteKind : uint8_t {
    LOCK_SITE_STEP = 0U,
    LOCK_SITE_STMT = 1U,
    LOCK_SITE_TERM = 2U,
};

struct LockLocalDesc {
    bool has_type;
    enum LockTypeKind type_kind;
    bool is_array_view;
    bool is_guard;
    bool contains_ref;
    bool reaches_dtor;
    bool has_inner;
    enum LockTypeKind inner_kind;
    uint32_t inner_record_id;
};

struct LockPlaceDesc {
    uint32_t local;
    uint8_t field_depth;
    bool has_deref;
    bool has_index;
    bool has_ref_path;
};

struct LockStepDesc {
    enum LockStepKind kind;
    size_t before;
    uint32_t local;
    uint32_t mutex_bit;
    uint32_t span_id;
};

struct LockCallArgDesc {
    uint32_t call_local;
    uint32_t ref_local;
    bool stores_ref;
    bool is_noescape_ptr;
};

struct LockStmtDesc {
    enum LockStmtKind kind;
    struct LockPlaceDesc dst;
    struct LockPlaceDesc src;
    bool is_mut;
    enum LockRefKind ref_kind;
    enum LockDropPhase drop_phase;
    uint32_t span_id;
    size_t req_start;
    size_t req_count;
    size_t arg_start;
    size_t arg_count;
};

struct LockBlockDesc {
    size_t stmt_start;
    size_t stmt_count;
    size_t step_start;
    size_t step_count;
    enum LockTermKind term_kind;
    uint32_t target;
    uint32_t false_target;
    uint32_t term_span_id;
};

struct LockDiagEvent {
    enum LockDiagKind kind;
    enum LockSiteKind site_kind;
    uint32_t span_id;
    uint32_t block_idx;
    uint32_t site_idx;
};

struct LockFuncDesc {
    size_t words;
    uint32_t tracked_count;
    const struct LockLocalDesc[_Slice] locals;
    const uint32_t[_Slice] tracked;
    const uint8_t[_Slice] exposed;
    const uint64_t[_Slice] entry;
    const struct LockBlockDesc[_Slice] blocks;
    const struct LockStepDesc[_Slice] steps;
    const struct LockStmtDesc[_Slice] stmts;
    const uint32_t[_Slice] req_locks;
    const struct LockCallArgDesc[_Slice] call_args;
};

struct LockScratch {
    uint64_t[_Slice] state;
    uint64_t[_Slice] held;
    uint64_t[_Slice] lent;
    uint64_t[_Slice] block_in;
    uint8_t[_Slice] reached;
    uint32_t[_Slice] work;
    uint8_t[_Slice] waits;
    uint8_t[_Slice] reported_span;
    struct LockDiagEvent[_Slice] diags;
    size_t diag_count;
    bool report;
};

bool lock_set_has(const uint64_t[_Slice] set, uint32_t bit) {
    return ((set[(size_t)(bit >> 6U)] >> (bit & 63U)) & 1ULL) != 0ULL;
}

void lock_set_add(uint64_t[_Slice] set, uint32_t bit) {
    set[(size_t)(bit >> 6U)] |= ((uint64_t)1ULL) << (bit & 63U);
}

void lock_set_remove(uint64_t[_Slice] set, uint32_t bit) {
    set[(size_t)(bit >> 6U)] &= ~(((uint64_t)1ULL) << (bit & 63U));
}

static size_t lock_fn_off(size_t words, enum LockSetKind set) {
    return (size_t)set * words;
}

static size_t lock_row_off(size_t words, uint32_t row, enum LockSetKind set) {
    return ((1U + (size_t)row) * (size_t)LOCK_SET_COUNT + (size_t)set) * words;
}

static bool lock_state_has(const uint64_t[_Slice] state, size_t off, uint32_t bit) {
    return ((state[off + (size_t)(bit >> 6U)] >> (bit & 63U)) & 1ULL) != 0ULL;
}

static void lock_state_add(uint64_t[_Slice] state, size_t off, uint32_t bit) {
    state[off + (size_t)(bit >> 6U)] |= ((uint64_t)1ULL) << (bit & 63U);
}

static void lock_state_remove(uint64_t[_Slice] state, size_t off, uint32_t bit) {
    state[off + (size_t)(bit >> 6U)] &= ~(((uint64_t)1ULL) << (bit & 63U));
}

void lock_compute_held(size_t words,
                       uint32_t tracked_count,
                       const uint64_t[_Slice] entry,
                       const uint64_t[_Slice] state,
                       enum LockSetKind set,
                       uint64_t[_Slice] held) {
    const size_t taken_off = lock_fn_off(words, set);
    for (size_t w = 0U; w < words; ++w) {
        held[w] = entry[w] | state[taken_off + w];
    }
    for (uint32_t row = 0U; row < tracked_count; ++row) {
        const size_t guard_off = lock_row_off(words, row, set);
        for (size_t w = 0U; w < words; ++w) {
            held[w] |= state[guard_off + w];
        }
    }
}

bool lock_join_state(size_t words,
                     uint64_t[_Slice] into,
                     const uint64_t[_Slice] from) {
    if (words == 0U) {
        return false;
    }
    bool changed = false;
    for (size_t at = 0U; at < into.len; ++at) {
        const bool must = ((at / words) % (size_t)LOCK_SET_COUNT) == (size_t)LOCK_SET_MUST;
        const uint64_t met = must ? (into[at] & from[at]) : (into[at] | from[at]);
        if (met != into[at]) {
            changed = true;
            into[at] = met;
        }
    }
    return changed;
}

bool lock_place_is_whole(struct LockPlaceDesc p) {
    return !p.has_deref && !p.has_index && p.field_depth == 0U && !p.has_ref_path;
}

bool lock_may_hold(struct LockLocalDesc local,
                   bool has_value,
                   struct LockLocalDesc value) {
    if (!has_value || !value.has_type) {
        return true;
    }
    if (!local.has_type) {
        return false;
    }
    if (local.type_kind == LOCK_TY_STRUCT || local.type_kind == LOCK_TY_ARRAY) {
        return true;
    }
    if (local.type_kind != value.type_kind) {
        return false;
    }
    if (local.type_kind != LOCK_TY_PTR && local.type_kind != LOCK_TY_SLICE) {
        return false;
    }
    if (!local.has_inner || !value.has_inner) {
        return false;
    }
    return local.inner_kind == value.inner_kind &&
           (local.inner_kind != LOCK_TY_STRUCT || local.inner_record_id == value.inner_record_id);
}

uint32_t lock_prepare_locals(const struct LockLocalDesc[_Slice] locals,
                             const struct LockStmtDesc[_Slice] stmts,
                             uint32_t[_Slice] tracked,
                             uint8_t[_Slice] exposed) {
    uint32_t tracked_count = 0U;
    for (size_t i = 0U; i < locals.len; ++i) {
        const struct LockLocalDesc l = locals[i];
        const bool follows = l.is_array_view || l.is_guard || l.contains_ref;
        if (follows) {
            tracked[i] = tracked_count;
            ++tracked_count;
        } else {
            tracked[i] = LOCK_UNTRACKED;
        }
    }
    for (uint32_t r = 0U; r < tracked_count; ++r) {
        exposed[(size_t)r] = 0U;
    }
    for (size_t i = 0U; i < stmts.len; ++i) {
        const struct LockStmtDesc s = stmts[i];
        if (s.kind == LOCK_MIR_BORROW && !s.src.has_deref && (size_t)s.src.local < locals.len) {
            const uint32_t row = tracked[(size_t)s.src.local];
            if (row != LOCK_UNTRACKED) {
                exposed[(size_t)row] = 1U;
            }
        }
    }
    return tracked_count;
}

static uint32_t lock_row_of(const struct LockFuncDesc *fn, uint32_t local) {
    return (size_t)local < fn->locals.len ? fn->tracked[(size_t)local] : LOCK_UNTRACKED;
}

static uint32_t lock_guard_row(const struct LockFuncDesc *fn, struct LockPlaceDesc p) {
    const uint32_t row = lock_row_of(fn, p.local);
    if (row == LOCK_UNTRACKED) {
        return LOCK_UNTRACKED;
    }
    if (!lock_place_is_whole(p)) {
        return LOCK_UNTRACKED;
    }
    return fn->locals[(size_t)p.local].is_guard ? row : LOCK_UNTRACKED;
}

static void lock_fill_held(const struct LockFuncDesc *fn,
                           struct LockScratch *sc,
                           enum LockSetKind set) {
    const size_t words = fn->words;
    const size_t taken_off = lock_fn_off(words, set);
    for (size_t w = 0U; w < words; ++w) {
        sc->held[w] = fn->entry[w] | sc->state[taken_off + w];
    }
    for (uint32_t row = 0U; row < fn->tracked_count; ++row) {
        const size_t guard_off = lock_row_off(words, row, set);
        for (size_t w = 0U; w < words; ++w) {
            sc->held[w] |= sc->state[guard_off + w];
        }
    }
}

static void lock_record_error(struct LockScratch *sc,
                              enum LockDiagKind kind,
                              enum LockSiteKind site_kind,
                              uint32_t span_id,
                              uint32_t block_idx,
                              uint32_t site_idx) {
    if (!sc->report) {
        return;
    }
    if (sc->reported_span[(size_t)span_id] != 0U) {
        return;
    }
    sc->reported_span[(size_t)span_id] = 1U;
    sc->diags[sc->diag_count] = (struct LockDiagEvent){
        .kind = kind,
        .site_kind = site_kind,
        .span_id = span_id,
        .block_idx = block_idx,
        .site_idx = site_idx,
    };
    ++sc->diag_count;
}

/* Releases the mutexes present in sc->lent[0..words). */
static void lock_release_lent(const struct LockFuncDesc *fn, struct LockScratch *sc) {
    const size_t words = fn->words;
    lock_fill_held(fn, sc, LOCK_SET_MUST);
    for (uint32_t row = 0U; row < fn->tracked_count; ++row) {
        const size_t loans_off = lock_row_off(words, row, LOCK_SET_LOANS);
        const size_t stale_off = lock_row_off(words, row, LOCK_SET_STALE);
        for (size_t w = 0U; w < words; ++w) {
            sc->state[stale_off + w] |= sc->state[loans_off + w] & sc->lent[w] & ~sc->held[w];
        }
    }
}

static void lock_end_guard(const struct LockFuncDesc *fn,
                           struct LockScratch *sc,
                           uint32_t row) {
    if (row == LOCK_UNTRACKED) {
        return;
    }
    const size_t words = fn->words;
    const size_t must_off = lock_row_off(words, row, LOCK_SET_MUST);
    const size_t may_off = lock_row_off(words, row, LOCK_SET_MAY);
    for (size_t w = 0U; w < words; ++w) {
        sc->lent[w] = sc->state[may_off + w];
        sc->state[must_off + w] = 0ULL;
        sc->state[may_off + w] = 0ULL;
    }
    lock_release_lent(fn, sc);
}

static void lock_move_guard(const struct LockFuncDesc *fn,
                            struct LockScratch *sc,
                            struct LockPlaceDesc dst,
                            struct LockPlaceDesc src) {
    const uint32_t to = lock_guard_row(fn, dst);
    const uint32_t from = lock_guard_row(fn, src);
    if (to == from) {
        return;
    }
    if (to == LOCK_UNTRACKED) {
        lock_end_guard(fn, sc, from);
        return;
    }
    lock_end_guard(fn, sc, to);
    if (from == LOCK_UNTRACKED) {
        return;
    }
    const size_t words = fn->words;
    const size_t to_must = lock_row_off(words, to, LOCK_SET_MUST);
    const size_t from_must = lock_row_off(words, from, LOCK_SET_MUST);
    const size_t to_may = lock_row_off(words, to, LOCK_SET_MAY);
    const size_t from_may = lock_row_off(words, from, LOCK_SET_MAY);
    for (size_t w = 0U; w < words; ++w) {
        sc->state[to_must + w] = sc->state[from_must + w];
        sc->state[from_must + w] = 0ULL;
        sc->state[to_may + w] = sc->state[from_may + w];
        sc->state[from_may + w] = 0ULL;
    }
}

static void lock_lent_clear(const struct LockFuncDesc *fn, struct LockScratch *sc) {
    const size_t len2 = 2U * fn->words;
    for (size_t w = 0U; w < len2; ++w) {
        sc->lent[w] = 0ULL;
    }
}

static void lock_lent_add(const struct LockFuncDesc *fn,
                          struct LockScratch *sc,
                          uint32_t row) {
    if (row == LOCK_UNTRACKED) {
        return;
    }
    const size_t len2 = 2U * fn->words;
    const size_t loans_off = lock_row_off(fn->words, row, LOCK_SET_LOANS);
    for (size_t w = 0U; w < len2; ++w) {
        sc->lent[w] |= sc->state[loans_off + w];
    }
}

static void lock_lent_store(const struct LockFuncDesc *fn,
                            struct LockScratch *sc,
                            uint32_t row,
                            bool replaces) {
    if (row == LOCK_UNTRACKED) {
        return;
    }
    const size_t len2 = 2U * fn->words;
    const size_t loans_off = lock_row_off(fn->words, row, LOCK_SET_LOANS);
    for (size_t w = 0U; w < len2; ++w) {
        const uint64_t prev = replaces ? 0ULL : sc->state[loans_off + w];
        sc->state[loans_off + w] = prev | sc->lent[w];
    }
}

static bool lock_reached(const struct LockFuncDesc *fn,
                         size_t local_idx,
                         bool has_value,
                         struct LockLocalDesc value) {
    const uint32_t row = fn->tracked[local_idx];
    return row != LOCK_UNTRACKED &&
           fn->exposed[(size_t)row] != 0U &&
           lock_may_hold(fn->locals[local_idx], has_value, value);
}

static void lock_lent_expose(const struct LockFuncDesc *fn,
                             struct LockScratch *sc,
                             bool has_value,
                             struct LockLocalDesc value) {
    for (size_t i = 0U; i < fn->locals.len; ++i) {
        if (lock_reached(fn, i, has_value, value)) {
            lock_lent_store(fn, sc, fn->tracked[i], false);
        }
    }
}

static void lock_flow(const struct LockFuncDesc *fn,
                      struct LockScratch *sc,
                      struct LockPlaceDesc dst,
                      struct LockPlaceDesc src,
                      bool replaces) {
    lock_lent_clear(fn, sc);
    lock_lent_add(fn, sc, lock_row_of(fn, src.local));
    lock_lent_store(fn, sc, lock_row_of(fn, dst.local), replaces && lock_place_is_whole(dst));
}

static void lock_use(const struct LockFuncDesc *fn,
                     struct LockScratch *sc,
                     uint32_t local,
                     uint32_t span_id,
                     uint32_t block_idx,
                     uint32_t stmt_idx) {
    const uint32_t row = lock_row_of(fn, local);
    if (row == LOCK_UNTRACKED || !sc->report) {
        return;
    }
    const size_t words = fn->words;
    lock_fill_held(fn, sc, LOCK_SET_MUST);
    const size_t loans_off = lock_row_off(words, row, LOCK_SET_LOANS);
    const size_t stale_off = lock_row_off(words, row, LOCK_SET_STALE);
    bool bad = false;
    for (size_t w = 0U; w < words; ++w) {
        if (sc->state[stale_off + w] != 0ULL ||
            (sc->state[loans_off + w] & ~sc->held[w]) != 0ULL) {
            bad = true;
            break;
        }
    }
    if (bad) {
        lock_record_error(sc, LOCK_DIAG_STALE_REF, LOCK_SITE_STMT, span_id, block_idx, stmt_idx);
    }
}

static void lock_check_free(const struct LockFuncDesc *fn,
                            struct LockScratch *sc,
                            uint32_t bit,
                            enum LockDiagKind kind,
                            uint32_t span_id,
                            uint32_t block_idx,
                            uint32_t step_idx) {
    lock_fill_held(fn, sc, LOCK_SET_MAY);
    if (lock_set_has(sc->held, bit)) {
        lock_record_error(sc, kind, LOCK_SITE_STEP, span_id, block_idx, step_idx);
    }
}

void lock_transfer_step(const struct LockFuncDesc *fn,
                        struct LockScratch *sc,
                        struct LockStepDesc step,
                        uint32_t block_idx,
                        uint32_t step_idx) {
    if (step.kind == LOCK_STEP_GIVE) {
        const struct LockPlaceDesc whole = { .local = step.local };
        lock_end_guard(fn, sc, lock_guard_row(fn, whole));
        return;
    }
    if (step.mutex_bit == LOCK_UNTRACKED) {
        return;
    }
    const uint32_t row = lock_row_of(fn, step.local);
    const uint32_t bit = step.mutex_bit;
    const size_t words = fn->words;

    switch (step.kind) {
        case LOCK_STEP_NEED:
            lock_fill_held(fn, sc, LOCK_SET_MUST);
            if (!lock_set_has(sc->held, bit)) {
                lock_record_error(sc, LOCK_DIAG_NEED_UNHELD, LOCK_SITE_STEP,
                                  step.span_id, block_idx, step_idx);
            }
            break;
        case LOCK_STEP_LEND:
            if (row == LOCK_UNTRACKED) {
                break;
            }
            lock_state_add(sc->state, lock_row_off(words, row, LOCK_SET_LOANS), bit);
            lock_fill_held(fn, sc, LOCK_SET_MUST);
            if (!lock_set_has(sc->held, bit)) {
                lock_state_add(sc->state, lock_row_off(words, row, LOCK_SET_STALE), bit);
            }
            break;
        case LOCK_STEP_GUARD:
            lock_check_free(fn, sc, bit, LOCK_DIAG_GUARD_REACQUIRE,
                            step.span_id, block_idx, step_idx);
            if (row == LOCK_UNTRACKED) {
                break;
            }
            lock_state_add(sc->state, lock_row_off(words, row, LOCK_SET_MUST), bit);
            lock_state_add(sc->state, lock_row_off(words, row, LOCK_SET_MAY), bit);
            break;
        case LOCK_STEP_TAKE:
            lock_check_free(fn, sc, bit, LOCK_DIAG_TAKE_RELOCK,
                            step.span_id, block_idx, step_idx);
            lock_state_add(sc->state, lock_fn_off(words, LOCK_SET_MUST), bit);
            lock_state_add(sc->state, lock_fn_off(words, LOCK_SET_MAY), bit);
            break;
        case LOCK_STEP_RETURN: {
            const size_t taken_off = lock_fn_off(words, LOCK_SET_MUST);
            lock_fill_held(fn, sc, LOCK_SET_MUST);
            if (!lock_set_has(sc->held, bit)) {
                lock_record_error(sc, LOCK_DIAG_UNLOCK_UNHELD, LOCK_SITE_STEP,
                                  step.span_id, block_idx, step_idx);
            } else if (!lock_state_has(sc->state, taken_off, bit)) {
                lock_record_error(sc, LOCK_DIAG_UNLOCK_OWNED, LOCK_SITE_STEP,
                                  step.span_id, block_idx, step_idx);
            }
            lock_state_remove(sc->state, taken_off, bit);
            lock_state_remove(sc->state, lock_fn_off(words, LOCK_SET_MAY), bit);
            for (size_t w = 0U; w < words; ++w) {
                sc->lent[w] = 0ULL;
            }
            lock_set_add(sc->lent, bit);
            lock_release_lent(fn, sc);
            break;
        }
        case LOCK_STEP_GIVE:
            break;
    }
}

static void lock_transfer_call(const struct LockFuncDesc *fn,
                               struct LockScratch *sc,
                               struct LockStmtDesc s,
                               uint32_t block_idx,
                               uint32_t stmt_idx) {
    /* Phase 1: callee [[sc::requires_lock(...)]] obligations. */
    for (size_t i = 0U; i < s.req_count; ++i) {
        const uint32_t bit = fn->req_locks[s.req_start + i];
        if (bit == LOCK_UNTRACKED) {
            continue;
        }
        lock_fill_held(fn, sc, LOCK_SET_MUST);
        if (!lock_set_has(sc->held, bit)) {
            lock_record_error(sc, LOCK_DIAG_CALL_REQUIRES, LOCK_SITE_STMT,
                              s.span_id, block_idx, stmt_idx);
        }
    }

    /* Phase 2: reference arguments are used at the call. */
    for (size_t i = 0U; i < s.arg_count; ++i) {
        const struct LockCallArgDesc arg = fn->call_args[s.arg_start + i];
        lock_use(fn, sc, arg.ref_local, s.span_id, block_idx, stmt_idx);
    }

    /* Phase 3: guard arguments passed by value end in the caller. */
    for (size_t i = 0U; i < s.arg_count; ++i) {
        const struct LockCallArgDesc arg = fn->call_args[s.arg_start + i];
        if (arg.call_local != LOCK_UNTRACKED) {
            const struct LockPlaceDesc whole = { .local = arg.call_local };
            lock_end_guard(fn, sc, lock_guard_row(fn, whole));
        }
    }

    /* Phase 4: overwriting dst ends any guard currently held there. */
    lock_end_guard(fn, sc, lock_guard_row(fn, s.dst));

    /* Phase 5: callee may store references through mutable reference params
     * and/or return non-noescape reference loans into dst.local. */
    bool stores = false;
    lock_lent_clear(fn, sc);
    for (size_t i = 0U; i < s.arg_count; ++i) {
        const struct LockCallArgDesc arg = fn->call_args[s.arg_start + i];
        const uint32_t row = lock_row_of(fn, arg.ref_local);
        lock_lent_add(fn, sc, row);
        if (row != LOCK_UNTRACKED && arg.stores_ref) {
            stores = true;
        }
    }
    if (stores) {
        const struct LockLocalDesc none_val = {};
        lock_lent_expose(fn, sc, false, none_val);
        for (size_t i = 0U; i < s.arg_count; ++i) {
            const struct LockCallArgDesc arg = fn->call_args[s.arg_start + i];
            lock_lent_store(fn, sc, lock_row_of(fn, arg.ref_local), false);
        }
    }
    lock_lent_clear(fn, sc);
    for (size_t i = 0U; i < s.arg_count; ++i) {
        const struct LockCallArgDesc arg = fn->call_args[s.arg_start + i];
        if (arg.is_noescape_ptr) {
            continue;
        }
        lock_lent_add(fn, sc, lock_row_of(fn, arg.ref_local));
    }
    lock_lent_store(fn, sc, lock_row_of(fn, s.dst.local), true);
}

static void lock_transfer_ref(const struct LockFuncDesc *fn,
                              struct LockScratch *sc,
                              struct LockStmtDesc s) {
    switch (s.ref_kind) {
        case LOCK_REF_COPY:
        case LOCK_REF_ADDRESS:
        case LOCK_REF_ZERO:
            lock_flow(fn, sc, s.dst, s.src, true);
            break;
        case LOCK_REF_LOAD:
            lock_lent_clear(fn, sc);
            lock_lent_add(fn, sc, lock_row_of(fn, s.src.local));
            if (s.src.has_deref) {
                const bool has_dst = (size_t)s.dst.local < fn->locals.len;
                const struct LockLocalDesc dst_val = has_dst
                    ? fn->locals[(size_t)s.dst.local]
                    : (struct LockLocalDesc){};
                for (size_t i = 0U; i < fn->locals.len; ++i) {
                    if (lock_reached(fn, i, has_dst, dst_val)) {
                        lock_lent_add(fn, sc, fn->tracked[i]);
                    }
                }
            }
            lock_lent_store(fn, sc, lock_row_of(fn, s.dst.local), lock_place_is_whole(s.dst));
            break;
        case LOCK_REF_STORE:
            lock_flow(fn, sc, s.dst, s.src, true);
            if (s.dst.has_deref) {
                const bool has_src = (size_t)s.src.local < fn->locals.len;
                const struct LockLocalDesc src_val = has_src
                    ? fn->locals[(size_t)s.src.local]
                    : (struct LockLocalDesc){};
                lock_lent_expose(fn, sc, has_src, src_val);
            }
            break;
        case LOCK_REF_USE:
            break;
    }
}

static void lock_transfer_drop(const struct LockFuncDesc *fn,
                               struct LockScratch *sc,
                               struct LockStmtDesc s,
                               uint32_t block_idx,
                               uint32_t stmt_idx) {
    lock_end_guard(fn, sc, lock_guard_row(fn, s.dst));
    const uint32_t local = s.drop_phase == LOCK_DROP_CAPTURED ? s.src.local : s.dst.local;
    if ((size_t)local >= fn->locals.len || s.drop_phase == LOCK_DROP_CHECK_OLD) {
        return;
    }
    const struct LockLocalDesc desc = fn->locals[(size_t)local];
    if (!desc.is_guard && desc.reaches_dtor) {
        lock_use(fn, sc, local, s.span_id, block_idx, stmt_idx);
    }
}

void lock_transfer_stmt(const struct LockFuncDesc *fn,
                        struct LockScratch *sc,
                        struct LockStmtDesc s,
                        uint32_t block_idx,
                        uint32_t stmt_idx) {
    switch (s.kind) {
        case LOCK_MIR_INIT:
        case LOCK_MIR_MOVE:
            lock_move_guard(fn, sc, s.dst, s.src);
            lock_flow(fn, sc, s.dst, s.src, true);
            break;
        case LOCK_MIR_WRITE_PLACE:
            lock_move_guard(fn, sc, s.dst, s.src);
            break;
        case LOCK_MIR_TAKE:
            lock_flow(fn, sc, s.dst, s.src, true);
            break;
        case LOCK_MIR_BORROW:
            if (s.src.has_deref) {
                lock_use(fn, sc, s.src.local, s.span_id, block_idx, stmt_idx);
            }
            if (s.is_mut) {
                lock_end_guard(fn, sc, lock_guard_row(fn, s.src));
            }
            lock_flow(fn, sc, s.dst, s.src, true);
            break;
        case LOCK_MIR_COPY_BORROW:
            lock_flow(fn, sc, s.dst, s.src, false);
            break;
        case LOCK_MIR_READ_PLACE:
            if (s.src.has_deref) {
                lock_use(fn, sc, s.src.local, s.span_id, block_idx, stmt_idx);
            }
            break;
        case LOCK_MIR_DEREF_READ:
            lock_use(fn, sc, s.src.local, s.span_id, block_idx, stmt_idx);
            break;
        case LOCK_MIR_DEREF_WRITE:
            lock_use(fn, sc, s.dst.local, s.span_id, block_idx, stmt_idx);
            if (s.src.has_deref) {
                lock_use(fn, sc, s.src.local, s.span_id, block_idx, stmt_idx);
            }
            break;
        case LOCK_MIR_CALL:
            lock_transfer_call(fn, sc, s, block_idx, stmt_idx);
            break;
        case LOCK_MIR_DROP:
            lock_transfer_drop(fn, sc, s, block_idx, stmt_idx);
            break;
        case LOCK_MIR_RETURN_VAL:
            lock_use(fn, sc, s.src.local, s.span_id, block_idx, stmt_idx);
            lock_end_guard(fn, sc, lock_guard_row(fn, s.src));
            break;
        case LOCK_MIR_REF:
            lock_transfer_ref(fn, sc, s);
            break;
        case LOCK_MIR_NULL_CHECK:
        case LOCK_MIR_ASSUME_NONNULL:
        case LOCK_MIR_ASSUME_NULL:
        case LOCK_MIR_TAG_CHECK:
        case LOCK_MIR_ASSUME_TAG:
        case LOCK_MIR_RESET_TAG:
        case LOCK_MIR_ARENA_ENTER:
        case LOCK_MIR_ARENA_EXIT:
        case LOCK_MIR_ARENA_RESET:
        case LOCK_MIR_ARENA_FREE:
        case LOCK_MIR_BOUNDS_CHECK:
        case LOCK_MIR_NONNULL_STORE:
            break;
    }
}

void lock_transfer_block(const struct LockFuncDesc *fn,
                         struct LockScratch *sc,
                         uint32_t block_idx) {
    const struct LockBlockDesc block = fn->blocks[(size_t)block_idx];
    size_t step_rel = 0U;
    for (size_t i = 0U; i <= block.stmt_count; ++i) {
        while (step_rel < block.step_count &&
               fn->steps[block.step_start + step_rel].before == i) {
            const struct LockStepDesc step = fn->steps[block.step_start + step_rel];
            lock_transfer_step(fn, sc, step, block_idx, (uint32_t)step_rel);
            ++step_rel;
        }
        if (i < block.stmt_count) {
            const struct LockStmtDesc stmt = fn->stmts[block.stmt_start + i];
            lock_transfer_stmt(fn, sc, stmt, block_idx, (uint32_t)i);
        }
    }
    if (block.term_kind != LOCK_TERM_RETURN) {
        return;
    }
    const size_t words = fn->words;
    const size_t taken_may_off = lock_fn_off(words, LOCK_SET_MAY);
    for (size_t w = 0U; w < words; ++w) {
        if (sc->state[taken_may_off + w] != 0ULL) {
            lock_record_error(sc, LOCK_DIAG_EXIT_LEAK, LOCK_SITE_TERM,
                              block.term_span_id, block_idx, 0U);
            break;
        }
    }
}

size_t lock_solve_func(const struct LockFuncDesc *fn,
                       struct LockScratch *sc,
                       bool report) {
    const size_t n_blocks = fn->blocks.len;
    const size_t words = fn->words;
    if (n_blocks == 0U || words == 0U) {
        sc->diag_count = 0U;
        return 0U;
    }
    const size_t state_words = (1U + (size_t)fn->tracked_count) * (size_t)LOCK_SET_COUNT * words;

    for (size_t b = 0U; b < n_blocks; ++b) {
        sc->reached[b] = 0U;
        sc->waits[b] = 0U;
    }
    for (size_t w = 0U; w < state_words; ++w) {
        sc->block_in[w] = 0ULL;
    }

    sc->reached[0] = 1U;
    sc->waits[0] = 1U;
    sc->work[0] = 0U;
    size_t count = 1U;
    sc->report = false;
    sc->diag_count = 0U;

    while (count != 0U) {
        --count;
        const uint32_t b = sc->work[count];
        sc->waits[(size_t)b] = 0U;
        const size_t b_off = (size_t)b * state_words;
        for (size_t w = 0U; w < state_words; ++w) {
            sc->state[w] = sc->block_in[b_off + w];
        }
        lock_transfer_block(fn, sc, b);

        const struct LockBlockDesc block = fn->blocks[(size_t)b];
        const uint32_t next0 = (block.term_kind == LOCK_TERM_GOTO || block.term_kind == LOCK_TERM_BRANCH)
            ? block.target
            : LOCK_UNTRACKED;
        const uint32_t next1 = (block.term_kind == LOCK_TERM_BRANCH)
            ? block.false_target
            : LOCK_UNTRACKED;

        for (size_t e = 0U; e < 2U; ++e) {
            const uint32_t to = (e == 0U) ? next0 : next1;
            if ((size_t)to >= n_blocks) {
                continue;
            }
            const size_t to_off = (size_t)to * state_words;
            bool changed = false;
            if (sc->reached[(size_t)to] == 0U) {
                sc->reached[(size_t)to] = 1U;
                for (size_t w = 0U; w < state_words; ++w) {
                    sc->block_in[to_off + w] = sc->state[w];
                }
                changed = true;
            } else {
                for (size_t at = 0U; at < state_words; ++at) {
                    const bool must = ((at / words) % (size_t)LOCK_SET_COUNT) == (size_t)LOCK_SET_MUST;
                    const uint64_t cur = sc->block_in[to_off + at];
                    const uint64_t met = must ? (cur & sc->state[at]) : (cur | sc->state[at]);
                    if (met != cur) {
                        sc->block_in[to_off + at] = met;
                        changed = true;
                    }
                }
            }
            if (changed && sc->waits[(size_t)to] == 0U) {
                sc->waits[(size_t)to] = 1U;
                sc->work[count] = to;
                ++count;
            }
        }
    }

    if (!report) {
        return 0U;
    }

    for (size_t i = 0U; i < sc->reported_span.len; ++i) {
        sc->reported_span[i] = 0U;
    }
    sc->report = true;
    sc->diag_count = 0U;
    for (size_t b = 0U; b < n_blocks; ++b) {
        if (sc->reached[b] == 0U) {
            continue;
        }
        const size_t b_off = b * state_words;
        for (size_t w = 0U; w < state_words; ++w) {
            sc->state[w] = sc->block_in[b_off + w];
        }
        lock_transfer_block(fn, sc, (uint32_t)b);
    }
    return sc->diag_count;
}
