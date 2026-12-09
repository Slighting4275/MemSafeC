/*
 * M5d real-world stress gate (pure ISO C23, built with Fil-C).
 *
 * 1. Stress suite: the tests/stress modules form one multi-file Safe C23 program
 *    (byte codecs over slices, 48-byte structs by value, bitfield headers, an
 *    arena-allocated tree, a tagged-union VM and FFI calls through reviewed
 *    contracts). Its output must equal tests/stress/expected.txt on:
 *      - Backend A (cc), linking ffi_impl.c,
 *      - native x86-64 and native AArch64 (qemu-aarch64), each linking a
 *        Clang ELF64 object of ffi_impl.c,
 *      - native PE32+ under wine (firejail), linking a Clang COFF object,
 *      - --verify-filc with ffi_impl.c, and native x86-64 with ffi_stub.sc (the Safe C
 *        stand-in for the C side).
 * 2. Mach-O: aarch64-macos and x86_64-macos images of the suite (with the
 *    stub: --link-obj does not read Mach-O objects) must carry a valid
 *    LC_CODE_SIGNATURE whose every page hash re-verifies.
 * 3. Regression probes: tests/stress/regress.sc pins the native bugs the
 *    suite found (u64 <-> double at 2^63, array decay, compound-literal
 *    rvalues, growing arenas, PE argc) to tests/stress/regress.expected on
 *    five backends.
 * 4. Static verdicts for the M5d front-end rules (write targets, auto
 *    declarators, same-scope redeclaration), rejected and accepted forms.
 *
 * Wall time of each run is printed as INFO; it does not gate.
 */
#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "backend/sha256.h"

static constexpr char SC_BIN[] = "./build/safec23";
static constexpr char WORK[] = "build/m5d_gate";
static constexpr char SD[] = "tests/stress";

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

static ScProcResult run_cmd_with_limit(const char *const argv[], rlim_t address_limit) {
    char tmpl_out[] = "/tmp/sc_m5d_outXXXXXX";
    char tmpl_err[] = "/tmp/sc_m5d_errXXXXXX";
    int fo = mkstemp(tmpl_out);
    int fe = mkstemp(tmpl_err);
    if (fo < 0 || fe < 0) exit(1);
    unlink(tmpl_out);
    unlink(tmpl_err);
    pid_t pid = fork();
    if (pid < 0) exit(1);
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            close(devnull);
        }
        dup2(fo, STDOUT_FILENO);
        dup2(fe, STDERR_FILENO);
        close(fo);
        close(fe);
        if (address_limit != 0) {
            struct rlimit limit = { .rlim_cur = address_limit, .rlim_max = address_limit };
            if (setrlimit(RLIMIT_AS, &limit) != 0) {
                perror("setrlimit(RLIMIT_AS)");
                _exit(126);
            }
        }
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

static ScProcResult run_cmd(const char *const argv[]) {
    return run_cmd_with_limit(argv, 0);
}

static bool has_tool(const char *tool) {
    const char *argv[] = { "which", tool, nullptr };
    ScProcResult r = run_cmd(argv);
    bool ok = (r.exit_code == 0);
    sc_proc_free(&r);
    return ok;
}

static char *read_file(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "FAIL: cannot read %s\n", path);
        exit(1);
    }
    char *s = read_all_fd(fd);
    close(fd);
    return s;
}

static double now_ms(void) {
    struct timespec ts = {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int g_failures = 0;

static void fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("FAIL ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    ++g_failures;
}

/* Runs argv (a build command); on failure records it with the compiler's stderr. */
static bool step(const char *what, const char *const argv[]) {
    ScProcResult r = run_cmd(argv);
    bool ok = r.exit_code == 0;
    if (!ok) fail("[M5d] %s exited %d:\n%s", what, r.exit_code, r.stderr_buf);
    sc_proc_free(&r);
    return ok;
}

/* Runs a built program and compares its stdout with `want`. */
static bool check_run(const char *label, const char *const argv[], const char *want) {
    double t0 = now_ms();
    ScProcResult r = run_cmd(argv);
    double ms = now_ms() - t0;
    bool ok = r.exit_code == 0 && strcmp(r.stdout_buf, want) == 0;
    if (ok) {
        printf("INFO [M5d] %-34s %9.1f ms\n", label, ms);
    } else {
        fail("[M5d] %s: exit %d, output differs from golden:\n--- got ---\n%s--- want ---\n%s",
             label, r.exit_code, r.stdout_buf, want);
    }
    sc_proc_free(&r);
    return ok;
}

/* ------------------------------------------------------------------------ */
/* Mach-O LC_CODE_SIGNATURE verification (same checks as the M4 gate)        */
/* ------------------------------------------------------------------------ */

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static const char *const MISSING_CODE_SLOTS = "CodeDirectory slots do not cover the signed code range";

static const char *macho_code_directory_error(const uint8_t *data, uint32_t code_size,
                                             const uint8_t *cd, uint32_t cd_capacity,
                                             uint32_t page_size, uint32_t *pages_out) {
    if (cd_capacity < 40) return "truncated CS_CodeDirectory";
    uint32_t cd_size = rd_be32(cd + 4);
    uint32_t hash_off = rd_be32(cd + 16);
    uint32_t slots = rd_be32(cd + 28);
    if (rd_be32(cd) != 0xFADE0C02U || (rd_be32(cd + 12) & 0x20002U) != 0x20002U ||
        cd_size < 40 || cd_size > cd_capacity || cd[36] != 32 || cd[37] != 2 ||
        cd[39] >= 32 || (1U << cd[39]) != page_size || rd_be32(cd + 32) != code_size) {
        return "invalid CS_CodeDirectory metadata";
    }
    uint32_t required_slots = code_size / page_size + (code_size % page_size != 0);
    if (slots != required_slots) return MISSING_CODE_SLOTS;
    if (hash_off < 40 || hash_off > cd_size || slots > (cd_size - hash_off) / 32) {
        return "truncated CodeDirectory hash table";
    }
    for (uint32_t slot = 0; slot < slots; ++slot) {
        size_t p_start = (size_t)slot * page_size;
        size_t left = code_size - p_start;
        size_t chunk = left < page_size ? left : page_size;
        uint8_t h[32] = {};
        sc_sha256(data + p_start, chunk, h);
        if (memcmp(h, cd + hash_off + (size_t)slot * 32, 32) != 0) return "SHA-256 page hash mismatch";
    }
    *pages_out = slots;
    return nullptr;
}

static const char *macho_signature_error(const char *path, uint32_t page_size, uint32_t *pages_out) {
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) return "cannot open";
    fseek(fp, 0, SEEK_END);
    long sz_l = ftell(fp);
    rewind(fp);
    if (sz_l < 64) { fclose(fp); return "file too small"; }
    size_t sz = (size_t)sz_l;
    uint8_t *data = malloc(sz);
    if (data == nullptr) abort();
    bool read_ok = fread(data, 1, sz, fp) == sz;
    fclose(fp);
    const char *err = "short read";
    if (!read_ok) goto done;

    uint32_t ncmds = rd_le32(data + 16);
    uint32_t command_size = rd_le32(data + 20);
    err = "bad Mach-O header, load commands, or missing MH_PIE";
    if (rd_le32(data) != 0xFEEDFACFU || (rd_le32(data + 24) & 0x00200000U) == 0 ||
        command_size > sz - 32) goto done;

    uint32_t sig_off = 0, sig_sz = 0;
    size_t off = 32;
    size_t commands_end = off + command_size;
    for (uint32_t i = 0; i < ncmds; ++i) {
        if (commands_end - off < 8) goto done;
        uint32_t cmd = rd_le32(data + off);
        uint32_t cmdsize = rd_le32(data + off + 4);
        if (cmdsize < 8 || cmdsize > commands_end - off) goto done;
        if (cmd == 0x1DU) {
            if (cmdsize < 16 || sig_off != 0) goto done;
            sig_off = rd_le32(data + off + 8);
            sig_sz = rd_le32(data + off + 12);
        }
        off += cmdsize;
    }
    if (off != commands_end) goto done;

    err = "missing or out-of-range LC_CODE_SIGNATURE";
    if (sig_off < commands_end || sig_off > sz || sig_sz < 20 || sig_sz > sz - sig_off) goto done;
    const uint8_t *signature = data + sig_off;
    err = "invalid CS_SuperBlob";
    if (rd_be32(signature) != 0xFADE0CC0U || rd_be32(signature + 4) != sig_sz ||
        rd_be32(signature + 8) != 1 || rd_be32(signature + 12) != 0) goto done;
    uint32_t cd_off = rd_be32(signature + 16);
    if (cd_off < 20 || cd_off > sig_sz - 20) goto done;

    uint8_t *cd = data + sig_off + cd_off;
    err = macho_code_directory_error(data, sig_off, cd, sig_sz - cd_off, page_size, pages_out);
    if (err == nullptr) {
        /* Regression: removing the slots must fail even when all other
         * metadata is valid. Only the in-memory test copy is changed. */
        memset(cd + 28, 0, 4);
        uint32_t ignored = 0;
        if (macho_code_directory_error(data, sig_off, cd, sig_sz - cd_off, page_size, &ignored) !=
            MISSING_CODE_SLOTS) {
            err = "signature validator accepted missing hash slots";
        }
    }
done:
    free(data);
    return err;
}

/* ------------------------------------------------------------------------ */
/* 4. Front-end verdicts added in M5d (write targets, auto, redeclaration)   */
/* ------------------------------------------------------------------------ */

#define HDR "#include <stdint.h>\n#include <stddef.h>\n"
#define CB_T "struct CB { [[sc::counted_by(len)]] const int *ptr; size_t len; };\n"
#define TU_T "enum K : uint8_t { KA = 0, KB = 1 };\n[[sc::tagged_by(t)]] struct V { enum K t; union { [[sc::when(KA)]] int i; [[sc::when(KB)]] double d; }; };\n"

typedef struct Verdict {
    const char *name;
    const char *want; /* diagnostic code, or nullptr when the program must compile */
    const char *src;
} Verdict;

static const Verdict VERDICTS[] = {
    { "slice .len += (spatial hole)", "SC0230", HDR "int main(void) { int a[4] = {}; int[_Slice] s = a[0..4]; s.len += 1000; return s[600]; }\n" },
    { "slice .len -- ",               "SC0230", HDR "int main(void) { int a[4] = {}; int[_Slice] s = a[0..4]; s.len--; return 0; }\n" },
    { "counted_by len +=",            "SC0503", HDR CB_T "int main(void) { int x = 5; struct CB cb = { .ptr = &x, .len = 1 }; cb.len += 5; return 0; }\n" },
    { "counted_by len ++",            "SC0503", HDR CB_T "int main(void) { int x = 5; struct CB cb = { .ptr = &x, .len = 1 }; cb.len++; return 0; }\n" },
    { "tagged-union tag ++",          "SC0502", HDR TU_T "int main(void) { struct V v = { .t = KA, .i = 1 }; v.t++; return 0; }\n" },
    { "tagged-union tag |=",          "SC0502", HDR TU_T "int main(void) { struct V v = { .t = KA, .i = 1 }; v.t |= KB; return 0; }\n" },
    { "compound assign to rvalue",    "SC0229", HDR "int main(void) { int a = 1; int b = 2; (a && b) -= 3; return a; }\n" },
    { "assign to rvalue",             "SC0229", HDR "int main(void) { int a = 1; int b = 2; (a + b) = 3; return a; }\n" },
    { "increment a literal",          "SC0229", HDR "int main(void) { 3++; return 0; }\n" },
    { "assign to a call result",      "SC0229", HDR "int f(void) { return 1; }\nint main(void) { f() = 2; return 0; }\n" },
    { "compound assign to const",     "SC0229", HDR "int main(void) { const int c = 1; c += 1; return c; }\n" },
    { "write through const slice",    "SC0229", HDR "int main(void) { int a[3] = {}; const int[_Slice] s = a[0..3]; s[0] = 1; return 0; }\n" },
    { "redeclaration in one scope",   "SC0227", HDR "int main(void) { int x = 1; int x = 2; return x; }\n" },
    { "auto array declarator",        "SC0228", HDR "int main(void) { auto a[2] = { 1, 2 }; return 0; }\n" },
    { "address of an rvalue",         "SC0229", HDR "int main(void) { int *p = &1; return *p; }\n" },
    { "call a non-function",          "SC0231", HDR "struct P { int x; };\nint main(void) { struct P p = {}; return p.x(3); }\n" },
    { "return; in an int function",   "SC0232", HDR "int main(void) { return; }\n" },
    { "return a struct from int",     "SC0232", HDR "struct P { int x; };\nint main(void) { struct P p = {}; return p; }\n" },
    { "return a value from void",     "SC0232", HDR "void f(void) { return 1; }\nint main(void) { f(); return 0; }\n" },
    { "ok: converting/void/nullable returns", nullptr, HDR "static uint8_t g(void) { return 300 - 45; }\nstatic void h(void) { return; }\nint *_Nullable n(void) { return nullptr; }\nint main(void) { h(); return g() - 255 + (n() == nullptr ? 0 : 1); }\n" },
    { "ok: re-slice const-elem slice", nullptr, HDR "int main(void) { int a[4] = {}; const int[_Slice] s = a[0..2]; s = a[1..4]; return (int)s.len - 3; }\n" },
    { "ok: element/field/deref writes", nullptr, HDR "struct Q { int x; };\nint main(void) { int a[4] = {}; int[_Slice] s = a[0..4]; s[1] = 3; a[2] += 1; struct Q q = {}; q.x++; int *p = &a[0]; *p = 2; const char *m = \"a\"; m = \"b\"; (void)m; return 0; }\n" },
    { "ok: shadowing in inner blocks", nullptr, HDR "int f(int x) { { int x = 2; return x; } }\nint main(void) { int y = 1; { int y = 3; (void)y; } return f(y) - 2; }\n" },
    { "ok: whole tagged-union assign", nullptr, HDR TU_T "int main(void) { struct V v = { .t = KA, .i = 1 }; v = (struct V){ .t = KB, .d = 2.0 }; return 0; }\n" },
    { "array initializer exceeds local length", "SC0234", "int main(void) { int a[1] = { 1, 2 }; return 0; }\n" },
    { "array initializer exceeds global length", "SC0234", "const int a[1] = { 1, 2 };\nint main(void) { return 0; }\n" },
    { "nested array initializer exceeds field length", "SC0234",
      "struct P { int other; int a[1]; };\nint main(void) { struct P p = { .a = { 1, 2 } }; return 0; }\n" },
    { "array compound literal exceeds length", "SC0234", "int main(void) { return ((int[1]){ 1, 2 })[0]; }\n" },
    { "multidimensional initializer exceeds outer length", "SC0234",
      "int main(void) { int a[1][3] = { { 1 }, { 2 } }; return 0; }\n" },
    { "flat initializer exceeds the combined array extent", "SC0234",
      "int main(void) { int a[1][2] = { 1, 2, 3 }; return 0; }\n" },
    { "typed compound literal mismatches return type", "SC0232",
      "struct P { int value; };\nint f(void) { return (struct P){ .value = 1 }; }\n" },
    { "const compound literal is read-only", "SC0229", "int main(void) { (const int){ 1 } = 2; return 0; }\n" },
    { "member of a struct result is an rvalue", "SC0229",
      "struct P { int value; };\nstruct P f(void) { return (struct P){ .value = 1 }; }\n"
      "int main(void) { f().value = 2; return 0; }\n" },
    { "a dynamic bound must fit the destination extent", "SC0225",
      HDR "void f(size_t n) { uint8_t a[8] = {}; if (n < 16) sc_memset(a, 1, n); }\n" },
    { "a signed slice index still requires an unsigned value", "SC0602",
      "int f(const int[_Slice] s, int i) { if (i < s.len) return s[i]; return 0; }\n" },
    { "goto cannot enter a sibling arena", "SC0221",
      "int main(void) { arena A { goto target; } arena B { target: return 0; } return 1; }\n" },
    { "arena borrow ends on break", "SC0403",
      "int main(void) { int local = 0; int *p = &local; do { arena A { p = arena_alloc(A, int); "
      "break; } } while (false); return *p; }\n" },
    { "arena borrow ends on outward goto", "SC0403",
      "int main(void) { int local = 0; int *p = &local; arena A { p = arena_alloc(A, int); "
      "goto done; } done: return *p; }\n" },
};

static void run_verdicts(void) {
    size_t pass = 0, n = sizeof VERDICTS / sizeof VERDICTS[0];
    for (size_t i = 0; i < n; ++i) {
        char src[128], exe[128];
        snprintf(src, sizeof src, "%s/verdict_%zu.sc", WORK, i);
        snprintf(exe, sizeof exe, "%s/verdict_%zu", WORK, i);
        FILE *f = fopen(src, "wb");
        if (f == nullptr) exit(1);
        fputs(VERDICTS[i].src, f);
        fclose(f);
        const char *build[] = { SC_BIN, "build", "--backend=native", "-o", exe, src, nullptr };
        const char *check[] = { SC_BIN, "check", src, nullptr };
        ScProcResult r = run_cmd(VERDICTS[i].want == nullptr ? build : check);
        bool ok = VERDICTS[i].want == nullptr ? r.exit_code == 0
                                              : r.exit_code != 0 && strstr(r.stderr_buf, VERDICTS[i].want) != nullptr;
        if (ok) {
            ++pass;
        } else {
            fail("[M5d verdict] %s: want %s, got exit %d:\n%s", VERDICTS[i].name,
                 VERDICTS[i].want != nullptr ? VERDICTS[i].want : "acceptance", r.exit_code, r.stderr_buf);
        }
        sc_proc_free(&r);
    }
    if (pass == n) {
        printf("PASS [M5d verdict] all %zu front-end cases\n", n);
    }
}

static void run_arena_exit_probe(void) {
    const char *exe = "build/m5d_gate/arena_exits";
    const char *build[] = { SC_BIN, "build", "--backend=native", "-o", exe, "tests/stress/arena_exits.sc", nullptr };
    if (!step("build arena-exit probe", build)) return;
    const char *run[] = { exe, nullptr };
    /* Repeated exits would retain more than 64 MiB even if only one
     * chunk per iteration escaped the cleanup. */
    ScProcResult r = run_cmd_with_limit(run, 64 * 1024 * 1024);
    if (r.exit_code != 0) {
        fail("[M5d arena exits] expected exit 0, got %d:\n%s", r.exit_code, r.stderr_buf);
    } else {
        puts("PASS [M5d arena exits] multi-chunk return, goto, break and continue under a 64 MiB limit");
    }
    sc_proc_free(&r);
}

static void run_page_free_probe(void) {
    const char *exe = "build/m5d_gate/page_free.exe";
    const char *build[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-windows-msvc",
                            "-o", exe, "tests/stress/page_free.sc", nullptr };
    if (!step("build Win64 page-free probe", build)) return;
    const char *run[] = { "timeout", "-k", "5", "120", "env", "WINEDEBUG=-all", "firejail", "--quiet",
                          "--deterministic-exit-code", "/usr/bin/wine", exe, nullptr };
    ScProcResult r = run_cmd(run);
    if (r.exit_code != 42) {
        fail("[M5d Win64 page free] expected exit 42, got %d:\n%s", r.exit_code, r.stderr_buf);
    } else {
        puts("PASS [M5d Win64 page free] Wine exit 42");
    }
    sc_proc_free(&r);
}

static void path_in(char *out, size_t cap, const char *dir, const char *name) {
    snprintf(out, cap, "%s/%s", dir, name);
}

int main(void) {
    (void)mkdir("build", 0755);
    (void)mkdir(WORK, 0755);

    static const char *const MODULES[] = {
        "s0_types.sc", "s1_codec.sc", "s2_records.sc", "s3_arena.sc", "s4_vm.sc", "s5_ffi.sc", "main.sc",
    };
    static constexpr size_t N_MOD = sizeof MODULES / sizeof MODULES[0];
    char mod_path[N_MOD][128];
    for (size_t i = 0; i < N_MOD; ++i) path_in(mod_path[i], sizeof mod_path[i], SD, MODULES[i]);
    char decls[128], stub[128], impl[128], golden_path[128], regress[128], regress_golden[128];
    path_in(decls, sizeof decls, SD, "ffi_decls.sc");
    path_in(stub, sizeof stub, SD, "ffi_stub.sc");
    path_in(impl, sizeof impl, SD, "ffi_impl.c");
    path_in(golden_path, sizeof golden_path, SD, "expected.txt");
    path_in(regress, sizeof regress, SD, "regress.sc");
    path_in(regress_golden, sizeof regress_golden, SD, "regress.expected");
    char *golden = read_file(golden_path);
    char *rgolden = read_file(regress_golden);

    static const char *const REQUIRED_TOOLS[] = { "cc", "clang", "qemu-aarch64", "firejail", "timeout", "env" };
    for (size_t i = 0; i < sizeof REQUIRED_TOOLS / sizeof REQUIRED_TOOLS[0]; ++i) {
        if (!has_tool(REQUIRED_TOOLS[i])) fail("[M5d tools] required tool missing: %s", REQUIRED_TOOLS[i]);
    }
    if (access("/usr/bin/wine", X_OK) != 0) fail("[M5d tools] required tool missing: /usr/bin/wine");
    if (access("/opt/fil/bin/filcc", X_OK) != 0) fail("[M5d tools] required tool missing: /opt/fil/bin/filcc");
    if (g_failures != 0) {
        free(golden);
        free(rgolden);
        return 1;
    }

    /* Foreign objects of the C side, one per target. */
    char obj_x[128], obj_a[128], obj_w[128];
    path_in(obj_x, sizeof obj_x, WORK, "ffi_x64.o");
    path_in(obj_a, sizeof obj_a, WORK, "ffi_a64.o");
    path_in(obj_w, sizeof obj_w, WORK, "ffi_win.obj");
    {
        const char *cx[] = { "clang", "--target=x86_64-linux-gnu", "-O2", "-fPIE", "-fvisibility=hidden",
                             "-ffreestanding", "-c", impl, "-o", obj_x, nullptr };
        const char *ca[] = { "clang", "--target=aarch64-linux-gnu", "-O2", "-fPIE", "-fvisibility=hidden",
                             "-ffreestanding", "-c", impl, "-o", obj_a, nullptr };
        const char *cw[] = { "clang", "--target=x86_64-pc-windows-msvc", "-O2", "-ffreestanding",
                             "-fno-stack-protector", "-c", impl, "-o", obj_w, nullptr };
        if (!step("clang x86-64 ELF object", cx) || !step("clang AArch64 ELF object", ca) ||
            !step("clang COFF object", cw)) {
            free(golden);
            free(rgolden);
            return 1;
        }
    }

    /* ---- 1. Stress suite on six configurations ---- */
    typedef struct Config {
        const char *label;
        const char *mode;    /* "build" or "verify-filc" */
        const char *backend; /* nullptr: Backend A */
        const char *target;  /* nullptr: host */
        const char *link;    /* --link-obj value, or nullptr to use the stub */
        const char *exe;
        int runner;          /* 0 direct, 1 qemu-aarch64, 2 wine */
    } Config;
    char lk_impl[160], lk_x[160], lk_a[160], lk_w[160];
    snprintf(lk_impl, sizeof lk_impl, "--link-obj=%s", impl);
    snprintf(lk_x, sizeof lk_x, "--link-obj=%s", obj_x);
    snprintf(lk_a, sizeof lk_a, "--link-obj=%s", obj_a);
    snprintf(lk_w, sizeof lk_w, "--link-obj=%s", obj_w);
    Config cfgs[] = {
        { "Backend A (cc) + ffi_impl.c",       "build",       "--backend=cc",     nullptr,                         lk_impl, "build/m5d_gate/st_cc",      0 },
        { "native x86-64 + ELF object",        "build",       "--backend=native", nullptr,                         lk_x,    "build/m5d_gate/st_x64",     0 },
        { "native AArch64 (qemu) + ELF object","build",       "--backend=native", "--target=aarch64-linux-gnu",    lk_a,    "build/m5d_gate/st_a64",     1 },
        { "native PE32+ (wine) + COFF object", "build",       "--backend=native", "--target=x86_64-windows-msvc",  lk_w,    "build/m5d_gate/st_win.exe", 2 },
        { "--verify-filc + ffi_impl.c",       "verify-filc", nullptr,            nullptr,                         lk_impl, "build/m5d_gate/st_filc",    0 },
        { "native x86-64 + ffi_stub.sc",       "build",       "--backend=native", nullptr,                         nullptr, "build/m5d_gate/st_x64s",    0 },
    };
    size_t runs = 0, pass = 0;
    for (size_t c = 0; c < sizeof cfgs / sizeof cfgs[0]; ++c) {
        const Config *cf = &cfgs[c];
        const char *argv[32];
        size_t n = 0;
        argv[n++] = SC_BIN;
        argv[n++] = cf->mode;
        if (cf->backend != nullptr) argv[n++] = cf->backend;
        if (cf->target != nullptr) argv[n++] = cf->target;
        if (cf->link != nullptr) argv[n++] = cf->link;
        argv[n++] = "-o";
        argv[n++] = cf->exe;
        argv[n++] = cf->link != nullptr ? decls : stub;
        for (size_t i = 0; i < N_MOD; ++i) argv[n++] = mod_path[i];
        argv[n] = nullptr;
        ++runs;
        if (!step(cf->label, argv)) continue;
        const char *ra[8];
        size_t m = 0;
        if (cf->runner == 1) ra[m++] = "qemu-aarch64";
        if (cf->runner == 2) {
            const char *wa[] = { "timeout", "-k", "5", "300", "env", "WINEDEBUG=-all", "firejail", "--quiet",
                                 "--deterministic-exit-code", "/usr/bin/wine", cf->exe, nullptr };
            if (check_run(cf->label, wa, golden)) ++pass;
            continue;
        }
        ra[m++] = cf->exe;
        ra[m] = nullptr;
        if (check_run(cf->label, ra, golden)) ++pass;
    }
    if (runs > 0 && pass == runs) {
        printf("PASS [M5d stress] multi-file suite (7 modules: slices, >16-byte structs, bitfields, arenas, "
               "tagged unions, FFI contracts) matches golden on %zu configurations\n", runs);
    }

    /* ---- 2. Mach-O code signatures ---- */
    static const struct { const char *triple; uint32_t page; } MACHO[] = {
        { "--target=aarch64-macos", 16384 },
        { "--target=x86_64-macos", 4096 },
    };
    size_t mpass = 0;
    for (size_t t = 0; t < sizeof MACHO / sizeof *MACHO; ++t) {
        for (unsigned debug = 0; debug < 2; ++debug) {
            char exe[128];
            snprintf(exe, sizeof exe, "%s/st_macho_%zu%s", WORK, t, debug ? "-g" : "");
            const char *argv[32];
            size_t n = 0;
            argv[n++] = SC_BIN;
            argv[n++] = "build";
            argv[n++] = "--backend=native";
            argv[n++] = MACHO[t].triple;
            if (debug) argv[n++] = "-g";
            argv[n++] = "-o";
            argv[n++] = exe;
            argv[n++] = stub;
            for (size_t i = 0; i < N_MOD; ++i) argv[n++] = mod_path[i];
            argv[n] = nullptr;
            if (!step(MACHO[t].triple, argv)) continue;
            uint32_t pages = 0;
            const char *err = macho_signature_error(exe, MACHO[t].page, &pages);
            if (err != nullptr) {
                fail("[M5d macho] %s%s: %s", MACHO[t].triple, debug ? " -g" : "", err);
            } else {
                printf("INFO [M5d macho] %s%s LC_CODE_SIGNATURE OK, %u pages of %u bytes re-hashed\n",
                       MACHO[t].triple + 9, debug ? " -g" : "", pages, MACHO[t].page);
                ++mpass;
            }
        }
    }
    if (mpass == 4) {
        puts("PASS [M5d macho] both macOS targets carry valid, re-verified signatures with and without -g");
    }

    /* ---- 3. Regression probes ---- */
    typedef struct Probe { const char *label; const char *mode; const char *backend; const char *target;
                           const char *exe; int runner; } Probe;
    Probe probes[] = {
        { "regress Backend A",       "build",       nullptr,            nullptr,                        "build/m5d_gate/rg_cc",      0 },
        { "regress native x86-64",   "build",       "--backend=native", nullptr,                        "build/m5d_gate/rg_x64",     0 },
        { "regress native AArch64",  "build",       "--backend=native", "--target=aarch64-linux-gnu",   "build/m5d_gate/rg_a64",     1 },
        { "regress native PE32+",    "build",       "--backend=native", "--target=x86_64-windows-msvc", "build/m5d_gate/rg_win.exe", 2 },
        { "regress --verify-filc",   "verify-filc", nullptr,            nullptr,                        "build/m5d_gate/rg_filc",    0 },
    };
    size_t pruns = 0, ppass = 0;
    for (size_t p = 0; p < sizeof probes / sizeof probes[0]; ++p) {
        const Probe *pr = &probes[p];
        const char *argv[12];
        size_t n = 0;
        argv[n++] = SC_BIN;
        argv[n++] = pr->mode;
        if (pr->backend != nullptr) argv[n++] = pr->backend;
        if (pr->target != nullptr) argv[n++] = pr->target;
        argv[n++] = "-o";
        argv[n++] = pr->exe;
        argv[n++] = regress;
        argv[n] = nullptr;
        ++pruns;
        if (!step(pr->label, argv)) continue;
        bool ok;
        if (pr->runner == 2) {
            const char *wa[] = { "timeout", "-k", "5", "120", "env", "WINEDEBUG=-all", "firejail", "--quiet",
                                 "--deterministic-exit-code", "/usr/bin/wine", pr->exe, nullptr };
            ok = check_run(pr->label, wa, rgolden);
        } else if (pr->runner == 1) {
            const char *qa[] = { "qemu-aarch64", pr->exe, nullptr };
            ok = check_run(pr->label, qa, rgolden);
        } else {
            const char *da[] = { pr->exe, nullptr };
            ok = check_run(pr->label, da, rgolden);
        }
        if (ok) ++ppass;
    }
    if (pruns > 0 && ppass == pruns) {
        printf("PASS [M5d regress] u64<->double at 2^63, array decay, compound-literal rvalues, growing arenas "
               "and PE argc match golden on %zu backends\n", pruns);
    }

    /* ---- 4. Front-end verdicts ---- */
    run_verdicts();
    run_arena_exit_probe();
    run_page_free_probe();

    free(golden);
    free(rgolden);
    if (g_failures > 0) {
        fprintf(stderr, "M5d stress gate: %d failure(s)\n", g_failures);
        return 1;
    }
    puts("PASS [M5d] real-world stress gate");
    return 0;
}
