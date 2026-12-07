/*
 * M5a: Full struct-by-value C-ABI differential verification (Fil-C C23 runner).
 *
 * Generates matching C and Safe C23 sources for a matrix of aggregate shapes
 * (1 to 64 bytes: odd sizes, padding, all-float, all-double, mixed INTEGER/SSE
 * eightbytes, nested and array members, HFA and non-HFA composites) and checks,
 * for every shape, in both directions across the language boundary:
 *
 *   1. native Safe C23 caller -> host C callee      (argument passing)
 *   2. host C callee -> native caller               (aggregate return)
 *   3. 17-argument mixed call exhausting GPR + FPR  (stack spill rules)
 *   4. host C caller -> native callee + returns     (callbacks)
 *   5. native call through a function pointer       (indirect calls)
 *
 * The C side is compiled by the host compiler into a freestanding object and
 * merged with --link-obj, so the native backend is checked against the real
 * SysV AMD64, AAPCS64 and Win64 ABIs as implemented by Clang (and GCC on
 * x86-64), under native Linux, qemu-aarch64, wine (inside firejail when
 * present), and the --verify-filc Backend A oracle.
 *
 * Each program exits 250 on success. A failure exits 1 + case*6 + step.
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
static constexpr char OUT_DIR[] = "build/m5a_abi";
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

static ScProcResult run_cmd(const char *const argv[]) {
    int out_p[2] = {}, err_p[2] = {};
    if (pipe(out_p) != 0 || pipe(err_p) != 0) exit(1);
    pid_t pid = fork();
    if (pid < 0) exit(1);
    if (pid == 0) {
        dup2(out_p[1], STDOUT_FILENO);
        dup2(err_p[1], STDERR_FILENO);
        close(out_p[0]); close(out_p[1]);
        close(err_p[0]); close(err_p[1]);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(out_p[1]);
    close(err_p[1]);
    ScProcResult res = {};
    res.stdout_buf = read_all_fd(out_p[0]);
    res.stderr_buf = read_all_fd(err_p[0]);
    close(out_p[0]);
    close(err_p[0]);
    int status = 0;
    (void)waitpid(pid, &status, 0);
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

/* ---------------------------------------------------------------------------
 * Growable text buffer
 * ------------------------------------------------------------------------- */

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
 * Case matrix
 * ------------------------------------------------------------------------- */

/* Field list per case: scalar types i8 u8 i16 i32 i64 f32 f64, optional [N],
 * or S<k> for a nested struct of an earlier case. */
static const char *const CASES[] = {
    /*  0 */ "i8",
    /*  1 */ "i8 i8 i8",
    /*  2 */ "i16 i8",
    /*  3 */ "i32",
    /*  4 */ "u8 u8 u8 u8 u8",
    /*  5 */ "i16 i16 i16",
    /*  6 */ "i8[7]",
    /*  7 */ "i64",
    /*  8 */ "i32 i16",
    /*  9 */ "f32",
    /* 10 */ "f32 f32",
    /* 11 */ "f64",
    /* 12 */ "f32 i32",
    /* 13 */ "f64 f64",
    /* 14 */ "f32 f32 f32",
    /* 15 */ "f32[4]",
    /* 16 */ "i64 f64",
    /* 17 */ "f64 i32",
    /* 18 */ "i64 i64",
    /* 19 */ "i32 i32 i32",
    /* 20 */ "i8[9]",
    /* 21 */ "f32 f32 f64",
    /* 22 */ "S10 f64",
    /* 23 */ "S13 f64",
    /* 24 */ "f64 f64 f64",
    /* 25 */ "f64 f64 f64 f64",
    /* 26 */ "i64 i64 i64",
    /* 27 */ "f32 f32 f32 f32 f32",
    /* 28 */ "i64 i64 i64 i64 i64 i64 i64 i64",
    /* 29 */ "f64[2] i8",
    /* 30 */ "i8 f64",
    /* 31 */ "S1 S9",
    /* 32 */ "i16 f32 i16",
    /* 33 */ "u8 i64",
};
static constexpr int NCASES = (int)(sizeof CASES / sizeof CASES[0]);

typedef enum Kind { K_I8, K_U8, K_I16, K_I32, K_I64, K_F32, K_F64, K_NEST } Kind;

typedef struct Field {
    Kind kind;
    int nest;  /* case index for K_NEST */
    int arr;   /* array length, 0 for scalar */
} Field;

typedef struct Spec {
    Field f[8];
    int nf;
} Spec;

static Spec SPECS[64];

static const char *ctype_of(Kind k) {
    switch (k) {
        case K_I8:  return "int8_t";
        case K_U8:  return "uint8_t";
        case K_I16: return "int16_t";
        case K_I32: return "int32_t";
        case K_I64: return "int64_t";
        case K_F32: return "float";
        case K_F64: return "double";
        default:    return "?";
    }
}

static void parse_specs(void) {
    for (int c = 0; c < NCASES; ++c) {
        char tmp[256];
        snprintf(tmp, sizeof tmp, "%s", CASES[c]);
        Spec *s = &SPECS[c];
        for (char *tok = strtok(tmp, " "); tok != nullptr; tok = strtok(nullptr, " ")) {
            Field fd = {};
            char *br = strchr(tok, '[');
            if (br != nullptr) {
                fd.arr = atoi(br + 1);
                *br = '\0';
            }
            if (tok[0] == 'S') { fd.kind = K_NEST; fd.nest = atoi(tok + 1); }
            else if (strcmp(tok, "i8") == 0)  fd.kind = K_I8;
            else if (strcmp(tok, "u8") == 0)  fd.kind = K_U8;
            else if (strcmp(tok, "i16") == 0) fd.kind = K_I16;
            else if (strcmp(tok, "i32") == 0) fd.kind = K_I32;
            else if (strcmp(tok, "i64") == 0) fd.kind = K_I64;
            else if (strcmp(tok, "f32") == 0) fd.kind = K_F32;
            else if (strcmp(tok, "f64") == 0) fd.kind = K_F64;
            else { fprintf(stderr, "bad case token %s\n", tok); exit(1); }
            s->f[s->nf++] = fd;
        }
    }
}

/* Deterministic, exactly representable literal for leaf L of case K. */
static void leaf_literal(Kind k, int K, int L, char *out, size_t n) {
    int base = ((K * 37 + L * 11 + 5) % 97) - 48;
    switch (k) {
        case K_I8:  snprintf(out, n, "(int8_t)(%d)", base); break;
        case K_U8:  snprintf(out, n, "(uint8_t)(%d)", base + 48); break;
        case K_I16: snprintf(out, n, "(int16_t)(%d)", base * 300); break;
        case K_I32: snprintf(out, n, "(int32_t)(%lld)", (long long)base * 40000003LL); break;
        case K_I64: snprintf(out, n, "(int64_t)(%lld)", (long long)base * 100000000003LL); break;
        case K_F32: snprintf(out, n, "(float)(%.2f)", base / 4.0); break;
        case K_F64: snprintf(out, n, "(double)(%.3f)", 1000.0 + base / 8.0); break;
        default: out[0] = '\0'; break;
    }
}

typedef void (*LeafFn)(Buf *b, const char *path, Kind k, const char *lit, int idx, void *ctx);

static void walk_leaves(int c, const char *prefix, int K, int *L, Buf *b, LeafFn fn, void *ctx) {
    const Spec *s = &SPECS[c];
    for (int j = 0; j < s->nf; ++j) {
        const Field *fd = &s->f[j];
        int count = fd->arr > 0 ? fd->arr : 1;
        for (int e = 0; e < count; ++e) {
            char path[256];
            if (fd->arr > 0) snprintf(path, sizeof path, "%sf%d[%d]", prefix, j, e);
            else snprintf(path, sizeof path, "%sf%d", prefix, j);
            if (fd->kind == K_NEST) {
                char np[260];
                snprintf(np, sizeof np, "%s.", path);
                walk_leaves(fd->nest, np, K, L, b, fn, ctx);
            } else {
                char lit[96];
                leaf_literal(fd->kind, K, *L, lit, sizeof lit);
                fn(b, path, fd->kind, lit, *L, ctx);
                (*L)++;
            }
        }
    }
}

static void emit_struct_def(Buf *b, int c) {
    bp(b, "struct S_%d {", c);
    const Spec *s = &SPECS[c];
    for (int j = 0; j < s->nf; ++j) {
        const Field *fd = &s->f[j];
        if (fd->kind == K_NEST) bp(b, " struct S_%d f%d", fd->nest, j);
        else bp(b, " %s f%d", ctype_of(fd->kind), j);
        if (fd->arr > 0) bp(b, "[%d]", fd->arr);
        bp(b, ";");
    }
    bp(b, " };\n");
}

static void leaf_assign(Buf *b, const char *path, Kind k, const char *lit, int idx, void *ctx) {
    (void)k; (void)idx; (void)ctx;
    bp(b, "    v.%s = %s;\n", path, lit);
}

static void leaf_check(Buf *b, const char *path, Kind k, const char *lit, int idx, void *ctx) {
    (void)k; (void)ctx;
    bp(b, "    if (v.%s != %s) return %d;\n", path, lit, idx + 1);
}

static const char MIX_PARAMS_FMT[] =
    "int64_t a0, double d0, struct S_%d v, int32_t a1, float f1, struct S_%d w, double d2, "
    "int64_t a3, int64_t a4, int64_t a5, int64_t a6, double d3, double d4, double d5, double d6, double d7, "
    "struct S_%d z";

static void emit_mix_body(Buf *b, const char *check_fn, int c) {
    bp(b, "    if (a0 != 1111111111111) return 101;\n");
    bp(b, "    if (d0 != 0.5) return 102;\n");
    bp(b, "    if (a1 != -7) return 103;\n");
    bp(b, "    if (f1 != 2.25) return 104;\n");
    bp(b, "    if (d2 != 3.75) return 105;\n");
    bp(b, "    if (a3 != 3) return 106;\n    if (a4 != 4) return 106;\n    if (a5 != 5) return 106;\n    if (a6 != 6) return 106;\n");
    bp(b, "    if (d3 != 10.5) return 107;\n    if (d4 != 11.5) return 107;\n    if (d5 != 12.5) return 107;\n");
    bp(b, "    if (d6 != 13.5) return 107;\n    if (d7 != 14.5) return 107;\n");
    bp(b, "    int64_t r = %s_%d(v);\n    if (r != 0) return 200 + r;\n", check_fn, c);
    bp(b, "    r = %s_%d(w);\n    if (r != 0) return 300 + r;\n", check_fn, c);
    bp(b, "    r = %s_%d(z);\n    if (r != 0) return 400 + r;\n", check_fn, c);
    bp(b, "    return 0;\n");
}

static void gen_c_side(Buf *b) {
    bp(b, "/* Generated by tests/run_m5a_abi_tests.c: host C side of the M5a ABI matrix */\n");
    bp(b, "#include <stdint.h>\n");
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
        int L = 0;
        bp(b, "struct S_%d c_make_%d(void) {\n    struct S_%d v = {};\n", c, c, c);
        walk_leaves(c, "", c, &L, b, leaf_assign, nullptr);
        bp(b, "    return v;\n}\n");
        L = 0;
        bp(b, "int64_t c_check_%d(struct S_%d v) {\n", c, c);
        walk_leaves(c, "", c, &L, b, leaf_check, nullptr);
        bp(b, "    return 0;\n}\n");
        bp(b, "int64_t c_mix_%d(", c);
        bp(b, MIX_PARAMS_FMT, c, c, c);
        bp(b, ") {\n");
        emit_mix_body(b, "c_check", c);
        bp(b, "}\n");
        bp(b, "extern NATIVE struct S_%d n_make_%d(void);\n", c, c);
        bp(b, "extern NATIVE int64_t n_take_%d(struct S_%d v);\n", c, c);
        bp(b, "extern NATIVE int64_t n_mix_%d(", c);
        bp(b, MIX_PARAMS_FMT, c, c, c);
        bp(b, ");\n");
        bp(b, "int64_t c_callback_%d(void) {\n", c);
        bp(b, "    if (n_take_%d(c_make_%d()) != 0) return 1;\n", c, c);
        bp(b, "    if (c_check_%d(n_make_%d()) != 0) return 2;\n", c, c);
        bp(b, "    if (n_mix_%d(1111111111111, 0.5, c_make_%d(), -7, 2.25f, c_make_%d(), 3.75, 3, 4, 5, 6, "
              "10.5, 11.5, 12.5, 13.5, 14.5, c_make_%d()) != 0) return 3;\n", c, c, c, c);
        bp(b, "    return 0;\n}\n\n");
    }
}

static void gen_sc_side(Buf *b) {
    bp(b, "/* Generated by tests/run_m5a_abi_tests.c: native Safe C23 side of the M5a ABI matrix */\n");
    bp(b, "#include <stdint.h>\n\n");
    for (int c = 0; c < NCASES; ++c) emit_struct_def(b, c);
    bp(b, "\n");
    for (int c = 0; c < NCASES; ++c) {
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern struct S_%d c_make_%d(void);\n", c, c);
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern int64_t c_check_%d(struct S_%d v);\n", c, c);
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern int64_t c_mix_%d(", c);
        bp(b, MIX_PARAMS_FMT, c, c, c);
        bp(b, ");\n");
        bp(b, "[[sc::ffi_contract(\"reviewed: generated in lockstep with the C side\")]] extern int64_t c_callback_%d(void);\n", c);
        int L = 0;
        bp(b, "struct S_%d n_make_%d(void) {\n    struct S_%d v = {};\n", c, c, c);
        walk_leaves(c, "", c, &L, b, leaf_assign, nullptr);
        bp(b, "    return v;\n}\n");
        L = 0;
        bp(b, "int64_t n_check_%d(struct S_%d v) {\n", c, c);
        walk_leaves(c, "", c, &L, b, leaf_check, nullptr);
        bp(b, "    return 0;\n}\n");
        bp(b, "int64_t n_take_%d(struct S_%d v) {\n    return n_check_%d(v);\n}\n", c, c, c);
        bp(b, "int64_t n_mix_%d(", c);
        bp(b, MIX_PARAMS_FMT, c, c, c);
        bp(b, ") {\n");
        emit_mix_body(b, "n_check", c);
        bp(b, "}\n\n");
    }
    bp(b, "int main(void) {\n");
    for (int c = 0; c < NCASES; ++c) {
        int code = 1 + c * 6;
        bp(b, "    if (c_check_%d(n_make_%d()) != 0) return %d;\n", c, c, code + 0);
        bp(b, "    if (n_check_%d(c_make_%d()) != 0) return %d;\n", c, c, code + 1);
        bp(b, "    if (c_mix_%d(1111111111111, 0.5, n_make_%d(), -7, 2.25, n_make_%d(), 3.75, 3, 4, 5, 6, "
              "10.5, 11.5, 12.5, 13.5, 14.5, n_make_%d()) != 0) return %d;\n", c, c, c, c, code + 2);
        bp(b, "    if (c_callback_%d() != 0) return %d;\n", c, code + 3);
        bp(b, "    {\n        int64_t (*fp)(struct S_%d) = c_check_%d;\n", c, c);
        bp(b, "        if (fp(n_make_%d()) != 0) return %d;\n    }\n", c, code + 4);
    }
    bp(b, "    return %d;\n}\n", SUCCESS_CODE);
}

/* ---------------------------------------------------------------------------
 * Build + run matrix
 * ------------------------------------------------------------------------- */

static int g_fail = 0;

static void report_exit(const char *label, int code) {
    if (code == SUCCESS_CODE) {
        printf("PASS [M5a ABI] %-44s all %d cases x 5 directions (exit=%d)\n", label, NCASES, code);
        return;
    }
    g_fail++;
    if (code >= 1 && code < SUCCESS_CODE) {
        int c = (code - 1) / 6, step = (code - 1) % 6 + 1;
        static const char *const STEPS[] = { "", "native->C arg", "C->native return", "17-arg mixed spill",
                                             "C->native callback", "native indirect call", "?" };
        fprintf(stderr, "FAIL [M5a ABI] %s: case %d {%s} step %d (%s)\n", label, c,
                c < NCASES ? CASES[c] : "?", step, STEPS[step]);
    } else {
        fprintf(stderr, "FAIL [M5a ABI] %s: abnormal exit %d\n", label, code);
    }
}

static bool run_or_fail(const char *label, const char *const argv[]) {
    ScProcResult r = run_cmd(argv);
    if (r.exit_code != 0) {
        fprintf(stderr, "FAIL [M5a ABI] %s:\n%s%s\n", label, r.stdout_buf, r.stderr_buf);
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
    if (r.exit_code != SUCCESS_CODE && r.stderr_buf[0] != '\0') fprintf(stderr, "%s\n", r.stderr_buf);
    sc_proc_free(&r);
}

int main(void) {
    (void)mkdir("build", 0755);
    (void)mkdir(OUT_DIR, 0755);
    parse_specs();

    Buf cb = {}, sb = {};
    gen_c_side(&cb);
    gen_sc_side(&sb);
    write_buf("build/m5a_abi/abi_cases.c", &cb);
    write_buf("build/m5a_abi/abi_cases.sc", &sb);
    free(cb.p);
    free(sb.p);
    printf("INFO [M5a ABI] generated %d aggregate shapes (1..64 bytes) into %s/abi_cases.{c,sc}\n", NCASES, OUT_DIR);

    const char *src_sc = "build/m5a_abi/abi_cases.sc";
    const char *src_c = "build/m5a_abi/abi_cases.c";
    size_t nelf = sizeof CFLAGS_ELF / sizeof CFLAGS_ELF[0];
    size_t nwin = sizeof CFLAGS_WIN / sizeof CFLAGS_WIN[0];

    /* 1. x86_64-linux-gnu vs Clang */
    if (compile_host("clang x86_64-linux-gnu object", "clang", "--target=x86_64-linux-gnu", CFLAGS_ELF, nelf,
                     src_c, "build/m5a_abi/c_x64.o") &&
        native_build("native x86_64-linux-gnu build (clang obj)", "--target=x86_64-linux-gnu",
                     "--link-obj=build/m5a_abi/c_x64.o", "build/m5a_abi/abi_x64", src_sc)) {
        const char *a[] = { "build/m5a_abi/abi_x64", nullptr };
        run_and_report("SysV AMD64 native <-> Clang (Linux)", a);
    }

    /* 2. x86_64-linux-gnu vs GCC */
    if (has_tool("gcc")) {
        if (compile_host("gcc x86_64-linux-gnu object", "gcc", nullptr, CFLAGS_ELF, nelf,
                         src_c, "build/m5a_abi/c_x64_gcc.o") &&
            native_build("native x86_64-linux-gnu build (gcc obj)", "--target=x86_64-linux-gnu",
                         "--link-obj=build/m5a_abi/c_x64_gcc.o", "build/m5a_abi/abi_x64_gcc", src_sc)) {
            const char *a[] = { "build/m5a_abi/abi_x64_gcc", nullptr };
            run_and_report("SysV AMD64 native <-> GCC (Linux)", a);
        }
    } else {
        printf("SKIP [M5a ABI] gcc not found\n");
    }

    /* 3. aarch64-linux-gnu vs Clang under qemu-aarch64 */
    if (compile_host("clang aarch64-linux-gnu object", "clang", "--target=aarch64-linux-gnu", CFLAGS_ELF, nelf,
                     src_c, "build/m5a_abi/c_a64.o") &&
        native_build("native aarch64-linux-gnu build", "--target=aarch64-linux-gnu",
                     "--link-obj=build/m5a_abi/c_a64.o", "build/m5a_abi/abi_a64", src_sc)) {
        if (has_tool("qemu-aarch64")) {
            const char *a[] = { "qemu-aarch64", "build/m5a_abi/abi_a64", nullptr };
            run_and_report("AAPCS64 native <-> Clang (qemu-aarch64)", a);
        } else {
            printf("SKIP [M5a ABI] qemu-aarch64 not found (AArch64 build verified only)\n");
        }
    }

    /* 4. x86_64-windows-msvc vs Clang under wine (sandboxed with firejail when present) */
    if (compile_host("clang x86_64-windows-msvc object", "clang", "--target=x86_64-windows-msvc", CFLAGS_WIN, nwin,
                     src_c, "build/m5a_abi/c_win.obj") &&
        native_build("native x86_64-windows-msvc build", "--target=x86_64-windows-msvc",
                     "--link-obj=build/m5a_abi/c_win.obj", "build/m5a_abi/abi_win.exe", src_sc)) {
        const char *wine = file_exists("/usr/bin/wine") ? "/usr/bin/wine" : (has_tool("wine") ? "wine" : nullptr);
        if (wine == nullptr) {
            printf("SKIP [M5a ABI] wine not found (PE32+ build verified only)\n");
        } else if (has_tool("firejail") && strcmp(wine, "/usr/bin/wine") == 0) {
            const char *a[] = { "env", "WINEDEBUG=-all", "firejail", "--quiet", "--deterministic-exit-code",
                                wine, "build/m5a_abi/abi_win.exe", nullptr };
            run_and_report("Win64 native <-> Clang (wine, firejail)", a);
        } else {
            const char *a[] = { "env", "WINEDEBUG=-all", wine, "build/m5a_abi/abi_win.exe", nullptr };
            run_and_report("Win64 native <-> Clang (wine)", a);
        }
    }

    /* 5. --verify-filc: Backend A C23 + the same C side, both compiled by filcc */
    {
        const char *b[] = { SC_BIN, "verify-filc", "--link-obj=build/m5a_abi/abi_cases.c",
                            "-o", "build/m5a_abi/abi_filc", src_sc, nullptr };
        if (run_or_fail("verify-filc build", b)) {
            const char *a[] = { "build/m5a_abi/abi_filc", nullptr };
            run_and_report("Backend A --verify-filc oracle (Fil-C)", a);
        }
    }

    if (g_fail != 0) {
        fprintf(stderr, "M5a ABI MATRIX: %d FAILURE(S)\n", g_fail);
        return 1;
    }
    puts("ALL M5a FULL STRUCT-BY-VALUE C-ABI DIFFERENTIAL TESTS PASSED (Fil-C C23 runner)!");
    return 0;
}
