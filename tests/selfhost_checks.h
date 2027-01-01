#ifndef SC_TEST_SELFHOST_CHECKS_H
#define SC_TEST_SELFHOST_CHECKS_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/sema/checks.sc + src/sema/checks_host.c.
 * Includes stage 0's src/sema/checks.c under renamed symbols so one program
 * compares both implementations across all 16 exports and all 5 targets
 * (volatile subslice capture, index/bounds-elision plans, deep effect/place
 * walks, overwrite vs. plain assign order, call plans and >64-arg holds,
 * extent checks and byte-call arg-before-extent plans, and C23 arithmetic
 * plans including _BitInt trap exemption and shift LHS-only promotion),
 * confirms >= 10 planted-fault detectors, and emits queries + expected answers
 * for tests/selfhost/checks_harness.sc. */

typedef struct ChecksCounts {
    size_t targets;
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} ChecksCounts;

void selfhost_checks_cases(FILE *queries, FILE *answers, ChecksCounts *out);

#endif
