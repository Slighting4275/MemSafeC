#ifndef SC_TEST_SELFHOST_PP_EVAL_H
#define SC_TEST_SELFHOST_PP_EVAL_H

#include <stddef.h>
#include <stdio.h>

/* The cases for src/front/pp_eval.sc. This file also holds stage 0's evaluator, pp_eval.c,
 * under other names, and the pp.c that calls it, so that every #if here goes through both. */

typedef struct PpEvalCounts {
    size_t cases;       /* #if lines with the answer written beside them. */
    size_t chars;       /* Character literals, over all targets. */
    size_t arithmetic;  /* Two boundary values and an operator, in several places. */
    size_t sequences;   /* Every short sequence of tokens. */
    size_t random;      /* Longer ones, most of them well formed. */
    size_t depths;      /* Nestings around each limit. */
    size_t compared;    /* Evaluations in all of these. */
    size_t errors;      /* Those that end in an error. */
    size_t statuses;    /* Different results among them. */
    size_t queries;     /* For pp_eval_harness.sc. */
} PpEvalCounts;

/* Requires pp_eval.c and pp_eval.h, as linked, to agree on the value, the sign, the status
 * and the token at fault. Writes token lists for pp_eval_harness.sc, and what it should
 * print according to pp_eval.c. */
PpEvalCounts selfhost_pp_eval_cases(FILE *queries, FILE *answers);

/* An #if for each error, and what the compiler says about it. */
typedef struct PpEvalError {
    const char *source;
    const char *message;
} PpEvalError;
static constexpr size_t SELFHOST_PP_EVAL_ERROR_COUNT = 18;
extern const PpEvalError SELFHOST_PP_EVAL_ERRORS[SELFHOST_PP_EVAL_ERROR_COUNT];

/* A source whose #if nests this deep, in one of a few ways. The caller frees it. */
static constexpr size_t SELFHOST_PP_EVAL_SHAPES = 4;
char *selfhost_pp_eval_nested(size_t shape, size_t depth);

#endif
