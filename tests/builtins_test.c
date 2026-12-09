/*
 * Checks the built-in table (sema/builtins.c) against Backend A's runtime
 * header: every sc_* built-in must be defined in include/safec23.h, and every
 * sc_* function the header defines must be a built-in or a listed helper.
 * Native lowering treats every row as an intrinsic, so a row without a
 * header definition would build natively but not through Backend A.
 * Usage: builtins_test include/safec23.h
 */

#include "sema/builtins.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Functions and macros the header uses internally; not callable built-ins. */
static const char *const HEADER_HELPERS[] = { "sc_bit_cast", "sc_fd_table_slot", "sc_open_mode", "sc_pow2_f64" };

static bool is_helper(const char *name) {
    for (size_t i = 0; i < sizeof HEADER_HELPERS / sizeof HEADER_HELPERS[0]; ++i) {
        if (strcmp(HEADER_HELPERS[i], name) == 0) return true;
    }
    return false;
}

static char *read_all(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f == nullptr) return nullptr;
    size_t cap = 1 << 16, len = 0;
    char *buf = malloc(cap);
    size_t n;
    while (buf != nullptr && (n = fread(buf + len, 1, cap - len - 1, f)) > 0) {
        len += n;
        if (len + 1 == cap) buf = realloc(buf, cap *= 2);
    }
    fclose(f);
    if (buf != nullptr) buf[len] = '\0';
    return buf;
}

static bool ident_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/* True if the header defines or declares name as a function or macro:
 * the identifier followed (after spaces) by '('. */
static bool header_defines(const char *text, const char *name) {
    size_t len = strlen(name);
    for (const char *p = strstr(text, name); p != nullptr; p = strstr(p + 1, name)) {
        if (p > text && ident_char(p[-1])) continue;
        const char *q = p + len;
        while (*q == ' ') ++q;
        if (*q == '(') return true;
    }
    return false;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fputs("usage: builtins_test include/safec23.h\n", stderr);
        return 2;
    }
    char *header = read_all(argv[1]);
    if (header == nullptr) {
        fprintf(stderr, "FAIL [builtins] cannot read %s\n", argv[1]);
        return 1;
    }
    int failures = 0;
    for (size_t i = 0; i < SC_BUILTIN_COUNT; ++i) {
        const ScBuiltin *b = &SC_BUILTINS[i];
        if (b->from_stdckdint != (strncmp(b->name, "ckd_", 4) == 0)) {
            fprintf(stderr, "FAIL [builtins] %s: from_stdckdint does not match its name\n", b->name);
            ++failures;
        }
        if (!b->from_stdckdint && !header_defines(header, b->name)) {
            fprintf(stderr, "FAIL [builtins] %s is a built-in but include/safec23.h does not define it\n", b->name);
            ++failures;
        }
        if (sc_builtin_find(b->name) != b) {
            fprintf(stderr, "FAIL [builtins] %s appears more than once\n", b->name);
            ++failures;
        }
        if ((size_t)b->id != i) {
            fprintf(stderr, "FAIL [builtins] %s: id %u is not its row %zu\n", b->name, (unsigned)b->id, i);
            ++failures;
        }
        const ScBuiltinContract *c = &b->contract;
        int8_t arg_refs[5] = { c->str_args[0], c->str_args[1], c->ptr_args[0], c->ptr_args[1], c->len_arg };
        for (int k = 0; k < 5; ++k) {
            if (arg_refs[k] >= 0 && arg_refs[k] >= b->arity) {
                fprintf(stderr, "FAIL [builtins] %s: contract names argument %d of %u\n",
                        b->name, arg_refs[k], (unsigned)b->arity);
                ++failures;
            }
        }
        for (int k = 0; k < 2; ++k) {
            if (c->ptr_args[k] >= 0 && c->len_arg < 0) {
                fprintf(stderr, "FAIL [builtins] %s: pointer argument without a length argument\n", b->name);
                ++failures;
            }
        }
    }
    size_t header_functions = 0;
    for (const char *p = strstr(header, "sc_"); p != nullptr; p = strstr(p + 1, "sc_")) {
        if (p > header && ident_char(p[-1])) continue;
        size_t len = 0;
        while (ident_char(p[len])) ++len;
        const char *q = p + len;
        while (*q == ' ') ++q;
        if (*q != '(' || len >= 64) continue;
        char name[64];
        memcpy(name, p, len);
        name[len] = '\0';
        ++header_functions;
        if (sc_builtin_find(name) == nullptr && !is_helper(name)) {
            fprintf(stderr, "FAIL [builtins] include/safec23.h defines %s, which is neither a built-in nor a listed helper\n",
                    name);
            ++failures;
        }
    }
    free(header);
    if (failures != 0) return 1;
    printf("PASS [builtins] %zu built-ins match include/safec23.h (%zu sc_* references checked)\n", SC_BUILTIN_COUNT,
           header_functions);
    return 0;
}
