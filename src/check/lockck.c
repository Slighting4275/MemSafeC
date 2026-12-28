/*
 * Locks (MSC-020, MSC-021). On every path of the MIR, this check knows which
 * mutexes the function holds, and which references point to data that a mutex
 * guards:
 *
 *   - Guarded data and [[sc::requires_lock]] functions need their mutex held on
 *     all paths that come here.
 *   - A mutex that may be held already cannot be taken again, and one taken with
 *     sc_mutex_lock is released before the function returns.
 *   - A reference to guarded data cannot be used after its mutex is released.
 *
 * The statements say how guards and references move from place to place, and in
 * which order. The lock steps beside them (mir/mir.h) say what each does to a
 * mutex. ADR 0009 explains why there is no separate graph.
 */

#include "check/check.h"
#include "sema/typeck.h"

#include <stdlib.h>
#include <string.h>

static constexpr uint32_t SC_UNTRACKED = UINT32_MAX;

/* One path's knowledge, as words of one array. A mutex is a bit in a set of
 * `words` words. First come the sets for the whole function, and then the same
 * number of sets for each tracked local. The sets named MUST hold what is true
 * on every path, the others what is true on some path. */
typedef enum ScLockSet : uint8_t {
    SC_SET_MUST = 0, /* taken with sc_mutex_lock; for a local: held by this guard */
    SC_SET_MAY,
    SC_SET_LOANS,    /* what the local refers to is guarded by these */
    SC_SET_STALE,    /* and these were released since */
    SC_SET_COUNT,
} ScLockSet;

typedef struct ScLockCheck {
    ScDiagEngine *diag;
    const ScMirFunc *fn;

    ScSymId *mutexes;
    uint32_t mutex_count, mutex_cap;
    size_t words;

    uint32_t *tracked; /* per local: its row in a state, or SC_UNTRACKED */
    uint32_t tracked_count;
    bool *exposed;     /* per row: something may write to the local through a pointer */

    size_t state_words;
    uint64_t *entry;   /* set of the mutexes the caller holds */
    uint64_t *held;    /* scratch set */
    uint64_t *lent;    /* scratch set, twice as long: loans and stale loans */
    uint64_t *state;   /* where the walk is */

    bool report;
    ScSpan *reported;
    size_t reported_count, reported_cap;
} ScLockCheck;

static void *sc_lock_alloc(size_t count, size_t size) {
    void *p = calloc(count == 0 ? 1 : count, size);
    if (p == nullptr) abort();
    return p;
}

static uint32_t sc_mutex_bit(ScLockCheck *lc, ScSymId mutex) {
    for (uint32_t i = 0; i < lc->mutex_count; ++i) {
        if (lc->mutexes[i] == mutex) return i;
    }
    if (lc->mutex_count == lc->mutex_cap) {
        lc->mutex_cap = lc->mutex_cap == 0 ? 8 : lc->mutex_cap * 2;
        ScSymId *grown = realloc(lc->mutexes, lc->mutex_cap * sizeof *grown);
        if (grown == nullptr) abort();
        lc->mutexes = grown;
    }
    lc->mutexes[lc->mutex_count] = mutex;
    return lc->mutex_count++;
}

/* A set of the function, or of the local in this row. */
static uint64_t *sc_lock_fn_set(ScLockCheck *lc, ScLockSet set) {
    return lc->state + (size_t)set * lc->words;
}
static uint64_t *sc_lock_row_set(ScLockCheck *lc, uint32_t row, ScLockSet set) {
    return lc->state + ((1 + (size_t)row) * SC_SET_COUNT + (size_t)set) * lc->words;
}

static bool sc_set_has(const uint64_t *set, uint32_t bit) { return (set[bit / 64] >> (bit % 64) & 1u) != 0; }
static void sc_set_add(uint64_t *set, uint32_t bit) { set[bit / 64] |= 1ull << (bit % 64); }
static void sc_set_remove(uint64_t *set, uint32_t bit) { set[bit / 64] &= ~(1ull << (bit % 64)); }

/* The mutexes held on all paths (SC_SET_MUST) or on some path (SC_SET_MAY). */
static const uint64_t *sc_held(ScLockCheck *lc, ScLockSet set) {
    const uint64_t *taken = sc_lock_fn_set(lc, set);
    for (size_t w = 0; w < lc->words; ++w) lc->held[w] = lc->entry[w] | taken[w];
    for (uint32_t row = 0; row < lc->tracked_count; ++row) {
        const uint64_t *guard = sc_lock_row_set(lc, row, set);
        for (size_t w = 0; w < lc->words; ++w) lc->held[w] |= guard[w];
    }
    return lc->held;
}

/* One place in the source gives one message, however many statements it has. */
static void sc_lock_error(ScLockCheck *lc, ScSpan span, const char *message, const char *note, const char *help) {
    if (!lc->report) return;
    for (size_t i = 0; i < lc->reported_count; ++i) {
        const ScSpan *r = &lc->reported[i];
        if (r->file_id == span.file_id && r->offset == span.offset && r->len == span.len) return;
    }
    if (lc->reported_count == lc->reported_cap) {
        lc->reported_cap = lc->reported_cap == 0 ? 8 : lc->reported_cap * 2;
        ScSpan *grown = realloc(lc->reported, lc->reported_cap * sizeof *grown);
        if (grown == nullptr) abort();
        lc->reported = grown;
    }
    lc->reported[lc->reported_count++] = span;
    sc_diag_emit(lc->diag, SC_DIAG_ERROR, "SC0703", span, message, nullptr, 0, note, help);
}

static uint32_t sc_lock_row(const ScLockCheck *lc, uint32_t local) {
    return local < lc->fn->local_count ? lc->tracked[local] : SC_UNTRACKED;
}

static bool sc_is_whole(ScMirPlace p) {
    return !p.has_deref && !p.has_index && p.field_depth == 0 && p.ref_path == nullptr;
}

static bool sc_is_guard_type(const ScType *type) {
    return type != nullptr && type->kind == SC_TY_STRUCT && type->record != nullptr && type->record->is_lock_guard;
}

/* The row of a guard variable or temporary, not of a guard inside something. */
static uint32_t sc_guard_row(const ScLockCheck *lc, ScMirPlace p) {
    uint32_t row = sc_lock_row(lc, p.local);
    return row != SC_UNTRACKED && sc_is_whole(p) && sc_is_guard_type(lc->fn->locals[p.local].type) ? row : SC_UNTRACKED;
}

/* These mutexes were released: what is no longer held for certain makes the
 * references to its data stale. */
static void sc_release(ScLockCheck *lc, const uint64_t *released) {
    const uint64_t *held = sc_held(lc, SC_SET_MUST);
    for (uint32_t row = 0; row < lc->tracked_count; ++row) {
        const uint64_t *loans = sc_lock_row_set(lc, row, SC_SET_LOANS);
        uint64_t *stale = sc_lock_row_set(lc, row, SC_SET_STALE);
        for (size_t w = 0; w < lc->words; ++w) stale[w] |= loans[w] & released[w] & ~held[w];
    }
}

/* The guard is dropped, or goes where this function cannot follow it. */
static void sc_end_guard(ScLockCheck *lc, uint32_t row) {
    if (row == SC_UNTRACKED) return;
    uint64_t *must = sc_lock_row_set(lc, row, SC_SET_MUST), *may = sc_lock_row_set(lc, row, SC_SET_MAY);
    memcpy(lc->lent, may, lc->words * sizeof *may);
    memset(must, 0, lc->words * sizeof *must);
    memset(may, 0, lc->words * sizeof *may);
    sc_release(lc, lc->lent);
}

/* The guard in `src` is now the one in `dst`. */
static void sc_move_guard(ScLockCheck *lc, ScMirPlace dst, ScMirPlace src) {
    const uint32_t to = sc_guard_row(lc, dst), from = sc_guard_row(lc, src);
    if (to == from) return;
    if (to == SC_UNTRACKED) {
        sc_end_guard(lc, from);
        return;
    }
    sc_end_guard(lc, to);
    if (from == SC_UNTRACKED) return;
    for (ScLockSet set = SC_SET_MUST; set <= SC_SET_MAY; ++set) {
        uint64_t *old = sc_lock_row_set(lc, from, set);
        memcpy(sc_lock_row_set(lc, to, set), old, lc->words * sizeof *old);
        memset(old, 0, lc->words * sizeof *old);
    }
}

/* What the reference in a local depends on, gathered in lc->lent. */
static void sc_lent_clear(ScLockCheck *lc) { memset(lc->lent, 0, 2 * lc->words * sizeof *lc->lent); }

static void sc_lent_add(ScLockCheck *lc, uint32_t row) {
    if (row == SC_UNTRACKED) return;
    const uint64_t *loans = sc_lock_row_set(lc, row, SC_SET_LOANS); /* SC_SET_STALE follows it */
    for (size_t w = 0; w < 2 * lc->words; ++w) lc->lent[w] |= loans[w];
}

static void sc_lent_store(ScLockCheck *lc, uint32_t row, bool replaces) {
    if (row == SC_UNTRACKED) return;
    uint64_t *loans = sc_lock_row_set(lc, row, SC_SET_LOANS);
    for (size_t w = 0; w < 2 * lc->words; ++w) loans[w] = (replaces ? 0 : loans[w]) | lc->lent[w];
}

/* Whether a value of one type can be all or part of a local of another. */
static bool sc_may_hold(const ScType *local, const ScType *value) {
    if (value == nullptr || local->kind == SC_TY_STRUCT || local->kind == SC_TY_ARRAY) return true;
    if (local->kind != value->kind) return false;
    const ScType *a = local->kind == SC_TY_PTR ? local->ptr.inner : local->slice.elem;
    const ScType *b = value->kind == SC_TY_PTR ? value->ptr.inner : value->slice.elem;
    return a->kind == b->kind && (a->kind != SC_TY_STRUCT || a->record == b->record);
}

/* A pointer may lead to any local whose address was taken: whether this is one of
 * them, for a value of this type, or of any type if it is null. */
static bool sc_reached(const ScLockCheck *lc, uint32_t local, const ScType *value) {
    const uint32_t row = lc->tracked[local];
    return row != SC_UNTRACKED && lc->exposed[row] && sc_may_hold(lc->fn->locals[local].type, value);
}

static void sc_lent_expose(ScLockCheck *lc, const ScType *value) {
    for (uint32_t i = 0; i < lc->fn->local_count; ++i) {
        if (sc_reached(lc, i, value)) sc_lent_store(lc, lc->tracked[i], false);
    }
}

/* The reference moves from place to place: `dst` now depends on what `src` does. */
static void sc_flow(ScLockCheck *lc, ScMirPlace dst, ScMirPlace src, bool replaces) {
    sc_lent_clear(lc);
    sc_lent_add(lc, sc_lock_row(lc, src.local));
    sc_lent_store(lc, sc_lock_row(lc, dst.local), replaces && sc_is_whole(dst));
}

static void sc_use(ScLockCheck *lc, uint32_t local, ScSpan span) {
    const uint32_t row = sc_lock_row(lc, local);
    if (row == SC_UNTRACKED || !lc->report) return;
    const uint64_t *held = sc_held(lc, SC_SET_MUST);
    const uint64_t *loans = sc_lock_row_set(lc, row, SC_SET_LOANS), *stale = sc_lock_row_set(lc, row, SC_SET_STALE);
    bool bad = false;
    for (size_t w = 0; w < lc->words; ++w) bad |= stale[w] != 0 || (loans[w] & ~held[w]) != 0;
    if (!bad) return;
    sc_lock_error(lc, span, "cannot use reference derived from [[sc::guarded_by]] storage after its protecting mutex was released",
                  "the protecting mutex left the must-hold set before this reference was used",
                  "finish using references to guarded data before unlocking or moving/dropping the lock guard");
}

static void sc_check_free(ScLockCheck *lc, uint32_t bit, ScSpan span, const char *message, const char *help) {
    if (!sc_set_has(sc_held(lc, SC_SET_MAY), bit)) return;
    sc_lock_error(lc, span, message,
                  "re-locking a non-recursive mutex deadlocks (and traps under PTHREAD_MUTEX_ERRORCHECK)", help);
}

static void sc_lock_step(ScLockCheck *lc, const ScMirLockStep *step) {
    const uint32_t row = sc_lock_row(lc, step->local);
    if (step->kind == SC_LOCK_GIVE) {
        sc_end_guard(lc, sc_guard_row(lc, sc_place_local(step->local)));
        return;
    }
    const uint32_t bit = sc_mutex_bit(lc, step->mutex);
    switch (step->kind) {
        case SC_LOCK_NEED:
            if (sc_set_has(sc_held(lc, SC_SET_MUST), bit)) break;
            sc_lock_error(lc, step->span, "access to [[sc::guarded_by]] variable requires holding its mutex on all paths",
                          "variable is protected by a mutex that is not statically proven held at this program point",
                          "acquire the mutex with ScLockGuard / sc_lock_acquire or annotate the function with [[sc::requires_lock(...)]]");
            break;
        case SC_LOCK_LEND:
            if (row == SC_UNTRACKED) break;
            sc_set_add(sc_lock_row_set(lc, row, SC_SET_LOANS), bit);
            if (!sc_set_has(sc_held(lc, SC_SET_MUST), bit)) sc_set_add(sc_lock_row_set(lc, row, SC_SET_STALE), bit);
            break;
        case SC_LOCK_GUARD:
            sc_check_free(lc, bit, step->span, "cannot acquire mutex that may already be held on this path",
                          "release the existing lock guard before acquiring the mutex again");
            if (row == SC_UNTRACKED) break;
            sc_set_add(sc_lock_row_set(lc, row, SC_SET_MUST), bit);
            sc_set_add(sc_lock_row_set(lc, row, SC_SET_MAY), bit);
            break;
        case SC_LOCK_TAKE:
            sc_check_free(lc, bit, step->span, "cannot lock mutex that may already be held on this path",
                          "unlock the mutex before acquiring it again");
            sc_set_add(sc_lock_fn_set(lc, SC_SET_MUST), bit);
            sc_set_add(sc_lock_fn_set(lc, SC_SET_MAY), bit);
            break;
        case SC_LOCK_RETURN: {
            uint64_t *taken = sc_lock_fn_set(lc, SC_SET_MUST);
            if (!sc_set_has(sc_held(lc, SC_SET_MUST), bit)) {
                sc_lock_error(lc, step->span, "cannot unlock mutex that is not held on all paths",
                              "unlocking an unheld mutex traps at runtime",
                              "ensure the mutex is acquired on every path reaching this unlock");
            } else if (!sc_set_has(taken, bit)) {
                sc_lock_error(lc, step->span,
                              "cannot call sc_mutex_unlock on a mutex owned by an active ScLockGuard or caller contract",
                              "manually unlocking a guarded mutex would cause a double-unlock on guard drop or caller return",
                              "release the ScLockGuard with sc_lock_unlock(guard) instead");
            }
            sc_set_remove(taken, bit);
            sc_set_remove(sc_lock_fn_set(lc, SC_SET_MAY), bit);
            memset(lc->lent, 0, lc->words * sizeof *lc->lent);
            sc_set_add(lc->lent, bit);
            sc_release(lc, lc->lent);
            break;
        }
        case SC_LOCK_GIVE:
            break;
    }
}

/* A parameter through which the callee can store a reference. */
static bool sc_stores_reference(const ScType *param) {
    if (param == nullptr) return true;
    if (param->kind == SC_TY_PTR) return !param->ptr.inner->is_const && sc_type_contains_reference(param->ptr.inner);
    if (param->kind == SC_TY_SLICE) return !param->slice.is_const_elem && sc_type_contains_reference(param->slice.elem);
    return false;
}

static void sc_lock_call(ScLockCheck *lc, const ScMirStmt *s) {
    const ScType *signature = s->callee_type != nullptr && s->callee_type->kind == SC_TY_FUNC ? s->callee_type : nullptr;
    for (uint8_t i = 0; signature != nullptr && i < signature->func.requires_lock_count; ++i) {
        const uint32_t bit = sc_mutex_bit(lc, signature->func.requires_locks[i]);
        if (sc_set_has(sc_held(lc, SC_SET_MUST), bit)) continue;
        sc_lock_error(lc, s->span, "calling [[sc::requires_lock]] function requires holding its mutex on all paths",
                      "callee requires a mutex that is not statically proven held at this program point",
                      "acquire the mutex with ScLockGuard / sc_lock_acquire or annotate the caller with [[sc::requires_lock(...)]]");
    }
    for (size_t i = 0; i < s->call_arg_count; ++i) sc_use(lc, s->ref_args[i], s->span);
    for (size_t i = 0; i < s->call_arg_count; ++i) {
        if (s->call_args[i] != SC_LOCAL_NONE) sc_end_guard(lc, sc_guard_row(lc, sc_place_local(s->call_args[i])));
    }

    sc_end_guard(lc, sc_guard_row(lc, s->dst));

    /* What the callee gets, it can store or return. */
    bool stores = false;
    sc_lent_clear(lc);
    for (size_t i = 0; i < s->call_arg_count; ++i) {
        const ScType *param = signature != nullptr && i < signature->func.param_count ? signature->func.params[i] : nullptr;
        sc_lent_add(lc, sc_lock_row(lc, s->ref_args[i]));
        stores = stores || (sc_lock_row(lc, s->ref_args[i]) != SC_UNTRACKED && sc_stores_reference(param));
    }
    if (stores) {
        sc_lent_expose(lc, nullptr);
        for (size_t i = 0; i < s->call_arg_count; ++i) sc_lent_store(lc, sc_lock_row(lc, s->ref_args[i]), false);
    }
    sc_lent_clear(lc);
    for (size_t i = 0; i < s->call_arg_count; ++i) {
        const ScType *param = signature != nullptr && i < signature->func.param_count ? signature->func.params[i] : nullptr;
        if (param != nullptr && param->kind == SC_TY_PTR && param->ptr.is_noescape) continue;
        sc_lent_add(lc, sc_lock_row(lc, s->ref_args[i]));
    }
    sc_lent_store(lc, sc_lock_row(lc, s->dst.local), true);
}

static void sc_lock_reference(ScLockCheck *lc, const ScMirStmt *s) {
    switch (s->ref_kind) {
        case SC_REF_COPY:
        case SC_REF_ADDRESS:
        case SC_REF_ZERO:
            sc_flow(lc, s->dst, s->src, true);
            break;
        case SC_REF_LOAD:
            sc_lent_clear(lc);
            sc_lent_add(lc, sc_lock_row(lc, s->src.local));
            if (s->src.has_deref) {
                const ScType *value = s->dst.local < lc->fn->local_count ? lc->fn->locals[s->dst.local].type : nullptr;
                for (uint32_t i = 0; i < lc->fn->local_count; ++i) {
                    if (sc_reached(lc, i, value)) sc_lent_add(lc, lc->tracked[i]);
                }
            }
            sc_lent_store(lc, sc_lock_row(lc, s->dst.local), sc_is_whole(s->dst));
            break;
        case SC_REF_STORE:
            sc_flow(lc, s->dst, s->src, true);
            if (s->dst.has_deref) {
                sc_lent_expose(lc, s->src.local < lc->fn->local_count ? lc->fn->locals[s->src.local].type : nullptr);
            }
            break;
        case SC_REF_USE: /* To read a reference is not to use what it refers to. */
            break;
    }
}

/* The destructor of a value that holds references reads what they refer to. */
static void sc_lock_drop(ScLockCheck *lc, const ScMirStmt *s) {
    sc_end_guard(lc, sc_guard_row(lc, s->dst));
    const uint32_t local = s->drop_phase == SC_MIR_DROP_CAPTURED ? s->src.local : s->dst.local;
    if (local >= lc->fn->local_count || s->drop_phase == SC_MIR_DROP_CHECK_OLD) return;
    const ScType *type = lc->fn->locals[local].type;
    if (!sc_is_guard_type(type) && sc_type_reaches_destructor(type)) sc_use(lc, local, s->span);
}

static void sc_lock_stmt(ScLockCheck *lc, const ScMirStmt *s) {
    switch (s->kind) {
        case SC_MIR_INIT:
        case SC_MIR_MOVE:
            sc_move_guard(lc, s->dst, s->src);
            sc_flow(lc, s->dst, s->src, true);
            break;
        case SC_MIR_WRITE_PLACE:
            sc_move_guard(lc, s->dst, s->src); /* A reference follows as a SC_REF_STORE. */
            break;
        case SC_MIR_TAKE:
            sc_flow(lc, s->dst, s->src, true);
            break;
        case SC_MIR_BORROW:
            if (s->src.has_deref) sc_use(lc, s->src.local, s->span);
            /* Whoever can write to a guard can release its mutex. */
            if (s->is_mut) sc_end_guard(lc, sc_guard_row(lc, s->src));
            sc_flow(lc, s->dst, s->src, true);
            break;
        case SC_MIR_COPY_BORROW:
            sc_flow(lc, s->dst, s->src, false);
            break;
        case SC_MIR_READ_PLACE:
            if (s->src.has_deref) sc_use(lc, s->src.local, s->span);
            break;
        case SC_MIR_DEREF_READ:
            sc_use(lc, s->src.local, s->span);
            break;
        case SC_MIR_DEREF_WRITE:
            sc_use(lc, s->dst.local, s->span);
            if (s->src.has_deref) sc_use(lc, s->src.local, s->span);
            break;
        case SC_MIR_CALL:
            sc_lock_call(lc, s);
            break;
        case SC_MIR_DROP:
            sc_lock_drop(lc, s);
            break;
        case SC_MIR_RETURN_VAL:
            sc_use(lc, s->src.local, s->span);
            sc_end_guard(lc, sc_guard_row(lc, s->src));
            break;
        case SC_MIR_REF:
            sc_lock_reference(lc, s);
            break;
        case SC_MIR_NULL_CHECK: case SC_MIR_ASSUME_NONNULL: case SC_MIR_ASSUME_NULL:
        case SC_MIR_TAG_CHECK: case SC_MIR_ASSUME_TAG: case SC_MIR_RESET_TAG:
        case SC_MIR_ARENA_ENTER: case SC_MIR_ARENA_EXIT: case SC_MIR_ARENA_RESET: case SC_MIR_ARENA_FREE:
        case SC_MIR_BOUNDS_CHECK: case SC_MIR_NONNULL_STORE:
            break;
    }
}

/* From the start of a block to its end, in lc->state. */
static void sc_lock_block(ScLockCheck *lc, const ScMirBlock *block) {
    const ScMirLockStep *step = block->locks;
    for (size_t i = 0; i <= block->stmt_count; ++i) {
        for (; step != nullptr && step->before == i; step = step->next) sc_lock_step(lc, step);
        if (i < block->stmt_count) sc_lock_stmt(lc, &block->stmts[i]);
    }
    if (block->term.kind != SC_TERM_RETURN) return;
    const uint64_t *taken = sc_lock_fn_set(lc, SC_SET_MAY);
    for (size_t w = 0; w < lc->words; ++w) {
        if (taken[w] == 0) continue;
        sc_lock_error(lc, block->term.span, "mutex acquired with sc_mutex_lock is not released on all exit paths",
                      "returning while still holding an imperatively locked mutex leaks the lock and causes deadlock",
                      "pair sc_mutex_lock with `defer { sc_mutex_unlock(&mtx); }` or use an RAII ScLockGuard");
        break;
    }
}

/* Two paths meet in `into`. Returns whether it changed. */
static bool sc_lock_join(const ScLockCheck *lc, uint64_t *into, const uint64_t *from) {
    bool changed = false;
    for (size_t at = 0; at < lc->state_words; ++at) {
        const bool must = at / lc->words % SC_SET_COUNT == SC_SET_MUST;
        const uint64_t met = must ? into[at] & from[at] : into[at] | from[at];
        changed |= met != into[at];
        into[at] = met;
    }
    return changed;
}

/* Give each mutex the function names its bit, and each guard and reference its
 * row. Returns whether the function has anything to do with locks. */
static bool sc_lock_prepare(ScLockCheck *lc) {
    const ScMirFunc *fn = lc->fn;
    for (uint8_t i = 0; i < fn->requires_lock_count; ++i) (void)sc_mutex_bit(lc, fn->requires_locks[i]);
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScMirBlock *block = &fn->blocks[b];
        for (const ScMirLockStep *step = block->locks; step != nullptr; step = step->next) {
            if (step->kind != SC_LOCK_GIVE) (void)sc_mutex_bit(lc, step->mutex);
        }
        for (size_t i = 0; i < block->stmt_count; ++i) {
            const ScMirStmt *s = &block->stmts[i];
            if (s->kind != SC_MIR_CALL || s->callee_type == nullptr || s->callee_type->kind != SC_TY_FUNC) continue;
            for (uint8_t k = 0; k < s->callee_type->func.requires_lock_count; ++k) {
                (void)sc_mutex_bit(lc, s->callee_type->func.requires_locks[k]);
            }
        }
    }
    if (lc->mutex_count == 0) return false;

    lc->tracked = sc_lock_alloc(fn->local_count, sizeof *lc->tracked);
    for (uint32_t i = 0; i < fn->local_count; ++i) {
        const ScMirLocal *local = &fn->locals[i];
        const bool follows = local->is_array_view || sc_is_guard_type(local->type) || sc_type_contains_reference(local->type);
        lc->tracked[i] = follows ? lc->tracked_count++ : SC_UNTRACKED;
    }
    lc->exposed = sc_lock_alloc(lc->tracked_count, sizeof *lc->exposed);
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
            const ScMirStmt *s = &fn->blocks[b].stmts[i];
            const uint32_t row = s->kind == SC_MIR_BORROW && !s->src.has_deref ? sc_lock_row(lc, s->src.local) : SC_UNTRACKED;
            if (row != SC_UNTRACKED) lc->exposed[row] = true;
        }
    }
    lc->words = ((size_t)lc->mutex_count + 63) / 64;
    lc->state_words = (1 + (size_t)lc->tracked_count) * SC_SET_COUNT * lc->words;
    return true;
}

static void sc_check_function_locks(ScDiagEngine *diag, const ScMirFunc *fn) {
    ScLockCheck lc = { .diag = diag, .fn = fn };
    if (sc_lock_prepare(&lc)) {
        lc.entry = sc_lock_alloc(lc.words, sizeof *lc.entry);
        lc.held = sc_lock_alloc(lc.words, sizeof *lc.held);
        lc.lent = sc_lock_alloc(2 * lc.words, sizeof *lc.lent);
        lc.state = sc_lock_alloc(lc.state_words, sizeof *lc.state);
        for (uint8_t i = 0; i < fn->requires_lock_count; ++i) sc_set_add(lc.entry, sc_mutex_bit(&lc, fn->requires_locks[i]));

        /* The state at the start of each block that can be reached, or null. */
        uint64_t **in = sc_lock_alloc(fn->block_count, sizeof *in);
        uint32_t *work = sc_lock_alloc(fn->block_count, sizeof *work);
        bool *waits = sc_lock_alloc(fn->block_count, sizeof *waits);
        uint32_t count = 1;
        in[0] = sc_lock_alloc(lc.state_words, sizeof **in);
        waits[0] = true;
        while (count != 0) {
            const uint32_t b = work[--count];
            waits[b] = false;
            memcpy(lc.state, in[b], lc.state_words * sizeof *lc.state);
            sc_lock_block(&lc, &fn->blocks[b]);
            const ScMirTerm *term = &fn->blocks[b].term;
            const uint32_t next[] = {
                term->kind == SC_TERM_GOTO || term->kind == SC_TERM_BRANCH ? term->target : SC_BLOCK_NONE,
                term->kind == SC_TERM_BRANCH ? term->false_target : SC_BLOCK_NONE,
            };
            for (size_t i = 0; i < sizeof next / sizeof *next; ++i) {
                const uint32_t to = next[i];
                if (to >= fn->block_count) continue;
                bool changed = in[to] == nullptr;
                if (changed) {
                    in[to] = sc_lock_alloc(lc.state_words, sizeof **in);
                    memcpy(in[to], lc.state, lc.state_words * sizeof *lc.state);
                } else {
                    changed = sc_lock_join(&lc, in[to], lc.state);
                }
                if (changed && !waits[to]) {
                    waits[to] = true;
                    work[count++] = to;
                }
            }
        }
        lc.report = true;
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            if (in[b] == nullptr) continue;
            memcpy(lc.state, in[b], lc.state_words * sizeof *lc.state);
            sc_lock_block(&lc, &fn->blocks[b]);
            free(in[b]);
        }
        free(in);
        free(work);
        free(waits);
    }
    free(lc.mutexes);
    free(lc.tracked);
    free(lc.exposed);
    free(lc.entry);
    free(lc.held);
    free(lc.lent);
    free(lc.state);
    free(lc.reported);
}

bool sc_check_locks(ScDiagEngine *diag, const ScMirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) sc_check_function_locks(diag, &prog->funcs[i]);
    return !sc_diag_has_errors(diag);
}
