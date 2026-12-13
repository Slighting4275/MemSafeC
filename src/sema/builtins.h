#ifndef SC_SEMA_BUILTINS_H
#define SC_SEMA_BUILTINS_H

/*
 * The built-in functions: one row each. Type checking declares each row's
 * prototype from the row's signature and reads its safety contract; native
 * lowering treats every row as an intrinsic it lowers itself; Backend A gets
 * the sc_* rows from include/safec23.h. builtins_test checks this table,
 * signatures included, against that header.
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

/* One id per row of SC_BUILTINS, in table order (builtins_test checks it). */
typedef enum ScBuiltinId : uint8_t {
    SC_BI_CKD_ADD,
    SC_BI_CKD_MUL,
    SC_BI_CKD_SUB,
    SC_BI_ABS_I64,
    SC_BI_ALLOC_PAGES,
    SC_BI_BSWAP64,
    SC_BI_CLAMP_I64,
    SC_BI_CLOCK_NS,
    SC_BI_CLOSE_FD,
    SC_BI_CLZ64,
    SC_BI_CTZ64,
    SC_BI_EXIT,
    SC_BI_FABS,
    SC_BI_FNV1A64,
    SC_BI_FREE_PAGES,
    SC_BI_GETPID,
    SC_BI_GETRANDOM,
    SC_BI_MAX_I64,
    SC_BI_MEMCMP,
    SC_BI_MEMCPY,
    SC_BI_MEMSET,
    SC_BI_MIN_I64,
    SC_BI_OPEN_READ,
    SC_BI_OPEN_WRITE,
    SC_BI_PARSE_I64,
    SC_BI_POPCOUNT64,
    SC_BI_PRINT,
    SC_BI_PRINT_F64,
    SC_BI_PRINT_HEX64,
    SC_BI_PRINT_I64,
    SC_BI_PRINT_U64,
    SC_BI_READ_FD,
    SC_BI_READ_STDIN,
    SC_BI_RENAME,
    SC_BI_ROTL64,
    SC_BI_ROTR64,
    SC_BI_SLEEP_MS,
    SC_BI_SQRT,
    SC_BI_STR_EQ,
    SC_BI_STRLEN,
    SC_BI_UNLINK,
    SC_BI_WRITE_FD,
    SC_BI_WRITE_STDERR,
    SC_BI_WRITE_STDOUT,
} ScBuiltinId;

/* A type in a built-in's C prototype. ANY marks the type-generic ckd_* rows,
 * which the type checker types from their arguments. */
typedef enum ScBuiltinType : uint8_t {
    SC_BT_ANY,
    SC_BT_VOID,
    SC_BT_BOOL,
    SC_BT_U8,
    SC_BT_I32,
    SC_BT_I64,
    SC_BT_U64,
    SC_BT_USIZE,
    SC_BT_F64,
    SC_BT_U8_PTR,  /* uint8_t * */
    SC_BT_CU8_PTR, /* const uint8_t * */
    SC_BT_CSTR,    /* const char * */
} ScBuiltinType;

/* The prototype the type checker declares and include/safec23.h defines.
 * param_count is the argument count calls must have. */
enum { SC_BUILTIN_MAX_PARAMS = 3 };

typedef struct ScBuiltinSig {
    ScBuiltinType ret;
    uint8_t param_count;
    ScBuiltinType params[SC_BUILTIN_MAX_PARAMS];
} ScBuiltinSig;

typedef struct ScBuiltin {
    const char *name;
    ScBuiltinId id;
    bool from_stdckdint;          /* ckd_*: declared by <stdckdint.h>, not include/safec23.h. */
    ScBuiltinSig sig;
    ScBuiltinContract contract;   /* All -1 and not gated: no contract. */
} ScBuiltin;

extern const ScBuiltin SC_BUILTINS[];
extern const size_t SC_BUILTIN_COUNT;

/* The row for name, or nullptr. */
const ScBuiltin *sc_builtin_find(const char *name);

#endif /* SC_SEMA_BUILTINS_H */
