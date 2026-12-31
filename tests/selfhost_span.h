#ifndef SC_TEST_SELFHOST_SPAN_H
#define SC_TEST_SELFHOST_SPAN_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/common/span.sc + src/common/span_host.c.
 * Includes stage 0's src/common/span.c under renamed symbols so one program
 * compares both implementations across all 9 edge-case families, verifies
 * overflow and OOM controls, confirms planted-fault detection, and emits
 * queries + expected answers for tests/selfhost/span_harness.sc. */

typedef struct SpanCounts {
    size_t families;
    size_t buffers;
    size_t comparisons;
    size_t merges;
    size_t faults;
    size_t queries;
} SpanCounts;

SpanCounts selfhost_span_cases(const char *work_dir, FILE *queries, FILE *answers);

#endif
