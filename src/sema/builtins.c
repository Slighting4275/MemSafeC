#include "sema/builtins.h"

#include <string.h>

#define NONE { { -1, -1 }, { -1, -1 }, -1, false }
#define STR1 { { 0, -1 }, { -1, -1 }, -1, false }
#define STR2 { { 0, 1 }, { -1, -1 }, -1, false }
#define EXTENT(p0, p1, len) { { -1, -1 }, { p0, p1 }, len, false }
#define GATED { { -1, -1 }, { -1, -1 }, -1, true }

const ScBuiltin SC_BUILTINS[] = {
    { "ckd_add", true, NONE },
    { "ckd_mul", true, NONE },
    { "ckd_sub", true, NONE },
    { "sc_abs_i64", false, NONE },
    { "sc_alloc_pages", false, GATED },
    { "sc_bswap64", false, NONE },
    { "sc_clamp_i64", false, NONE },
    { "sc_clock_ns", false, NONE },
    { "sc_close_fd", false, NONE },
    { "sc_clz64", false, NONE },
    { "sc_ctz64", false, NONE },
    { "sc_exit", false, NONE },
    { "sc_fabs", false, NONE },
    { "sc_fnv1a64", false, EXTENT(0, -1, 1) },
    { "sc_free_pages", false, GATED },
    { "sc_getpid", false, NONE },
    { "sc_getrandom", false, EXTENT(0, -1, 1) },
    { "sc_max_i64", false, NONE },
    { "sc_memcmp", false, EXTENT(0, 1, 2) },
    { "sc_memcpy", false, EXTENT(0, 1, 2) },
    { "sc_memset", false, EXTENT(0, -1, 2) },
    { "sc_min_i64", false, NONE },
    { "sc_open_read", false, STR1 },
    { "sc_open_write", false, STR1 },
    { "sc_parse_i64", false, STR1 },
    { "sc_popcount64", false, NONE },
    { "sc_print", false, STR1 },
    { "sc_print_f64", false, NONE },
    { "sc_print_hex64", false, NONE },
    { "sc_print_i64", false, NONE },
    { "sc_print_u64", false, NONE },
    { "sc_read_fd", false, EXTENT(1, -1, 2) },
    { "sc_read_stdin", false, EXTENT(0, -1, 1) },
    { "sc_rename", false, STR2 },
    { "sc_rotl64", false, NONE },
    { "sc_rotr64", false, NONE },
    { "sc_sleep_ms", false, NONE },
    { "sc_sqrt", false, NONE },
    { "sc_str_eq", false, STR2 },
    { "sc_strlen", false, STR1 },
    { "sc_unlink", false, STR1 },
    { "sc_write_fd", false, EXTENT(1, -1, 2) },
    { "sc_write_stderr", false, EXTENT(0, -1, 1) },
    { "sc_write_stdout", false, EXTENT(0, -1, 1) },
};

const size_t SC_BUILTIN_COUNT = sizeof SC_BUILTINS / sizeof SC_BUILTINS[0];

const ScBuiltin *sc_builtin_find(const char *name) {
    for (size_t i = 0; i < SC_BUILTIN_COUNT; ++i) {
        if (strcmp(SC_BUILTINS[i].name, name) == 0) return &SC_BUILTINS[i];
    }
    return nullptr;
}
