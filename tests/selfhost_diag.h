#ifndef SC_TEST_SELFHOST_DIAG_H
#define SC_TEST_SELFHOST_DIAG_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/common/diag.sc + src/common/diag_host.c.
 * Includes stage 0's src/common/diag.c under renamed symbols so one program
 * compares both implementations byte-for-byte across all 11 edge-case families,
 * confirms planted-fault detection, and emits queries + expected answers for
 * tests/selfhost/diag_harness.sc. */

typedef struct DiagCounts {
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} DiagCounts;

DiagCounts selfhost_diag_cases(FILE *queries, FILE *answers);

#endif
