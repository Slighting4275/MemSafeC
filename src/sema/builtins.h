#ifndef SC_SEMA_BUILTINS_H
#define SC_SEMA_BUILTINS_H

/*
 * The built-in functions: one row each. The type checker declares every row
 * from its signature and puts the row on the function's type, so whatever a
 * program declares under the same name hides it. Later passes ask
 * sc_call_builtin (sema/ast_query.h) which built-in a call names, and nothing
 * compares names. builtins_test checks the table, signatures included, against
 * the C23 headers.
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
    SC_BI_CELL_GET,
    SC_BI_CELL_REPLACE,
    SC_BI_CELL_SET,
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
    SC_BI_LOCK_ACQUIRE,
    SC_BI_LOCK_RELEASE,
    SC_BI_LOCK_UNLOCK,
    SC_BI_MAX_I64,
    SC_BI_MEMCMP,
    SC_BI_MEMCPY,
    SC_BI_MEMSET,
    SC_BI_MIN_I64,
    SC_BI_MUTEX_LOCK,
    SC_BI_MUTEX_UNLOCK,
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
    SC_BI_THREAD_DROP_HANDLE,
    SC_BI_THREAD_JOIN,
    SC_BI_THREAD_SCOPE,
    SC_BI_THREAD_SCOPE_DROP,
    SC_BI_THREAD_SCOPE_SPAWN,
    SC_BI_THREAD_SPAWN,
    SC_BI_UNLINK,
    SC_BI_WRITE_FD,
    SC_BI_WRITE_STDERR,
    SC_BI_WRITE_STDOUT,
    SC_BI_NONE, /* Not a built-in: the one id without a row. */
} ScBuiltinId;

/* A type in a built-in's C prototype. ANY is a type that depends on the
 * arguments: the type checker types each call of such a row. */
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
    SC_BT_MUTEX_PTR,
    SC_BT_GUARD,
    SC_BT_GUARD_PTR,
    SC_BT_HANDLE,
    SC_BT_HANDLE_PTR,
    SC_BT_SCOPE,
    SC_BT_SCOPE_PTR,
} ScBuiltinType;

/* The prototype the type checker declares and the C23 header defines.
 * param_count is the argument count calls must have. */
enum { SC_BUILTIN_MAX_PARAMS = 3 };

typedef struct ScBuiltinSig {
    ScBuiltinType ret;
    uint8_t param_count;
    ScBuiltinType params[SC_BUILTIN_MAX_PARAMS];
} ScBuiltinSig;

/* Where the C23 definition of a built-in is. Only one from include/safec23.h
 * is a function that a pointer may hold. */
typedef enum ScBuiltinHome : uint8_t {
    SC_BH_SAFEC23,   /* include/safec23.h */
    SC_BH_STDCKDINT, /* <stdckdint.h> */
    SC_BH_SYNC,      /* stdlib/sync.h: native code has no such runtime (SC0802). */
    SC_BH_CALL,      /* Nowhere: each backend writes the code at the call. */
} ScBuiltinHome;

typedef struct ScBuiltin {
    const char *name;
    ScBuiltinId id;
    ScBuiltinHome home;
    ScBuiltinSig sig;
    ScBuiltinContract contract;   /* All -1 and not gated: no contract. */
} ScBuiltin;

extern const ScBuiltin SC_BUILTINS[];
extern const size_t SC_BUILTIN_COUNT;

/* The row for name, or nullptr. */
const ScBuiltin *sc_builtin_find(const char *name);

#endif /* SC_SEMA_BUILTINS_H */
