/*
 * M5b: C23 bitfield verification (Fil-C C23 runner).
 *
 * 1. Layout: for every case record, `safec23 check --dump-layouts` must match
 *    `clang -fdump-record-layouts-simple` (size, alignment, and the bit offset of
 *    every member, including unnamed and zero-width bitfields) on
 *    x86_64-linux-gnu, aarch64-linux-gnu, x86_64-windows-msvc (Microsoft
 *    rules), aarch64-macos and x86_64-macos.
 *
 * 2. Runtime: generated Safe C23 and C sources exchange bitfield records across
 *    the language boundary (host C compiled by Clang or GCC, merged with
 *    --link-obj) in seven steps per case:
 *      0 native fills via pointer, C reads every member
 *      1 native-filled bytes are byte-identical to the C-filled record
 *      2 C fills via pointer, native reads every member
 *      3 native passes the record by value to C
 *      4 C returns the record by value to native
 *      5 sizeof agrees
 *      6 C calls back into native with the record by value
 *    run on native x86-64 Linux (Clang and GCC objects), qemu-aarch64, wine
 *    (inside firejail when present), and the --verify-filc oracle.
 *
 * 3. Negative: misuse is rejected with SC0223 / SC0224 / SC0209.
 *
 * Each runtime program exits 250 on success; a failure exits 1 + case*7 + step.
 */
#define _POSIX_C_SOURCE 200809L

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static constexpr char SC_BIN[] = "./build/safec23";
static constexpr int SUCCESS_CODE = 250;

typedef struct ScProcResult {
    int exit_code;
    char *stdout_buf;
    char *stderr_buf;
} ScProcResult;

static void sc_proc_free(ScProcResult *r) {
    free(r->stdout_buf);
    free(r->stderr_buf);
    r->stdout_buf = nullptr;
    r->stderr_buf = nullptr;
}

static char *read_all_fd(int fd) {
    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    if (buf == nullptr) abort();
    while (true) {
        if (len + 1024 >= cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (nb == nullptr) abort();
            buf = nb;
        }
        ssize_t n = read(fd, buf + len, cap - len - 1);
        if (n <= 0) break;
        len += (size_t)n;
    }
    buf[len] = '\0';
    return buf;
}

/* Runs argv. stdout and stderr are drained by a helper child so neither pipe can fill. */
static ScProcResult run_cmd(const char *const argv[]) {
    char tmpl_out[] = "/tmp/sc_m5b_outXXXXXX";
    char tmpl_err[] = "/tmp/sc_m5b_errXXXXXX";
    int fo = mkstemp(tmpl_out);
    int fe = mkstemp(tmpl_err);
    if (fo < 0 || fe < 0) exit(1);
    unlink(tmpl_out);
    unlink(tmpl_err);
    pid_t pid = fork();
    if (pid < 0) exit(1);
    if (pid == 0) {
        dup2(fo, STDOUT_FILENO);
        dup2(fe, STDERR_FILENO);
        close(fo);
        close(fe);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    int status = 0;
    (void)waitpid(pid, &status, 0);
    ScProcResult res = {};
    lseek(fo, 0, SEEK_SET);
    lseek(fe, 0, SEEK_SET);
    res.stdout_buf = read_all_fd(fo);
    res.stderr_buf = read_all_fd(fe);
    close(fo);
    close(fe);
    if (WIFEXITED(status))        res.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) res.exit_code = -WTERMSIG(status);
    else                          res.exit_code = -1;
    return res;
}

static bool has_tool(const char *tool) {
    const char *argv[] = { "which", tool, nullptr };
    ScProcResult r = run_cmd(argv);
    bool ok = (r.exit_code == 0);
    sc_proc_free(&r);
    return ok;
}

static bool file_exists(const char *p) {
    struct stat st;
    return stat(p, &st) == 0;
}

typedef struct Buf {
    char *p;
    size_t len, cap;
} Buf;

[[gnu::format(printf, 2, 3)]]
static void bp(Buf *b, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    va_list ap2;
    va_copy(ap2, ap);
    int n = vsnprintf(nullptr, 0, fmt, ap);
    va_end(ap);
    if (n < 0) abort();
    if (b->len + (size_t)n + 1 > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 8192;
        while (nc < b->len + (size_t)n + 1) nc *= 2;
        char *np = realloc(b->p, nc);
        if (np == nullptr) abort();
        b->p = np;
        b->cap = nc;
    }
    vsnprintf(b->p + b->len, b->cap - b->len, fmt, ap2);
    va_end(ap2);
    b->len += (size_t)n;
}

static void write_buf(const char *path, const Buf *b) {
    FILE *fp = fopen(path, "wb");
    if (fp == nullptr) {
        fprintf(stderr, "FAIL: cannot write %s\n", path);
        exit(1);
    }
    fwrite(b->p, 1, b->len, fp);
    fclose(fp);
}

/* ---------------------------------------------------------------------------
 * Case matrix. Tokens: TYPE (plain member), TYPE:W (bitfield), _TYPE:W (unnamed
 * bitfield), S<k> (nested record of case k). TYPE is one of i8 u8 i16 u16 i32
 * u32 i64 u64 bool f32 f64 bi<N> ubi<N> char long ulong.
 * Cases marked layout-only use types whose value is target-dependent.
 * ------------------------------------------------------------------------- */

typedef struct CaseDef {
    const char *fields;
    bool layout_only;
} CaseDef;

static const CaseDef CASES[] = {
    /*  0 */ { "i32:3 i32:5 i32:7", false },
    /*  1 */ { "i8 i32:4", false },
    /*  2 */ { "i8:3 i16:5 i32:7 i64:20", false },
    /*  3 */ { "u32:30 u32:5", false },
    /*  4 */ { "u8:1 _i8:0 u8:1 i32:4", false },
    /*  5 */ { "bool:1 u64:63 u16:9", false },
    /*  6 */ { "i32:1 i64:1 i32:1", false },
    /*  7 */ { "u16:9 u16:9 u16:9 u8", false },
    /*  8 */ { "i64:40 i64:24 i8", false },
    /*  9 */ { "i8 _i32:0 i8", false },
    /* 10 */ { "u32:4 _u32:8 u32:4", false },
    /* 11 */ { "f32 u32:3", false },
    /* 12 */ { "f64 i32:12 i32:20", false },
    /* 13 */ { "i16:4 u8 i16:4", false },
    /* 14 */ { "u64:1 u8:7", false },
    /* 15 */ { "i32:17 i32:17 i32:17 i32:17 i32:17", false },
    /* 16 */ { "bool:1 bool:1 bool:1 i8", false },
    /* 17 */ { "u8:3 _u8:0 u8:3 _i64:0 u8:3", false },
    /* 18 */ { "i32 u16:3 u32:20", false },
    /* 19 */ { "bi12:12 ubi7:7 i8", false },
    /* 20 */ { "u32:31 u8:2 f32", false },
    /* 21 */ { "i64:63 bool:1", false },
    /* 22 */ { "S2 i32:5", false },
    /* 23 */ { "i8 _i32:4", false },
    /* 24 */ { "u16:3 _u64:0 u16:3", false },
    /* 25 */ { "i8:7 i8:7 i8:7 i8:7 i8:7 i8:7 i8:7 i8:7 i8:7", false },
    /* 26 */ { "f32 f32 i8:1", false },
    /* 27 */ { "long:20 i32:5 ulong:3", true },
    /* 28 */ { "char:3 char:6 long:30", true },
    /* 29 */ { "i32:5 long:5 i64:5", true },
};
static constexpr int NCASES = (int)(sizeof CASES / sizeof CASES[0]);

typedef enum Kind { K_I8, K_U8, K_I16, K_U16, K_I32, K_U32, K_I64, K_U64, K_BOOL, K_F32, K_F64,
                    K_BI, K_UBI, K_CHAR, K_LONG, K_ULONG, K_NEST } Kind;

typedef struct Field {
    Kind kind;
    int bits;      /* _BitInt width or nested case index */
    int width;     /* bitfield width, -1 for a plain member */
    bool unnamed;
} Field;

typedef struct Spec {
    Field f[12];
    int nf;
} Spec;

static Spec SPECS[64];

static const char *type_name(const Field *fd, char *buf, size_t n) {
    switch (fd->kind) {
        case K_I8:    return "int8_t";
        case K_U8:    return "uint8_t";
        case K_I16:   return "int16_t";
        case K_U16:   return "uint16_t";
        case K_I32:   return "int32_t";
        case K_U32:   return "uint32_t";
        case K_I64:   return "int64_t";
        case K_U64:   return "uint64_t";
        case K_BOOL:  return "bool";
        case K_F32:   return "float";
        case K_F64:   return "double";
        case K_CHAR:  return "char";
        case K_LONG:  return "long";
        case K_ULONG: return "unsigned long";
        case K_BI:    snprintf(buf, n, "_BitInt(%d)", fd->bits); return buf;
        case K_UBI:   snprintf(buf, n, "unsigned _BitInt(%d)", fd->bits); return buf;
        case K_NEST:  snprintf(buf, n, "struct S_%d", fd->bits); return buf;
    }
    return "?";
}

static int kind_bits(const Field *fd) {
    switch (fd->kind) {
        case K_I8: case K_U8: case K_CHAR: return 8;
        case K_I16: case K_U16: return 16;
        case K_I32: case K_U32: return 32;
        case K_I64: case K_U64: case K_LONG: case K_ULONG: return 64;
        case K_BOOL: return 1;
        case K_BI: case K_UBI: return fd->bits;
        default: return 0;
    }
}

static bool kind_signed(Kind k) {
    return k == K_I8 || k == K_I16 || k == K_I32 || k == K_I64 || k == K_BI || k == K_LONG;
}

static void parse_specs(void) {
    for (int c = 0; c < NCASES; ++c) {
        char tmp[256];
        snprintf(tmp, sizeof tmp, "%s", CASES[c].fields);
        Spec *s = &SPECS[c];
        for (char *tok = strtok(tmp, " "); tok != nullptr; tok = strtok(nullptr, " ")) {
            Field fd = { .width = -1 };
            if (tok[0] == '_') { fd.unnamed = true; tok++; }
            char *colon = strchr(tok, ':');
            if (colon != nullptr) { fd.width = atoi(colon + 1); *colon = '\0'; }
            if (tok[0] == 'S') { fd.kind = K_NEST; fd.bits = atoi(tok + 1); }
            else if (strncmp(tok, "ubi", 3) == 0) { fd.kind = K_UBI; fd.bits = atoi(tok + 3); }
            else if (strncmp(tok, "bi", 2) == 0)  { fd.kind = K_BI; fd.bits = atoi(tok + 2); }
            else if (strcmp(tok, "i8") == 0)    fd.kind = K_I8;
            else if (strcmp(tok, "u8") == 0)    fd.kind = K_U8;
            else if (strcmp(tok, "i16") == 0)   fd.kind = K_I16;
            else if (strcmp(tok, "u16") == 0)   fd.kind = K_U16;
            else if (strcmp(tok, "i32") == 0)   fd.kind = K_I32;
            else if (strcmp(tok, "u32") == 0)   fd.kind = K_U32;
            else if (strcmp(tok, "i64") == 0)   fd.kind = K_I64;
            else if (strcmp(tok, "u64") == 0)   fd.kind = K_U64;
            else if (strcmp(tok, "bool") == 0)  fd.kind = K_BOOL;
            else if (strcmp(tok, "f32") == 0)   fd.kind = K_F32;
            else if (strcmp(tok, "f64") == 0)   fd.kind = K_F64;
            else if (strcmp(tok, "char") == 0)  fd.kind = K_CHAR;
            else if (strcmp(tok, "long") == 0)  fd.kind = K_LONG;
            else if (strcmp(tok, "ulong") == 0) fd.kind = K_ULONG;
            else { fprintf(stderr, "bad case token %s\n", tok); exit(1); }
            s->f[s->nf++] = fd;
        }
    }
}

static void emit_struct_def(Buf *b, int c) {
    bp(b, "struct S_%d {", c);
    const Spec *s = &SPECS[c];
    for (int j = 0; j < s->nf; ++j) {
        const Field *fd = &s->f[j];
        char tb[64];
        bp(b, " %s", type_name(fd, tb, sizeof tb));
        if (!fd->unnamed) bp(b, " f%d", j);
        if (fd->width >= 0) bp(b, " : %d", fd->width);
        bp(b, ";");
    }
    bp(b, " };\n");
}

/* ---------------------------------------------------------------------------
 * Runtime value generation: every named leaf gets a deterministic literal that
 * fits its width and signedness (including negative values for signed fields).
 * ------------------------------------------------------------------------- */

static uint64_t mix(uint64_t x) {
    x ^= x >> 33; x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}

static void leaf_literal(const Field *fd, int K, int L, char *out, size_t n) {
    uint64_t h = mix((uint64_t)K * 1000003ULL + (uint64_t)L * 7919ULL + 17ULL);
    if (fd->kind == K_F32) { snprintf(out, n, "%.2f", (double)((int)(h % 97) - 48) / 4.0); return; }
    if (fd->kind == K_F64) { snprintf(out, n, "%.3f", 1000.0 + (double)((int)(h % 97) - 48) / 8.0); return; }
    if (fd->kind == K_BOOL) { snprintf(out, n, "%s", (h & 1U) ? "true" : "false"); return; }
    int w = fd->width >= 0 ? fd->width : kind_bits(fd);
    if (w > 63) w = 63;
    if (w < 1) w = 1;
    uint64_t v = h & ((UINT64_C(1) << w) - 1);
    if (kind_signed(fd->kind) && w > 1 && (v >> (w - 1)) != 0) {
        uint64_t mag = (UINT64_C(1) << w) - v;
        snprintf(out, n, "(-%llu)", (unsigned long long)mag);
    } else if (kind_signed(fd->kind) && w == 1 && v != 0) {
        snprintf(out, n, "(-1)");
    } else {
        snprintf(out, n, "%llu", (unsigned long long)v);
    }
}

typedef enum LeafMode { LM_ASSIGN, LM_CHECK } LeafMode;

static void walk(Buf *b, int c, const char *prefix, int K, int *L, LeafMode mode, int *ret_code) {
    const Spec *s = &SPECS[c];
    for (int j = 0; j < s->nf; ++j) {
        const Field *fd = &s->f[j];
        if (fd->unnamed) continue;
        char path[256];
        snprintf(path, sizeof path, "%sf%d", prefix, j);
        if (fd->kind == K_NEST) {
            char np[260];
            snprintf(np, sizeof np, "%s.", path);
            walk(b, fd->bits, np, K, L, mode, ret_code);
            continue;
        }
        char lit[96];
        leaf_literal(fd, K, *L, lit, sizeof lit);
        if (mode == LM_ASSIGN) bp(b, "    %s = %s;\n", path, lit);
        else bp(b, "    if (%s != %s) return %d;\n", path, lit, ++*ret_code);
        (*L)++;
    }
}

static void emit_fill(Buf *b, int c, const char *target_prefix) {
    int L = 0, rc = 0;
    walk(b, c, target_prefix, c, &L, LM_ASSIGN, &rc);
}

static void emit_check(Buf *b, int c, const char *target_prefix) {
    int L = 0, rc = 0;
    walk(b, c, target_prefix, c, &L, LM_CHECK, &rc);
}

static void gen_runtime_c(Buf *b) {
    bp(b, "/* Generated by tests/run_m5b_bitfield_tests.c: host C side */\n#include <stdint.h>\n");
    bp(b, "#if defined(__ELF__) && !defined(__FILC__)\n#define NATIVE __attribute__((visibility(\"hidden\")))\n#else\n#define NATIVE\n#endif\n");
    bp(b, "#if !defined(__FILC__)\n");
    bp(b, "void *memcpy(void *d, const void *s, __SIZE_TYPE__ n) {\n"
          "    volatile unsigned char *dp = d; const volatile unsigned char *sp = s;\n"
          "    while (n--) *dp++ = *sp++;\n    return d;\n}\n");
    bp(b, "void *memset(void *d, int c, __SIZE_TYPE__ n) {\n"
          "    volatile unsigned char *dp = d;\n    while (n--) *dp++ = (unsigned char)c;\n    return d;\n}\n");
    bp(b, "#endif\n\n");
    for (int c = 0; c < NCASES; ++c) emit_struct_def(b, c);
    bp(b, "\n");
    for (int c = 0; c < NCASES; ++c) {
        if (CASES[c].layout_only) continue;
        bp(b, "static void c_fill_impl_%d(struct S_%d *v) {\n", c, c);
        bp(b, "    volatile unsigned char *z = (volatile unsigned char *)v;\n"
              "    for (__SIZE_TYPE__ i = 0; i < sizeof *v; ++i) z[i] = 0;\n");
        emit_fill(b, c, "v->");
        bp(b, "}\n");
        bp(b, "void c_fill_%d(struct S_%d *v) { c_fill_impl_%d(v); }\n", c, c, c);
        bp(b, "int64_t c_check_%d(const struct S_%d *v) {\n", c, c);
        emit_check(b, c, "v->");
        bp(b, "    return 0;\n}\n");
        bp(b, "int64_t c_bytes_%d(const struct S_%d *v) {\n", c, c);
        bp(b, "    struct S_%d ref;\n    c_fill_impl_%d(&ref);\n", c, c);
        bp(b, "    const volatile unsigned char *a = (const volatile unsigned char *)v;\n"
              "    const volatile unsigned char *r = (const volatile unsigned char *)&ref;\n"
              "    for (__SIZE_TYPE__ i = 0; i < sizeof ref; ++i) if (a[i] != r[i]) return 1 + (int64_t)i;\n"
              "    return 0;\n}\n");
        bp(b, "int64_t c_byval_%d(struct S_%d v) { return c_check_%d(&v); }\n", c, c, c);
        bp(b, "struct S_%d c_ret_%d(void) { struct S_%d v; c_fill_impl_%d(&v); return v; }\n", c, c, c, c);
        bp(b, "int64_t c_sizeof_%d(void) { return (int64_t)sizeof(struct S_%d); }\n", c, c);
        bp(b, "extern NATIVE int64_t n_take_%d(struct S_%d v);\n", c, c);
        bp(b, "int64_t c_callback_%d(void) { struct S_%d v; c_fill_impl_%d(&v); return n_take_%d(v); }\n\n",
           c, c, c, c);
    }
}

static void gen_runtime_sc(Buf *b) {
    bp(b, "/* Generated by tests/run_m5b_bitfield_tests.c: native Safe C23 side */\n#include <stdint.h>\n\n");
    for (int c = 0; c < NCASES; ++c) emit_struct_def(b, c);
    bp(b, "\n");
    for (int c = 0; c < NCASES; ++c) {
        if (CASES[c].layout_only) continue;
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern void c_fill_%d(struct S_%d *v);\n", c, c);
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern int64_t c_check_%d(const struct S_%d *v);\n", c, c);
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern int64_t c_bytes_%d(const struct S_%d *v);\n", c, c);
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern int64_t c_byval_%d(struct S_%d v);\n", c, c);
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern struct S_%d c_ret_%d(void);\n", c, c);
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern int64_t c_sizeof_%d(void);\n", c);
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern int64_t c_callback_%d(void);\n", c);
        bp(b, "void n_fill_%d(struct S_%d *v) {\n", c, c);
        emit_fill(b, c, "v->");
        bp(b, "}\n");
        bp(b, "int64_t n_check_%d(const struct S_%d *v) {\n", c, c);
        emit_check(b, c, "v->");
        bp(b, "    return 0;\n}\n");
        bp(b, "int64_t n_take_%d(struct S_%d v) {\n    return n_check_%d(&v);\n}\n", c, c, c);
        bp(b, "int64_t n_case_%d(void) {\n", c);
        int code = 1 + c * 7;
        bp(b, "    struct S_%d a = {};\n    n_fill_%d(&a);\n", c, c);
        bp(b, "    if (c_check_%d(&a) != 0) return %d;\n", c, code + 0);
        bp(b, "    if (c_bytes_%d(&a) != 0) return %d;\n", c, code + 1);
        bp(b, "    struct S_%d b = {};\n    c_fill_%d(&b);\n", c, c);
        bp(b, "    if (n_check_%d(&b) != 0) return %d;\n", c, code + 2);
        bp(b, "    if (c_byval_%d(a) != 0) return %d;\n", c, code + 3);
        bp(b, "    struct S_%d r = c_ret_%d();\n", c, c);
        bp(b, "    if (n_check_%d(&r) != 0) return %d;\n", c, code + 4);
        bp(b, "    if (c_sizeof_%d() != (int64_t)sizeof(struct S_%d)) return %d;\n", c, c, code + 5);
        bp(b, "    if (c_callback_%d() != 0) return %d;\n", c, code + 6);
        bp(b, "    return 0;\n}\n\n");
    }
    bp(b, "int main(void) {\n    int64_t r = 0;\n");
    for (int c = 0; c < NCASES; ++c) {
        if (CASES[c].layout_only) continue;
        bp(b, "    r = n_case_%d();\n    if (r != 0) return (int)r;\n", c);
    }
    bp(b, "    return %d;\n}\n", SUCCESS_CODE);
}

static void gen_layout_c(Buf *b) {
    bp(b, "#include <stdint.h>\n");
    for (int c = 0; c < NCASES; ++c) emit_struct_def(b, c);
    for (int c = 0; c < NCASES; ++c) bp(b, "struct S_%d g_%d;\n", c, c);
}

static void gen_layout_sc(Buf *b) {
    bp(b, "#include <stdint.h>\n");
    for (int c = 0; c < NCASES; ++c) emit_struct_def(b, c);
    bp(b, "int main(void) { return 0; }\n");
}

/* ---------------------------------------------------------------------------
 * Layout comparison
 * ------------------------------------------------------------------------- */

typedef struct Lay {
    int found;
    unsigned long long size_bits;
    unsigned long long align_bits;
    unsigned long long off[16];
    int noff;
} Lay;

static void parse_clang(const char *txt, Lay *out) {
    const char *p = txt;
    int cur = -1;
    while ((p = strstr(p, "Type: struct S_")) != nullptr) {
        cur = atoi(p + 15);
        const char *sz = strstr(p, "Size:");
        const char *al = strstr(p, "Alignment:");
        const char *fo = strstr(p, "FieldOffsets: [");
        p += 15;
        if (cur < 0 || cur >= NCASES || sz == nullptr || al == nullptr || fo == nullptr) continue;
        Lay *l = &out[cur];
        l->found = 1;
        l->size_bits = strtoull(sz + 5, nullptr, 10);
        l->align_bits = strtoull(al + 10, nullptr, 10);
        const char *q = fo + 15;
        l->noff = 0;
        while (*q != ']' && *q != '\0' && l->noff < 16) {
            char *end = nullptr;
            l->off[l->noff++] = strtoull(q, &end, 10);
            q = end;
            while (*q == ',' || *q == ' ') q++;
        }
    }
}

static void parse_sc(const char *txt, Lay *out) {
    const char *p = txt;
    while ((p = strstr(p, "struct S_")) != nullptr) {
        int cur = atoi(p + 9);
        const char *sz = strstr(p, "size=");
        const char *al = strstr(p, "align=");
        p += 9;
        if (cur < 0 || cur >= NCASES || sz == nullptr || al == nullptr) continue;
        Lay *l = &out[cur];
        l->found = 1;
        l->size_bits = strtoull(sz + 5, nullptr, 10) * 8;
        l->align_bits = strtoull(al + 6, nullptr, 10) * 8;
        l->noff = 0;
        const char *line = strchr(p, '\n');
        while (line != nullptr && strncmp(line + 1, "  field ", 8) == 0 && l->noff < 16) {
            const char *bit = strstr(line + 1, " bit=");
            const char *byt = strstr(line + 1, " byte=");
            const char *nl = strchr(line + 1, '\n');
            if (bit != nullptr && (nl == nullptr || bit < nl)) l->off[l->noff++] = strtoull(bit + 5, nullptr, 10);
            else if (byt != nullptr) l->off[l->noff++] = strtoull(byt + 6, nullptr, 10) * 8;
            line = nl;
        }
    }
}

static int g_fail = 0;

static void check_layouts(const char *sc_triple, const char *clang_triple) {
    Lay cl[64] = {}, sl[64] = {};
    const char *ca[] = { "clang", clang_triple, "-std=c2x", "-emit-llvm", "-S", "-o", "/dev/null", "-w",
                         "-Xclang", "-fdump-record-layouts-simple", "build/m5b_bf/layout_cases.c", nullptr };
    ScProcResult r = run_cmd(ca);
    parse_clang(r.stdout_buf, cl);
    parse_clang(r.stderr_buf, cl);
    sc_proc_free(&r);
    char tflag[96];
    snprintf(tflag, sizeof tflag, "--target=%s", sc_triple);
    const char *sa[] = { SC_BIN, "check", tflag, "--dump-layouts", "build/m5b_bf/layout_cases.sc", nullptr };
    r = run_cmd(sa);
    if (r.exit_code != 0) {
        fprintf(stderr, "FAIL [M5b layout] %s: safec23 check failed\n%s%s\n", sc_triple, r.stdout_buf, r.stderr_buf);
        g_fail++;
        sc_proc_free(&r);
        return;
    }
    parse_sc(r.stdout_buf, sl);
    sc_proc_free(&r);
    int bad = 0;
    for (int c = 0; c < NCASES; ++c) {
        bool same = cl[c].found && sl[c].found && cl[c].size_bits == sl[c].size_bits &&
                    cl[c].align_bits == sl[c].align_bits && cl[c].noff == sl[c].noff;
        for (int i = 0; same && i < cl[c].noff; ++i) same = cl[c].off[i] == sl[c].off[i];
        if (!same) {
            bad++;
            fprintf(stderr, "FAIL [M5b layout] %s case %d {%s}: clang size=%llu align=%llu offs=", sc_triple, c,
                    CASES[c].fields, cl[c].size_bits / 8, cl[c].align_bits / 8);
            for (int i = 0; i < cl[c].noff; ++i) fprintf(stderr, "%s%llu", i ? "," : "", cl[c].off[i]);
            fprintf(stderr, " | safec23 size=%llu align=%llu offs=", sl[c].size_bits / 8, sl[c].align_bits / 8);
            for (int i = 0; i < sl[c].noff; ++i) fprintf(stderr, "%s%llu", i ? "," : "", sl[c].off[i]);
            fprintf(stderr, "\n");
        }
    }
    if (bad == 0) {
        printf("PASS [M5b layout] %-22s all %d records match clang (size, align, every bit offset)\n", sc_triple, NCASES);
    } else {
        g_fail++;
    }
}

/* ---------------------------------------------------------------------------
 * Runtime matrix
 * ------------------------------------------------------------------------- */

static int runtime_cases(void) {
    int n = 0;
    for (int c = 0; c < NCASES; ++c) n += CASES[c].layout_only ? 0 : 1;
    return n;
}

static void report_exit(const char *label, int code) {
    if (code == SUCCESS_CODE) {
        printf("PASS [M5b runtime] %-40s all %d records x 7 steps (exit=%d)\n", label, runtime_cases(), code);
        return;
    }
    g_fail++;
    if (code >= 1 && code < SUCCESS_CODE) {
        static const char *const STEPS[] = { "native fill -> C read", "byte-exact layout", "C fill -> native read",
                                             "by-value native -> C", "by-value return C -> native", "sizeof",
                                             "C -> native callback" };
        int c = (code - 1) / 7, step = (code - 1) % 7;
        fprintf(stderr, "FAIL [M5b runtime] %s: case %d {%s} step %d (%s)\n", label, c,
                c < NCASES ? CASES[c].fields : "?", step, STEPS[step]);
    } else {
        fprintf(stderr, "FAIL [M5b runtime] %s: abnormal exit %d\n", label, code);
    }
}

static bool run_or_fail(const char *label, const char *const argv[]) {
    ScProcResult r = run_cmd(argv);
    if (r.exit_code != 0) {
        fprintf(stderr, "FAIL [M5b] %s:\n%s%s\n", label, r.stdout_buf, r.stderr_buf);
        sc_proc_free(&r);
        g_fail++;
        return false;
    }
    sc_proc_free(&r);
    return true;
}

static const char *const CFLAGS_ELF[] = {
    "-c", "-std=c2x", "-O1", "-ffreestanding", "-fno-builtin", "-fPIE", "-fvisibility=hidden",
    "-fno-stack-protector", "-fno-asynchronous-unwind-tables", "-fno-jump-tables", "-w",
};
static const char *const CFLAGS_WIN[] = {
    "-c", "-std=c2x", "-O1", "-ffreestanding", "-fno-builtin", "-fno-stack-protector",
    "-fno-asynchronous-unwind-tables", "-fno-jump-tables", "-mno-stack-arg-probe", "-w",
};

static bool compile_host(const char *label, const char *cc, const char *target_flag,
                         const char *const *flags, size_t nflags, const char *src, const char *obj) {
    const char *argv[32] = {};
    size_t n = 0;
    argv[n++] = cc;
    if (target_flag != nullptr) argv[n++] = target_flag;
    for (size_t i = 0; i < nflags; ++i) argv[n++] = flags[i];
    argv[n++] = "-o";
    argv[n++] = obj;
    argv[n++] = src;
    argv[n] = nullptr;
    return run_or_fail(label, argv);
}

static bool native_build(const char *label, const char *triple_flag, const char *obj_flag,
                         const char *out, const char *src) {
    const char *argv[] = { SC_BIN, "build", "--backend=native", triple_flag, obj_flag, "-o", out, src, nullptr };
    return run_or_fail(label, argv);
}

static void run_and_report(const char *label, const char *const argv[]) {
    ScProcResult r = run_cmd(argv);
    report_exit(label, r.exit_code);
    sc_proc_free(&r);
}

/* ---------------------------------------------------------------------------
 * Negative tests
 * ------------------------------------------------------------------------- */

typedef struct NegCase {
    const char *label;
    const char *src;
    const char *code;
} NegCase;

static const NegCase NEG[] = {
    { "address of a bitfield",
      "struct S { int32_t a : 3; };\nint main(void) { struct S s = {}; int32_t *p = &s.a; return *p; }\n", "SC0224" },
    { "width exceeds type",
      "struct S { int32_t a : 33; };\nint main(void) { return 0; }\n", "SC0223" },
    { "named zero-width bitfield",
      "struct S { int32_t a : 0; };\nint main(void) { return 0; }\n", "SC0223" },
    { "negative width",
      "struct S { int32_t a : -1; };\nint main(void) { return 0; }\n", "SC0223" },
    { "bool wider than 1 bit",
      "struct S { bool a : 2; };\nint main(void) { return 0; }\n", "SC0223" },
    { "floating-point bitfield",
      "struct S { double a : 3; };\nint main(void) { return 0; }\n", "SC0223" },
    { "pointer bitfield",
      "struct S { int32_t *a : 3; };\nint main(void) { return 0; }\n", "SC0223" },
    { "non-constant width",
      "int32_t w = 3;\nstruct S { int32_t a : w; };\nint main(void) { return 0; }\n", "SC0223" },
    { "bitfield in a packed record",
      "[[sc::packed]] struct S { int32_t a : 3; };\nint main(void) { return 0; }\n", "SC0223" },
    { "sc_bit_cast of a bitfield record",
      "struct S { int32_t a : 3; int32_t b : 29; };\n"
      "int main(void) { struct S s = {}; int32_t v = sc_bit_cast(int32_t, s); return v; }\n", "SC0209" },
};

static void run_negative(void) {
    int n = (int)(sizeof NEG / sizeof NEG[0]);
    int ok = 0;
    for (int i = 0; i < n; ++i) {
        Buf b = {};
        bp(&b, "#include <stdint.h>\n%s", NEG[i].src);
        write_buf("build/m5b_bf/neg.sc", &b);
        free(b.p);
        const char *argv[] = { SC_BIN, "check", "build/m5b_bf/neg.sc", nullptr };
        ScProcResult r = run_cmd(argv);
        if (r.exit_code != 0 && strstr(r.stderr_buf, NEG[i].code) != nullptr) {
            ok++;
        } else {
            g_fail++;
            fprintf(stderr, "FAIL [M5b negative] %s: expected %s, got exit %d\n%s\n", NEG[i].label, NEG[i].code,
                    r.exit_code, r.stderr_buf);
        }
        sc_proc_free(&r);
    }
    if (ok == n) printf("PASS [M5b negative] all %d misuse cases rejected (SC0223/SC0224/SC0209)\n", n);
}

int main(void) {
    (void)mkdir("build", 0755);
    (void)mkdir("build/m5b_bf", 0755);
    parse_specs();

    Buf b = {};
    gen_layout_c(&b);
    write_buf("build/m5b_bf/layout_cases.c", &b);
    b.len = 0;
    gen_layout_sc(&b);
    write_buf("build/m5b_bf/layout_cases.sc", &b);
    b.len = 0;
    gen_runtime_c(&b);
    write_buf("build/m5b_bf/bf_cases.c", &b);
    b.len = 0;
    gen_runtime_sc(&b);
    write_buf("build/m5b_bf/bf_cases.sc", &b);
    free(b.p);
    printf("INFO [M5b] generated %d bitfield records (%d with runtime checks) into build/m5b_bf/\n",
           NCASES, runtime_cases());

    /* 1. Layout vs clang on every target triple */
    check_layouts("x86_64-linux-gnu", "--target=x86_64-linux-gnu");
    check_layouts("aarch64-linux-gnu", "--target=aarch64-linux-gnu");
    check_layouts("x86_64-windows-msvc", "--target=x86_64-windows-msvc");
    check_layouts("aarch64-macos", "--target=arm64-apple-macos");
    check_layouts("x86_64-macos", "--target=x86_64-apple-macos");

    /* 2. Runtime matrix */
    const char *src_sc = "build/m5b_bf/bf_cases.sc";
    const char *src_c = "build/m5b_bf/bf_cases.c";
    size_t nelf = sizeof CFLAGS_ELF / sizeof CFLAGS_ELF[0];
    size_t nwin = sizeof CFLAGS_WIN / sizeof CFLAGS_WIN[0];

    if (compile_host("clang x86_64-linux-gnu object", "clang", "--target=x86_64-linux-gnu", CFLAGS_ELF, nelf,
                     src_c, "build/m5b_bf/c_x64.o") &&
        native_build("native x86_64-linux-gnu build (clang obj)", "--target=x86_64-linux-gnu",
                     "--link-obj=build/m5b_bf/c_x64.o", "build/m5b_bf/bf_x64", src_sc)) {
        const char *a[] = { "build/m5b_bf/bf_x64", nullptr };
        run_and_report("SysV x86-64 native <-> Clang (Linux)", a);
    }
    if (has_tool("gcc")) {
        if (compile_host("gcc x86_64-linux-gnu object", "gcc", nullptr, CFLAGS_ELF, nelf,
                         src_c, "build/m5b_bf/c_x64_gcc.o") &&
            native_build("native x86_64-linux-gnu build (gcc obj)", "--target=x86_64-linux-gnu",
                         "--link-obj=build/m5b_bf/c_x64_gcc.o", "build/m5b_bf/bf_x64_gcc", src_sc)) {
            const char *a[] = { "build/m5b_bf/bf_x64_gcc", nullptr };
            run_and_report("SysV x86-64 native <-> GCC (Linux)", a);
        }
    } else {
        printf("SKIP [M5b runtime] gcc not found\n");
    }
    if (compile_host("clang aarch64-linux-gnu object", "clang", "--target=aarch64-linux-gnu", CFLAGS_ELF, nelf,
                     src_c, "build/m5b_bf/c_a64.o") &&
        native_build("native aarch64-linux-gnu build", "--target=aarch64-linux-gnu",
                     "--link-obj=build/m5b_bf/c_a64.o", "build/m5b_bf/bf_a64", src_sc)) {
        if (has_tool("qemu-aarch64")) {
            const char *a[] = { "qemu-aarch64", "build/m5b_bf/bf_a64", nullptr };
            run_and_report("AAPCS64 native <-> Clang (qemu-aarch64)", a);
        } else {
            printf("SKIP [M5b runtime] qemu-aarch64 not found (AArch64 build verified only)\n");
        }
    }
    if (compile_host("clang x86_64-windows-msvc object", "clang", "--target=x86_64-windows-msvc", CFLAGS_WIN, nwin,
                     src_c, "build/m5b_bf/c_win.obj") &&
        native_build("native x86_64-windows-msvc build", "--target=x86_64-windows-msvc",
                     "--link-obj=build/m5b_bf/c_win.obj", "build/m5b_bf/bf_win.exe", src_sc)) {
        const char *wine = file_exists("/usr/bin/wine") ? "/usr/bin/wine" : (has_tool("wine") ? "wine" : nullptr);
        if (wine == nullptr) {
            printf("SKIP [M5b runtime] wine not found (PE32+ build verified only)\n");
        } else if (has_tool("firejail") && strcmp(wine, "/usr/bin/wine") == 0) {
            const char *a[] = { "env", "WINEDEBUG=-all", "firejail", "--quiet", "--deterministic-exit-code",
                                wine, "build/m5b_bf/bf_win.exe", nullptr };
            run_and_report("Win64 (MSVC layout) native <-> Clang (wine)", a);
        } else {
            const char *a[] = { "env", "WINEDEBUG=-all", wine, "build/m5b_bf/bf_win.exe", nullptr };
            run_and_report("Win64 (MSVC layout) native <-> Clang (wine)", a);
        }
    }
    {
        const char *bargv[] = { SC_BIN, "verify-filc", "--link-obj=build/m5b_bf/bf_cases.c",
                                "-o", "build/m5b_bf/bf_filc", src_sc, nullptr };
        if (run_or_fail("verify-filc build", bargv)) {
            const char *a[] = { "build/m5b_bf/bf_filc", nullptr };
            run_and_report("Backend A --verify-filc oracle (Fil-C)", a);
        }
    }

    /* 3. Negative */
    run_negative();

    if (g_fail != 0) {
        fprintf(stderr, "M5b BITFIELD MATRIX: %d FAILURE(S)\n", g_fail);
        return 1;
    }
    puts("ALL M5b C23 BITFIELD LAYOUT, CODEGEN & SAFETY TESTS PASSED (Fil-C C23 runner)!");
    return 0;
}
