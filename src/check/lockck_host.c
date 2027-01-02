/*
 * The C API of check.h (`sc_check_locks`) over the Safe C23 lock-state
 * dataflow solver in src/check/lockck.sc.
 *
 * build/safec23 links this file with selfhost/lockck_sc.o. Stage 0 links
 * src/check/lockck.c.
 */

#include "check/check.h"
#include "lockck_sc.h" /* Generated from lockck.sc by the bootstrap. */
#include "sema/typeck.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static constexpr uint32_t LOCK_HOST_UNTRACKED = UINT32_MAX;

static_assert(SC_LOCAL_NONE == LOCK_HOST_UNTRACKED);
static_assert(SC_BLOCK_NONE == LOCK_HOST_UNTRACKED);

static_assert((unsigned)LOCK_SET_MUST == 0U);
static_assert((unsigned)LOCK_SET_MAY == 1U);
static_assert((unsigned)LOCK_SET_LOANS == 2U);
static_assert((unsigned)LOCK_SET_STALE == 3U);
static_assert((unsigned)LOCK_SET_COUNT == 4U);

static_assert((unsigned)SC_TY_ERROR == (unsigned)LOCK_TY_ERROR);
static_assert((unsigned)SC_TY_PRIM == (unsigned)LOCK_TY_PRIM);
static_assert((unsigned)SC_TY_STRUCT == (unsigned)LOCK_TY_STRUCT);
static_assert((unsigned)SC_TY_ENUM == (unsigned)LOCK_TY_ENUM);
static_assert((unsigned)SC_TY_PTR == (unsigned)LOCK_TY_PTR);
static_assert((unsigned)SC_TY_ARRAY == (unsigned)LOCK_TY_ARRAY);
static_assert((unsigned)SC_TY_SLICE == (unsigned)LOCK_TY_SLICE);
static_assert((unsigned)SC_TY_BITINT == (unsigned)LOCK_TY_BITINT);
static_assert((unsigned)SC_TY_NULLPTR == (unsigned)LOCK_TY_NULLPTR);
static_assert((unsigned)SC_TY_FUNC == (unsigned)LOCK_TY_FUNC);

static_assert((unsigned)SC_MIR_INIT == (unsigned)LOCK_MIR_INIT);
static_assert((unsigned)SC_MIR_MOVE == (unsigned)LOCK_MIR_MOVE);
static_assert((unsigned)SC_MIR_TAKE == (unsigned)LOCK_MIR_TAKE);
static_assert((unsigned)SC_MIR_BORROW == (unsigned)LOCK_MIR_BORROW);
static_assert((unsigned)SC_MIR_COPY_BORROW == (unsigned)LOCK_MIR_COPY_BORROW);
static_assert((unsigned)SC_MIR_READ_PLACE == (unsigned)LOCK_MIR_READ_PLACE);
static_assert((unsigned)SC_MIR_WRITE_PLACE == (unsigned)LOCK_MIR_WRITE_PLACE);
static_assert((unsigned)SC_MIR_DEREF_READ == (unsigned)LOCK_MIR_DEREF_READ);
static_assert((unsigned)SC_MIR_DEREF_WRITE == (unsigned)LOCK_MIR_DEREF_WRITE);
static_assert((unsigned)SC_MIR_NULL_CHECK == (unsigned)LOCK_MIR_NULL_CHECK);
static_assert((unsigned)SC_MIR_ASSUME_NONNULL == (unsigned)LOCK_MIR_ASSUME_NONNULL);
static_assert((unsigned)SC_MIR_ASSUME_NULL == (unsigned)LOCK_MIR_ASSUME_NULL);
static_assert((unsigned)SC_MIR_TAG_CHECK == (unsigned)LOCK_MIR_TAG_CHECK);
static_assert((unsigned)SC_MIR_ASSUME_TAG == (unsigned)LOCK_MIR_ASSUME_TAG);
static_assert((unsigned)SC_MIR_RESET_TAG == (unsigned)LOCK_MIR_RESET_TAG);
static_assert((unsigned)SC_MIR_ARENA_ENTER == (unsigned)LOCK_MIR_ARENA_ENTER);
static_assert((unsigned)SC_MIR_ARENA_EXIT == (unsigned)LOCK_MIR_ARENA_EXIT);
static_assert((unsigned)SC_MIR_ARENA_RESET == (unsigned)LOCK_MIR_ARENA_RESET);
static_assert((unsigned)SC_MIR_ARENA_FREE == (unsigned)LOCK_MIR_ARENA_FREE);
static_assert((unsigned)SC_MIR_BOUNDS_CHECK == (unsigned)LOCK_MIR_BOUNDS_CHECK);
static_assert((unsigned)SC_MIR_CALL == (unsigned)LOCK_MIR_CALL);
static_assert((unsigned)SC_MIR_DROP == (unsigned)LOCK_MIR_DROP);
static_assert((unsigned)SC_MIR_RETURN_VAL == (unsigned)LOCK_MIR_RETURN_VAL);
static_assert((unsigned)SC_MIR_REF == (unsigned)LOCK_MIR_REF);
static_assert((unsigned)SC_MIR_NONNULL_STORE == (unsigned)LOCK_MIR_NONNULL_STORE);

static_assert((unsigned)SC_REF_COPY == (unsigned)LOCK_REF_COPY);
static_assert((unsigned)SC_REF_ADDRESS == (unsigned)LOCK_REF_ADDRESS);
static_assert((unsigned)SC_REF_LOAD == (unsigned)LOCK_REF_LOAD);
static_assert((unsigned)SC_REF_STORE == (unsigned)LOCK_REF_STORE);
static_assert((unsigned)SC_REF_USE == (unsigned)LOCK_REF_USE);
static_assert((unsigned)SC_REF_ZERO == (unsigned)LOCK_REF_ZERO);

static_assert((unsigned)SC_MIR_DROP_COMPLETE == (unsigned)LOCK_DROP_COMPLETE);
static_assert((unsigned)SC_MIR_DROP_CHECK_OLD == (unsigned)LOCK_DROP_CHECK_OLD);
static_assert((unsigned)SC_MIR_DROP_CAPTURED == (unsigned)LOCK_DROP_CAPTURED);

static_assert((unsigned)SC_TERM_NONE == (unsigned)LOCK_TERM_NONE);
static_assert((unsigned)SC_TERM_GOTO == (unsigned)LOCK_TERM_GOTO);
static_assert((unsigned)SC_TERM_BRANCH == (unsigned)LOCK_TERM_BRANCH);
static_assert((unsigned)SC_TERM_RETURN == (unsigned)LOCK_TERM_RETURN);

static_assert((unsigned)SC_LOCK_NEED == (unsigned)LOCK_STEP_NEED);
static_assert((unsigned)SC_LOCK_LEND == (unsigned)LOCK_STEP_LEND);
static_assert((unsigned)SC_LOCK_GUARD == (unsigned)LOCK_STEP_GUARD);
static_assert((unsigned)SC_LOCK_TAKE == (unsigned)LOCK_STEP_TAKE);
static_assert((unsigned)SC_LOCK_RETURN == (unsigned)LOCK_STEP_RETURN);
static_assert((unsigned)SC_LOCK_GIVE == (unsigned)LOCK_STEP_GIVE);

static_assert((unsigned)LOCK_DIAG_NONE == 0U);
static_assert((unsigned)LOCK_DIAG_STALE_REF == 1U);
static_assert((unsigned)LOCK_DIAG_NEED_UNHELD == 2U);
static_assert((unsigned)LOCK_DIAG_GUARD_REACQUIRE == 3U);
static_assert((unsigned)LOCK_DIAG_TAKE_RELOCK == 4U);
static_assert((unsigned)LOCK_DIAG_UNLOCK_UNHELD == 5U);
static_assert((unsigned)LOCK_DIAG_UNLOCK_OWNED == 6U);
static_assert((unsigned)LOCK_DIAG_CALL_REQUIRES == 7U);
static_assert((unsigned)LOCK_DIAG_EXIT_LEAK == 8U);

static_assert((unsigned)LOCK_SITE_STEP == 0U);
static_assert((unsigned)LOCK_SITE_STMT == 1U);
static_assert((unsigned)LOCK_SITE_TERM == 2U);

/* ---- Overflow-checked allocation & interning helpers -------------------- */

static size_t lock_checked_add(size_t a, size_t b) {
    if (a > SIZE_MAX - b) {
        abort();
    }
    return a + b;
}

static size_t lock_checked_mul(size_t a, size_t b) {
    if (a != 0U && b > SIZE_MAX / a) {
        abort();
    }
    return a * b;
}

static void *lock_calloc_checked(size_t count, size_t elem_size) {
    const size_t n = count == 0U ? 1U : count;
    (void)lock_checked_mul(n, elem_size);
    void *p = calloc(n, elem_size);
    if (p == nullptr) {
        abort();
    }
    return p;
}

typedef struct LockSymTable {
    ScSymId *data;
    ScSymId *stack;
    uint32_t count;
    uint32_t cap;
} LockSymTable;

static uint32_t lock_intern_mutex(LockSymTable *t, ScSymId sym) {
    for (uint32_t i = 0U; i < t->count; ++i) {
        if (t->data[i] == sym) {
            return i;
        }
    }
    if (t->count == t->cap) {
        if (t->cap > (UINT32_MAX - 1U) / 2U) {
            abort();
        }
        const uint32_t new_cap = t->cap * 2U;
        ScSymId *grown = lock_calloc_checked((size_t)new_cap, sizeof(*grown));
        memcpy(grown, t->data, (size_t)t->count * sizeof(*grown));
        if (t->data != t->stack) {
            free(t->data);
        }
        t->data = grown;
        t->cap = new_cap;
    }
    const uint32_t id = t->count;
    t->data[id] = sym;
    ++t->count;
    return id;
}

typedef struct LockRecordTable {
    const ScStructInfo **data;
    const ScStructInfo **stack;
    uint32_t count;
    uint32_t cap;
} LockRecordTable;

static uint32_t lock_intern_record(LockRecordTable *t, const ScStructInfo *rec) {
    if (rec == nullptr) {
        return 0U;
    }
    for (uint32_t i = 0U; i < t->count; ++i) {
        if (t->data[i] == rec) {
            return i + 1U;
        }
    }
    if (t->count == t->cap) {
        if (t->cap > (UINT32_MAX - 2U) / 2U) {
            abort();
        }
        const uint32_t new_cap = t->cap * 2U;
        const ScStructInfo **grown = lock_calloc_checked((size_t)new_cap, sizeof(*grown));
        memcpy(grown, t->data, (size_t)t->count * sizeof(*grown));
        if (t->data != t->stack) {
            free(t->data);
        }
        t->data = grown;
        t->cap = new_cap;
    }
    const uint32_t idx = t->count;
    t->data[idx] = rec;
    ++t->count;
    return idx + 1U;
}

typedef struct LockSpanKey {
    uint32_t file_id;
    uint32_t offset;
    uint32_t len;
} LockSpanKey;

typedef struct LockSpanTable {
    LockSpanKey *keys;
    LockSpanKey *stack_keys;
    uint32_t *ht;
    uint32_t *stack_ht;
    uint32_t count;
    uint32_t cap;
    uint32_t ht_cap;
} LockSpanTable;

static uint32_t lock_span_hash(LockSpanKey k) {
    uint32_t h = k.file_id * 2654435761U;
    h ^= k.offset * 2246822519U;
    h ^= k.len * 3266489917U;
    h ^= h >> 16U;
    return h;
}

static void lock_span_rehash(LockSpanTable *t, uint32_t new_ht_cap) {
    uint32_t *new_ht = lock_calloc_checked((size_t)new_ht_cap, sizeof(*new_ht));
    for (uint32_t i = 0U; i < new_ht_cap; ++i) {
        new_ht[i] = LOCK_HOST_UNTRACKED;
    }
    const uint32_t mask = new_ht_cap - 1U;
    for (uint32_t i = 0U; i < t->count; ++i) {
        uint32_t slot = lock_span_hash(t->keys[i]) & mask;
        while (new_ht[slot] != LOCK_HOST_UNTRACKED) {
            slot = (slot + 1U) & mask;
        }
        new_ht[slot] = i;
    }
    if (t->ht != t->stack_ht) {
        free(t->ht);
    }
    t->ht = new_ht;
    t->ht_cap = new_ht_cap;
}

static uint32_t lock_intern_span(LockSpanTable *t, ScSpan span) {
    const LockSpanKey key = {
        .file_id = span.file_id,
        .offset = span.offset,
        .len = span.len,
    };
    const uint32_t mask = t->ht_cap - 1U;
    uint32_t slot = lock_span_hash(key) & mask;
    while (t->ht[slot] != LOCK_HOST_UNTRACKED) {
        const uint32_t id = t->ht[slot];
        const LockSpanKey cur = t->keys[id];
        if (cur.file_id == key.file_id && cur.offset == key.offset && cur.len == key.len) {
            return id;
        }
        slot = (slot + 1U) & mask;
    }
    if (t->count == t->cap) {
        if (t->cap > (UINT32_MAX - 1U) / 2U) {
            abort();
        }
        const uint32_t new_cap = t->cap * 2U;
        LockSpanKey *grown = lock_calloc_checked((size_t)new_cap, sizeof(*grown));
        memcpy(grown, t->keys, (size_t)t->count * sizeof(*grown));
        if (t->keys != t->stack_keys) {
            free(t->keys);
        }
        t->keys = grown;
        t->cap = new_cap;
    }
    const uint32_t id = t->count;
    t->keys[id] = key;
    ++t->count;
    t->ht[slot] = id;
    if (t->count * 2U >= t->ht_cap) {
        if (t->ht_cap > (UINT32_MAX / 2U)) {
            abort();
        }
        lock_span_rehash(t, t->ht_cap * 2U);
    }
    return id;
}

static bool lock_host_is_guard_type(const ScType *type) {
    return type != nullptr &&
           type->kind == SC_TY_STRUCT &&
           type->record != nullptr &&
           type->record->is_lock_guard;
}

static bool lock_host_stores_reference(const ScType *param) {
    if (param == nullptr) {
        return true;
    }
    if (param->kind == SC_TY_PTR) {
        return param->ptr.inner != nullptr && !param->ptr.inner->is_const && sc_type_contains_reference(param->ptr.inner);
    }
    if (param->kind == SC_TY_SLICE) {
        return param->slice.elem != nullptr && !param->slice.is_const_elem && sc_type_contains_reference(param->slice.elem);
    }
    return false;
}

static struct LockPlaceDesc lock_host_place(ScMirPlace p) {
    return (struct LockPlaceDesc){
        .local = p.local,
        .field_depth = p.field_depth,
        .has_deref = p.has_deref,
        .has_index = p.has_index,
        .has_ref_path = (p.ref_path != nullptr),
    };
}

static ScSpan lock_event_span(const ScMirFunc *fn, struct LockDiagEvent ev) {
    const ScMirBlock *bb = &fn->blocks[ev.block_idx];
    if (ev.site_kind == LOCK_SITE_STEP) {
        const ScMirLockStep *step = bb->locks;
        for (uint32_t i = 0U; step != nullptr && i < ev.site_idx; ++i) {
            step = step->next;
        }
        return step != nullptr ? step->span : bb->term.span;
    }
    if (ev.site_kind == LOCK_SITE_STMT) {
        return bb->stmts[ev.site_idx].span;
    }
    return bb->term.span;
}

static void lock_emit_event(ScDiagEngine *diag, const ScMirFunc *fn, struct LockDiagEvent ev) {
    const ScSpan span = lock_event_span(fn, ev);
    switch (ev.kind) {
        case LOCK_DIAG_STALE_REF:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", span,
                         "cannot use reference derived from [[sc::guarded_by]] storage after its protecting mutex was released",
                         nullptr, 0,
                         "the protecting mutex left the must-hold set before this reference was used",
                         "finish using references to guarded data before unlocking or moving/dropping the lock guard");
            break;
        case LOCK_DIAG_NEED_UNHELD:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", span,
                         "access to [[sc::guarded_by]] variable requires holding its mutex on all paths",
                         nullptr, 0,
                         "variable is protected by a mutex that is not statically proven held at this program point",
                         "acquire the mutex with ScLockGuard / sc_lock_acquire or annotate the function with [[sc::requires_lock(...)]]");
            break;
        case LOCK_DIAG_GUARD_REACQUIRE:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", span,
                         "cannot acquire mutex that may already be held on this path",
                         nullptr, 0,
                         "re-locking a non-recursive mutex deadlocks (and traps under PTHREAD_MUTEX_ERRORCHECK)",
                         "release the existing lock guard before acquiring the mutex again");
            break;
        case LOCK_DIAG_TAKE_RELOCK:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", span,
                         "cannot lock mutex that may already be held on this path",
                         nullptr, 0,
                         "re-locking a non-recursive mutex deadlocks (and traps under PTHREAD_MUTEX_ERRORCHECK)",
                         "unlock the mutex before acquiring it again");
            break;
        case LOCK_DIAG_UNLOCK_UNHELD:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", span,
                         "cannot unlock mutex that is not held on all paths",
                         nullptr, 0,
                         "unlocking an unheld mutex traps at runtime",
                         "ensure the mutex is acquired on every path reaching this unlock");
            break;
        case LOCK_DIAG_UNLOCK_OWNED:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", span,
                         "cannot call sc_mutex_unlock on a mutex owned by an active ScLockGuard or caller contract",
                         nullptr, 0,
                         "manually unlocking a guarded mutex would cause a double-unlock on guard drop or caller return",
                         "release the ScLockGuard with sc_lock_unlock(guard) instead");
            break;
        case LOCK_DIAG_CALL_REQUIRES:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", span,
                         "calling [[sc::requires_lock]] function requires holding its mutex on all paths",
                         nullptr, 0,
                         "callee requires a mutex that is not statically proven held at this program point",
                         "acquire the mutex with ScLockGuard / sc_lock_acquire or annotate the caller with [[sc::requires_lock(...)]]");
            break;
        case LOCK_DIAG_EXIT_LEAK:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", span,
                         "mutex acquired with sc_mutex_lock is not released on all exit paths",
                         nullptr, 0,
                         "returning while still holding an imperatively locked mutex leaks the lock and causes deadlock",
                         "pair sc_mutex_lock with `defer { sc_mutex_unlock(&mtx); }` or use an RAII ScLockGuard");
            break;
        default:
            break;
    }
}

static void sc_check_function_locks(ScDiagEngine *diag, const ScMirFunc *fn) {
    if (fn->block_count == 0U) {
        return;
    }

    static constexpr uint32_t STACK_MUTEXES = 32U;
    static constexpr uint32_t STACK_RECORDS = 32U;
    static constexpr uint32_t STACK_SPANS = 64U;
    static constexpr uint32_t STACK_SPAN_HT = 128U;
    static constexpr size_t STACK_LOCALS = 32U;
    static constexpr size_t STACK_BLOCKS = 32U;
    static constexpr size_t STACK_STEPS = 48U;
    static constexpr size_t STACK_STMTS = 48U;
    static constexpr size_t STACK_REQ_LOCKS = 32U;
    static constexpr size_t STACK_CALL_ARGS = 48U;
    static constexpr size_t STACK_WORDS = 4U;
    static constexpr size_t STACK_STATE_WORDS = 128U;
    static constexpr size_t STACK_BLOCK_IN_WORDS = 384U;
    static constexpr size_t STACK_DIAGS = 48U;

    ScSymId stack_mutexes[STACK_MUTEXES];
    LockSymTable mutex_tbl = {
        .data = stack_mutexes,
        .stack = stack_mutexes,
        .count = 0U,
        .cap = STACK_MUTEXES,
    };

    /* Pre-pass: intern all mutex symbols in exact Stage 0 order and count flat MIR tables. */
    for (uint8_t i = 0U; i < fn->requires_lock_count; ++i) {
        (void)lock_intern_mutex(&mutex_tbl, fn->requires_locks[i]);
    }
    size_t total_steps = 0U;
    size_t total_stmts = 0U;
    size_t total_req_locks = 0U;
    size_t total_call_args = 0U;
    const size_t n_blocks = (size_t)fn->block_count;
    for (size_t b = 0U; b < n_blocks; ++b) {
        const ScMirBlock *bb = &fn->blocks[b];
        for (const ScMirLockStep *step = bb->locks; step != nullptr; step = step->next) {
            total_steps = lock_checked_add(total_steps, 1U);
            if (step->kind != SC_LOCK_GIVE) {
                (void)lock_intern_mutex(&mutex_tbl, step->mutex);
            }
        }
        total_stmts = lock_checked_add(total_stmts, bb->stmt_count);
        for (size_t i = 0U; i < bb->stmt_count; ++i) {
            const ScMirStmt *s = &bb->stmts[i];
            if (s->kind != SC_MIR_CALL) {
                continue;
            }
            total_call_args = lock_checked_add(total_call_args, s->call_arg_count);
            if (s->callee_type != nullptr && s->callee_type->kind == SC_TY_FUNC) {
                total_req_locks = lock_checked_add(total_req_locks, (size_t)s->callee_type->func.requires_lock_count);
                for (uint8_t k = 0U; k < s->callee_type->func.requires_lock_count; ++k) {
                    (void)lock_intern_mutex(&mutex_tbl, s->callee_type->func.requires_locks[k]);
                }
            }
        }
    }

    if (mutex_tbl.count == 0U) {
        if (mutex_tbl.data != mutex_tbl.stack) {
            free(mutex_tbl.data);
        }
        return;
    }

    const size_t words = ((size_t)mutex_tbl.count + 63U) / 64U;
    const size_t n_locals = (size_t)fn->local_count;

    const ScStructInfo *stack_records[STACK_RECORDS];
    LockRecordTable record_tbl = {
        .data = stack_records,
        .stack = stack_records,
        .count = 0U,
        .cap = STACK_RECORDS,
    };

    LockSpanKey stack_span_keys[STACK_SPANS];
    uint32_t stack_span_ht[STACK_SPAN_HT];
    for (uint32_t i = 0U; i < STACK_SPAN_HT; ++i) {
        stack_span_ht[i] = LOCK_HOST_UNTRACKED;
    }
    LockSpanTable span_tbl = {
        .keys = stack_span_keys,
        .stack_keys = stack_span_keys,
        .ht = stack_span_ht,
        .stack_ht = stack_span_ht,
        .count = 0U,
        .cap = STACK_SPANS,
        .ht_cap = STACK_SPAN_HT,
    };

    struct LockLocalDesc stack_locals[STACK_LOCALS];
    uint32_t stack_tracked[STACK_LOCALS];
    uint8_t stack_exposed[STACK_LOCALS];
    struct LockBlockDesc stack_blocks[STACK_BLOCKS];
    struct LockStepDesc stack_steps[STACK_STEPS];
    struct LockStmtDesc stack_stmts[STACK_STMTS];
    uint32_t stack_req_locks[STACK_REQ_LOCKS];
    struct LockCallArgDesc stack_call_args[STACK_CALL_ARGS];
    uint64_t stack_entry[STACK_WORDS];
    uint64_t stack_held[STACK_WORDS];
    uint64_t stack_lent[2U * STACK_WORDS];
    uint8_t stack_reached[STACK_BLOCKS];
    uint32_t stack_work[STACK_BLOCKS];
    uint8_t stack_waits[STACK_BLOCKS];

    struct LockLocalDesc *locals_buf = n_locals > STACK_LOCALS
        ? lock_calloc_checked(n_locals, sizeof(*locals_buf))
        : stack_locals;
    uint32_t *tracked_buf = n_locals > STACK_LOCALS
        ? lock_calloc_checked(n_locals, sizeof(*tracked_buf))
        : stack_tracked;
    uint8_t *exposed_buf = n_locals > STACK_LOCALS
        ? lock_calloc_checked(n_locals, sizeof(*exposed_buf))
        : stack_exposed;
    struct LockBlockDesc *blocks_buf = n_blocks > STACK_BLOCKS
        ? lock_calloc_checked(n_blocks, sizeof(*blocks_buf))
        : stack_blocks;
    struct LockStepDesc *steps_buf = total_steps > STACK_STEPS
        ? lock_calloc_checked(total_steps, sizeof(*steps_buf))
        : stack_steps;
    struct LockStmtDesc *stmts_buf = total_stmts > STACK_STMTS
        ? lock_calloc_checked(total_stmts, sizeof(*stmts_buf))
        : stack_stmts;
    uint32_t *req_locks_buf = total_req_locks > STACK_REQ_LOCKS
        ? lock_calloc_checked(total_req_locks, sizeof(*req_locks_buf))
        : stack_req_locks;
    struct LockCallArgDesc *call_args_buf = total_call_args > STACK_CALL_ARGS
        ? lock_calloc_checked(total_call_args, sizeof(*call_args_buf))
        : stack_call_args;
    uint64_t *entry_buf = words > STACK_WORDS
        ? lock_calloc_checked(words, sizeof(*entry_buf))
        : stack_entry;
    uint64_t *held_buf = words > STACK_WORDS
        ? lock_calloc_checked(words, sizeof(*held_buf))
        : stack_held;
    const size_t lent_words = lock_checked_mul(2U, words);
    uint64_t *lent_buf = words > STACK_WORDS
        ? lock_calloc_checked(lent_words, sizeof(*lent_buf))
        : stack_lent;
    uint8_t *reached_buf = n_blocks > STACK_BLOCKS
        ? lock_calloc_checked(n_blocks, sizeof(*reached_buf))
        : stack_reached;
    uint32_t *work_buf = n_blocks > STACK_BLOCKS
        ? lock_calloc_checked(n_blocks, sizeof(*work_buf))
        : stack_work;
    uint8_t *waits_buf = n_blocks > STACK_BLOCKS
        ? lock_calloc_checked(n_blocks, sizeof(*waits_buf))
        : stack_waits;

    if (entry_buf == stack_entry) {
        memset(entry_buf, 0, words * sizeof(*entry_buf));
    }
    for (uint8_t i = 0U; i < fn->requires_lock_count; ++i) {
        const uint32_t bit = lock_intern_mutex(&mutex_tbl, fn->requires_locks[i]);
        lock_set_add((sc_slice_uint64_t){ .ptr = entry_buf, .len = words }, bit);
    }

    for (size_t i = 0U; i < n_locals; ++i) {
        const ScMirLocal *local = &fn->locals[i];
        const ScType *t = local->type;
        const bool has_type = (t != nullptr);
        const ScType *inner = nullptr;
        if (has_type && t->kind == SC_TY_PTR) {
            inner = t->ptr.inner;
        } else if (has_type && t->kind == SC_TY_SLICE) {
            inner = t->slice.elem;
        }
        const uint32_t inner_rec = (inner != nullptr && inner->kind == SC_TY_STRUCT)
            ? lock_intern_record(&record_tbl, inner->record)
            : 0U;
        locals_buf[i] = (struct LockLocalDesc){
            .has_type = has_type,
            .type_kind = has_type ? (enum LockTypeKind)t->kind : LOCK_TY_ERROR,
            .is_array_view = local->is_array_view,
            .is_guard = lock_host_is_guard_type(t),
            .contains_ref = sc_type_contains_reference(t),
            .reaches_dtor = has_type && sc_type_reaches_destructor(t),
            .has_inner = (inner != nullptr),
            .inner_kind = (inner != nullptr) ? (enum LockTypeKind)inner->kind : LOCK_TY_ERROR,
            .inner_record_id = inner_rec,
        };
    }

    const bool want_report = (diag != nullptr);
    size_t step_pos = 0U;
    size_t stmt_pos = 0U;
    size_t req_pos = 0U;
    size_t arg_pos = 0U;
    for (size_t b = 0U; b < n_blocks; ++b) {
        const ScMirBlock *bb = &fn->blocks[b];
        const size_t step_start = step_pos;
        for (const ScMirLockStep *step = bb->locks; step != nullptr; step = step->next) {
            const uint32_t bit = step->kind == SC_LOCK_GIVE
                ? LOCK_HOST_UNTRACKED
                : lock_intern_mutex(&mutex_tbl, step->mutex);
            const uint32_t sid = (want_report && step->kind != SC_LOCK_LEND && step->kind != SC_LOCK_GIVE)
                ? lock_intern_span(&span_tbl, step->span)
                : 0U;
            steps_buf[step_pos++] = (struct LockStepDesc){
                .kind = (enum LockStepKind)step->kind,
                .before = step->before,
                .local = step->local,
                .mutex_bit = bit,
                .span_id = sid,
            };
        }
        const size_t stmt_start = stmt_pos;
        for (size_t i = 0U; i < bb->stmt_count; ++i) {
            const ScMirStmt *s = &bb->stmts[i];
            const size_t req_start = req_pos;
            size_t req_count = 0U;
            const size_t arg_start = arg_pos;
            size_t arg_count = 0U;
            if (s->kind == SC_MIR_CALL) {
                const ScType *sig = (s->callee_type != nullptr && s->callee_type->kind == SC_TY_FUNC)
                    ? s->callee_type
                    : nullptr;
                if (sig != nullptr) {
                    req_count = (size_t)sig->func.requires_lock_count;
                    for (uint8_t k = 0U; k < sig->func.requires_lock_count; ++k) {
                        req_locks_buf[req_pos++] = lock_intern_mutex(&mutex_tbl, sig->func.requires_locks[k]);
                    }
                }
                arg_count = s->call_arg_count;
                for (size_t k = 0U; k < s->call_arg_count; ++k) {
                    const ScType *param = (sig != nullptr && k < sig->func.param_count)
                        ? sig->func.params[k]
                        : nullptr;
                    call_args_buf[arg_pos++] = (struct LockCallArgDesc){
                        .call_local = s->call_args[k],
                        .ref_local = s->ref_args[k],
                        .stores_ref = lock_host_stores_reference(param),
                        .is_noescape_ptr = (param != nullptr && param->kind == SC_TY_PTR && param->ptr.is_noescape),
                    };
                }
            }
            const bool stmt_may_diag =
                (s->kind == SC_MIR_BORROW && s->src.has_deref) ||
                (s->kind == SC_MIR_READ_PLACE && s->src.has_deref) ||
                s->kind == SC_MIR_DEREF_READ ||
                s->kind == SC_MIR_DEREF_WRITE ||
                s->kind == SC_MIR_CALL ||
                s->kind == SC_MIR_DROP ||
                s->kind == SC_MIR_RETURN_VAL;
            const uint32_t sid = (want_report && stmt_may_diag)
                ? lock_intern_span(&span_tbl, s->span)
                : 0U;
            stmts_buf[stmt_pos++] = (struct LockStmtDesc){
                .kind = (enum LockStmtKind)s->kind,
                .dst = lock_host_place(s->dst),
                .src = lock_host_place(s->src),
                .is_mut = s->is_mut,
                .ref_kind = (enum LockRefKind)s->ref_kind,
                .drop_phase = (enum LockDropPhase)s->drop_phase,
                .span_id = sid,
                .req_start = req_start,
                .req_count = req_count,
                .arg_start = arg_start,
                .arg_count = arg_count,
            };
        }
        const uint32_t term_sid = (want_report && bb->term.kind == SC_TERM_RETURN)
            ? lock_intern_span(&span_tbl, bb->term.span)
            : 0U;
        blocks_buf[b] = (struct LockBlockDesc){
            .stmt_start = stmt_start,
            .stmt_count = bb->stmt_count,
            .step_start = step_start,
            .step_count = step_pos - step_start,
            .term_kind = (enum LockTermKind)bb->term.kind,
            .target = bb->term.target,
            .false_target = bb->term.false_target,
            .term_span_id = term_sid,
        };
    }

    const uint32_t tracked_count = lock_prepare_locals(
        (sc_slice_c_struct_LockLocalDesc){ .ptr = locals_buf, .len = n_locals },
        (sc_slice_c_struct_LockStmtDesc){ .ptr = stmts_buf, .len = total_stmts },
        (sc_slice_uint32_t){ .ptr = tracked_buf, .len = n_locals },
        (sc_slice_uint8_t){ .ptr = exposed_buf, .len = n_locals });

    const size_t rows = lock_checked_add(1U, (size_t)tracked_count);
    const size_t sets = lock_checked_mul(rows, (size_t)LOCK_SET_COUNT);
    const size_t state_words = lock_checked_mul(sets, words);
    const size_t block_in_words = lock_checked_mul(n_blocks, state_words);

    uint64_t stack_state[STACK_STATE_WORDS];
    uint64_t stack_block_in[STACK_BLOCK_IN_WORDS];
    uint8_t stack_reported_span[STACK_SPANS];
    struct LockDiagEvent stack_diags[STACK_DIAGS];

    uint64_t *state_buf = state_words > STACK_STATE_WORDS
        ? lock_calloc_checked(state_words, sizeof(*state_buf))
        : stack_state;
    uint64_t *block_in_buf = block_in_words > STACK_BLOCK_IN_WORDS
        ? lock_calloc_checked(block_in_words, sizeof(*block_in_buf))
        : stack_block_in;
    const size_t unique_spans = want_report ? (size_t)span_tbl.count : 0U;
    uint8_t *reported_span_buf = unique_spans > STACK_SPANS
        ? lock_calloc_checked(unique_spans, sizeof(*reported_span_buf))
        : stack_reported_span;
    struct LockDiagEvent *diags_buf = unique_spans > STACK_DIAGS
        ? lock_calloc_checked(unique_spans, sizeof(*diags_buf))
        : stack_diags;

    const struct LockFuncDesc desc = {
        .words = words,
        .tracked_count = tracked_count,
        .locals = { .ptr = locals_buf, .len = n_locals },
        .tracked = { .ptr = tracked_buf, .len = n_locals },
        .exposed = { .ptr = exposed_buf, .len = (size_t)tracked_count },
        .entry = { .ptr = entry_buf, .len = words },
        .blocks = { .ptr = blocks_buf, .len = n_blocks },
        .steps = { .ptr = steps_buf, .len = total_steps },
        .stmts = { .ptr = stmts_buf, .len = total_stmts },
        .req_locks = { .ptr = req_locks_buf, .len = total_req_locks },
        .call_args = { .ptr = call_args_buf, .len = total_call_args },
    };

    struct LockScratch scratch = {
        .state = { .ptr = state_buf, .len = state_words },
        .held = { .ptr = held_buf, .len = words },
        .lent = { .ptr = lent_buf, .len = lent_words },
        .block_in = { .ptr = block_in_buf, .len = block_in_words },
        .reached = { .ptr = reached_buf, .len = n_blocks },
        .work = { .ptr = work_buf, .len = n_blocks },
        .waits = { .ptr = waits_buf, .len = n_blocks },
        .reported_span = { .ptr = reported_span_buf, .len = unique_spans },
        .diags = { .ptr = diags_buf, .len = unique_spans },
        .diag_count = 0U,
        .report = false,
    };

    const size_t emitted = lock_solve_func(&desc, &scratch, want_report);

    if (want_report) {
        for (size_t i = 0U; i < emitted; ++i) {
            lock_emit_event(diag, fn, diags_buf[i]);
        }
    }

    if (diags_buf != stack_diags) free(diags_buf);
    if (reported_span_buf != stack_reported_span) free(reported_span_buf);
    if (block_in_buf != stack_block_in) free(block_in_buf);
    if (state_buf != stack_state) free(state_buf);
    if (waits_buf != stack_waits) free(waits_buf);
    if (work_buf != stack_work) free(work_buf);
    if (reached_buf != stack_reached) free(reached_buf);
    if (lent_buf != stack_lent) free(lent_buf);
    if (held_buf != stack_held) free(held_buf);
    if (entry_buf != stack_entry) free(entry_buf);
    if (call_args_buf != stack_call_args) free(call_args_buf);
    if (req_locks_buf != stack_req_locks) free(req_locks_buf);
    if (stmts_buf != stack_stmts) free(stmts_buf);
    if (steps_buf != stack_steps) free(steps_buf);
    if (blocks_buf != stack_blocks) free(blocks_buf);
    if (exposed_buf != stack_exposed) free(exposed_buf);
    if (tracked_buf != stack_tracked) free(tracked_buf);
    if (locals_buf != stack_locals) free(locals_buf);
    if (span_tbl.ht != span_tbl.stack_ht) free(span_tbl.ht);
    if (span_tbl.keys != span_tbl.stack_keys) free(span_tbl.keys);
    if (record_tbl.data != record_tbl.stack) free(record_tbl.data);
    if (mutex_tbl.data != mutex_tbl.stack) free(mutex_tbl.data);
}

bool sc_check_locks(ScDiagEngine *diag, const ScMirProgram *prog) {
    if (prog == nullptr) {
        return diag != nullptr ? !sc_diag_has_errors(diag) : true;
    }
    for (size_t i = 0U; i < prog->func_count; ++i) {
        sc_check_function_locks(diag, &prog->funcs[i]);
    }
    return diag != nullptr ? !sc_diag_has_errors(diag) : true;
}
