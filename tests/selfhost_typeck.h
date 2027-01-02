#ifndef SC_TEST_SELFHOST_TYPECK_H
#define SC_TEST_SELFHOST_TYPECK_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/sema/typeck.sc + src/sema/typeck_host.c.
 * Includes Stage 0's src/sema/typeck.c under renamed symbols so one program
 * compares both implementations across all 7 <stdckdint.h> replacement sites
 * (multi-TU symbol mangling + constant-expression integer folding), all pure
 * lookup/validation predicates & tables, and end-to-end sc_typecheck runs,
 * confirms >= 12 planted-fault detectors, and emits queries + expected answers
 * for tests/selfhost/typeck_harness.sc. */

typedef struct TypeckCounts {
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} TypeckCounts;

void selfhost_typeck_cases(FILE *queries, FILE *answers, TypeckCounts *out);

#endif
