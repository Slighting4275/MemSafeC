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

#endif /* SC_STDLIB_SYNC_H */
