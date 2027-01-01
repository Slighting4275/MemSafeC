#ifndef SC_TEST_SELFHOST_AST_QUERY_H
#define SC_TEST_SELFHOST_AST_QUERY_H

#include <stddef.h>
#include <stdio.h>

/* Differential qualification for src/sema/ast_query.sc + src/sema/ast_query_host.c.
 * Includes stage 0's src/sema/ast_query.c under renamed symbols so one program
 * compares both implementations across all 23 ScExprKind values, all 18 ScStmtKind
 * values, switch empty-case skipping and >64-case heap fallback, and call target /
 * built-in classification, confirms >= 8 planted-fault detectors, and emits
 * queries + expected answers for tests/selfhost/ast_query_harness.sc. */

typedef struct AstQueryCounts {
    size_t families;
    size_t comparisons;
    size_t faults;
    size_t queries;
} AstQueryCounts;

void selfhost_ast_query_cases(FILE *queries, FILE *answers, AstQueryCounts *out);

#endif
