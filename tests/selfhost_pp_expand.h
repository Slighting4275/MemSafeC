#ifndef SC_TEST_SELFHOST_PP_EXPAND_H
#define SC_TEST_SELFHOST_PP_EXPAND_H

#include <stddef.h>
#include <stdio.h>

/* The cases for src/front/pp_expand.sc. This file also holds stage 0's expander, pp_expand.c,
 * under other names, and the pp.c that calls it, so that every line here goes through both. */

typedef struct PpExpandCounts {
    size_t cases;    /* Sources with the expansion or the error written beside them. */
    size_t limits;   /* Budgets, spellings and depths around each limit. */
    size_t random;   /* Generated macros and calls. */
    size_t files;    /* Sources of this repository. */
    size_t lines;    /* Lines expanded in all of these. */
    size_t tokens;   /* Tokens compared. */
    size_t errors;   /* Lines that end in an error. */
    size_t messages; /* Different ones among them. */
    size_t queries;  /* For pp_expand_harness.sc, */
    size_t runs;     /* and expansions in them, most cut short by a limit. */
} PpExpandCounts;

/* Requires pp_expand.c and pp_expand.h, as linked, to agree on the tokens, their spelling and
 * place, the messages, the names interned and the work done. Writes macros and lines for
 * pp_expand_harness.sc, and what it should print according to pp_expand.c. */
PpExpandCounts selfhost_pp_expand_cases(FILE *queries, FILE *answers);

#endif
