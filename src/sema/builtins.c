#include "sema/builtins.h"

#include <string.h>

#define NONE { { -1, -1 }, { -1, -1 }, -1, false }
#define STR1 { { 0, -1 }, { -1, -1 }, -1, false }
#define STR2 { { 0, 1 }, { -1, -1 }, -1, false }
#define EXTENT(p0, p1, len) { { -1, -1 }, { p0, p1 }, len, false }
#define GATED { { -1, -1 }, { -1, -1 }, -1, true }

#define SIG0(r) { SC_BT_##r, 0, { } }
#define SIG1(r, a) { SC_BT_##r, 1, { SC_BT_##a } }
#define SIG2(r, a, b) { SC_BT_##r, 2, { SC_BT_##a, SC_BT_##b } }
#define SIG3(r, a, b, c) { SC_BT_##r, 3, { SC_BT_##a, SC_BT_##b, SC_BT_##c } }

const ScBuiltin SC_BUILTINS[] = {
    { "ckd_add", SC_BI_CKD_ADD, SC_BH_STDCKDINT, SIG3(BOOL, ANY, ANY, ANY), NONE },
    { "ckd_mul", SC_BI_CKD_MUL, SC_BH_STDCKDINT, SIG3(BOOL, ANY, ANY, ANY), NONE },
    { "ckd_sub", SC_BI_CKD_SUB, SC_BH_STDCKDINT, SIG3(BOOL, ANY, ANY, ANY), NONE },
    { "sc_abs_i64", SC_BI_ABS_I64, SC_BH_SAFEC23, SIG1(I64, I64), NONE },
    { "sc_alloc_pages", SC_BI_ALLOC_PAGES, SC_BH_SAFEC23, SIG1(U8_PTR, USIZE), GATED },
    { "sc_bswap64", SC_BI_BSWAP64, SC_BH_SAFEC23, SIG1(U64, U64), NONE },
    { "sc_cell_get", SC_BI_CELL_GET, SC_BH_CALL, SIG1(ANY, ANY), NONE },
    { "sc_cell_replace", SC_BI_CELL_REPLACE, SC_BH_CALL, SIG2(ANY, ANY, ANY), NONE },
    { "sc_cell_set", SC_BI_CELL_SET, SC_BH_CALL, SIG2(VOID, ANY, ANY), NONE },
    { "sc_clamp_i64", SC_BI_CLAMP_I64, SC_BH_SAFEC23, SIG3(I64, I64, I64, I64), NONE },
    { "sc_clock_ns", SC_BI_CLOCK_NS, SC_BH_SAFEC23, SIG0(I64), NONE },
    { "sc_close_fd", SC_BI_CLOSE_FD, SC_BH_SAFEC23, SIG1(I32, I32), NONE },
    { "sc_clz64", SC_BI_CLZ64, SC_BH_SAFEC23, SIG1(U64, U64), NONE },
    { "sc_ctz64", SC_BI_CTZ64, SC_BH_SAFEC23, SIG1(U64, U64), NONE },
    { "sc_exit", SC_BI_EXIT, SC_BH_SAFEC23, SIG1(VOID, I32), NONE },
    { "sc_fabs", SC_BI_FABS, SC_BH_SAFEC23, SIG1(F64, F64), NONE },
    { "sc_fnv1a64", SC_BI_FNV1A64, SC_BH_SAFEC23, SIG2(U64, CU8_PTR, USIZE), EXTENT(0, -1, 1) },
    { "sc_free_pages", SC_BI_FREE_PAGES, SC_BH_SAFEC23, SIG2(I64, U8_PTR, USIZE), GATED },
    { "sc_getpid", SC_BI_GETPID, SC_BH_SAFEC23, SIG0(I32), NONE },
    { "sc_getrandom", SC_BI_GETRANDOM, SC_BH_SAFEC23, SIG2(I64, U8_PTR, USIZE), EXTENT(0, -1, 1) },
    { "sc_lock_acquire", SC_BI_LOCK_ACQUIRE, SC_BH_SYNC, SIG1(GUARD, MUTEX_PTR), NONE },
    { "sc_lock_release", SC_BI_LOCK_RELEASE, SC_BH_SYNC, SIG1(VOID, GUARD_PTR), NONE },
    { "sc_lock_unlock", SC_BI_LOCK_UNLOCK, SC_BH_SYNC, SIG1(VOID, GUARD), NONE },
    { "sc_max_i64", SC_BI_MAX_I64, SC_BH_SAFEC23, SIG2(I64, I64, I64), NONE },
    { "sc_memcmp", SC_BI_MEMCMP, SC_BH_SAFEC23, SIG3(I32, CU8_PTR, CU8_PTR, USIZE), EXTENT(0, 1, 2) },
    { "sc_memcpy", SC_BI_MEMCPY, SC_BH_SAFEC23, SIG3(VOID, U8_PTR, CU8_PTR, USIZE), EXTENT(0, 1, 2) },
    { "sc_memset", SC_BI_MEMSET, SC_BH_SAFEC23, SIG3(VOID, U8_PTR, U8, USIZE), EXTENT(0, -1, 2) },
    { "sc_min_i64", SC_BI_MIN_I64, SC_BH_SAFEC23, SIG2(I64, I64, I64), NONE },
    { "sc_mutex_lock", SC_BI_MUTEX_LOCK, SC_BH_SYNC, SIG1(VOID, MUTEX_PTR), NONE },
    { "sc_mutex_unlock", SC_BI_MUTEX_UNLOCK, SC_BH_SYNC, SIG1(VOID, MUTEX_PTR), NONE },
    { "sc_open_read", SC_BI_OPEN_READ, SC_BH_SAFEC23, SIG1(I32, CSTR), STR1 },
    { "sc_open_write", SC_BI_OPEN_WRITE, SC_BH_SAFEC23, SIG1(I32, CSTR), STR1 },
    { "sc_parse_i64", SC_BI_PARSE_I64, SC_BH_SAFEC23, SIG1(I64, CSTR), STR1 },
    { "sc_popcount64", SC_BI_POPCOUNT64, SC_BH_SAFEC23, SIG1(U64, U64), NONE },
    { "sc_print", SC_BI_PRINT, SC_BH_SAFEC23, SIG1(I64, CSTR), STR1 },
    { "sc_print_f64", SC_BI_PRINT_F64, SC_BH_SAFEC23, SIG1(I64, F64), NONE },
    { "sc_print_hex64", SC_BI_PRINT_HEX64, SC_BH_SAFEC23, SIG1(I64, U64), NONE },
    { "sc_print_i64", SC_BI_PRINT_I64, SC_BH_SAFEC23, SIG1(I64, I64), NONE },
    { "sc_print_u64", SC_BI_PRINT_U64, SC_BH_SAFEC23, SIG1(I64, U64), NONE },
    { "sc_read_fd", SC_BI_READ_FD, SC_BH_SAFEC23, SIG3(I64, I32, U8_PTR, USIZE), EXTENT(1, -1, 2) },
    { "sc_read_stdin", SC_BI_READ_STDIN, SC_BH_SAFEC23, SIG2(I64, U8_PTR, USIZE), EXTENT(0, -1, 1) },
    { "sc_rename", SC_BI_RENAME, SC_BH_SAFEC23, SIG2(I32, CSTR, CSTR), STR2 },
    { "sc_rotl64", SC_BI_ROTL64, SC_BH_SAFEC23, SIG2(U64, U64, U64), NONE },
    { "sc_rotr64", SC_BI_ROTR64, SC_BH_SAFEC23, SIG2(U64, U64, U64), NONE },
    { "sc_sleep_ms", SC_BI_SLEEP_MS, SC_BH_SAFEC23, SIG1(I32, U64), NONE },
    { "sc_sqrt", SC_BI_SQRT, SC_BH_SAFEC23, SIG1(F64, F64), NONE },
    { "sc_str_eq", SC_BI_STR_EQ, SC_BH_SAFEC23, SIG2(BOOL, CSTR, CSTR), STR2 },
    { "sc_strlen", SC_BI_STRLEN, SC_BH_SAFEC23, SIG1(USIZE, CSTR), STR1 },
    { "sc_thread_drop_handle", SC_BI_THREAD_DROP_HANDLE, SC_BH_SYNC, SIG1(VOID, HANDLE_PTR), NONE },
    { "sc_thread_join", SC_BI_THREAD_JOIN, SC_BH_SYNC, SIG1(I64, HANDLE), NONE },
    { "sc_thread_scope", SC_BI_THREAD_SCOPE, SC_BH_SYNC, SIG0(SCOPE), NONE },
    { "sc_thread_scope_drop", SC_BI_THREAD_SCOPE_DROP, SC_BH_SYNC, SIG1(VOID, SCOPE_PTR), NONE },
    { "sc_thread_scope_spawn", SC_BI_THREAD_SCOPE_SPAWN, SC_BH_SYNC, SIG3(VOID, SCOPE_PTR, ANY, ANY), NONE },
    { "sc_thread_spawn", SC_BI_THREAD_SPAWN, SC_BH_SYNC, SIG2(HANDLE, ANY, ANY), NONE },
    { "sc_unlink", SC_BI_UNLINK, SC_BH_SAFEC23, SIG1(I32, CSTR), STR1 },
    { "sc_write_fd", SC_BI_WRITE_FD, SC_BH_SAFEC23, SIG3(I64, I32, CU8_PTR, USIZE), EXTENT(1, -1, 2) },
    { "sc_write_stderr", SC_BI_WRITE_STDERR, SC_BH_SAFEC23, SIG2(I64, CSTR, USIZE), EXTENT(0, -1, 1) },
    { "sc_write_stdout", SC_BI_WRITE_STDOUT, SC_BH_SAFEC23, SIG2(I64, CSTR, USIZE), EXTENT(0, -1, 1) },
};

const size_t SC_BUILTIN_COUNT = sizeof SC_BUILTINS / sizeof SC_BUILTINS[0];

const ScBuiltin *sc_builtin_find(const char *name) {
    for (size_t i = 0; i < SC_BUILTIN_COUNT; ++i) {
        if (strcmp(SC_BUILTINS[i].name, name) == 0) return &SC_BUILTINS[i];
    }
    return nullptr;
}
