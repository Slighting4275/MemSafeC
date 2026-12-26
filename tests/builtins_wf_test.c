#define _POSIX_C_SOURCE 200809L

/*
 * Cluster 2 Wave A Builtins, Checked Arithmetic, Extent & FD Concurrency Test Suite
 * (`builtins-wf-test`, MSC-023)
 *
 * Group 1: Compile-fail matrix:
 *   - ckd_add / ckd_sub / ckd_mul C23 <stdckdint.h> typing & borrow/nullability checks
 *   - Overlapping sc_memcpy array-decay & pointer aliasing forms (SC0401)
 *   - Exact call arity enforcement on builtins & user functions (SC0214)
 *   - Lexical shadowing of sc_* builtins (local fn-ptr, file-scope user fn, non-callable)
 * Group 2: 3-way differential runtime oracle (--backend=native, --backend=native
 *          --retain-bounds-checks, --backend=filcc):
 *   - ckd_add / ckd_sub / ckd_mul across int8_t..uint64_t and mixed signedness
 *   - AArch64 ckd_* cross-compile + Win64 FD slot lock-free concurrency disassembly
 *   - All 10 EXTENT builtins (exact/zero/one-past/OOB + arg evaluation order)
 * Group 3: Multi-threaded Fil-C FD slot hammer stressing concurrent
 *          sc_open_write / sc_open_read / sc_write_fd / sc_read_fd / sc_close_fd
 *          with zero UAF / null-deref / ABA and full slot reclamation.
 */

#include "safec23.h"
#include "arena.h"
#include "slice.h"
#include "str.h"
#include "sync.h"
#include "vec.h"
#include "backend/native.h"
#include "common/target.h"
#include "driver/cbackend.h"
#include "driver/frontend.h"
#include "sema/checks.h"
#include "test_process.h"

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct CheckResult {
    bool ok;
    char diag[4096];
} CheckResult;

static CheckResult check_frontend_src(const char *src) {
    CheckResult res = {};
    ScTargetInfo target = sc_target_default();
    FILE *df = tmpfile();
    REQUIRE(df != nullptr);

    ScFrontendSource s = { .path = "<builtins-wf>", .text = src, .length = strlen(src) };
    ScFrontendOptions opts = {
        .sources = &s,
        .source_count = 1,
        .target = &target,
        .diagnostics = df,
    };
    ScFrontend fe = {};
    sc_frontend_init(&fe, &opts);
    ScFrontendStage stage = sc_frontend_run(&fe, SC_STAGE_CHECKED);
    res.ok = (stage == SC_STAGE_CHECKED && !fe.failed && !sc_diag_has_errors(&fe.diag));

    REQUIRE(fflush(df) == 0 && fseek(df, 0, SEEK_SET) == 0);
    size_t dn = fread(res.diag, 1, sizeof(res.diag) - 1, df);
    res.diag[dn] = '\0';
    REQUIRE(fclose(df) == 0);
    sc_frontend_destroy(&fe);
    return res;
}

static void expect_pass(const char *label, const char *src) {
    CheckResult r = check_frontend_src(src);
    if (!r.ok) {
        fprintf(stderr, "FAIL [builtins_wf_test] expected PASS for %s:\n%s\n", label, r.diag);
        exit(1);
    }
}

static void expect_fail(const char *label, const char *src, const char *code) {
    CheckResult r = check_frontend_src(src);
    if (r.ok || strstr(r.diag, code) == nullptr) {
        fprintf(stderr, "FAIL [builtins_wf_test] expected %s for %s (ok=%d):\n%s\n",
                code, label, (int)r.ok, r.diag);
        exit(1);
    }
}

static void build_bin(const char *compiler, const char *backend, const char *extra_flag,
                      const char *out_path, const char *src_path) {
    const char *argv[12] = {};
    size_t k = 0;
    argv[k++] = compiler;
    argv[k++] = "build";
    argv[k++] = backend;
    argv[k++] = "--no-review";
    if (extra_flag != nullptr) argv[k++] = extra_flag;
    argv[k++] = "-o";
    argv[k++] = out_path;
    argv[k++] = src_path;
    argv[k] = nullptr;
    Result r = run_command_timeout(argv, 30);
    if (r.status != 0) {
        fprintf(stderr, "FAIL [builtins_wf_test] build failed (%s %s) for %s:\n%s%s\n",
                backend, extra_flag ? extra_flag : "", src_path, r.out.data, r.err.data);
        exit(1);
    }
    free_result(r);
}

static Result run_with_stdin_file(const char *prog, const char *arg1, const char *stdin_path) {
    int out_pipe[2], err_pipe[2];
    REQUIRE(pipe(out_pipe) == 0 && pipe(err_pipe) == 0);
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        if (stdin_path != nullptr) {
            int in_fd = open(stdin_path, O_RDONLY);
            if (in_fd < 0 || dup2(in_fd, STDIN_FILENO) < 0) _exit(126);
            close(in_fd);
        }
        dup2(out_pipe[1], STDOUT_FILENO);
        dup2(err_pipe[1], STDERR_FILENO);
        close(out_pipe[0]); close(out_pipe[1]);
        close(err_pipe[0]); close(err_pipe[1]);
        char *const argv[] = { (char *)prog, (char *)arg1, nullptr };
        execv(prog, argv);
        _exit(127);
    }
    close(out_pipe[1]);
    close(err_pipe[1]);

    Result r = {};
    size_t ocap = 256, ecap = 256;
    r.out.data = malloc(ocap);
    r.err.data = malloc(ecap);
    REQUIRE(r.out.data != nullptr && r.err.data != nullptr);
    ssize_t n;
    while ((n = read(out_pipe[0], r.out.data + r.out.size, ocap - r.out.size - 1)) > 0) {
        r.out.size += (size_t)n;
        if (r.out.size + 1 >= ocap) {
            ocap *= 2;
            r.out.data = realloc(r.out.data, ocap);
            REQUIRE(r.out.data != nullptr);
        }
    }
    r.out.data[r.out.size] = '\0';
    while ((n = read(err_pipe[0], r.err.data + r.err.size, ecap - r.err.size - 1)) > 0) {
        r.err.size += (size_t)n;
        if (r.err.size + 1 >= ecap) {
            ecap *= 2;
            r.err.data = realloc(r.err.data, ecap);
            REQUIRE(r.err.data != nullptr);
        }
    }
    r.err.data[r.err.size] = '\0';
    close(out_pipe[0]);
    close(err_pipe[0]);

    int status = 0;
    REQUIRE(waitpid(pid, &status, 0) == pid);
    if (WIFEXITED(status)) r.status = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) r.status = -WTERMSIG(status);
    else r.status = -1;
    return r;
}

static void write_text_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    REQUIRE(f != nullptr);
    size_t len = strlen(text);
    REQUIRE(fwrite(text, 1, len, f) == len);
    REQUIRE(fclose(f) == 0);
}

static const char *find_llvm_objdump(void) {
    static const char *const candidates[] = {
        "llvm-objdump", "/opt/fil/bin/llvm-objdump",
        "llvm-objdump-20", "llvm-objdump-19", "llvm-objdump-18",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i) {
        Result r = run_command_timeout((const char *const[]){ candidates[i], "--version", nullptr }, 10);
        bool ok = r.status == 0;
        free_result(r);
        if (ok) return candidates[i];
    }
    return "llvm-objdump";
}

/* ---------------------------------------------------------------------------
 * Group 1: Compile-Fail & Positive Matrix
 * ------------------------------------------------------------------------- */
static void test_compile_fail_matrix(const char *compiler, const char *dir) {
    /* 1a. ckd_* typing, nullability, constness, arity, and borrow exclusivity */
    expect_fail("ckd_add const result ptr",
        "#include <stdint.h>\n"
        "int main(void) { const int x = 0; return ckd_add(&x, 1, 2) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_sub const ptr var",
        "#include <stdint.h>\n"
        "int main(void) { int x = 0; const int *p = &x; return ckd_sub(p, 1, 2) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_mul nullptr result",
        "#include <stdint.h>\n"
        "int main(void) { return ckd_mul(nullptr, 2, 3) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add unnarrowed _Nullable result",
        "#include <stdint.h>\n"
        "bool f(int *_Nullable p) { return ckd_add(p, 1, 2); }\n"
        "int main(void) { return f(nullptr) ? 1 : 0; }\n",
        "SC0505");
    expect_fail("ckd_add non-pointer arg0",
        "#include <stdint.h>\n"
        "int main(void) { int x = 0; return ckd_add(x, 1, 2) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add wrong arity (2)",
        "#include <stdint.h>\n"
        "int main(void) { int x = 0; return ckd_add(&x, 1) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_sub wrong arity (4)",
        "#include <stdint.h>\n"
        "int main(void) { int x = 0; return ckd_sub(&x, 1, 2, 3) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add bool result",
        "#include <stdint.h>\n"
        "int main(void) { bool b = false; return ckd_add(&b, 1, 2) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add bool operand",
        "#include <stdint.h>\n"
        "int main(void) { int x = 0; return ckd_add(&x, true, 2) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add _BitInt result",
        "#include <stdint.h>\n"
        "int main(void) { _BitInt(16) b = 0; return ckd_add(&b, 1, 2) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_mul _BitInt operand",
        "#include <stdint.h>\n"
        "int main(void) { int x = 0; _BitInt(16) b = 2; return ckd_mul(&x, b, 3) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add enum result",
        "#include <stdint.h>\n"
        "enum Color { RED = 0, BLUE = 1 };\n"
        "int main(void) { enum Color c = RED; return ckd_add(&c, 1, 1) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_sub enum operand",
        "#include <stdint.h>\n"
        "enum Color { RED = 0, BLUE = 1 };\n"
        "int main(void) { int x = 0; enum Color c = BLUE; return ckd_sub(&x, c, 1) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add plain char result",
        "#include <stdint.h>\n"
        "int main(void) { char c = 0; return ckd_add(&c, 1, 2) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add plain char operand",
        "#include <stdint.h>\n"
        "int main(void) { int x = 0; char c = 1; return ckd_add(&x, c, 2) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add float operand",
        "#include <stdint.h>\n"
        "int main(void) { int x = 0; return ckd_add(&x, 1.5, 2) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add pointer operand",
        "#include <stdint.h>\n"
        "int main(void) { int x = 0; return ckd_add(&x, &x, 1) ? 1 : 0; }\n",
        "SC0214");
    expect_fail("ckd_add mutable borrow exclusivity",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    int x = 1;\n"
        "    const int *p = &x;\n"
        "    bool ov = ckd_add(&x, 2, 3);\n"
        "    return (ov ? 1 : 0) + *p;\n"
        "}\n",
        "SC0401");
    expect_pass("ckd_add narrowed _Nullable positive control",
        "#include <stdint.h>\n"
        "int f(int *_Nullable p) {\n"
        "    if (p != nullptr) { (void)ckd_add(p, 1, 2); return *p; }\n"
        "    return 0;\n"
        "}\n"
        "int main(void) { int x = 0; return f(&x) == 3 ? 0 : 1; }\n");

    /* 1b. Overlapping sc_memcpy array-decay & pointer aliasing forms */
    expect_fail("sc_memcpy(buf, buf, n)",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t buf[8] = {1,2,3,4,5,6,7,8};\n"
        "    sc_memcpy(buf, buf, 4u);\n"
        "    return buf[0];\n"
        "}\n",
        "SC0401");
    expect_fail("sc_memcpy(buf, &buf[1], n)",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t buf[8] = {1,2,3,4,5,6,7,8};\n"
        "    sc_memcpy(buf, &buf[1], 4u);\n"
        "    return buf[0];\n"
        "}\n",
        "SC0401");
    expect_fail("sc_memcpy(&buf[1], buf, n)",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t buf[8] = {1,2,3,4,5,6,7,8};\n"
        "    sc_memcpy(&buf[1], buf, 4u);\n"
        "    return buf[1];\n"
        "}\n",
        "SC0401");
    expect_fail("sc_memcpy(buf, &slice_of_buf[0], n)",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t buf[8] = {1,2,3,4,5,6,7,8};\n"
        "    const uint8_t[_Slice] s = buf[0..8];\n"
        "    sc_memcpy(buf, &s[0u], 4u);\n"
        "    return buf[0];\n"
        "}\n",
        "SC0401");
    expect_fail("sc_memcpy(buf, p, n) rejected (extent/borrow)",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t buf[8] = {1,2,3,4,5,6,7,8};\n"
        "    const uint8_t *p = &buf[0];\n"
        "    sc_memcpy(buf, p, 4u);\n"
        "    return buf[0];\n"
        "}\n",
        "SC0225");
    expect_fail("mut_call(buf, p, n) same-call array-decay vs ptr alias",
        "#include <stdint.h>\n"
        "static void copy_like(uint8_t *d, const uint8_t *s, size_t n) { (void)d; (void)s; (void)n; }\n"
        "int main(void) {\n"
        "    uint8_t buf[8] = {1,2,3,4,5,6,7,8};\n"
        "    const uint8_t *p = &buf[0];\n"
        "    copy_like(buf, p, 4u);\n"
        "    return buf[0];\n"
        "}\n",
        "SC0401");
    expect_fail("mut_call(p, p, n) same-call same-ptr alias",
        "#include <stdint.h>\n"
        "static void copy_like(uint8_t *d, const uint8_t *s, size_t n) { (void)d; (void)s; (void)n; }\n"
        "int main(void) {\n"
        "    uint8_t buf[8] = {1,2,3,4,5,6,7,8};\n"
        "    uint8_t *p = &buf[0];\n"
        "    copy_like(p, p, 4u);\n"
        "    return buf[0];\n"
        "}\n",
        "SC0401");
    expect_fail("mut_call(p, q, n) copied mut ptr alias",
        "#include <stdint.h>\n"
        "static void copy_like(uint8_t *d, const uint8_t *s, size_t n) { (void)d; (void)s; (void)n; }\n"
        "int main(void) {\n"
        "    uint8_t buf[8] = {1,2,3,4,5,6,7,8};\n"
        "    uint8_t *p = &buf[0];\n"
        "    uint8_t *q = p;\n"
        "    copy_like(p, q, 4u);\n"
        "    return buf[0];\n"
        "}\n",
        "SC0401");
    expect_fail("array decay to single mut param invalidates shared borrow",
        "#include <stdint.h>\n"
        "static void touch(uint8_t *p) { *p = 9u; }\n"
        "int main(void) {\n"
        "    uint8_t buf[4] = {1,2,3,4};\n"
        "    const uint8_t *r = &buf[0];\n"
        "    touch(buf);\n"
        "    return *r;\n"
        "}\n",
        "SC0401");
    expect_pass("disjoint struct array fields sc_memcpy positive control",
        "#include <stdint.h>\n"
        "struct Pair { uint8_t a[4]; uint8_t b[4]; };\n"
        "int main(void) {\n"
        "    struct Pair p = { .a = {1,2,3,4}, .b = {5,6,7,8} };\n"
        "    sc_memcpy(p.a, p.b, 4u);\n"
        "    return p.a[0] == 5u ? 0 : 1;\n"
        "}\n");

    /* 1c. Exact call arity enforcement on builtins & user functions */
    expect_fail("builtin too few args",
        "#include <stdint.h>\n"
        "int main(void) { return (int)sc_abs_i64(); }\n",
        "SC0214");
    expect_fail("builtin too many args",
        "#include <stdint.h>\n"
        "int main(void) { return (int)sc_abs_i64(1, 2); }\n",
        "SC0214");
    expect_fail("builtin write_stdout too few args",
        "#include <stdint.h>\n"
        "int main(void) { return (int)sc_write_stdout(\"hi\"); }\n",
        "SC0214");
    expect_fail("builtin write_stdout too many args",
        "#include <stdint.h>\n"
        "int main(void) { return (int)sc_write_stdout(\"hi\", 2u, 3u); }\n",
        "SC0214");
    expect_fail("user function too few args",
        "#include <stdint.h>\n"
        "static int add2(int a, int b) { return a + b; }\n"
        "int main(void) { return add2(1); }\n",
        "SC0214");
    expect_fail("user function too many args",
        "#include <stdint.h>\n"
        "static int add2(int a, int b) { return a + b; }\n"
        "int main(void) { return add2(1, 2, 3); }\n",
        "SC0214");
    expect_fail("user 0-arg function called with arg",
        "#include <stdint.h>\n"
        "static int zero(void) { return 0; }\n"
        "int main(void) { return zero(1); }\n",
        "SC0214");

    /* 1d. Lexical shadowing of sc_* builtins */
    expect_fail("local non-callable shadows sc_abs_i64",
        "#include <stdint.h>\n"
        "int main(void) { int sc_abs_i64 = 7; return sc_abs_i64(1); }\n",
        "SC0231");

    char src[256], bin_fil[256], bin_nat[256], bin_ret[256];
    snprintf(src, sizeof src, "%s/shadow_local.sc", dir);
    snprintf(bin_fil, sizeof bin_fil, "%s/shadow_local_fil", dir);
    snprintf(bin_nat, sizeof bin_nat, "%s/shadow_local_nat", dir);
    snprintf(bin_ret, sizeof bin_ret, "%s/shadow_local_ret", dir);
    write_text_file(src,
        "#include <stdint.h>\n"
        "static int64_t custom_fn(int64_t x) { return x + 100; }\n"
        "int main(void) {\n"
        "    int64_t (*sc_abs_i64)(int64_t) = custom_fn;\n"
        "    return sc_abs_i64(-5) == 95 ? 0 : 1;\n"
        "}\n");
    build_bin(compiler, "--backend=filcc", nullptr, bin_fil, src);
    build_bin(compiler, "--backend=native", nullptr, bin_nat, src);
    build_bin(compiler, "--backend=native", "--retain-bounds-checks", bin_ret, src);
    const char *bins[3] = { bin_fil, bin_nat, bin_ret };
    for (size_t i = 0; i < 3; ++i) {
        Result r = run_command_timeout((const char *const[]){ bins[i], nullptr }, 10);
        REQUIRE(r.status == 0);
        free_result(r);
    }

    /* Native file-scope user function shadowing sc_abs_i64 with a different arity */
    snprintf(src, sizeof src, "%s/shadow_file.sc", dir);
    snprintf(bin_nat, sizeof bin_nat, "%s/shadow_file_nat", dir);
    write_text_file(src,
        "#include <stdint.h>\n"
        "static int64_t sc_abs_i64(int64_t a, int64_t b) { return a * 10 + b; }\n"
        "int main(void) {\n"
        "    return sc_abs_i64(4, 2) == 42 ? 0 : 1;\n"
        "}\n");
    build_bin(compiler, "--backend=native", nullptr, bin_nat, src);
    Result sr = run_command_timeout((const char *const[]){ bin_nat, nullptr }, 10);
    REQUIRE(sr.status == 0);
    free_result(sr);

    puts("PASS [builtins-wf] compile-fail matrix (ckd_*, sc_memcpy aliasing, call arity, lexical shadowing)");
}

/* ---------------------------------------------------------------------------
 * Group 2a: 3-Way Differential Runtime Oracle for ckd_add / ckd_sub / ckd_mul
 * ------------------------------------------------------------------------- */
static void test_ckd_differential_oracle(const char *compiler, const char *dir) {
    char src[256], bin_fil[256], bin_nat[256], bin_ret[256], out_a64[256], out_win[256];
    snprintf(src, sizeof src, "%s/ckd_oracle.sc", dir);
    snprintf(bin_fil, sizeof bin_fil, "%s/ckd_oracle_fil", dir);
    snprintf(bin_nat, sizeof bin_nat, "%s/ckd_oracle_nat", dir);
    snprintf(bin_ret, sizeof bin_ret, "%s/ckd_oracle_ret", dir);
    snprintf(out_a64, sizeof out_a64, "%s/ckd_oracle_a64.elf", dir);
    snprintf(out_win, sizeof out_win, "%s/win_fd_lock.exe", dir);

    write_text_file(src,
        "#include <stdint.h>\n"
        "#define emit_s(tag, ov_expr, val_expr) do { \\\n"
        "    bool _ov = (ov_expr); int64_t _v = (int64_t)(val_expr); \\\n"
        "    sc_print(tag); sc_print(\":\"); sc_print_i64(_ov ? 1 : 0); \\\n"
        "    sc_print(\":\"); sc_print_i64(_v); sc_print(\"\\n\"); \\\n"
        "} while (0)\n"
        "#define emit_u(tag, ov_expr, val_expr) do { \\\n"
        "    bool _ov = (ov_expr); uint64_t _v = (uint64_t)(val_expr); \\\n"
        "    sc_print(tag); sc_print(\":\"); sc_print_i64(_ov ? 1 : 0); \\\n"
        "    sc_print(\":\"); sc_print_u64(_v); sc_print(\"\\n\"); \\\n"
        "} while (0)\n"
        "int main(void) {\n"
        "    /* int8_t */\n"
        "    int8_t r_i8 = 0;\n"
        "    emit_s(\"i8_add_ok\",  ckd_add(&r_i8, (int8_t)60, (int8_t)67), r_i8);\n"
        "    emit_s(\"i8_add_ov\",  ckd_add(&r_i8, (int8_t)100, (int8_t)30), r_i8);\n"
        "    emit_s(\"i8_sub_ov\",  ckd_sub(&r_i8, (int8_t)-100, (int8_t)30), r_i8);\n"
        "    emit_s(\"i8_mul_ov\",  ckd_mul(&r_i8, (int8_t)-16, (int8_t)-8), r_i8);\n"
        "    emit_s(\"i8_mul_min\", ckd_mul(&r_i8, (int8_t)-128, (int8_t)-1), r_i8);\n"
        "    emit_s(\"i8_mix_u\",   ckd_add(&r_i8, (uint8_t)200, (int8_t)-100), r_i8);\n"
        "    /* uint8_t */\n"
        "    uint8_t r_u8 = 0;\n"
        "    emit_u(\"u8_add_ok\",  ckd_add(&r_u8, (uint8_t)200, (uint8_t)55), r_u8);\n"
        "    emit_u(\"u8_add_ov\",  ckd_add(&r_u8, (uint8_t)200, (uint8_t)56), r_u8);\n"
        "    emit_u(\"u8_sub_neg\", ckd_sub(&r_u8, (uint8_t)1, (uint8_t)2), r_u8);\n"
        "    emit_u(\"u8_sub_mix\", ckd_sub(&r_u8, (int8_t)-1, (int8_t)-5), r_u8);\n"
        "    emit_u(\"u8_mul_ok\",  ckd_mul(&r_u8, (int8_t)-15, (int8_t)-17), r_u8);\n"
        "    emit_u(\"u8_mul_ov\",  ckd_mul(&r_u8, (int8_t)-16, (int8_t)-16), r_u8);\n"
        "    /* int16_t / uint16_t */\n"
        "    int16_t r_i16 = 0;\n"
        "    emit_s(\"i16_add_ov\", ckd_add(&r_i16, (int16_t)32767, (int16_t)1), r_i16);\n"
        "    emit_s(\"i16_sub_ov\", ckd_sub(&r_i16, (int16_t)-32768, (int16_t)1), r_i16);\n"
        "    emit_s(\"i16_mul_ov\", ckd_mul(&r_i16, (int16_t)-32768, (int16_t)-1), r_i16);\n"
        "    uint16_t r_u16 = 0;\n"
        "    emit_u(\"u16_sub_ov\", ckd_sub(&r_u16, (uint16_t)0, (uint16_t)1), r_u16);\n"
        "    emit_u(\"u16_mul_ok\", ckd_mul(&r_u16, (int16_t)-256, (int16_t)-255), r_u16);\n"
        "    emit_u(\"u16_mul_ov\", ckd_mul(&r_u16, (int16_t)-256, (int16_t)-256), r_u16);\n"
        "    /* int32_t / uint32_t */\n"
        "    int32_t r_i32 = 0;\n"
        "    emit_s(\"i32_add_ov\", ckd_add(&r_i32, (int32_t)2147483647, (int32_t)1), r_i32);\n"
        "    emit_s(\"i32_sub_ov\", ckd_sub(&r_i32, (int32_t)-2147483647 - 1, (int32_t)1), r_i32);\n"
        "    emit_s(\"i32_mul_ov\", ckd_mul(&r_i32, (int32_t)-2147483647 - 1, (int32_t)-1), r_i32);\n"
        "    emit_s(\"i32_mix_ok\", ckd_add(&r_i32, (uint32_t)3000000000u, (int32_t)-2000000000), r_i32);\n"
        "    uint32_t r_u32 = 0;\n"
        "    emit_u(\"u32_add_ov\", ckd_add(&r_u32, (uint32_t)4294967295u, (uint32_t)1u), r_u32);\n"
        "    emit_u(\"u32_sub_ov\", ckd_sub(&r_u32, (uint32_t)5u, (uint32_t)6u), r_u32);\n"
        "    emit_u(\"u32_mul_ok\", ckd_mul(&r_u32, (int32_t)-65536, (int32_t)-65535), r_u32);\n"
        "    emit_u(\"u32_mul_ov\", ckd_mul(&r_u32, (int32_t)-65536, (int32_t)-65536), r_u32);\n"
        "    /* int64_t / uint64_t + mixed signedness edge cases */\n"
        "    int64_t r_i64 = 0;\n"
        "    int64_t i64_min = (int64_t)(-9223372036854775807LL - 1LL);\n"
        "    int64_t i64_max = 9223372036854775807LL;\n"
        "    uint64_t u64_max = 18446744073709551615ULL;\n"
        "    emit_s(\"i64_add_ov\",  ckd_add(&r_i64, i64_max, 1LL), r_i64);\n"
        "    emit_s(\"i64_sub_ov\",  ckd_sub(&r_i64, i64_min, 1LL), r_i64);\n"
        "    emit_s(\"i64_mul_min\", ckd_mul(&r_i64, i64_min, -1LL), r_i64);\n"
        "    emit_s(\"i64_mix_add\", ckd_add(&r_i64, u64_max, -1LL), r_i64);\n"
        "    emit_s(\"i64_mix_sub\", ckd_sub(&r_i64, i64_min, u64_max), r_i64);\n"
        "    emit_s(\"i64_mix_mul\", ckd_mul(&r_i64, u64_max, -1LL), r_i64);\n"
        "    emit_s(\"i64_mix_z\",   ckd_mul(&r_i64, u64_max, 0LL), r_i64);\n"
        "    emit_s(\"i64_mix_fit\", ckd_add(&r_i64, (uint64_t)10000000000000000000ULL, i64_min), r_i64);\n"
        "    uint64_t r_u64 = 0;\n"
        "    emit_u(\"u64_add_ov\",  ckd_add(&r_u64, u64_max, 1ULL), r_u64);\n"
        "    emit_u(\"u64_add_mix\", ckd_add(&r_u64, u64_max, -1LL), r_u64);\n"
        "    emit_u(\"u64_sub_ov\",  ckd_sub(&r_u64, 0ULL, 1ULL), r_u64);\n"
        "    emit_u(\"u64_sub_mix\", ckd_sub(&r_u64, 0ULL, i64_min), r_u64);\n"
        "    emit_u(\"u64_mul_fit\", ckd_mul(&r_u64, i64_min, -1LL), r_u64);\n"
        "    emit_u(\"u64_mul_ov\",  ckd_mul(&r_u64, u64_max, u64_max), r_u64);\n"
        "    emit_u(\"u64_mul_neg\", ckd_mul(&r_u64, 1ULL, -1LL), r_u64);\n"
        "    emit_u(\"u64_mul_z\",   ckd_mul(&r_u64, -5LL, 0ULL), r_u64);\n"
        "    /* Narrow result from wide operands */\n"
        "    emit_s(\"i8_wide_ov\",  ckd_mul(&r_i8, u64_max, u64_max), r_i8);\n"
        "    emit_u(\"u8_wide_ok\",  ckd_add(&r_u8, (int64_t)-10000000000LL, (uint64_t)10000000255ULL), r_u8);\n"
        "    return 0;\n"
        "}\n");

    build_bin(compiler, "--backend=filcc", nullptr, bin_fil, src);
    build_bin(compiler, "--backend=native", nullptr, bin_nat, src);
    build_bin(compiler, "--backend=native", "--retain-bounds-checks", bin_ret, src);

    Result rf = run_command_timeout((const char *const[]){ bin_fil, nullptr }, 15);
    Result rn = run_command_timeout((const char *const[]){ bin_nat, nullptr }, 15);
    Result rr = run_command_timeout((const char *const[]){ bin_ret, nullptr }, 15);
    REQUIRE(rf.status == 0 && rn.status == 0 && rr.status == 0);
    if (rf.out.size != rn.out.size || memcmp(rf.out.data, rn.out.data, rf.out.size) != 0) {
        fprintf(stderr, "FAIL [builtins_wf_test] ckd_* native vs filcc mismatch!\nFILCC:\n%s\nNATIVE:\n%s\n",
                rf.out.data, rn.out.data);
        exit(1);
    }
    if (rf.out.size != rr.out.size || memcmp(rf.out.data, rr.out.data, rf.out.size) != 0) {
        fprintf(stderr, "FAIL [builtins_wf_test] ckd_* native-retain vs filcc mismatch!\n");
        exit(1);
    }
    /* Spot-check key mathematical oracle lines. */
    REQUIRE(strstr(rf.out.data, "i8_add_ov:1:-126\n") != nullptr);
    REQUIRE(strstr(rf.out.data, "u8_sub_mix:0:4\n") != nullptr);
    REQUIRE(strstr(rf.out.data, "i64_mix_add:1:-2\n") != nullptr);
    REQUIRE(strstr(rf.out.data, "u64_add_mix:0:18446744073709551614\n") != nullptr);
    REQUIRE(strstr(rf.out.data, "u64_mul_fit:0:9223372036854775808\n") != nullptr);
    REQUIRE(strstr(rf.out.data, "i64_mul_min:1:-9223372036854775808\n") != nullptr);
    REQUIRE(strstr(rf.out.data, "i8_wide_ov:1:1\n") != nullptr);
    REQUIRE(strstr(rf.out.data, "u8_wide_ok:0:255\n") != nullptr);
    free_result(rf);
    free_result(rn);
    free_result(rr);

    /* Verify AArch64 cross-compile uses umulh/adds/subs cleanly */
    const char *objdump = find_llvm_objdump();
    Result a64_b = run_command_timeout((const char *const[]){
        compiler, "build", "--backend=native", "--target=aarch64-linux-gnu",
        "--no-review", "-o", out_a64, src, nullptr
    }, 30);
    REQUIRE(a64_b.status == 0);
    free_result(a64_b);
    Result a64_d = run_command_timeout((const char *const[]){ objdump, "-d", out_a64, nullptr }, 20);
    REQUIRE(a64_d.status == 0);
    REQUIRE(strstr(a64_d.out.data, "umulh") != nullptr);
    REQUIRE(strstr(a64_d.out.data, "adds") != nullptr);
    REQUIRE(strstr(a64_d.out.data, "subs") != nullptr);
    free_result(a64_d);

    /* Verify Win64 FD ops emit atomic cmpxchg + xadd refcount handoff cleanly */
    char win_src[256];
    snprintf(win_src, sizeof win_src, "%s/win_fd_lock.sc", dir);
    write_text_file(win_src,
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t buf[8] = {1,2,3,4,5,6,7,8};\n"
        "    int32_t fd = sc_open_write(\"test.tmp\");\n"
        "    if (fd >= 0) {\n"
        "        (void)sc_write_fd(fd, &buf[0u], 4u);\n"
        "        (void)sc_read_fd(fd, &buf[0u], 4u);\n"
        "        (void)sc_close_fd(fd);\n"
        "    }\n"
        "    return 0;\n"
        "}\n");
    Result win_b = run_command_timeout((const char *const[]){
        compiler, "build", "--backend=native", "--target=x86_64-windows-msvc",
        "--no-review", "-o", out_win, win_src, nullptr
    }, 30);
    REQUIRE(win_b.status == 0);
    free_result(win_b);
    Result win_d = run_command_timeout((const char *const[]){ objdump, "-d", out_win, nullptr }, 20);
    REQUIRE(win_d.status == 0);
    REQUIRE(strstr(win_d.out.data, "cmpxchg") != nullptr);
    REQUIRE(strstr(win_d.out.data, "xadd") != nullptr);
    free_result(win_d);

    puts("PASS [builtins-wf] 3-way ckd_add/sub/mul differential oracle (int8..uint64, mixed signedness) + AArch64/Win64 disasm");
}

/* ---------------------------------------------------------------------------
 * Group 2b: 3-Way Differential Runtime Oracle for ALL 10 EXTENT Builtins
 * ------------------------------------------------------------------------- */
typedef struct ExtentCase {
    const char *name;
    const char *body_fmt;
    bool needs_file;
    bool needs_stdin;
} ExtentCase;

static void build_native_fe(ScFrontend *fe, const ScTargetInfo *target, const char *output, bool retain) {
    const ScNativeOptions options = { .retain_bounds_checks = retain };
    ScNativeImage image;
    char error[192];
    ScNativeStatus status = sc_native_compile(&fe->arena, &fe->intern, &fe->diag, &fe->sema,
                                              &fe->tu, &options, &image, error, sizeof error);
    if (status != SC_NATIVE_OK) {
        fprintf(stderr, "FAIL [builtins_wf_test] native compile: %s\n", error);
        exit(1);
    }
    REQUIRE(sc_native_write_executable(&image, target, &fe->intern, &fe->sources, false, output));
    sc_native_image_destroy(&image);
}

static void bump_plus_rhs(ScExpr *e) {
    REQUIRE(e != nullptr && e->kind == SC_EXPR_BINARY && e->binary.op == SC_TOK_PLUS);
    REQUIRE(e->binary.rhs != nullptr && e->binary.rhs->kind == SC_EXPR_INT && e->binary.rhs->int_lit.val == 1u);
    e->binary.rhs->int_lit.val = 2u;
}

static void test_all_10_extent_builtins(const char *compiler, const char *dir) {
    (void)compiler;
    const ScTargetInfo target = sc_target_default();
    char tmp_data[256], tmp_in[256];
    snprintf(tmp_data, sizeof tmp_data, "%s/fd_io.bin", dir);
    snprintf(tmp_in, sizeof tmp_in, "%s/stdin.bin", dir);
    write_text_file(tmp_data, "ABCD");
    write_text_file(tmp_in, "WXYZ");

    static const ExtentCase CASES[10] = {
        {
            "sc_write_stdout",
            "const uint8_t[_Slice] v = a[1..3];\n"
            "(void)sc_write_stdout(&v[(mark(1) & 0u) + %uu], (mark(2) & 0u) + %uu);\n",
            false, false
        },
        {
            "sc_write_stderr",
            "const uint8_t[_Slice] v = a[1..3];\n"
            "(void)sc_write_stderr(&v[(mark(1) & 0u) + %uu], (mark(2) & 0u) + %uu);\n",
            false, false
        },
        {
            "sc_write_fd",
            "int32_t fd = sc_open_write(argv[1]); if (fd < 0) return 9;\n"
            "const uint8_t[_Slice] v = a[1..3];\n"
            "(void)sc_write_fd(fd, &v[(mark(1) & 0u) + %uu], (mark(2) & 0u) + %uu);\n"
            "(void)sc_close_fd(fd);\n",
            true, false
        },
        {
            "sc_read_fd",
            "int32_t fd = sc_open_read(argv[1]); if (fd < 0) return 9;\n"
            "uint8_t[_Slice] v = a[1..3];\n"
            "(void)sc_read_fd(fd, &v[(mark(1) & 0u) + %uu], (mark(2) & 0u) + %uu);\n"
            "(void)sc_close_fd(fd);\n",
            true, false
        },
        {
            "sc_read_stdin",
            "uint8_t[_Slice] v = a[1..3];\n"
            "(void)sc_read_stdin(&v[(mark(1) & 0u) + %uu], (mark(2) & 0u) + %uu);\n",
            false, true
        },
        {
            "sc_getrandom",
            "uint8_t[_Slice] v = a[1..3];\n"
            "int64_t r = sc_getrandom(&v[(mark(1) & 0u) + %uu], (mark(2) & 0u) + %uu);\n"
            "if (r < 0) return 8;\n",
            false, false
        },
        {
            "sc_fnv1a64",
            "const uint8_t[_Slice] v = a[1..3];\n"
            "uint64_t h = sc_fnv1a64(&v[(mark(1) & 0u) + %uu], (mark(2) & 0u) + %uu);\n"
            "if (h == 0u) return 8;\n",
            false, false
        },
        {
            "sc_memcpy",
            "uint8_t[_Slice] dst = a[1..3];\n"
            "const uint8_t[_Slice] src = b[1..3];\n"
            "sc_memcpy(&dst[(mark(1) & 0u) + %uu], &src[1u], (mark(2) & 0u) + %uu);\n",
            false, false
        },
        {
            "sc_memset",
            "uint8_t[_Slice] dst = a[1..3];\n"
            "sc_memset(&dst[(mark(1) & 0u) + %uu], 65u, (mark(2) & 0u) + %uu);\n",
            false, false
        },
        {
            "sc_memcmp",
            "const uint8_t[_Slice] s1 = a[1..3];\n"
            "const uint8_t[_Slice] s2 = b[1..3];\n"
            "(void)sc_memcmp(&s1[(mark(1) & 0u) + %uu], &s2[1u], (mark(2) & 0u) + %uu);\n",
            false, false
        },
    };

    /* 4 modes per builtin:
     *   0: exact fit (idx=1, len=1) -> exit 0, stdout starts with "12"
     *   1: zero len  (idx=1, len=0) -> exit 0, stdout starts with "12"
     *   2: one-past  (idx=1, len=1 mutated to 2 after VRP) -> runtime trap after "12"
     *   3: OOB index (idx=1 mutated to 2 after VRP, len=1) -> runtime trap after "1" */
    static const struct { const char *tag; unsigned idx; unsigned len; bool traps; const char *order_prefix; } MODES[4] = {
        { "exact",    1u, 1u, false, "12" },
        { "zero",     1u, 0u, false, "12" },
        { "one_past", 1u, 1u, true,  "12" },
        { "oob_idx",  1u, 1u, true,  "1"  },
    };

    char bin_fil[256], bin_nat[256], bin_ret[256], emitted_c[256];
    char body[512], prog[1024];
    for (size_t c = 0; c < 10; ++c) {
        /* Static SC0225 verification on statically out-of-bounds length. */
        snprintf(body, sizeof body, CASES[c].body_fmt, 1u, 2u);
        snprintf(prog, sizeof prog,
            "#include <stdint.h>\n"
            "static unsigned mark(unsigned n) { sc_print_u64(n); return n; }\n"
            "int main(%s) {\n"
            "%s"
            "    uint8_t a[5] = {'X','A','B','C','Y'};\n"
            "    uint8_t b[5] = {'X','D','E','F','Y'};\n"
            "    (void)b;\n"
            "    %s"
            "    return 0;\n"
            "}\n",
            CASES[c].needs_file ? "int argc, char **argv" : "void",
            CASES[c].needs_file ? "    if (argc < 2) return 9;\n" : "",
            body);
        expect_fail(CASES[c].name, prog, "SC0225");

        for (size_t m = 0; m < 4; ++m) {
            snprintf(body, sizeof body, CASES[c].body_fmt, MODES[m].idx, MODES[m].len);
            snprintf(prog, sizeof prog,
                "#include <stdint.h>\n"
                "static unsigned mark(unsigned n) { sc_print_u64(n); return n; }\n"
                "int main(%s) {\n"
                "%s"
                "    uint8_t a[5] = {'X','A','B','C','Y'};\n"
                "    uint8_t b[5] = {'X','D','E','F','Y'};\n"
                "    (void)b;\n"
                "    %s"
                "    return 0;\n"
                "}\n",
                CASES[c].needs_file ? "int argc, char **argv" : "void",
                CASES[c].needs_file ? "    if (argc < 2) return 9;\n" : "",
                body);

            FILE *df = tmpfile();
            REQUIRE(df != nullptr);
            ScFrontendSource src = { .path = CASES[c].name, .text = prog, .length = strlen(prog) };
            ScFrontend fe = {};
            sc_frontend_init(&fe, &(ScFrontendOptions){ .sources = &src, .source_count = 1,
                                                        .target = &target, .diagnostics = df });
            ScFrontendStage st = sc_frontend_run(&fe, SC_STAGE_CHECKED);
            REQUIRE(st == SC_STAGE_CHECKED && !fe.failed && !sc_diag_has_errors(&fe.diag));
            REQUIRE(fclose(df) == 0);

            /* Verify runtime ScByteCallPlan is active for every one of the 10 EXTENT builtins! */
            REQUIRE(fe.sema.extent_checks != nullptr);
            ScExtentCheck *chk = fe.sema.extent_checks;
            REQUIRE(chk->seen && chk->proven);
            ScByteCallPlan plan = sc_byte_call_plan(chk->call);
            REQUIRE(plan.step_count != 0);

            if (m == 2) {
                bump_plus_rhs(chk->call->call.args[chk->length_arg]);
            } else if (m == 3) {
                ScExpr *ptr_arg = chk->call->call.args[chk->buffers[0].arg];
                REQUIRE(ptr_arg->kind == SC_EXPR_UNARY && ptr_arg->unary.op == SC_TOK_AMP);
                REQUIRE(ptr_arg->unary.operand->kind == SC_EXPR_INDEX);
                bump_plus_rhs(ptr_arg->unary.operand->index.index);
            }

            snprintf(bin_fil, sizeof bin_fil, "%s/ext_%s_%s_fil", dir, CASES[c].name, MODES[m].tag);
            snprintf(emitted_c, sizeof emitted_c, "%s/ext_%s_%s_fil.c", dir, CASES[c].name, MODES[m].tag);
            snprintf(bin_nat, sizeof bin_nat, "%s/ext_%s_%s_nat", dir, CASES[c].name, MODES[m].tag);
            snprintf(bin_ret, sizeof bin_ret, "%s/ext_%s_%s_ret", dir, CASES[c].name, MODES[m].tag);

            const ScCBackendOptions copt = { .compiler = "/opt/fil/bin/filcc", .filc = true, .output_path = bin_fil };
            REQUIRE(sc_cbackend_build(&fe, &copt));
            build_native_fe(&fe, &target, bin_nat, false);
            build_native_fe(&fe, &target, bin_ret, true);
            sc_frontend_destroy(&fe);

            const char *bins[3] = { bin_fil, bin_nat, bin_ret };
            const char *arg1 = CASES[c].needs_file ? tmp_data : nullptr;
            const char *in_file = CASES[c].needs_stdin ? tmp_in : nullptr;
            Result res[3];
            for (size_t k = 0; k < 3; ++k) {
                if (CASES[c].needs_file) write_text_file(tmp_data, "ABCD");
                res[k] = run_with_stdin_file(bins[k], arg1, in_file);
                if (MODES[m].traps) {
                    int want_sig = (k == 0) ? -SIGTRAP : -SIGILL;
                    if (res[k].status != want_sig) {
                        fprintf(stderr, "FAIL [builtins_wf_test] %s/%s backend %zu expected sig %d, got %d (out='%s', err='%s')\n",
                                CASES[c].name, MODES[m].tag, k, want_sig, res[k].status, res[k].out.data, res[k].err.data);
                        exit(1);
                    }
                } else {
                    if (res[k].status != 0) {
                        fprintf(stderr, "FAIL [builtins_wf_test] %s/%s backend %zu expected 0, got %d (out='%s', err='%s')\n",
                                CASES[c].name, MODES[m].tag, k, res[k].status, res[k].out.data, res[k].err.data);
                        exit(1);
                    }
                }
                if (strncmp(res[k].out.data, MODES[m].order_prefix, strlen(MODES[m].order_prefix)) != 0) {
                    fprintf(stderr, "FAIL [builtins_wf_test] %s/%s backend %zu arg order mismatch: got '%s', want prefix '%s'\n",
                            CASES[c].name, MODES[m].tag, k, res[k].out.data, MODES[m].order_prefix);
                    exit(1);
                }
                if (m == 3 && strchr(res[k].out.data, '2') != nullptr) {
                    fprintf(stderr, "FAIL [builtins_wf_test] %s/%s backend %zu evaluated arg2 after OOB index: '%s'\n",
                            CASES[c].name, MODES[m].tag, k, res[k].out.data);
                    exit(1);
                }
            }
            /* Exact 3-way stdout parity across all 3 backends (and non-trapping stderr parity) */
            for (size_t k = 1; k < 3; ++k) {
                REQUIRE(res[0].out.size == res[k].out.size &&
                        memcmp(res[0].out.data, res[k].out.data, res[0].out.size) == 0);
                if (!MODES[m].traps) {
                    REQUIRE(res[0].err.size == res[k].err.size &&
                            memcmp(res[0].err.data, res[k].err.data, res[0].err.size) == 0);
                }
            }
            for (size_t k = 0; k < 3; ++k) free_result(res[k]);
            (void)unlink(bin_fil);
            REQUIRE(access(emitted_c, F_OK) != 0);
            (void)unlink(bin_nat);
            (void)unlink(bin_ret);
        }
    }

    puts("PASS [builtins-wf] 3-way differential oracle across all 10 EXTENT builtins (40 cases x 3 backends + SC0225 static)");
}

/* ---------------------------------------------------------------------------
 * Group 3: Multi-Threaded Fil-C FD Slot Hammer
 * ------------------------------------------------------------------------- */
typedef struct FdHammerCtx {
    char paths[6][256];
    _Atomic(int32_t) shared_fd;
    _Atomic(uint32_t) stop;
    _Atomic(uint64_t) ops;
} FdHammerCtx;

static void *fd_hammer_worker(void *arg) {
    FdHammerCtx *ctx = (FdHammerCtx *)arg;
    uint8_t wbuf[16] = "0123456789abcdef";
    uint8_t rbuf[16] = {};
    for (unsigned iter = 0; iter < 150; ++iter) {
        const char *p = ctx->paths[iter % 6];
        int32_t fd = (iter & 1u) ? sc_open_write(p) : sc_open_read(p);
        if (fd >= 3) {
            atomic_store_explicit(&ctx->shared_fd, fd, memory_order_release);
            if (iter & 1u) {
                (void)sc_write_fd(fd, wbuf, sizeof wbuf);
            } else {
                (void)sc_read_fd(fd, rbuf, sizeof rbuf);
            }
            /* Race our own close against peer closers/readers on shared_fd. */
            int32_t target = atomic_load_explicit(&ctx->shared_fd, memory_order_acquire);
            if (target >= 3) {
                (void)sc_read_fd(target, rbuf, 4u);
                (void)sc_close_fd(target);
            }
            (void)sc_close_fd(fd);
            /* Deliberate double-close on same fd must never crash/UAF. */
            (void)sc_close_fd(fd);
            atomic_fetch_add_explicit(&ctx->ops, 1u, memory_order_relaxed);
        }
        /* Also hammer the currently published shared_fd directly. */
        int32_t sfd = atomic_load_explicit(&ctx->shared_fd, memory_order_acquire);
        if (sfd >= 3) {
            (void)sc_write_fd(sfd, wbuf, 4u);
            (void)sc_read_fd(sfd, rbuf, 4u);
        }
    }
    return nullptr;
}

static void *fd_closer_worker(void *arg) {
    FdHammerCtx *ctx = (FdHammerCtx *)arg;
    uint8_t rbuf[8] = {};
    while (atomic_load_explicit(&ctx->stop, memory_order_acquire) == 0u) {
        int32_t fd = atomic_load_explicit(&ctx->shared_fd, memory_order_acquire);
        if (fd >= 3) {
            (void)sc_read_fd(fd, rbuf, sizeof rbuf);
            (void)sc_close_fd(fd);
        }
        for (int32_t slot = 3; slot < 11; ++slot) {
            (void)sc_read_fd(slot, rbuf, 2u);
        }
    }
    return nullptr;
}

static void test_fd_slot_concurrency_hammer(const char *dir) {
    FdHammerCtx ctx = {};
    atomic_init(&ctx.shared_fd, -1);
    atomic_init(&ctx.stop, 0u);
    atomic_init(&ctx.ops, 0u);
    for (unsigned i = 0; i < 6; ++i) {
        snprintf(ctx.paths[i], sizeof ctx.paths[i], "%s/hammer_%u.bin", dir, i);
        write_text_file(ctx.paths[i], "initial-payload");
    }

    pthread_t workers[6];
    pthread_t closers[2];
    for (size_t i = 0; i < 2; ++i) {
        REQUIRE(pthread_create(&closers[i], nullptr, fd_closer_worker, &ctx) == 0);
    }
    for (size_t i = 0; i < 6; ++i) {
        REQUIRE(pthread_create(&workers[i], nullptr, fd_hammer_worker, &ctx) == 0);
    }
    for (size_t i = 0; i < 6; ++i) {
        REQUIRE(pthread_join(workers[i], nullptr) == 0);
    }
    atomic_store_explicit(&ctx.stop, 1u, memory_order_release);
    for (size_t i = 0; i < 2; ++i) {
        REQUIRE(pthread_join(closers[i], nullptr) == 0);
    }
    REQUIRE(atomic_load_explicit(&ctx.ops, memory_order_relaxed) > 0u);

    /* Close any remaining open slots and verify every single slot returns cleanly to FREE (0). */
    for (int32_t fd = 3; fd < 35; ++fd) {
        (void)sc_close_fd(fd);
        FILE **slot = sc_fd_table_slot(fd);
        _Atomic(uint32_t) *state = sc_fd_state_slot(fd);
        REQUIRE(slot != nullptr && state != nullptr);
        REQUIRE(*slot == nullptr);
        REQUIRE(atomic_load_explicit(state, memory_order_acquire) == 0U);
    }

    puts("PASS [builtins-wf] multi-threaded Fil-C FD slot hammer (zero UAF/null-deref/ABA, 32/32 slots reclaimed)");
}

/* ---------------------------------------------------------------------------
 * Group 4 (Wave B): stdlib/sync.h, vec.h, slice.h, str.h, arena.h, I/O parity
 *                   & &slice[slice.len] / &arr[arr.len] (len == 0) checks
 * ------------------------------------------------------------------------- */
SC_DEFINE_VEC(ScTestI32Vec, int32_t)

typedef struct ScTestU8Slice {
    uint8_t *ptr;
    size_t len;
} ScTestU8Slice;

typedef struct SyncDestroyRace {
    ScMutex mtx;
    _Atomic(uint32_t) waiter_entered;
} SyncDestroyRace;

static void *sync_inflight_waiter(void *arg) {
    SyncDestroyRace *r = (SyncDestroyRace *)arg;
    atomic_store_explicit(&r->waiter_entered, 1u, memory_order_release);
    sc_mutex_lock(&r->mtx);
    sc_mutex_unlock(&r->mtx);
    return nullptr;
}

static int run_wave_b_probe(const char *probe) {
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);

    /* stdlib/sync.h destroy & re-init races */
    if (strcmp(probe, "sync-reinit-ready") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_init(&m);
        sc_mutex_init(&m);
        return 0;
    }
    if (strcmp(probe, "sync-reinit-active") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_lock(&m);
        sc_mutex_init(&m);
        return 0;
    }
    if (strcmp(probe, "sync-reinit-destroyed") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_init(&m);
        sc_mutex_destroy(&m);
        sc_mutex_init(&m);
        return 0;
    }
    if (strcmp(probe, "sync-destroy-while-locked") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_lock(&m);
        sc_mutex_destroy(&m);
        return 0;
    }
    if (strcmp(probe, "sync-destroy-inflight") == 0) {
        SyncDestroyRace race = { .mtx = SC_MUTEX_INIT };
        atomic_init(&race.waiter_entered, 0u);
        sc_mutex_lock(&race.mtx);
        pthread_t t;
        REQUIRE(pthread_create(&t, nullptr, sync_inflight_waiter, &race) == 0);
        while (atomic_load_explicit(&race.waiter_entered, memory_order_acquire) == 0u ||
               (atomic_load_explicit(&race.mtx.state, memory_order_acquire) & SC_MUTEX_ACTIVE_MASK) == 0u) {
            sched_yield();
        }
        /* Must trap via SC_TRAP() because waiter is actively pinned inside sc_mutex_lock. */
        sc_mutex_destroy(&race.mtx);
        return 0;
    }

    /* stdlib/vec.h invariants & bounds */
    if (strcmp(probe, "vec-null-push") == 0) {
        ScTestI32Vec_push(nullptr, 1);
        return 0;
    }
    if (strcmp(probe, "vec-null-get") == 0) {
        (void)ScTestI32Vec_get(nullptr, 0);
        return 0;
    }
    if (strcmp(probe, "vec-null-free") == 0) {
        ScTestI32Vec_free(nullptr);
        return 0;
    }
    if (strcmp(probe, "vec-bad-len-gt-cap") == 0) {
        int32_t dummy[2] = { 1, 2 };
        ScTestI32Vec bad = { .ptr = dummy, .len = 5, .cap = 2 };
        ScTestI32Vec_push(&bad, 3);
        return 0;
    }
    if (strcmp(probe, "vec-null-ptr-nonzero-cap") == 0) {
        ScTestI32Vec bad = { .ptr = nullptr, .len = 0, .cap = 4 };
        ScTestI32Vec_push(&bad, 3);
        return 0;
    }
    if (strcmp(probe, "vec-get-oob") == 0) {
        ScTestI32Vec v = {};
        ScTestI32Vec_push(&v, 7);
        (void)ScTestI32Vec_get(&v, 1);
        return 0;
    }
    if (strcmp(probe, "vec-set-oob") == 0) {
        ScTestI32Vec v = {};
        ScTestI32Vec_push(&v, 7);
        ScTestI32Vec_set(&v, 1, 9);
        return 0;
    }
    if (strcmp(probe, "vec-pop-empty") == 0) {
        ScTestI32Vec v = {};
        (void)ScTestI32Vec_pop(&v);
        return 0;
    }
    if (strcmp(probe, "vec-cap-overflow") == 0) {
        int32_t dummy = 0;
        ScTestI32Vec bad = { .ptr = &dummy, .len = (SIZE_MAX / 2u) + 1u, .cap = (SIZE_MAX / 2u) + 1u };
        ScTestI32Vec_push(&bad, 1);
        return 0;
    }

    /* stdlib/slice.h contracts */
    if (strcmp(probe, "slice-null-left") == 0) {
        uint8_t buf[4] = {};
        ScTestU8Slice s = { buf, 4 }, r = {};
        SC_SPLIT_AT_MUT(ScTestU8Slice, s, 2, nullptr, &r);
        return 0;
    }
    if (strcmp(probe, "slice-null-right") == 0) {
        uint8_t buf[4] = {};
        ScTestU8Slice s = { buf, 4 }, l = {};
        SC_SPLIT_AT_MUT(ScTestU8Slice, s, 2, &l, nullptr);
        return 0;
    }
    if (strcmp(probe, "slice-aliased-out") == 0) {
        uint8_t buf[4] = {};
        ScTestU8Slice s = { buf, 4 }, out = {};
        SC_SPLIT_AT_MUT(ScTestU8Slice, s, 2, &out, &out);
        return 0;
    }
    if (strcmp(probe, "slice-null-ptr-nonzero-len") == 0) {
        ScTestU8Slice s = { nullptr, 3 }, l = {}, r = {};
        SC_SPLIT_AT_MUT(ScTestU8Slice, s, 0, &l, &r);
        return 0;
    }
    if (strcmp(probe, "slice-mid-oob") == 0) {
        uint8_t buf[3] = {};
        ScTestU8Slice s = { buf, 3 }, l = {}, r = {};
        SC_SPLIT_AT_MUT(ScTestU8Slice, s, 4, &l, &r);
        return 0;
    }

    /* stdlib/str.h contracts */
    if (strcmp(probe, "str-from-null") == 0) {
        (void)sc_str_from_cstr(nullptr);
        return 0;
    }
    if (strcmp(probe, "strv-eq-null-a") == 0) {
        (void)sc_strv_eq((ScStrView){ nullptr, 2 }, (ScStrView){ "ab", 2 });
        return 0;
    }
    if (strcmp(probe, "strv-eq-null-b") == 0) {
        (void)sc_strv_eq((ScStrView){ "ab", 2 }, (ScStrView){ nullptr, 2 });
        return 0;
    }
    if (strcmp(probe, "strv-eq-null-mismatch-len") == 0) {
        (void)sc_strv_eq((ScStrView){ nullptr, 3 }, (ScStrView){ "a", 1 });
        return 0;
    }

    /* stdlib/arena.h nullptr contracts */
    if (strcmp(probe, "arena-null-alloc") == 0) {
        (void)sc_rt_arena_alloc(nullptr, 16, 8);
        return 0;
    }
    if (strcmp(probe, "arena-null-free") == 0) {
        sc_rt_arena_free(nullptr);
        return 0;
    }
    return 2;
}

typedef struct SyncContendCtx {
    ScMutex mtx;
    uint64_t total;
} SyncContendCtx;

static void *sync_contend_worker(void *arg) {
    SyncContendCtx *ctx = (SyncContendCtx *)arg;
    for (unsigned i = 0; i < 800; ++i) {
        if ((i & 3u) == 0u && sc_mutex_trylock(&ctx->mtx)) {
            ctx->total += 1u;
            sc_mutex_unlock(&ctx->mtx);
        } else {
            sc_mutex_lock(&ctx->mtx);
            ctx->total += 1u;
            sc_mutex_unlock(&ctx->mtx);
        }
    }
    return nullptr;
}

static void test_stdlib_and_wave_b_contracts(const char *self, const char *compiler, const char *dir) {
    /* 4a. Positive controls for vec.h, slice.h, str.h + safec23.h co-inclusion, sync.h contention */
    {
        ScTestI32Vec v = {};
        for (int32_t i = 0; i < 25; ++i) ScTestI32Vec_push(&v, i * 3);
        REQUIRE(v.len == 25 && v.cap >= 25);
        REQUIRE(ScTestI32Vec_get(&v, 0) == 0 && ScTestI32Vec_get(&v, 24) == 72);
        ScTestI32Vec_set(&v, 10, 999);
        REQUIRE(ScTestI32Vec_get(&v, 10) == 999);
        REQUIRE(ScTestI32Vec_pop(&v) == 72 && v.len == 24);
        ScTestI32Vec_free(&v);
        REQUIRE(v.ptr == nullptr && v.len == 0 && v.cap == 0);
    }
    {
        uint8_t buf[5] = { 10, 20, 30, 40, 50 };
        ScTestU8Slice s = { buf, 5 }, l = {}, r = {};
        SC_SPLIT_AT_MUT(ScTestU8Slice, s, 2, &l, &r);
        REQUIRE(l.ptr == buf && l.len == 2 && r.ptr == buf + 2 && r.len == 3);
        ScTestU8Slice empty = { nullptr, 0 }, el = {}, er = {};
        SC_SPLIT_AT_MUT(ScTestU8Slice, empty, 0, &el, &er);
        REQUIRE(el.ptr == nullptr && el.len == 0 && er.ptr == nullptr && er.len == 0);
    }
    {
        /* Co-inclusion of safec23.h (sc_str_eq) and stdlib/str.h (sc_strv_eq) in one TU */
        REQUIRE(sc_str_eq("alpha", "alpha") && !sc_str_eq("alpha", "beta"));
        ScStrView a = sc_str_from_cstr("alpha");
        ScStrView b = sc_str_from_cstr("alpha");
        ScStrView c = sc_str_from_cstr("beta");
        REQUIRE(sc_strv_eq(a, b) && !sc_strv_eq(a, c));
        REQUIRE(sc_strv_eq((ScStrView){ nullptr, 0 }, (ScStrView){ "", 0 }));
    }
    {
        SyncContendCtx ctx = {};
        sc_mutex_init(&ctx.mtx);
        pthread_t threads[4];
        for (size_t i = 0; i < 4; ++i) REQUIRE(pthread_create(&threads[i], nullptr, sync_contend_worker, &ctx) == 0);
        for (size_t i = 0; i < 4; ++i) REQUIRE(pthread_join(threads[i], nullptr) == 0);
        REQUIRE(ctx.total == 4u * 800u);
        sc_mutex_destroy(&ctx.mtx);
    }

    /* 4b. Child-process trap probes for sync.h, vec.h, slice.h, str.h, arena.h */
    static const char *const PROBES[] = {
        "sync-reinit-ready",
        "sync-reinit-active",
        "sync-reinit-destroyed",
        "sync-destroy-while-locked",
        "sync-destroy-inflight",
        "vec-null-push",
        "vec-null-get",
        "vec-null-free",
        "vec-bad-len-gt-cap",
        "vec-null-ptr-nonzero-cap",
        "vec-get-oob",
        "vec-set-oob",
        "vec-pop-empty",
        "vec-cap-overflow",
        "slice-null-left",
        "slice-null-right",
        "slice-aliased-out",
        "slice-null-ptr-nonzero-len",
        "slice-mid-oob",
        "str-from-null",
        "strv-eq-null-a",
        "strv-eq-null-b",
        "strv-eq-null-mismatch-len",
        "arena-null-alloc",
        "arena-null-free",
    };
    const int trap_status = target_trap_status(TEST_RUN_FILC);
    for (size_t i = 0; i < sizeof(PROBES) / sizeof(PROBES[0]); ++i) {
        Result r = run_command_timeout((const char *const[]){ self, "--probe", PROBES[i], nullptr }, 10);
        bool trapped = (r.status == -trap_status || r.status == -SIGABRT || r.status == -SIGILL ||
                        r.status == -SIGTRAP || r.status == -SIGKILL ||
                        (r.status != 0 && strstr(r.err.data, "filc") != nullptr));
        if (!trapped) {
            fprintf(stderr, "FAIL [builtins_wf_test] probe '%s' did not trap (status=%d, err='%s')\n",
                    PROBES[i], r.status, r.err.data);
            exit(1);
        }
        free_result(r);
    }

    /* 4c. &slice[slice.len] and &arr[arr.len] with len == 0 must NOT silently pass VRP */
    expect_fail("sc_write_stdout(&arr[arr.len], 0u)",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t arr[4] = { 1, 2, 3, 4 };\n"
        "    return (int)sc_write_stdout(&arr[4u], 0u);\n"
        "}\n", "SC0225");
    expect_fail("sc_write_stdout(&slice[slice.len], 0u)",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t arr[4] = { 1, 2, 3, 4 };\n"
        "    const uint8_t[_Slice] s = arr[0..4];\n"
        "    return (int)sc_write_stdout(&s[s.len], 0u);\n"
        "}\n", "SC0225");
    expect_fail("sc_memcpy(&arr[4u], &arr[0u], 0u)",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t a[4] = { 1, 2, 3, 4 };\n"
        "    uint8_t b[4] = { 5, 6, 7, 8 };\n"
        "    sc_memcpy(&a[4u], &b[0u], 0u);\n"
        "    return 0;\n"
        "}\n", "SC0225");
    expect_pass("in-bounds zero-length sc_write_stdout(&arr[3u], 0u) and &s[3u]",
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t arr[4] = { 1, 2, 3, 4 };\n"
        "    const uint8_t[_Slice] s = arr[0..4];\n"
        "    int64_t a = sc_write_stdout(&arr[3u], 0u);\n"
        "    int64_t b = sc_write_stdout(&s[3u], 0u);\n"
        "    return (int)(a + b);\n"
        "}\n");

    /* 4d. Backend A/B redirected stdout RLIMIT_FSIZE=3 partial-write parity */
    {
        char src[256], bin_fil[256], bin_nat[256], out_f[256];
        snprintf(src, sizeof src, "%s/stdout_fsize.sc", dir);
        snprintf(bin_fil, sizeof bin_fil, "%s/stdout_fsize_fil", dir);
        snprintf(bin_nat, sizeof bin_nat, "%s/stdout_fsize_nat", dir);
        write_text_file(src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    int64_t n1 = sc_write_stdout(\"ABCDEFG\", 7u);\n"
            "    int64_t n2 = sc_write_stdout(\"XYZ\", 3u);\n"
            "    if (n1 != 3) return 10;\n"
            "    if (n2 != -1) return 11;\n"
            "    return 0;\n"
            "}\n");
        build_bin(compiler, "--backend=filcc", nullptr, bin_fil, src);
        build_bin(compiler, "--backend=native", nullptr, bin_nat, src);

        const char *bins[2] = { bin_fil, bin_nat };
        for (size_t k = 0; k < 2; ++k) {
            snprintf(out_f, sizeof out_f, "%s/stdout_fsize_%zu.bin", dir, k);
            fflush(stdout);
            fflush(stderr);
            pid_t pid = fork();
            REQUIRE(pid >= 0);
            if (pid == 0) {
                signal(SIGXFSZ, SIG_IGN);
                struct rlimit rl = { 3, 3 };
                if (setrlimit(RLIMIT_FSIZE, &rl) != 0) _exit(125);
                int fd = open(out_f, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd < 0 || dup2(fd, STDOUT_FILENO) < 0) _exit(126);
                close(fd);
                char *const argv[] = { (char *)bins[k], nullptr };
                execv(bins[k], argv);
                _exit(127);
            }
            int st = 0;
            REQUIRE(waitpid(pid, &st, 0) == pid);
            if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
                fprintf(stderr, "FAIL [builtins_wf_test] redirected stdout RLIMIT_FSIZE backend %zu failed (status=0x%x exit=%d)\n",
                        k, st, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
                exit(1);
            }
            FILE *fp = fopen(out_f, "rb");
            REQUIRE(fp != nullptr);
            char got[16] = {};
            size_t gn = fread(got, 1, sizeof got, fp);
            REQUIRE(fclose(fp) == 0);
            REQUIRE(gn == 3 && memcmp(got, "ABC", 3) == 0);
        }
    }

    /* 4e. Backend A/B sc_unlink empty-directory rejection parity */
    {
        char src[256], bin_fil[256], bin_nat[256], empty_dir[256], reg_file[256];
        snprintf(src, sizeof src, "%s/unlink_parity.sc", dir);
        snprintf(bin_fil, sizeof bin_fil, "%s/unlink_parity_fil", dir);
        snprintf(bin_nat, sizeof bin_nat, "%s/unlink_parity_nat", dir);
        write_text_file(src,
            "#include <stdint.h>\n"
            "int main(int argc, char **argv) {\n"
            "    if (argc != 3) return 2;\n"
            "    if (sc_unlink(argv[1]) != -1) return 10;\n"
            "    if (sc_unlink(argv[2]) != 0) return 11;\n"
            "    if (sc_unlink(argv[2]) != -1) return 12;\n"
            "    return 0;\n"
            "}\n");
        build_bin(compiler, "--backend=filcc", nullptr, bin_fil, src);
        build_bin(compiler, "--backend=native", nullptr, bin_nat, src);

        const char *bins[2] = { bin_fil, bin_nat };
        for (size_t k = 0; k < 2; ++k) {
            snprintf(empty_dir, sizeof empty_dir, "%s/empty_dir_%zu", dir, k);
            snprintf(reg_file, sizeof reg_file, "%s/reg_file_%zu.tmp", dir, k);
            REQUIRE(mkdir(empty_dir, 0755) == 0);
            write_text_file(reg_file, "ok");
            Result r = run_command_timeout((const char *const[]){ bins[k], empty_dir, reg_file, nullptr }, 10);
            if (r.status != 0) {
                fprintf(stderr, "FAIL [builtins_wf_test] sc_unlink parity backend %zu failed (status=%d)\n", k, r.status);
                exit(1);
            }
            free_result(r);
            struct stat st = {};
            REQUIRE(stat(empty_dir, &st) == 0 && S_ISDIR(st.st_mode));
            REQUIRE(rmdir(empty_dir) == 0);
        }
    }

    puts("PASS [builtins-wf] Wave B: sync.h destroy/re-init, vec/slice/str/arena contracts, stdout RLIMIT_FSIZE & unlink parity, &s[s.len] VRP");
}

/* An early exit on an empty slice proves &s[0], as `if (s.len > 0) { ... }`
 * does. One run covers every accepted form with an empty and a full slice. */
static const char GUARDS_ACCEPTED[] =
    "#include <stddef.h>\n"
    "#include <stdint.h>\n"
    "#define GUARD(name, condition) \\\n"
    "    static int64_t name(const uint8_t[_Slice] s) { if (condition) return -7; return sc_write_stdout(&s[0], s.len); }\n"
    "GUARD(equal, s.len == 0)\n"
    "GUARD(reversed, 0 == s.len)\n"
    "GUARD(below_one, s.len < 1)\n"
    "GUARD(at_most_zero, s.len <= 0)\n"
    "GUARD(negated, !s.len)\n"
    "GUARD(not_unequal, !(s.len != 0))\n"
    "GUARD(either, s.len == 0 || s.len > 100)\n"
    "static int64_t positive(const uint8_t[_Slice] s) { if (s.len > 0) { return sc_write_stdout(&s[0], s.len); } return -7; }\n"
    "static int64_t unequal(const uint8_t[_Slice] s) { if (s.len != 0) { return sc_write_stdout(&s[0], s.len); } return -7; }\n"
    "static int64_t truthy(const uint8_t[_Slice] s) { if (s.len) return sc_write_stdout(&s[0], s.len); return -7; }\n"
    "static int64_t other_arm(const uint8_t[_Slice] s) {\n"
    "    if (s.len == 0) { return -7; } else { return sc_write_stdout(&s[0], s.len); }\n"
    "}\n"
    "static int64_t every_path(const uint8_t[_Slice] s, bool b) {\n"
    "    if (s.len == 0) { if (b) { return -7; } else { return -7; } }\n"
    "    return sc_write_stdout(&s[0], s.len);\n"
    "}\n"
    "static int64_t broken(const uint8_t[_Slice] s) {\n"
    "    int64_t n = -7;\n"
    "    for (int i = 0; i < 1; ++i) { if (s.len == 0) break; n = sc_write_stdout(&s[0], s.len); }\n"
    "    return n;\n"
    "}\n"
    "static int64_t continued(const uint8_t[_Slice] s) {\n"
    "    int64_t n = -7;\n"
    "    for (int i = 0; i < 1; ++i) { if (s.len == 0) continue; n = sc_write_stdout(&s[0], s.len); }\n"
    "    return n;\n"
    "}\n"
    "static int64_t guarded_again(const uint8_t[_Slice] s, const uint8_t[_Slice] t) {\n"
    "    if (s.len == 0) return -7;\n"
    "    s = t;\n"
    "    if (s.len == 0) return -7;\n"
    "    return sc_write_stdout(&s[0], s.len);\n"
    "}\n"
    "static int64_t exits(const uint8_t[_Slice] s) { if (s.len == 0) sc_exit(9); return sc_write_stdout(&s[0], s.len); }\n"
    "static bool all(const uint8_t[_Slice] s, int64_t n) {\n"
    "    return equal(s) == n && reversed(s) == n && below_one(s) == n && at_most_zero(s) == n && negated(s) == n &&\n"
    "           not_unequal(s) == n && either(s) == n && positive(s) == n && unequal(s) == n && truthy(s) == n &&\n"
    "           other_arm(s) == n && every_path(s, true) == n && every_path(s, false) == n && broken(s) == n &&\n"
    "           continued(s) == n && guarded_again(s, s) == n;\n"
    "}\n"
    "int main(void) {\n"
    "    const uint8_t a[2] = { 'o', 'k' };\n"
    "    if (!all(a[0..2], 2) || !all(a[1..1], -7)) return 1;\n"
    "    if (exits(a[0..2]) != 2) return 2;\n"
    "    return (int)exits(a[2..2]);\n"
    "}\n";

typedef struct GuardCase {
    const char *name;
    const char *body; /* Of a function that takes slices s and t and a bool b. */
} GuardCase;

#define WRITE_S " return sc_write_stdout(&s[0], s.len); "
#define COMPARE " return sc_memcmp(&s[0], &t[0], s.len); "

static const GuardCase GUARDS_REJECTED[] = {
    { "no guard", WRITE_S },
    { "branch does not exit", "if (s.len == 0) { b = !b; }" WRITE_S },
    { "exit on some paths", "if (s.len == 0) { if (b) return -7; }" WRITE_S },
    { "guard needs another condition", "if (s.len == 0 && b) return -7;" WRITE_S },
    { "guard on another slice", "if (t.len == 0) return -7;" WRITE_S },
    { "inverted guard", "if (s.len != 0) return -7;" WRITE_S },
    { "guard on another length", "if (s.len == 5) return -7;" WRITE_S },
    { "break leaves for the use", "for (;;) { if (s.len == 0) break; return 0; }" WRITE_S },
    { "continue leaves for the use", "for (int i = 0; i < 1; ++i) { if (s.len == 0) continue; b = !b; }" WRITE_S },
    { "reassigned", "if (s.len == 0) return -7; s = t;" WRITE_S },
    { "reassigned on one path", "if (s.len == 0) return -7; if (b) s = t;" WRITE_S },
    { "sliced again", "if (s.len == 0) return -7; s = s[1..s.len];" WRITE_S },
    { "more than the guard proves", "if (s.len == 0) return -7; return sc_write_stdout(&s[0], 2);" },
    { "next element", "if (s.len == 0) return -7; return sc_write_stdout(&s[1], 1);" },
    /* An equal length covers the other slice only while both keep their values. */
    { "no length test", "if (s.len == 0) return -7;" COMPARE },
    { "equal but maybe empty", "if (s.len != t.len) return -7;" COMPARE },
    { "equal branch falls through", "if (s.len == t.len) { b = !b; } if (s.len == 0) return -7;" COMPARE },
    { "unequal lengths", "if (s.len == t.len || s.len == 0) return -7;" COMPARE },
    { "second slice may be shorter", "if (s.len < t.len || s.len == 0) return -7;" COMPARE },
    { "more than the equal length", "if (s.len != t.len || s.len == 0) return -7; return sc_memcmp(&s[0], &t[0], s.len + 1);" },
    { "first slice reassigned", "if (s.len != t.len || s.len == 0) return -7; s = \"longer\";" COMPARE },
    { "second slice reassigned", "if (s.len != t.len || s.len == 0) return -7; t = \"x\";" COMPARE },
    { "second slice sliced again", "if (s.len != t.len || s.len == 0) return -7; t = t[1..];" COMPARE },
    { "sliced again on one path", "if (s.len != t.len || s.len == 0) return -7; if (b) t = t[..0];" COMPARE },
    { "sliced again by the loop", "if (s.len != t.len || s.len == 0) return -7;\n"
      "for (int i = 0; i < 2; ++i) { if (sc_memcmp(&s[0], &t[0], s.len) != 0) return 1; t = t[1..]; } return 0;" },
    { "sliced again in the bound", "if (s.len != t.len || s.len == 0) return -7;\n"
      "const uint8_t[_Slice] u = t[((t = \"x\").len & 0)..]; return sc_memcmp(&s[0], &u[0], s.len);" },
};

/* Both backends must refuse to write a program, not only the shared checks. */
static void test_empty_slice_guards(const char *compiler, const char *dir) {
    static const char *const BACKENDS[] = { "--backend=filcc", "--backend=native" };
    char src[256], bin[256], generated[256];
    REQUIRE(snprintf(src, sizeof src, "%s/guards.sc", dir) < (int)sizeof src);
    REQUIRE(snprintf(bin, sizeof bin, "%s/guards", dir) < (int)sizeof bin);
    REQUIRE(snprintf(generated, sizeof generated, "%s/guards.c", dir) < (int)sizeof generated);

    char expected[64] = "";
    for (size_t i = 0; i < 17; ++i) strcat(expected, "ok"); /* 16 forms, one of them called twice. */
    for (size_t b = 0; b < 2; ++b) {
        write_text_file(src, GUARDS_ACCEPTED);
        build_bin(compiler, BACKENDS[b], nullptr, bin, src);
        Result r = run_command_timeout((const char *const[]){ bin, nullptr }, 10);
        if (r.status != 9 || strcmp(r.out.data, expected) != 0) {
            fprintf(stderr, "FAIL [builtins_wf_test] slice guards %s: status=%d, out='%s'\n", BACKENDS[b], r.status, r.out.data);
            exit(1);
        }
        free_result(r);
        REQUIRE(unlink(bin) == 0);

        for (size_t i = 0; i < sizeof GUARDS_REJECTED / sizeof *GUARDS_REJECTED; ++i) {
            char program[1024];
            int n = snprintf(program, sizeof program,
                "#include <stddef.h>\n#include <stdint.h>\n"
                "static int64_t f(const uint8_t[_Slice] s, const uint8_t[_Slice] t, bool b) { (void)b; (void)t; %s }\n"
                "int main(void) { const uint8_t a[2] = {}; return (int)f(a[0..2], a[0..0], true); }\n",
                GUARDS_REJECTED[i].body);
            REQUIRE(n > 0 && (size_t)n < sizeof program);
            write_text_file(src, program);
            r = run_command_timeout((const char *const[]){ compiler, "build", "--no-review", BACKENDS[b], "-o", bin, src,
                                                           nullptr }, 60);
            if (r.status != 1 || strstr(r.err.data, "error[SC0225]") == nullptr || access(bin, F_OK) == 0) {
                fprintf(stderr, "FAIL [builtins_wf_test] slice guard '%s' %s: expected SC0225, got status=%d:\n%s\n",
                        GUARDS_REJECTED[i].name, BACKENDS[b], r.status, r.err.data);
                exit(1);
            }
            free_result(r);
            REQUIRE(access(generated, F_OK) != 0);
        }
    }
    printf("PASS [builtins-wf] slice guards: 16 forms prove &s[0], %zu other guards do not prove their use (filcc + native)\n",
           sizeof GUARDS_REJECTED / sizeof *GUARDS_REJECTED);
}

static const char EQUAL_LENGTHS[] =
    "#include <stddef.h>\n"
    "#include <stdint.h>\n"
    "static bool unequal(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {\n"
    "    if (a.len != b.len) return false;\n"
    "    if (a.len == 0) return true;\n"
    "    return sc_memcmp(&a[0], &b[0], a.len) == 0;\n"
    "}\n"
    "static bool symmetric(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {\n"
    "    if (b.len != a.len || a.len == 0) return a.len == b.len;\n"
    "    return sc_memcmp(&a[0], &b[0], b.len) == 0;\n"
    "}\n"
    "static bool guarded(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {\n"
    "    if (a.len == b.len) { if (b.len > 0) return sc_memcmp(&a[0], &b[0], a.len) == 0; return true; }\n"
    "    return false;\n"
    "}\n"
    "static bool in_loop(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {\n"
    "    for (int i = 0; i < 2; ++i) {\n"
    "        if (a.len != b.len) continue;\n"
    "        if (a.len == 0) break;\n"
    "        return sc_memcmp(&a[0], &b[0], a.len) == 0;\n"
    "    }\n"
    "    return a.len == b.len;\n"
    "}\n"
    "static bool rest(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {\n"
    "    if (a.len != b.len) return false;\n"
    "    if (a.len < 2) return a.len == 0 || a[0] == b[0];\n"
    "    return a[0] == b[0] && sc_memcmp(&a[1], &b[1], a.len - 1) == 0;\n"
    "}\n"
    "static bool copied(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {\n"
    "    const uint8_t[_Slice] c = b;\n"
    "    if (a.len != b.len) return false;\n"
    "    if (a.len == 0) return true;\n"
    "    return sc_memcmp(&a[0], &c[0], a.len) == 0;\n"
    "}\n"
    "static bool indexed(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {\n"
    "    if (a.len != b.len) return false;\n"
    "    for (size_t i = 0; i < a.len; i++) { if (a[i] != b[i]) return false; }\n"
    "    return true;\n"
    "}\n"
    "static bool exits(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {\n"
    "    if (a.len != b.len) sc_exit(9);\n"
    "    if (a.len == 0) return true;\n"
    "    return sc_memcmp(&a[0], &b[0], a.len) == 0;\n"
    "}\n"
    "static bool all(const uint8_t[_Slice] a, const uint8_t[_Slice] b, bool same) {\n"
    "    return unequal(a, b) == same && symmetric(a, b) == same && guarded(a, b) == same && in_loop(a, b) == same &&\n"
    "           rest(a, b) == same && copied(a, b) == same && indexed(a, b) == same;\n"
    "}\n"
    "int main(void) {\n"
    "    if (!all(\"abc\", \"abc\", true) || !all(\"\", \"\", true)) return 1;\n"
    "    if (!all(\"abc\", \"abd\", false) || !all(\"abc\", \"ab\", false) || !all(\"\", \"a\", false)) return 2;\n"
    "    if (!exits(\"abc\", \"abc\") || exits(\"abc\", \"abd\")) return 3;\n"
    "    sc_print(sc_strlen(\"ab\") == 2 ? \"equal\" : \"no\");\n"
    "    return exits(\"abc\", \"ab\") ? 4 : 5;\n"
    "}\n";

/* The length test covers t[i] until t changes; after that the index is checked when it runs. */
static const char EQUAL_LENGTHS_LOOP[] =
    "#include <stddef.h>\n#include <stdint.h>\n"
    "static uint8_t f(const uint8_t[_Slice] s, const uint8_t[_Slice] t) {\n"
    "    uint8_t n = 0;\n"
    "    if (s.len != t.len) return n;\n"
    "    %s\n"
    "    for (size_t i = 0; i < s.len; i++) n |= t[i];\n"
    "    return n;\n"
    "}\n"
    "int main(void) { return f(\"\\x01\\x02\", \"\\x04\\x08\") == 12 ? 0 : 1; }\n";

static void test_equal_lengths(const char *compiler, const char *dir) {
    static const char *const BACKENDS[] = { "--backend=filcc", "--backend=native" };
    static const char *const CHANGES[] = { "", "t = t[1..];", "s = \"\\x01\\x02\\x03\";" };
    char src[256], bin[256], unit[256];
    REQUIRE(snprintf(src, sizeof src, "%s/lengths.sc", dir) < (int)sizeof src);
    REQUIRE(snprintf(bin, sizeof bin, "%s/lengths", dir) < (int)sizeof bin);
    REQUIRE(snprintf(unit, sizeof unit, "%s/lengths-unit.c", dir) < (int)sizeof unit);
    for (size_t b = 0; b < 2; ++b) {
        write_text_file(src, EQUAL_LENGTHS);
        build_bin(compiler, BACKENDS[b], nullptr, bin, src);
        Result r = run_command_timeout((const char *const[]){ bin, nullptr }, 10);
        if (r.status != 9 || strcmp(r.out.data, "equal") != 0) {
            fprintf(stderr, "FAIL [builtins_wf_test] equal lengths %s: status=%d, out='%s'\n", BACKENDS[b], r.status, r.out.data);
            exit(1);
        }
        free_result(r);
        REQUIRE(unlink(bin) == 0);

        for (size_t i = 0; i < sizeof CHANGES / sizeof *CHANGES; ++i) {
            char program[1024];
            int n = snprintf(program, sizeof program, EQUAL_LENGTHS_LOOP, CHANGES[i]);
            REQUIRE(n > 0 && (size_t)n < sizeof program);
            write_text_file(src, program);
            build_bin(compiler, BACKENDS[b], nullptr, bin, src);
            r = run_command_timeout((const char *const[]){ bin, nullptr }, 10);
            REQUIRE(i == 0 ? r.status == 0 : r.status == -SIGILL || r.status == -SIGTRAP);
            free_result(r);
            REQUIRE(unlink(bin) == 0);
            if (b != 0) continue;
            r = run_command_timeout((const char *const[]){ compiler, "emit-c", "--no-review", "-o", unit, src, nullptr }, 60);
            REQUIRE(r.status == 0);
            free_result(r);
            Blob text = read_file(unit);
            REQUIRE((strstr(text.data, "(t.ptr[i])") != nullptr) == (i == 0));
            free(text.data);
            REQUIRE(unlink(unit) == 0);
        }
    }
    REQUIRE(unlink(src) == 0);
    puts("PASS [builtins-wf] equal lengths: 8 forms prove both operands and b[i], changing either slice restores the check "
         "(filcc + native)");
}

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "--probe") == 0) {
        return run_wave_b_probe(argv[2]);
    }
    const char *compiler = argc >= 2 ? argv[1] : "./build/safec23";
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);

    char dir[] = "build/tests/builtins-wf.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);

    test_compile_fail_matrix(compiler, dir);
    test_ckd_differential_oracle(compiler, dir);
    test_all_10_extent_builtins(compiler, dir);
    test_fd_slot_concurrency_hammer(dir);
    test_stdlib_and_wave_b_contracts(argv[0], compiler, dir);
    test_empty_slice_guards(compiler, dir);
    test_equal_lengths(compiler, dir);

    puts("PASS [builtins_wf_test] MSC-023 ckd_* precision, 10 EXTENT guards, sc_memcpy aliasing, arity/shadowing & FD concurrency");
    return 0;
}
