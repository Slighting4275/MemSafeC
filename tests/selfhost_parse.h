#ifndef SC_TEST_SELFHOST_PARSE_H
#define SC_TEST_SELFHOST_PARSE_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/front/parse.sc + src/front/parse_host.c.
 * Includes stage 0's src/front/parse.c under renamed symbols so one program
 * compares both implementations across all 5 edge-case families, confirms
 * planted-fault detection, and emits queries + expected answers for
 * tests/selfhost/parse_harness.sc. */

typedef struct ParseCounts {
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} ParseCounts;

ParseCounts selfhost_parse_cases(FILE *queries, FILE *answers);

#endif
