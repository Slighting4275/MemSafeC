#ifndef SC_COMMON_DIAG_CODES_H
#define SC_COMMON_DIAG_CODES_H

/*
 * Every diagnostic code there is, in order. docs/DIAGNOSTICS.md has the same
 * table for the reader, and tests/diag_codes_test.c compares them. A new code
 * needs a row here, a row there and a test.
 */

#include <stddef.h>

typedef struct ScDiagCode {
    const char *code;    /* "SC0401" */
    bool memory_safety;  /* After such an error, `build` offers edits (driver/review.h). */
    bool retired;        /* Not reported any more. */
    const char *summary; /* What the code says about a program. */
    const char *help;    /* For an error that comes without help, or nullptr. */
} ScDiagCode;

extern const ScDiagCode SC_DIAG_CODES[];
extern const size_t SC_DIAG_CODE_COUNT;

/* The row of a code, or nullptr. `code` may be nullptr. */
const ScDiagCode *sc_diag_code(const char *code);

#endif /* SC_COMMON_DIAG_CODES_H */
