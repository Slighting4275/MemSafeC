#ifndef SC_SEMA_CHECKS_H
#define SC_SEMA_CHECKS_H

/*
 * Which runtime safety check an operation needs. Backend A and native
 * lowering both emit exactly these checks; a backend may skip one only with
 * its own proof that it cannot fail (native lowering's loop patterns prove
 * some slice indices).
 */

#include "front/ast.h"
#include "sema/builtins.h"
#include "sema/ctype.h"

#include <stdint.h>

typedef enum ScIndexCheck : uint8_t {
    SC_INDEX_NONE,  /* Proven in bounds by value-range analysis, or a raw pointer subscript. */
    SC_INDEX_CSTR,  /* A byte of a NUL-terminated CRT argument: index < strlen. */
    SC_INDEX_ARGV,  /* The CRT argument vector: index < argc. */
    SC_INDEX_ARRAY, /* index < the array's length. */
    SC_INDEX_SLICE, /* index < the slice's length. */
} ScIndexCheck;

/* The check a subscript expression (SC_EXPR_INDEX) needs. */
ScIndexCheck sc_index_check(const ScExpr *index, bool retain_bounds_checks);

/* Record each byte-slice subscript to guard, indexed by its argument
 * position. The caller zero-initializes subscripts. */
bool sc_byte_slice_subscripts(const ScExpr *call, const ScExpr *subscripts[SC_BUILTIN_MAX_PARAMS]);

typedef enum ScArithCheck : uint8_t {
    SC_ARITH_NONE,
    SC_ARITH_DIVISOR, /* Trap on a zero divisor, and on MIN / -1 for signed types. */
    SC_ARITH_SHIFT,   /* Trap on a count outside [0, promoted width). */
} ScArithCheck;

/* The check an integer binary or compound-assignment operator needs. */
ScArithCheck sc_arith_check(ScTokKind op);

/*
 * How an integer operation is computed, checked and wrapped. Native lowering
 * and Backend A both follow the plan, so the C conversion rules, Q13's checks
 * and --trap-overflow's rule are decided here and nowhere else.
 */
typedef struct ScArithPlan {
    ScCType type;        /* The C type the operation computes in: the operands' common type, a
                          * shift's promoted left operand. { SC_C_OTHER, 0 } unless both
                          * operands are integers. */
    ScArithCheck check;  /* SC_ARITH_NONE when an operand is a float. */
    bool trap_overflow;  /* --trap-overflow: + - * in a signed type that is not bit-precise
                          * traps when the result does not fit type. */
    bool wraps;          /* Integer + - * <<: the result is reduced to type.bits. */
} ScArithPlan;

/* The operator a compound assignment, ++ or -- applies: + for +=, ++ and so on. */
ScTokKind sc_arith_base_op(ScTokKind op);

/* `x op y`, or `x op= y`, for operands of C types lhs and rhs (sc_ctype_of_expr). */
ScArithPlan sc_arith_plan(ScTokKind op, ScCType lhs, ScCType rhs, bool trap_overflow);

/* `x++`, `--x` and so on: x + 1 or x - 1, where 1 is an int (C23 6.5.3.1). */
ScArithPlan sc_arith_plan_incdec(ScTokKind op, ScCType operand, bool trap_overflow);

/* `-x`: 0 - x in x's promoted type. */
ScArithPlan sc_arith_plan_negate(ScCType operand, bool trap_overflow);

/* Whether --trap-overflow checks + - * computed in type: a signed integer
 * that is not bit-precise (C23 ckd_* and native lowering exempt _BitInt). */
bool sc_arith_traps(ScCType type, bool trap_overflow);

#endif /* SC_SEMA_CHECKS_H */
