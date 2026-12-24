#ifndef SC_STDLIB_SYNC_H
#define SC_STDLIB_SYNC_H

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE) && !defined(_XOPEN_SOURCE) && !defined(_GNU_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

/*
 * Safe C23 Concurrency Primitives — Fail-Closed Portable OS Shim
 * (_WIN32 / __APPLE__ / __linux__ glibc & musl Fil-C)
 *
 * State word layout (`ScMutex.state`):
 *   bits 0..1 (`SC_MUTEX_STATE_MASK = 3u`):
 *     0 = UNINIT, 1 = INITIALIZING, 2 = READY, 3 = DESTROYED
 *   bits 2..31 (`+4u` per active OS-call caller):
 *     in-flight active-caller pin count.
 *
 * Every contract violation (nullptr mutex, re-initializing an active/destroyed
 * mutex, self-relock deadlock, non-owner or double unlock, use-after-destroy,
 * double-destroy, destroying a locked or concurrently in-flight mutex, or
 * unexpected OS error) deterministically traps via SC_TRAP().
 */

#include "safec23.h"

enum : uint32_t {
    SC_MUTEX_STATE_UNINIT       = 0u,
    SC_MUTEX_STATE_INITIALIZING = 1u,
    SC_MUTEX_STATE_READY        = 2u,
    SC_MUTEX_STATE_DESTROYED    = 3u,
    SC_MUTEX_STATE_MASK         = 3u,
    SC_MUTEX_ACTIVE_STEP        = 4u,
    SC_MUTEX_ACTIVE_MASK        = ~3u,
    SC_MUTEX_ACTIVE_LIMIT       = 0xFFFFFFF0u,
};

#if defined(_WIN32)
#include <windows.h>

typedef struct ScMutex {
    _Atomic(uint32_t) state;
    _Atomic(DWORD) owner;
    SRWLOCK raw;
} ScMutex;

#define SC_MUTEX_INIT { .state = SC_MUTEX_STATE_UNINIT, .owner = 0u, .raw = SRWLOCK_INIT }

static inline void sc_mutex_pin(ScMutex *m) {
    if (m == nullptr) SC_TRAP();
    uint32_t st = atomic_load_explicit(&m->state, memory_order_acquire);
    for (;;) {
        uint32_t kind = st & SC_MUTEX_STATE_MASK;
        if (kind == SC_MUTEX_STATE_READY) {
            if ((st & SC_MUTEX_ACTIVE_MASK) >= SC_MUTEX_ACTIVE_LIMIT) SC_TRAP();
            if (atomic_compare_exchange_weak_explicit(
                    &m->state, &st, st + SC_MUTEX_ACTIVE_STEP,
                    memory_order_acquire, memory_order_acquire)) {
                return;
            }
            continue;
        }
        if (kind == SC_MUTEX_STATE_DESTROYED) SC_TRAP();
        if (st == SC_MUTEX_STATE_UNINIT) {
            if (atomic_compare_exchange_strong_explicit(
                    &m->state, &st, SC_MUTEX_STATE_INITIALIZING,
                    memory_order_acq_rel, memory_order_acquire)) {
                InitializeSRWLock(&m->raw);
                atomic_store_explicit(&m->owner, 0u, memory_order_relaxed);
                atomic_store_explicit(&m->state, SC_MUTEX_STATE_READY | SC_MUTEX_ACTIVE_STEP,
                                      memory_order_release);
                return;
            }
            continue;
        }
        if (kind == SC_MUTEX_STATE_INITIALIZING) {
            SwitchToThread();
            st = atomic_load_explicit(&m->state, memory_order_acquire);
            continue;
        }
        SC_TRAP();
    }
}

static inline void sc_mutex_unpin(ScMutex *m) {
    uint32_t prev = atomic_fetch_sub_explicit(&m->state, SC_MUTEX_ACTIVE_STEP, memory_order_acq_rel);
    if ((prev & SC_MUTEX_STATE_MASK) != SC_MUTEX_STATE_READY ||
        (prev & SC_MUTEX_ACTIVE_MASK) < SC_MUTEX_ACTIVE_STEP) {
        SC_TRAP();
    }
}

static inline void sc_mutex_init(ScMutex *m) {
    if (m == nullptr) SC_TRAP();
    uint32_t expected = SC_MUTEX_STATE_UNINIT;
    if (!atomic_compare_exchange_strong_explicit(
            &m->state, &expected, SC_MUTEX_STATE_INITIALIZING,
            memory_order_acq_rel, memory_order_acquire)) {
        SC_TRAP();
    }
    InitializeSRWLock(&m->raw);
    atomic_store_explicit(&m->owner, 0u, memory_order_relaxed);
    atomic_store_explicit(&m->state, SC_MUTEX_STATE_READY, memory_order_release);
}

static inline void sc_mutex_lock(ScMutex *m) {
    sc_mutex_pin(m);
    DWORD tid = GetCurrentThreadId();
    if (tid == 0u) SC_TRAP();
    if (atomic_load_explicit(&m->owner, memory_order_acquire) == tid) SC_TRAP();
    AcquireSRWLockExclusive(&m->raw);
    atomic_store_explicit(&m->owner, tid, memory_order_release);
    sc_mutex_unpin(m);
}

static inline bool sc_mutex_trylock(ScMutex *m) {
    sc_mutex_pin(m);
    DWORD tid = GetCurrentThreadId();
    if (tid == 0u) SC_TRAP();
    if (atomic_load_explicit(&m->owner, memory_order_acquire) == tid) {
        sc_mutex_unpin(m);
        return false;
    }
    if (!TryAcquireSRWLockExclusive(&m->raw)) {
        sc_mutex_unpin(m);
        return false;
    }
    atomic_store_explicit(&m->owner, tid, memory_order_release);
    sc_mutex_unpin(m);
    return true;
}

static inline void sc_mutex_unlock(ScMutex *m) {
    sc_mutex_pin(m);
    DWORD tid = GetCurrentThreadId();
    if (tid == 0u) SC_TRAP();
    DWORD expected = tid;
    if (!atomic_compare_exchange_strong_explicit(
            &m->owner, &expected, 0u,
            memory_order_acq_rel, memory_order_acquire)) {
        SC_TRAP();
    }
    ReleaseSRWLockExclusive(&m->raw);
    sc_mutex_unpin(m);
}

static inline void sc_mutex_destroy(ScMutex *m) {
    if (m == nullptr) SC_TRAP();
    uint32_t st = atomic_load_explicit(&m->state, memory_order_acquire);
    for (;;) {
        uint32_t kind = st & SC_MUTEX_STATE_MASK;
        if (kind == SC_MUTEX_STATE_DESTROYED || kind == SC_MUTEX_STATE_INITIALIZING) SC_TRAP();
        if (st == SC_MUTEX_STATE_UNINIT) {
            if (atomic_compare_exchange_strong_explicit(
                    &m->state, &st, SC_MUTEX_STATE_DESTROYED,
                    memory_order_acq_rel, memory_order_acquire)) {
                return;
            }
            continue;
        }
        if (kind == SC_MUTEX_STATE_READY) {
            if ((st & SC_MUTEX_ACTIVE_MASK) != 0u) SC_TRAP();
            if (atomic_load_explicit(&m->owner, memory_order_acquire) != 0u) SC_TRAP();
            if (atomic_compare_exchange_strong_explicit(
                    &m->state, &st, SC_MUTEX_STATE_DESTROYED,
                    memory_order_acq_rel, memory_order_acquire)) {
                if (!TryAcquireSRWLockExclusive(&m->raw)) SC_TRAP();
                if (atomic_load_explicit(&m->owner, memory_order_acquire) != 0u) {
                    ReleaseSRWLockExclusive(&m->raw);
                    SC_TRAP();
                }
                ReleaseSRWLockExclusive(&m->raw);
                return;
            }
            continue;
        }
        SC_TRAP();
    }
}

#else /* __linux__ || __APPLE__ (POSIX) */
#include <errno.h>
#include <pthread.h>
#include <sched.h>

typedef struct ScMutex {
    _Atomic(uint32_t) state;
    pthread_mutex_t raw;
} ScMutex;

#define SC_MUTEX_INIT { .state = SC_MUTEX_STATE_UNINIT, .raw = PTHREAD_MUTEX_INITIALIZER }

static inline void sc_mutex_init_raw_errorcheck(pthread_mutex_t *raw) {
    pthread_mutexattr_t attr;
    if (pthread_mutexattr_init(&attr) != 0) SC_TRAP();
    if (pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK) != 0) {
        (void)pthread_mutexattr_destroy(&attr);
        SC_TRAP();
    }
    int rc = pthread_mutex_init(raw, &attr);
    int drc = pthread_mutexattr_destroy(&attr);
    if (rc != 0 || drc != 0) SC_TRAP();
}

static inline void sc_mutex_pin(ScMutex *m) {
    if (m == nullptr) SC_TRAP();
    uint32_t st = atomic_load_explicit(&m->state, memory_order_acquire);
    for (;;) {
        uint32_t kind = st & SC_MUTEX_STATE_MASK;
        if (kind == SC_MUTEX_STATE_READY) {
            if ((st & SC_MUTEX_ACTIVE_MASK) >= SC_MUTEX_ACTIVE_LIMIT) SC_TRAP();
            if (atomic_compare_exchange_weak_explicit(
                    &m->state, &st, st + SC_MUTEX_ACTIVE_STEP,
                    memory_order_acquire, memory_order_acquire)) {
                return;
            }
            continue;
        }
        if (kind == SC_MUTEX_STATE_DESTROYED) SC_TRAP();
        if (st == SC_MUTEX_STATE_UNINIT) {
            if (atomic_compare_exchange_strong_explicit(
                    &m->state, &st, SC_MUTEX_STATE_INITIALIZING,
                    memory_order_acq_rel, memory_order_acquire)) {
                sc_mutex_init_raw_errorcheck(&m->raw);
                atomic_store_explicit(&m->state, SC_MUTEX_STATE_READY | SC_MUTEX_ACTIVE_STEP,
                                      memory_order_release);
                return;
            }
            continue;
        }
        if (kind == SC_MUTEX_STATE_INITIALIZING) {
            sched_yield();
            st = atomic_load_explicit(&m->state, memory_order_acquire);
            continue;
        }
        SC_TRAP();
    }
}

static inline void sc_mutex_unpin(ScMutex *m) {
    uint32_t prev = atomic_fetch_sub_explicit(&m->state, SC_MUTEX_ACTIVE_STEP, memory_order_acq_rel);
    if ((prev & SC_MUTEX_STATE_MASK) != SC_MUTEX_STATE_READY ||
        (prev & SC_MUTEX_ACTIVE_MASK) < SC_MUTEX_ACTIVE_STEP) {
        SC_TRAP();
    }
}

static inline void sc_mutex_init(ScMutex *m) {
    if (m == nullptr) SC_TRAP();
    uint32_t expected = SC_MUTEX_STATE_UNINIT;
    if (!atomic_compare_exchange_strong_explicit(
            &m->state, &expected, SC_MUTEX_STATE_INITIALIZING,
            memory_order_acq_rel, memory_order_acquire)) {
        SC_TRAP();
    }
    sc_mutex_init_raw_errorcheck(&m->raw);
    atomic_store_explicit(&m->state, SC_MUTEX_STATE_READY, memory_order_release);
}

static inline void sc_mutex_lock(ScMutex *m) {
    sc_mutex_pin(m);
    int rc = pthread_mutex_lock(&m->raw);
    sc_mutex_unpin(m);
    if (rc != 0) SC_TRAP();
}

static inline bool sc_mutex_trylock(ScMutex *m) {
    sc_mutex_pin(m);
    int rc = pthread_mutex_trylock(&m->raw);
    sc_mutex_unpin(m);
    if (rc == 0) return true;
    if (rc == EBUSY) return false;
    SC_TRAP();
}

static inline void sc_mutex_unlock(ScMutex *m) {
    sc_mutex_pin(m);
    int rc = pthread_mutex_unlock(&m->raw);
    sc_mutex_unpin(m);
    if (rc != 0) SC_TRAP();
}

static inline void sc_mutex_destroy(ScMutex *m) {
    if (m == nullptr) SC_TRAP();
    uint32_t st = atomic_load_explicit(&m->state, memory_order_acquire);
    for (;;) {
        uint32_t kind = st & SC_MUTEX_STATE_MASK;
        if (kind == SC_MUTEX_STATE_DESTROYED || kind == SC_MUTEX_STATE_INITIALIZING) SC_TRAP();
        if (st == SC_MUTEX_STATE_UNINIT) {
            if (atomic_compare_exchange_strong_explicit(
                    &m->state, &st, SC_MUTEX_STATE_DESTROYED,
                    memory_order_acq_rel, memory_order_acquire)) {
                return;
            }
            continue;
        }
        if (kind == SC_MUTEX_STATE_READY) {
            if ((st & SC_MUTEX_ACTIVE_MASK) != 0u) SC_TRAP();
            if (atomic_compare_exchange_strong_explicit(
                    &m->state, &st, SC_MUTEX_STATE_DESTROYED,
                    memory_order_acq_rel, memory_order_acquire)) {
                /* Verify mutex is unlocked across both glibc and musl before destroying. */
                if (pthread_mutex_trylock(&m->raw) != 0) SC_TRAP();
                if (pthread_mutex_unlock(&m->raw) != 0) SC_TRAP();
                if (pthread_mutex_destroy(&m->raw) != 0) SC_TRAP();
                return;
            }
            continue;
        }
        SC_TRAP();
    }
}

#endif

/*
 * Checked RAII Lock Guard — deterministic unlock on scope exit or explicit
 * early release. Moving or dropping a guard ends its lock authority.
 */
typedef struct ScLockGuard {
    ScMutex *mtx;
} ScLockGuard;

static inline ScLockGuard sc_lock_acquire(ScMutex *m) {
    sc_mutex_lock(m);
    return (ScLockGuard){ .mtx = m };
}

static inline void sc_lock_release(ScLockGuard *g) {
    if (g != nullptr && g->mtx != nullptr) {
        ScMutex *m = g->mtx;
        g->mtx = nullptr;
        sc_mutex_unlock(m);
    }
}

static inline void sc_lock_unlock(ScLockGuard g) {
    sc_lock_release(&g);
}

/*
 * Checked OS Thread Spawning (`ScJoinHandle` & lexical `ScThreadScope`) — MSC-019
 *
 * Lifecycle state (`ScJoinHandle.state` & `ScThreadNode.state`):
 *   0 = EMPTY, 1 = LIVE, 2 = JOINED
 *
 * Scope state (`ScThreadScope.state`):
 *   0 = OPEN, 1 = CLOSED
 *
 * Fail-closed jthread semantics:
 *   - Every OS error (allocation, thread creation, thread join, handle close),
 *     nullptr handle/scope/entry, double-join, joining an EMPTY/JOINED handle,
 *     or spawning into a CLOSED scope traps deterministically via SC_TRAP().
 *   - Dropping an unjoined LIVE ScJoinHandle auto-joins on scope exit so
 *     spawned threads never silently detach or leak.
 *   - Dropping a ScThreadScope joins every child thread before outer locals
 *     or enclosing arenas are destroyed.
 */
enum : uint32_t {
    SC_THREAD_STATE_EMPTY  = 0u,
    SC_THREAD_STATE_LIVE   = 1u,
    SC_THREAD_STATE_JOINED = 2u,
    SC_SCOPE_STATE_OPEN    = 0u,
    SC_SCOPE_STATE_CLOSED  = 1u,
};

typedef int64_t (*ScThreadEntryFn)(void *payload);

typedef struct ScThreadNode {
    _Atomic(uint32_t) state;
    int64_t result;
    ScThreadEntryFn entry;
    void *payload;
    struct ScThreadNode *next;
#if defined(_WIN32)
    HANDLE raw;
#else
    pthread_t raw;
#endif
} ScThreadNode;

typedef struct ScJoinHandle {
    _Atomic(uint32_t) state;
    ScThreadNode *node;
} ScJoinHandle;

#define SC_JOIN_HANDLE_EMPTY { .state = SC_THREAD_STATE_EMPTY, .node = nullptr }

typedef struct ScThreadScope {
    _Atomic(uint32_t) state;
    ScThreadNode *head;
} ScThreadScope;

#define SC_THREAD_SCOPE_INIT { .state = SC_SCOPE_STATE_OPEN, .head = nullptr }

#if defined(_WIN32)
static inline DWORD WINAPI sc_thread_os_entry(LPVOID raw_node) {
    ScThreadNode *node = (ScThreadNode *)raw_node;
    if (node == nullptr || node->entry == nullptr) SC_TRAP();
    node->result = node->entry(node->payload);
    return 0u;
}
#else
static inline void *sc_thread_os_entry(void *raw_node) {
    ScThreadNode *node = (ScThreadNode *)raw_node;
    if (node == nullptr || node->entry == nullptr) SC_TRAP();
    node->result = node->entry(node->payload);
    return nullptr;
}
#endif

static inline ScThreadNode *sc_thread_spawn_node(ScThreadEntryFn entry, void *payload) {
    if (entry == nullptr) SC_TRAP();
    ScThreadNode *node = (ScThreadNode *)calloc(1u, sizeof(ScThreadNode));
    if (node == nullptr) SC_TRAP();
    atomic_store_explicit(&node->state, SC_THREAD_STATE_LIVE, memory_order_relaxed);
    node->entry = entry;
    node->payload = payload;
    node->next = nullptr;
#if defined(_WIN32)
    HANDLE raw = CreateThread(nullptr, 0u, sc_thread_os_entry, node, 0u, nullptr);
    if (raw == nullptr) {
        free(node);
        SC_TRAP();
    }
    node->raw = raw;
#else
    if (pthread_create(&node->raw, nullptr, sc_thread_os_entry, node) != 0) {
        free(node);
        SC_TRAP();
    }
#endif
    return node;
}

static inline int64_t sc_thread_join_node(ScThreadNode *node) {
    if (node == nullptr) SC_TRAP();
    uint32_t expected = SC_THREAD_STATE_LIVE;
    if (!atomic_compare_exchange_strong_explicit(
            &node->state, &expected, SC_THREAD_STATE_JOINED,
            memory_order_acq_rel, memory_order_acquire)) {
        SC_TRAP();
    }
#if defined(_WIN32)
    if (WaitForSingleObject(node->raw, INFINITE) != WAIT_OBJECT_0) SC_TRAP();
    if (!CloseHandle(node->raw)) SC_TRAP();
#else
    if (pthread_join(node->raw, nullptr) != 0) SC_TRAP();
#endif
    int64_t res = node->result;
    free(node);
    return res;
}

static inline ScJoinHandle sc_thread_spawn_raw(ScThreadEntryFn entry, void *payload) {
    ScThreadNode *node = sc_thread_spawn_node(entry, payload);
    return (ScJoinHandle){
        .state = SC_THREAD_STATE_LIVE,
        .node = node,
    };
}

static inline int64_t sc_thread_join(ScJoinHandle h) {
    uint32_t expected = SC_THREAD_STATE_LIVE;
    if (!atomic_compare_exchange_strong_explicit(
            &h.state, &expected, SC_THREAD_STATE_JOINED,
            memory_order_acq_rel, memory_order_acquire)) {
        SC_TRAP();
    }
    ScThreadNode *node = h.node;
    h.node = nullptr;
    return sc_thread_join_node(node);
}

static inline void sc_thread_drop_handle(ScJoinHandle *h) {
    if (h == nullptr) SC_TRAP();
    uint32_t st = atomic_load_explicit(&h->state, memory_order_acquire);
    if (st == SC_THREAD_STATE_EMPTY || st == SC_THREAD_STATE_JOINED) {
        return;
    }
    if (st != SC_THREAD_STATE_LIVE) SC_TRAP();
    if (!atomic_compare_exchange_strong_explicit(
            &h->state, &st, SC_THREAD_STATE_JOINED,
            memory_order_acq_rel, memory_order_acquire)) {
        SC_TRAP();
    }
    ScThreadNode *node = h->node;
    h->node = nullptr;
    (void)sc_thread_join_node(node);
}

static inline ScThreadScope sc_thread_scope(void) {
    return (ScThreadScope)SC_THREAD_SCOPE_INIT;
}

static inline void sc_thread_scope_spawn_raw(ScThreadScope *scope, ScThreadEntryFn entry, void *payload) {
    if (scope == nullptr) SC_TRAP();
    if (atomic_load_explicit(&scope->state, memory_order_acquire) != SC_SCOPE_STATE_OPEN) {
        SC_TRAP();
    }
    ScThreadNode *node = sc_thread_spawn_node(entry, payload);
    node->next = scope->head;
    scope->head = node;
}

static inline void sc_thread_scope_drop(ScThreadScope *scope) {
    if (scope == nullptr) SC_TRAP();
    uint32_t expected = SC_SCOPE_STATE_OPEN;
    if (!atomic_compare_exchange_strong_explicit(
            &scope->state, &expected, SC_SCOPE_STATE_CLOSED,
            memory_order_acq_rel, memory_order_acquire)) {
        if (expected == SC_SCOPE_STATE_CLOSED) return;
        SC_TRAP();
    }
    ScThreadNode *cur = scope->head;
    scope->head = nullptr;
    while (cur != nullptr) {
        ScThreadNode *next = cur->next;
        cur->next = nullptr;
        (void)sc_thread_join_node(cur);
        cur = next;
    }
}

#endif /* SC_STDLIB_SYNC_H */
