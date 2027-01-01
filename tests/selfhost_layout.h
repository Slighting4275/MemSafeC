#ifndef SC_TEST_SELFHOST_LAYOUT_H
#define SC_TEST_SELFHOST_LAYOUT_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/sema/layout.sc + src/sema/layout_host.c.
 * Includes stage 0's src/sema/layout.c under renamed symbols so one program
 * compares both implementations across all 5 target ABI triples and all 7
 * layout edge-case families, confirms planted-fault detection, and emits
 * queries + expected answers for tests/selfhost/layout_harness.sc. */

typedef struct LayoutCounts {
    size_t targets;
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} LayoutCounts;

void selfhost_layout_cases(FILE *queries, FILE *answers, LayoutCounts *out);

#endif
