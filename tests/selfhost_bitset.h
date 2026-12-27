#ifndef SC_TEST_SELFHOST_BITSET_H
#define SC_TEST_SELFHOST_BITSET_H

#include <stdio.h>

/* The cases for src/common/bitset.sc. This file also holds stage 0's bit sets, bitset.c,
 * under other names, so that one program can compare them with those the compiler links. */

typedef struct BitsetCounts {
    size_t widths, comparisons, faults, queries;
} BitsetCounts;

/* Requires bitset.c and bitset.h, as linked, to agree on every operation, and shows that a
 * fault in any one of them is found. Writes sets for bitset_harness.sc, and what it should
 * print according to bitset.c. */
BitsetCounts selfhost_bitset_cases(FILE *queries, FILE *answers);

#endif
