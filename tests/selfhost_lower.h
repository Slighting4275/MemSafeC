#ifndef SC_TEST_SELFHOST_LOWER_H
#define SC_TEST_SELFHOST_LOWER_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/mir/lower.sc + src/mir/lower_host.c.
 * Includes Stage 0's src/mir/lower.c under renamed symbols so one program
 * compares both implementations across all Stage 18a pure cores (CFG BFS
 * fallthrough, null/tag narrowing, variant lookup, SC0306/SC0307 move
 * rejection, span equality, computed place, borrow-through projection,
 * lock-step classification, compound-assignment predicates, mutability &
 * rewrite plans, checked mir.h inline mirrors) and end-to-end sc_lower_to_mir
 * runs, confirms >= 12 planted-fault detectors, and emits queries + expected
 * answers for tests/selfhost/lower_harness.sc. */

typedef struct LowerCounts {
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} LowerCounts;

void selfhost_lower_cases(FILE *queries, FILE *answers, LowerCounts *out);

#endif
