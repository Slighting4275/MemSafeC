/*
 * Checks the built-in table (sema/builtins.c) against the C23 headers of Backend A:
 * a built-in must be defined in the header its row names, with the same types, and every
 * sc_* function include/safec23.h defines must be a built-in or a listed helper.
 * Native code writes built-ins itself, so a row without a
 * header definition would build natively but not through Backend A.
 * Usage: builtins_test include/safec23.h stdlib/sync.h
 */

#include "sema/builtins.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Functions and macros the header uses internally; not callable built-ins. */
static const char *const HEADER_HELPERS[] = { "sc_bit_cast", "sc_fd_state_slot", "sc_fd_table_slot", "sc_open_mode", "sc_pow2_f64" };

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

/* How the header spells each signature type. */
static const char *const TYPE_TEXT[] = {
    [SC_BT_VOID] = "void",       [SC_BT_BOOL] = "bool",          [SC_BT_U8] = "uint8_t",
    [SC_BT_I32] = "int32_t",     [SC_BT_I64] = "int64_t",        [SC_BT_U64] = "uint64_t",
    [SC_BT_USIZE] = "size_t",    [SC_BT_F64] = "double",         [SC_BT_U8_PTR] = "uint8_t *",
    [SC_BT_CU8_PTR] = "const uint8_t *", [SC_BT_CSTR] = "const char *",
    [SC_BT_MUTEX_PTR] = "ScMutex *", [SC_BT_GUARD] = "ScLockGuard",  [SC_BT_GUARD_PTR] = "ScLockGuard *",
    [SC_BT_HANDLE] = "ScJoinHandle", [SC_BT_HANDLE_PTR] = "ScJoinHandle *",
    [SC_BT_SCOPE] = "ScThreadScope", [SC_BT_SCOPE_PTR] = "ScThreadScope *",
};

static void trim(char *s) {
    size_t len = strlen(s), start = 0;
    while (start < len && s[start] == ' ') ++start;
    while (len > start && s[len - 1] == ' ') --len;
    memmove(s, s + start, len - start);
    s[len - start] = '\0';
}

/* Reads the header's `static inline RET name(PARAMS)` into ret and params,
 * dropping parameter names. Returns the parameter count, or -1 if absent. */
static int header_signature(const char *text, const char *name, char ret[64], char params[4][64]) {
    size_t len = strlen(name);
    static const char lead[] = "static inline ";
    for (const char *p = strstr(text, lead); p != nullptr; p = strstr(p + 1, lead)) {
        const char *start = p + sizeof lead - 1;
        const char *open = strchr(start, '(');
        const char *eol = strchr(start, '\n');
        if (open == nullptr || (eol != nullptr && eol < open) || (size_t)(open - start) < len) continue;
        const char *at = open - len;
        if (strncmp(at, name, len) != 0 || (at > start && ident_char(at[-1]))) continue;
        size_t ret_len = (size_t)(at - start);
        const char *close = strchr(open, ')');
        if (ret_len >= 64 || close == nullptr) return -1;
        memcpy(ret, start, ret_len);
        ret[ret_len] = '\0';
        trim(ret);
        int count = 0;
        for (const char *q = open + 1; q < close;) {
            const char *comma = memchr(q, ',', (size_t)(close - q));
            const char *end = comma != nullptr ? comma : close;
            size_t n = (size_t)(end - q);
            if (n >= 64 || count == 4) return -1;
            char *param = params[count];
            memcpy(param, q, n);
            param[n] = '\0';
            trim(param);
            if (strcmp(param, "void") != 0) {
                size_t m = strlen(param);
                while (m > 0 && ident_char(param[m - 1])) --m;
                param[m] = '\0';
                trim(param);
                ++count;
            }
            q = end + 1;
        }
        return count;
    }
    return -1;
}

/* A row's signature must be the prototype its header defines. */
static int check_signature(const char *header, const char *path, const ScBuiltin *b) {
    char ret[64], params[4][64];
    int count = header_signature(header, b->name, ret, params);
    if (count < 0) {
        fprintf(stderr, "FAIL [builtins] %s: no `static inline` definition in %s\n", b->name, path);
        return 1;
    }
    int failures = 0;
    if (strcmp(ret, TYPE_TEXT[b->sig.ret]) != 0) {
        fprintf(stderr, "FAIL [builtins] %s returns %s in the table but %s in the header\n", b->name,
                TYPE_TEXT[b->sig.ret], ret);
        ++failures;
    }
    if (count != b->sig.param_count) {
        fprintf(stderr, "FAIL [builtins] %s takes %u arguments in the table but %d in the header\n", b->name,
                (unsigned)b->sig.param_count, count);
        return failures + 1;
    }
    for (int k = 0; k < count; ++k) {
        if (strcmp(params[k], TYPE_TEXT[b->sig.params[k]]) != 0) {
            fprintf(stderr, "FAIL [builtins] %s argument %d is %s in the table but %s in the header\n", b->name, k,
                    TYPE_TEXT[b->sig.params[k]], params[k]);
            ++failures;
        }
    }
    return failures;
}
int main(int argc, char **argv) {
    if (argc != 3) {
        fputs("usage: builtins_test include/safec23.h stdlib/sync.h\n", stderr);
        return 2;
    }
    char *header = read_all(argv[1]), *sync = read_all(argv[2]);
    if (header == nullptr || sync == nullptr) {
        fprintf(stderr, "FAIL [builtins] cannot read %s\n", argv[header == nullptr ? 1 : 2]);
        return 1;
    }
    int failures = 0;
    for (size_t i = 0; i < SC_BUILTIN_COUNT; ++i) {
        const ScBuiltin *b = &SC_BUILTINS[i];
        if ((b->home == SC_BH_STDCKDINT) != (strncmp(b->name, "ckd_", 4) == 0)) {
            fprintf(stderr, "FAIL [builtins] %s: its home does not match its name\n", b->name);
            ++failures;
        }
        if (b->home == SC_BH_SAFEC23) failures += check_signature(header, argv[1], b);
        /* Each call of a spawn has a function of its own. */
        if (b->home == SC_BH_SYNC && b->id != SC_BI_THREAD_SPAWN && b->id != SC_BI_THREAD_SCOPE_SPAWN) {
            failures += check_signature(sync, argv[2], b);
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
            if (arg_refs[k] >= 0 && arg_refs[k] >= b->sig.param_count) {
                fprintf(stderr, "FAIL [builtins] %s: contract names argument %d of %u\n",
                        b->name, arg_refs[k], (unsigned)b->sig.param_count);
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
    free(sync);
    if (SC_BUILTIN_COUNT != SC_BI_NONE) {
        fprintf(stderr, "FAIL [builtins] %zu rows for %d ids\n", SC_BUILTIN_COUNT, (int)SC_BI_NONE);
        return 1;
    }
    if (failures != 0) return 1;
    printf("PASS [builtins] %zu built-ins match their headers (%zu sc_* references checked)\n", SC_BUILTIN_COUNT,
           header_functions);
    return 0;
}
