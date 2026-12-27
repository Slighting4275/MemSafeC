#ifndef SC_TEST_SELFHOST_TARGET_H
#define SC_TEST_SELFHOST_TARGET_H

#include <stdio.h>

/* The cases for src/common/target.sc. This file also holds Stage 0's table, target.c,
 * under other names, so that one program can compare it with the one the compiler links. */

static constexpr size_t SELFHOST_TARGET_COUNT = 5;
extern const char *const SELFHOST_TRIPLES[SELFHOST_TARGET_COUNT];

typedef struct TargetCounts {
    size_t fields, rejected;
} TargetCounts;

/* Requires target.c and target.h, as linked, to agree on every target and name. Writes
 * the names for target_harness.sc, and what it should print according to target.c. */
TargetCounts selfhost_target_cases(FILE *queries, FILE *answers);

#endif
