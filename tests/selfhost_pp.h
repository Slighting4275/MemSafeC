#ifndef SC_TEST_SELFHOST_PP_H
#define SC_TEST_SELFHOST_PP_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/front/pp.sc + src/front/pp_host.c.
 * Includes stage 0's src/front/pp.c under renamed symbols so one program
 * compares both implementations byte-for-byte across all 7 edge-case families,
 * confirms planted-fault detection, and emits queries + expected answers for
 * tests/selfhost/pp_harness.sc. */

typedef struct PpCounts {
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} PpCounts;

PpCounts selfhost_pp_cases(const char *work_dir, FILE *queries, FILE *answers);

#endif
