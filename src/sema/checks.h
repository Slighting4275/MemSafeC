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

bool sc_subslice_capture_first(const ScExpr *e);
/* Shared by type checking and safety MIR, including bitwise updates. */
bool sc_is_assign_tok(ScTokKind op);

typedef enum ScIndexKind : uint8_t {
    SC_INDEX_RAW,
    SC_INDEX_CSTR,  /* A byte of a NUL-terminated CRT argument: index < strlen. */
    SC_INDEX_ARGV,  /* The CRT argument vector: index < argc. */
    SC_INDEX_ARRAY, /* index < the array's length. */
    SC_INDEX_SLICE, /* index < the slice's length. */
} ScIndexKind;

typedef struct ScIndexPlan {
    ScIndexKind kind;
    bool check_bounds;
    const ScExpr *argv_count;
} ScIndexPlan;

/* Access kind survives bounds-check elision. */
ScIndexPlan sc_index_plan(const ScExpr *index, bool retain_bounds_checks);

/*
 * Evaluation order (docs/SPEC.md: strictly left to right). C leaves the base
 * and index of a subscript, and the target and value of an assignment,
 * unsequenced, so both backends ask here when the order can be observed.
 */

/* Evaluating the expression may write, call, or move. */
bool sc_has_effects(const ScExpr *e);
/* The subscript's base must be fixed before its index is evaluated. */
bool sc_index_base_first(const ScExpr *index);
/* An assignment evaluates its value and then its target, so that the value
 * cannot leave the target's address dangling (ADR 0002). A target with side
 * effects of its own is evaluated first. Neither holds when the order cannot
 * be observed. */
bool sc_assign_target_first(const ScExpr *assign);
bool sc_assign_value_first(const ScExpr *assign);

ScExtentCheck sc_extent_check(ScExpr *call, const ScBuiltin *builtin);

typedef struct ScByteCallStep {
    size_t arg;
    const ScExpr *byte_index;
    bool check_extent;
} ScByteCallStep;

typedef struct ScByteCallPlan {
    const ScExpr *indices[SC_BUILTIN_MAX_PARAMS];
    ScByteCallStep steps[SC_BUILTIN_MAX_PARAMS + 2];
    size_t step_count;
    size_t length_arg;
} ScByteCallPlan;

/* A guarded call evaluates arguments in source order. For a guarded operand,
 * evaluate the slice and index once and check the index before forming the
 * pointer. After all arguments are available, check the byte count against
 * each remaining extent, then dispatch. An unguarded call has no steps. */
ScByteCallPlan sc_byte_call_plan(const ScExpr *call);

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
