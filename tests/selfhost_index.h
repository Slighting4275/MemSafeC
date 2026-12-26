#ifndef SC_TEST_SELFHOST_INDEX_H
#define SC_TEST_SELFHOST_INDEX_H

#include <stdio.h>

/* The cases for src/pkg/index.sc. They are apart from selfhost_wf_test.c because
 * index_sc.h and toml_sc.h both define sc_slice_c_uint8_t. */

typedef struct IndexCounts {
    size_t trees, json_errors, limits, files, urls;
} IndexCounts;

/* Writes the texts for index_harness.sc and what it should print, and checks that
 * index.h gives the same results, with their messages. `path` is a scratch file. */
IndexCounts selfhost_index_cases(const char *path, FILE *queries, FILE *answers);

#endif
