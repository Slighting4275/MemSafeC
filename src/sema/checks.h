#ifndef SC_SEMA_CHECKS_H
#define SC_SEMA_CHECKS_H

/*
 * Which runtime safety check an operation needs. Backend A and native
 * lowering both emit exactly these checks; a backend may skip one only with
 * its own proof that it cannot fail (native lowering's loop patterns prove
 * some slice indices).
 */

#include "front/ast.h"

#include <stdint.h>

typedef enum ScIndexCheck : uint8_t {
    SC_INDEX_NONE,  /* Proven in bounds by value-range analysis, or a raw pointer subscript. */
    SC_INDEX_CSTR,  /* A byte of a NUL-terminated CRT argument: index < strlen. */
    SC_INDEX_ARGV,  /* The CRT argument vector: index < argc. */
    SC_INDEX_ARRAY, /* index < the array's length. */
    SC_INDEX_SLICE, /* index < the slice's length. */
} ScIndexCheck;

/* The check a subscript expression (SC_EXPR_INDEX) needs. */
ScIndexCheck sc_index_check(const ScExpr *index);

typedef enum ScArithCheck : uint8_t {
    SC_ARITH_NONE,
    SC_ARITH_DIVISOR, /* Trap on a zero divisor, and on MIN / -1 for signed types. */
    SC_ARITH_SHIFT,   /* Trap on a count outside [0, promoted width). */
} ScArithCheck;

/* The check an integer binary or compound-assignment operator needs. */
ScArithCheck sc_arith_check(ScTokKind op);

#endif /* SC_SEMA_CHECKS_H */
