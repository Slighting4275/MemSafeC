#ifndef SC_TEST_SELFHOST_INTERN_H
#define SC_TEST_SELFHOST_INTERN_H

#include <stdio.h>

/* Length-prefixed spelling stream and the C interner's per-operation results. */
size_t selfhost_intern_cases(FILE *queries, FILE *answers);

#endif
