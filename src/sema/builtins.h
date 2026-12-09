#ifndef SC_SEMA_BUILTINS_H
#define SC_SEMA_BUILTINS_H

/*
 * The built-in functions: one row each. Type checking reads a row's safety
 * contract; native lowering treats every row as an intrinsic it lowers
 * itself; Backend A gets the sc_* rows from include/safec23.h. builtins_test
 * checks this table against that header.
 */

#include <stddef.h>
#include <stdint.h>

/* M5c: safe-mode contract of a zero-libc sc_* built-in.
 * - (ptr, len) built-ins need a proven byte extent for every pointer operand.
 *   Type checking records the obligation and CFG range analysis discharges it.
 * - NUL-terminated string built-ins accept literals and checked CRT arguments.
 * - Gated built-ins manage raw memory lifetimes and always need __unsafe;
 *   `arena A` is the safe allocator. */
typedef struct ScBuiltinContract {
    int8_t str_args[2]; /* NUL-terminated string argument indices, -1 if none */
    int8_t ptr_args[2]; /* pointer argument indices bounded by len_arg, -1 if none */
    int8_t len_arg;
    bool gated;         /* always requires __unsafe */
} ScBuiltinContract;

typedef struct ScBuiltin {
    const char *name;
    bool from_stdckdint;          /* ckd_*: declared by <stdckdint.h>, not include/safec23.h. */
    ScBuiltinContract contract;   /* All -1 and not gated: no contract. */
} ScBuiltin;

extern const ScBuiltin SC_BUILTINS[];
extern const size_t SC_BUILTIN_COUNT;

/* The row for name, or nullptr. */
const ScBuiltin *sc_builtin_find(const char *name);

#endif /* SC_SEMA_BUILTINS_H */
