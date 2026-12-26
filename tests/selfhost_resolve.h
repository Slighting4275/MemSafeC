#ifndef SC_TEST_SELFHOST_RESOLVE_H
#define SC_TEST_SELFHOST_RESOLVE_H

#include <stdio.h>

/* The cases for src/pkg/resolve.sc, apart from selfhost_wf_test.c for their number. */

typedef struct ResolveCounts {
    size_t solved, failed, limits;
} ResolveCounts;

/* Writes the cases for resolve_harness.sc and what it should print, and checks that
 * resolve.h gives the same results, with their messages. It makes the directory `dir`
 * for its index files, and removes it. */
ResolveCounts selfhost_resolve_cases(const char *dir, FILE *queries, FILE *answers);

#endif
