#include "sema/builtins.h"

#include <string.h>

#define NONE { { -1, -1 }, { -1, -1 }, -1, false }
#define STR1 { { 0, -1 }, { -1, -1 }, -1, false }
#define STR2 { { 0, 1 }, { -1, -1 }, -1, false }
#define EXTENT(p0, p1, len) { { -1, -1 }, { p0, p1 }, len, false }
#define GATED { { -1, -1 }, { -1, -1 }, -1, true }

const ScBuiltin SC_BUILTINS[] = {
    { "ckd_add", SC_BI_CKD_ADD, 3, true, NONE },
    { "ckd_mul", SC_BI_CKD_MUL, 3, true, NONE },
    { "ckd_sub", SC_BI_CKD_SUB, 3, true, NONE },
    { "sc_abs_i64", SC_BI_ABS_I64, 1, false, NONE },
    { "sc_alloc_pages", SC_BI_ALLOC_PAGES, 1, false, GATED },
    { "sc_bswap64", SC_BI_BSWAP64, 1, false, NONE },
    { "sc_clamp_i64", SC_BI_CLAMP_I64, 3, false, NONE },
    { "sc_clock_ns", SC_BI_CLOCK_NS, 0, false, NONE },
    { "sc_close_fd", SC_BI_CLOSE_FD, 1, false, NONE },
    { "sc_clz64", SC_BI_CLZ64, 1, false, NONE },
    { "sc_ctz64", SC_BI_CTZ64, 1, false, NONE },
    { "sc_exit", SC_BI_EXIT, 1, false, NONE },
    { "sc_fabs", SC_BI_FABS, 1, false, NONE },
    { "sc_fnv1a64", SC_BI_FNV1A64, 2, false, EXTENT(0, -1, 1) },
    { "sc_free_pages", SC_BI_FREE_PAGES, 2, false, GATED },
    { "sc_getpid", SC_BI_GETPID, 0, false, NONE },
    { "sc_getrandom", SC_BI_GETRANDOM, 2, false, EXTENT(0, -1, 1) },
    { "sc_max_i64", SC_BI_MAX_I64, 2, false, NONE },
    { "sc_memcmp", SC_BI_MEMCMP, 3, false, EXTENT(0, 1, 2) },
    { "sc_memcpy", SC_BI_MEMCPY, 3, false, EXTENT(0, 1, 2) },
    { "sc_memset", SC_BI_MEMSET, 3, false, EXTENT(0, -1, 2) },
    { "sc_min_i64", SC_BI_MIN_I64, 2, false, NONE },
    { "sc_open_read", SC_BI_OPEN_READ, 1, false, STR1 },
    { "sc_open_write", SC_BI_OPEN_WRITE, 1, false, STR1 },
    { "sc_parse_i64", SC_BI_PARSE_I64, 1, false, STR1 },
    { "sc_popcount64", SC_BI_POPCOUNT64, 1, false, NONE },
    { "sc_print", SC_BI_PRINT, 1, false, STR1 },
    { "sc_print_f64", SC_BI_PRINT_F64, 1, false, NONE },
    { "sc_print_hex64", SC_BI_PRINT_HEX64, 1, false, NONE },
    { "sc_print_i64", SC_BI_PRINT_I64, 1, false, NONE },
    { "sc_print_u64", SC_BI_PRINT_U64, 1, false, NONE },
    { "sc_read_fd", SC_BI_READ_FD, 3, false, EXTENT(1, -1, 2) },
    { "sc_read_stdin", SC_BI_READ_STDIN, 2, false, EXTENT(0, -1, 1) },
    { "sc_rename", SC_BI_RENAME, 2, false, STR2 },
    { "sc_rotl64", SC_BI_ROTL64, 2, false, NONE },
    { "sc_rotr64", SC_BI_ROTR64, 2, false, NONE },
    { "sc_sleep_ms", SC_BI_SLEEP_MS, 1, false, NONE },
    { "sc_sqrt", SC_BI_SQRT, 1, false, NONE },
    { "sc_str_eq", SC_BI_STR_EQ, 2, false, STR2 },
    { "sc_strlen", SC_BI_STRLEN, 1, false, STR1 },
    { "sc_unlink", SC_BI_UNLINK, 1, false, STR1 },
    { "sc_write_fd", SC_BI_WRITE_FD, 3, false, EXTENT(1, -1, 2) },
    { "sc_write_stderr", SC_BI_WRITE_STDERR, 2, false, EXTENT(0, -1, 1) },
    { "sc_write_stdout", SC_BI_WRITE_STDOUT, 2, false, EXTENT(0, -1, 1) },
};

const size_t SC_BUILTIN_COUNT = sizeof SC_BUILTINS / sizeof SC_BUILTINS[0];

const ScBuiltin *sc_builtin_find(const char *name) {
    for (size_t i = 0; i < SC_BUILTIN_COUNT; ++i) {
        if (strcmp(SC_BUILTINS[i].name, name) == 0) return &SC_BUILTINS[i];
    }
    return nullptr;
}
