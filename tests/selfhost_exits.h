#ifndef SC_TEST_SELFHOST_EXITS_H
#define SC_TEST_SELFHOST_EXITS_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/sema/exits.sc + src/sema/exits_host.c.
 * Includes stage 0's src/sema/exits.c under renamed symbols so one program
 * compares both implementations across all 7 exports (scope-exit plans,
 * >64-entry pop windows and heap plan fallback, snapshot independence,
 * double-free safety, full ScDropPlan matrix, drop-flag formatting & overflow
 * guards, and exit-stack growth overflow guards), confirms >= 10 planted-fault
 * detectors, and emits queries + expected answers for
 * tests/selfhost/exits_harness.sc. */

typedef struct ExitsCounts {
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} ExitsCounts;

void selfhost_exits_cases(FILE *queries, FILE *answers, ExitsCounts *out);

#endif
