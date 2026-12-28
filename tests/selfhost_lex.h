#ifndef SC_TEST_SELFHOST_LEX_H
#define SC_TEST_SELFHOST_LEX_H

#include <stddef.h>
#include <stdio.h>

/* The cases for src/front/lex.sc. This file also holds Stage 0's lexer, lex.c, under
 * other names, so that one program can compare it with the one the compiler links. */

typedef struct LexCounts {
    size_t cases;     /* Written out in selfhost_lex.c, alone and inside other text. */
    size_t splices;   /* A line splice put into each place of those written out. */
    size_t comments;  /* That end in a `\`, most of them with code after it. */
    size_t strings;   /* Every short string over a few alphabets. */
    size_t files;     /* The project's own sources. */
    size_t mutations; /* Pieces of those files with a few bytes changed. */
    size_t tokens;    /* Compared in all of these. */
    size_t errors;
    size_t kinds;     /* Of the 65536 values, those with a name. */
    size_t fields;    /* Of a token. A change to any one is seen. */
    size_t queries;   /* For lex_harness.sc. */
} LexCounts;

/* Requires lex.c and lex.h, as linked, to agree on every token, error, preprocessing number
 * and name of a kind. Writes texts for lex_harness.sc, and what it should print according
 * to lex.c. */
LexCounts selfhost_lex_cases(FILE *queries, FILE *answers);

/* Whether they agree on one text. Prints the first difference. */
bool selfhost_lex_same(const char *text, size_t len, LexCounts *counts);

/* A piece of the text with one to four edits, always the same for a seed. Returns its length. */
size_t selfhost_lex_mutate(const char *text, size_t len, unsigned long long seed, char *out, size_t size);

/* A source for each error the lexer reports. */
extern const char *const SELFHOST_LEX_ERRORS[6];

#endif
