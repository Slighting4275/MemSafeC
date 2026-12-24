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
#include "backend/native.h"
#include "common/target.h"
#include "driver/cbackend.h"
#include "driver/frontend.h"
#include "sema/checks.h"
#include "test_process.h"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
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
            (void)unlink(emitted_c);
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

int main(int argc, char **argv) {
    const char *compiler = argc >= 2 ? argv[1] : "./build/safec23";
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);

    char dir[] = "build/tests/builtins-wf.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);

    test_compile_fail_matrix(compiler, dir);
    test_ckd_differential_oracle(compiler, dir);
    test_all_10_extent_builtins(compiler, dir);
    test_fd_slot_concurrency_hammer(dir);

    puts("PASS [builtins_wf_test] MSC-023 ckd_* precision, 10 EXTENT guards, sc_memcpy aliasing, arity/shadowing & FD concurrency");
    return 0;
}
