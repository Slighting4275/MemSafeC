#ifndef SC_TEST_SELFHOST_LOCKCK_H
#define SC_TEST_SELFHOST_LOCKCK_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/check/lockck.sc + src/check/lockck_host.c.
 * Includes Stage 0's src/check/lockck.c under renamed symbols so one program
 * compares both implementations across all 8 Stage 19b edge-case families
 * (imperative lock/unlock & exit leaks, RAII ScLockGuard lifecycle & moves,
 * guarded data & stale-reference propagation, reference flow / exposure /
 * aliasing, 5-phase call semantics, CFG joins / loops / diamonds, multi-word
 * >64-mutex bitsets & span deduplication, and end-to-end Safe C23 snippets +
 * null/empty fast paths), detects >= 12 planted faults, and emits queries +
 * expected answers for tests/selfhost/lockck_harness.sc. */

typedef struct LockckCounts {
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} LockckCounts;

void selfhost_lockck_cases(FILE *queries, FILE *answers, LockckCounts *out);

#endif
