#ifndef SC_TEST_SELFHOST_FLOWCK_H
#define SC_TEST_SELFHOST_FLOWCK_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/check/flowck.sc + src/check/flowck_host.c.
 * Includes Stage 0's src/check/flowck.c under renamed symbols so one program
 * compares both implementations across all 7 Stage 19a edge-case families
 * (4x4 nullability & tag lattice joins, initial null state & whole-local
 * predicates, pointer-tag invalidation, every MIR statement kind + in_unsafe
 * gating, CFG fixpoint & back-edge loops + >64 heap-fallback stress, exact
 * SC0501/SC0504/SC0505 diagnostics & nullptr diag safety, and >= 10 planted
 * fault detectors + end-to-end Safe C23 compile-and-check parity), and emits
 * queries + expected answers for tests/selfhost/flowck_harness.sc. */

typedef struct FlowckCounts {
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} FlowckCounts;

void selfhost_flowck_cases(FILE *queries, FILE *answers, FlowckCounts *out);

#endif
