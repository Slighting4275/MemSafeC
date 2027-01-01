#ifndef SC_TEST_SELFHOST_CTYPE_H
#define SC_TEST_SELFHOST_CTYPE_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/sema/ctype.sc + src/sema/ctype_host.c.
 * Includes stage 0's src/sema/ctype.c under renamed symbols so one program
 * compares both implementations across all 5 target ABI triples and all 7
 * ctype edge-case families, confirms >= 10 planted-fault detectors, and emits
 * queries + expected answers for tests/selfhost/ctype_harness.sc. */

typedef struct CtypeCounts {
    size_t targets;
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} CtypeCounts;

void selfhost_ctype_cases(FILE *queries, FILE *answers, CtypeCounts *out);

#endif
