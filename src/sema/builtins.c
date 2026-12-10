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
    { "ckd_add", SC_BI_CKD_ADD, true, SIG3(ANY, ANY, ANY, ANY), NONE },
    { "ckd_mul", SC_BI_CKD_MUL, true, SIG3(ANY, ANY, ANY, ANY), NONE },
    { "ckd_sub", SC_BI_CKD_SUB, true, SIG3(ANY, ANY, ANY, ANY), NONE },
    { "sc_abs_i64", SC_BI_ABS_I64, false, SIG1(I64, I64), NONE },
    { "sc_alloc_pages", SC_BI_ALLOC_PAGES, false, SIG1(U8_PTR, USIZE), GATED },
    { "sc_bswap64", SC_BI_BSWAP64, false, SIG1(U64, U64), NONE },
    { "sc_clamp_i64", SC_BI_CLAMP_I64, false, SIG3(I64, I64, I64, I64), NONE },
    { "sc_clock_ns", SC_BI_CLOCK_NS, false, SIG0(I64), NONE },
    { "sc_close_fd", SC_BI_CLOSE_FD, false, SIG1(I32, I32), NONE },
    { "sc_clz64", SC_BI_CLZ64, false, SIG1(U64, U64), NONE },
    { "sc_ctz64", SC_BI_CTZ64, false, SIG1(U64, U64), NONE },
    { "sc_exit", SC_BI_EXIT, false, SIG1(VOID, I32), NONE },
    { "sc_fabs", SC_BI_FABS, false, SIG1(F64, F64), NONE },
    { "sc_fnv1a64", SC_BI_FNV1A64, false, SIG2(U64, CU8_PTR, USIZE), EXTENT(0, -1, 1) },
    { "sc_free_pages", SC_BI_FREE_PAGES, false, SIG2(I64, U8_PTR, USIZE), GATED },
    { "sc_getpid", SC_BI_GETPID, false, SIG0(I32), NONE },
    { "sc_getrandom", SC_BI_GETRANDOM, false, SIG2(I64, U8_PTR, USIZE), EXTENT(0, -1, 1) },
    { "sc_max_i64", SC_BI_MAX_I64, false, SIG2(I64, I64, I64), NONE },
    { "sc_memcmp", SC_BI_MEMCMP, false, SIG3(I32, CU8_PTR, CU8_PTR, USIZE), EXTENT(0, 1, 2) },
    { "sc_memcpy", SC_BI_MEMCPY, false, SIG3(VOID, U8_PTR, CU8_PTR, USIZE), EXTENT(0, 1, 2) },
    { "sc_memset", SC_BI_MEMSET, false, SIG3(VOID, U8_PTR, U8, USIZE), EXTENT(0, -1, 2) },
    { "sc_min_i64", SC_BI_MIN_I64, false, SIG2(I64, I64, I64), NONE },
    { "sc_open_read", SC_BI_OPEN_READ, false, SIG1(I32, CSTR), STR1 },
    { "sc_open_write", SC_BI_OPEN_WRITE, false, SIG1(I32, CSTR), STR1 },
    { "sc_parse_i64", SC_BI_PARSE_I64, false, SIG1(I64, CSTR), STR1 },
    { "sc_popcount64", SC_BI_POPCOUNT64, false, SIG1(U64, U64), NONE },
    { "sc_print", SC_BI_PRINT, false, SIG1(I64, CSTR), STR1 },
    { "sc_print_f64", SC_BI_PRINT_F64, false, SIG1(I64, F64), NONE },
    { "sc_print_hex64", SC_BI_PRINT_HEX64, false, SIG1(I64, U64), NONE },
    { "sc_print_i64", SC_BI_PRINT_I64, false, SIG1(I64, I64), NONE },
    { "sc_print_u64", SC_BI_PRINT_U64, false, SIG1(I64, U64), NONE },
    { "sc_read_fd", SC_BI_READ_FD, false, SIG3(I64, I32, U8_PTR, USIZE), EXTENT(1, -1, 2) },
    { "sc_read_stdin", SC_BI_READ_STDIN, false, SIG2(I64, U8_PTR, USIZE), EXTENT(0, -1, 1) },
    { "sc_rename", SC_BI_RENAME, false, SIG2(I32, CSTR, CSTR), STR2 },
    { "sc_rotl64", SC_BI_ROTL64, false, SIG2(U64, U64, U64), NONE },
    { "sc_rotr64", SC_BI_ROTR64, false, SIG2(U64, U64, U64), NONE },
    { "sc_sleep_ms", SC_BI_SLEEP_MS, false, SIG1(I32, U64), NONE },
    { "sc_sqrt", SC_BI_SQRT, false, SIG1(F64, F64), NONE },
    { "sc_str_eq", SC_BI_STR_EQ, false, SIG2(BOOL, CSTR, CSTR), STR2 },
    { "sc_strlen", SC_BI_STRLEN, false, SIG1(USIZE, CSTR), STR1 },
    { "sc_unlink", SC_BI_UNLINK, false, SIG1(I32, CSTR), STR1 },
    { "sc_write_fd", SC_BI_WRITE_FD, false, SIG3(I64, I32, CU8_PTR, USIZE), EXTENT(1, -1, 2) },
    { "sc_write_stderr", SC_BI_WRITE_STDERR, false, SIG2(I64, CSTR, USIZE), EXTENT(0, -1, 1) },
    { "sc_write_stdout", SC_BI_WRITE_STDOUT, false, SIG2(I64, CSTR, USIZE), EXTENT(0, -1, 1) },
};

const size_t SC_BUILTIN_COUNT = sizeof SC_BUILTINS / sizeof SC_BUILTINS[0];

const ScBuiltin *sc_builtin_find(const char *name) {
    for (size_t i = 0; i < SC_BUILTIN_COUNT; ++i) {
        if (strcmp(SC_BUILTINS[i].name, name) == 0) return &SC_BUILTINS[i];
    }
    return nullptr;
}
