#ifndef SC_STDLIB_SYNC_H
#define SC_STDLIB_SYNC_H

/*
 * Safe C23 Concurrency Primitives — Thin OS Shim (_WIN32 / __APPLE__ / __linux__)
 */

#if defined(_WIN32)
#include <windows.h>

typedef struct ScMutex {
    SRWLOCK raw;
} ScMutex;

#define SC_MUTEX_INIT { .raw = SRWLOCK_INIT }

static inline void sc_mutex_lock(ScMutex *m)   { AcquireSRWLockExclusive(&m->raw); }
static inline void sc_mutex_unlock(ScMutex *m) { ReleaseSRWLockExclusive(&m->raw); }

#else /* __linux__ || __APPLE__ (POSIX) */
#include <pthread.h>

typedef struct ScMutex {
    pthread_mutex_t raw;
} ScMutex;

#define SC_MUTEX_INIT { .raw = PTHREAD_MUTEX_INITIALIZER }

static inline void sc_mutex_lock(ScMutex *m)   { pthread_mutex_lock(&m->raw); }
static inline void sc_mutex_unlock(ScMutex *m) { pthread_mutex_unlock(&m->raw); }

#endif

#endif /* SC_STDLIB_SYNC_H */
