/* Focused Rank #1 MSC-024 Runtime & Native Failure-Contract Test Suite
 * Wired as `make runtime-contract-test`:
 *  1. Backend A (--backend=filcc) vs Native (--backend=native) parity on closed
 *     fds (0/1/2), EBADF/ENOENT/overflow, /dev/full, GD13 3-byte RLIMIT_FSIZE
 *     short-write preservation, and single-write sc_print_f64 formatting.
 *  2. Fil-C injected-fault unit tests for safec23.h & stdlib/arena.h.
 *  3. Native Win64 SC0802 gate for the 7 unsupported syscalls + decoded machine
 *     code checks (no Linux `syscall`, x64_win_write DWORD clamp & BOOL check,
 *     mainCRTStartup checks, AArch64 clock/exit/errno-normalization checks).
 *  4. Native Linux mmap fault-injection (RLIMIT_AS & RLIMIT_DATA -> SIGILL).
 */
#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

extern void run_injected_runtime_faults(void);

static void build_prog(const char *compiler, const char *backend, const char *target_flag,
                       const char *extra_flag, const char *out_path, const char *src_path) {
    const char *argv[12] = {};
    size_t k = 0;
    argv[k++] = compiler;
    argv[k++] = "build";
    argv[k++] = backend;
    argv[k++] = "--no-review";
    if (target_flag != nullptr) argv[k++] = target_flag;
    if (extra_flag != nullptr) argv[k++] = extra_flag;
    argv[k++] = "-o";
    argv[k++] = out_path;
    argv[k++] = src_path;
    argv[k] = nullptr;
    Result r = run_command_timeout(argv, 30);
    if (r.status != 0) {
        fprintf(stderr, "build failed (%s %s):\n%s%s\n", backend, target_flag ? target_flag : "",
                r.out.data, r.err.data);
    }
    REQUIRE(r.status == 0);
    free_result(r);
}

static int run_with_closed_stdio(const char *prog) {
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        close(0);
        close(1);
        close(2);
        char *const argv[] = { (char *)prog, nullptr };
        execv(prog, argv);
        _exit(127);
    }
    int status = 0;
    REQUIRE(waitpid(pid, &status, 0) == pid);
    REQUIRE(WIFEXITED(status));
    return WEXITSTATUS(status);
}

static int run_with_fsize_limit(const char *prog, const char *out_file, rlim_t limit, bool redirect_stderr) {
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        signal(SIGXFSZ, SIG_IGN);
        struct rlimit rl = { limit, limit };
        if (setrlimit(RLIMIT_FSIZE, &rl) != 0) _exit(125);
        if (redirect_stderr) {
            int fd = open(out_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd < 0 || dup2(fd, STDERR_FILENO) < 0) _exit(126);
            close(fd);
        }
        char *const argv[] = { (char *)prog, (char *)out_file, nullptr };
        execv(prog, argv);
        _exit(127);
    }
    int status = 0;
    REQUIRE(waitpid(pid, &status, 0) == pid);
    REQUIRE(WIFEXITED(status));
    return WEXITSTATUS(status);
}

static void test_backend_parity_and_error_contracts(const char *compiler, const char *dir) {
    /* 1a. Closed fd 0/1/2 + invalid descriptors + nonexistent paths + sleep overflow. */
    char src[256], bin_fil[256], bin_nat[256];
    snprintf(src, sizeof src, "%s/closed_stdio.sc", dir);
    snprintf(bin_fil, sizeof bin_fil, "%s/closed_stdio_fil", dir);
    snprintf(bin_nat, sizeof bin_nat, "%s/closed_stdio_nat", dir);

    write_file(src,
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t buf[4] = { 1, 2, 3, 4 };\n"
        "    if (sc_write_stdout(\"hi\", 2u) != -1) return 10;\n"
        "    if (sc_write_stderr(\"err\", 3u) != -1) return 11;\n"
        "    if (sc_read_stdin(&buf[0u], 4u) != -1) return 12;\n"
        "    if (sc_print_f64(-123.456) != -1) return 13;\n"
        "    if (sc_print_i64(-42) != -1) return 14;\n"
        "    if (sc_print_u64(42u) != -1) return 15;\n"
        "    if (sc_print_hex64(0x1234u) != -1) return 16;\n"
        "    if (sc_read_fd(-1, &buf[0u], 1u) != -1) return 17;\n"
        "    if (sc_write_fd(-1, &buf[0u], 1u) != -1) return 18;\n"
        "    if (sc_close_fd(-1) != -1) return 19;\n"
        "    if (sc_open_read(\"/nonexistent/safec23/path\") != -1) return 20;\n"
        "    if (sc_unlink(\"/nonexistent/safec23/path\") != -1) return 21;\n"
        "    if (sc_rename(\"/nonexistent/safec23/a\", \"/nonexistent/safec23/b\") != -1) return 22;\n"
        "    if (sc_sleep_ms(18446744073709551615ULL) != -1) return 23;\n"
        "    return 0;\n"
        "}\n");

    build_prog(compiler, "--backend=filcc", nullptr, nullptr, bin_fil, src);
    build_prog(compiler, "--backend=native", nullptr, nullptr, bin_nat, src);
    REQUIRE(run_with_closed_stdio(bin_fil) == 0);
    REQUIRE(run_with_closed_stdio(bin_nat) == 0);

    /* 1b. /dev/full on stdout and stderr returns exact -1 on both backends. */
    snprintf(src, sizeof src, "%s/dev_full.sc", dir);
    snprintf(bin_fil, sizeof bin_fil, "%s/dev_full_fil", dir);
    snprintf(bin_nat, sizeof bin_nat, "%s/dev_full_nat", dir);
    write_file(src,
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    if (sc_write_stdout(\"abc\", 3u) != -1) return 1;\n"
        "    if (sc_write_stderr(\"xyz\", 3u) != -1) return 2;\n"
        "    if (sc_print_f64(-12.5) != -1) return 3;\n"
        "    return 0;\n"
        "}\n");
    build_prog(compiler, "--backend=filcc", nullptr, nullptr, bin_fil, src);
    build_prog(compiler, "--backend=native", nullptr, nullptr, bin_nat, src);

    const char *bins[2] = { bin_fil, bin_nat };
    for (size_t i = 0; i < 2; ++i) {
        pid_t pid = fork();
        REQUIRE(pid >= 0);
        if (pid == 0) {
            int full = open("/dev/full", O_WRONLY);
            if (full < 0 || dup2(full, STDOUT_FILENO) < 0 || dup2(full, STDERR_FILENO) < 0) _exit(126);
            close(full);
            char *const argv[] = { (char *)bins[i], nullptr };
            execv(bins[i], argv);
            _exit(127);
        }
        int st = 0;
        REQUIRE(waitpid(pid, &st, 0) == pid);
        REQUIRE(WIFEXITED(st) && WEXITSTATUS(st) == 0);
    }

    /* 1c. GD13 3-byte file-limit probe: partial write returns 3 and leaves "ABC",
     *     subsequent write returns -1, on both sc_write_fd and sc_write_stderr. */
    snprintf(src, sizeof src, "%s/short_write.sc", dir);
    snprintf(bin_fil, sizeof bin_fil, "%s/short_write_fil", dir);
    snprintf(bin_nat, sizeof bin_nat, "%s/short_write_nat", dir);
    write_file(src,
        "#include <stdint.h>\n"
        "int main(int argc, char **argv) {\n"
        "    if (argc != 2) return 1;\n"
        "    uint8_t b[7] = { 65, 66, 67, 68, 69, 70, 71 };\n"
        "    int32_t fd = sc_open_write(argv[1u]);\n"
        "    if (fd < 0) return 2;\n"
        "    int64_t first = sc_write_fd(fd, &b[0u], 7u);\n"
        "    int64_t next = sc_write_fd(fd, &b[0u], 1u);\n"
        "    if (sc_close_fd(fd) != 0) return 3;\n"
        "    if (first != 3) return 4;\n"
        "    if (next != -1) return 5;\n"
        "    return 0;\n"
        "}\n");
    build_prog(compiler, "--backend=filcc", nullptr, nullptr, bin_fil, src);
    build_prog(compiler, "--backend=native", nullptr, nullptr, bin_nat, src);
    for (size_t i = 0; i < 2; ++i) {
        char fpath[256];
        snprintf(fpath, sizeof fpath, "%s/fsize_fd_%zu.bin", dir, i);
        REQUIRE(run_with_fsize_limit(bins[i], fpath, 3, false) == 0);
        Blob content = read_file(fpath);
        REQUIRE(content.size == 3 && memcmp(content.data, "ABC", 3) == 0);
        free(content.data);
    }

    /* Same 3-byte file-limit probe on unbuffered stderr. */
    snprintf(src, sizeof src, "%s/short_stderr.sc", dir);
    snprintf(bin_fil, sizeof bin_fil, "%s/short_stderr_fil", dir);
    snprintf(bin_nat, sizeof bin_nat, "%s/short_stderr_nat", dir);
    write_file(src,
        "#include <stdint.h>\n"
        "int main(int argc, char **argv) {\n"
        "    (void)argc; (void)argv;\n"
        "    int64_t first = sc_write_stderr(\"ABCDEFG\", 7u);\n"
        "    int64_t next = sc_write_stderr(\"X\", 1u);\n"
        "    if (first != 3) return 4;\n"
        "    if (next != -1) return 5;\n"
        "    return 0;\n"
        "}\n");
    build_prog(compiler, "--backend=filcc", nullptr, nullptr, bin_fil, src);
    build_prog(compiler, "--backend=native", nullptr, nullptr, bin_nat, src);
    for (size_t i = 0; i < 2; ++i) {
        char fpath[256];
        snprintf(fpath, sizeof fpath, "%s/fsize_err_%zu.bin", dir, i);
        REQUIRE(run_with_fsize_limit(bins[i], fpath, 3, true) == 0);
        Blob content = read_file(fpath);
        REQUIRE(content.size == 3 && memcmp(content.data, "ABC", 3) == 0);
        free(content.data);
    }

    /* 1d. Single-write sc_print_f64 formatting & byte-count parity across all branches. */
    snprintf(src, sizeof src, "%s/print_f64.sc", dir);
    snprintf(bin_fil, sizeof bin_fil, "%s/print_f64_fil", dir);
    snprintf(bin_nat, sizeof bin_nat, "%s/print_f64_nat", dir);
    write_file(src,
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    double z = 0.0;\n"
        "    if (sc_print_f64(0.0) != 8) return 1;\n"
        "    sc_write_stdout(\"|\", 1u);\n"
        "    if (sc_print_f64(-12.345678) != 10) return 2;\n"
        "    sc_write_stdout(\"|\", 1u);\n"
        "    if (sc_print_f64(0.0 / z) != 3) return 3;\n"
        "    sc_write_stdout(\"|\", 1u);\n"
        "    if (sc_print_f64(-1.0 / z) != 4) return 4;\n"
        "    sc_write_stdout(\"|\", 1u);\n"
        "    if (sc_print_f64(1.0e20) != 3) return 5;\n"
        "    sc_write_stdout(\"|\", 1u);\n"
        "    if (sc_print_f64(-1.0e20) != 4) return 6;\n"
        "    return 0;\n"
        "}\n");
    build_prog(compiler, "--backend=filcc", nullptr, nullptr, bin_fil, src);
    build_prog(compiler, "--backend=native", nullptr, nullptr, bin_nat, src);
    const char *expect_f64 = "0.000000|-12.345678|nan|-inf|ovf|-ovf";
    for (size_t i = 0; i < 2; ++i) {
        Result r = run_command_timeout((const char *const[]){ bins[i], nullptr }, 15);
        REQUIRE(r.status == 0 && r.err.size == 0);
        REQUIRE(r.out.size == strlen(expect_f64) && memcmp(r.out.data, expect_f64, r.out.size) == 0);
        free_result(r);
    }

    puts("PASS [runtime-contract] Backend A / Native parity (closed stdio, -1 errors, /dev/full, GD13 short writes, sc_print_f64)");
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

static void test_win64_gate_and_decoded_instructions(const char *compiler, const char *dir) {
    static const struct { const char *label; const char *body; } unsupported_win[] = {
        { "read_stdin", "uint8_t b[4] = {}; return (int)sc_read_stdin(&b[0u], 4u);" },
        { "clock_ns",   "return (int)sc_clock_ns();" },
        { "getpid",     "return sc_getpid();" },
        { "getrandom",  "uint8_t b[4] = {}; return (int)sc_getrandom(&b[0u], 4u);" },
        { "sleep_ms",   "return sc_sleep_ms(1u);" },
        { "unlink",     "return sc_unlink(\"x\");" },
        { "rename",     "return sc_rename(\"a\", \"b\");" },
    };
    char src[256], out[256];
    for (size_t i = 0; i < sizeof unsupported_win / sizeof unsupported_win[0]; ++i) {
        snprintf(src, sizeof src, "%s/win_unsup_%s.sc", dir, unsupported_win[i].label);
        snprintf(out, sizeof out, "%s/win_unsup_%s.exe", dir, unsupported_win[i].label);
        char prog[512];
        snprintf(prog, sizeof prog, "#include <stdint.h>\nint main(void) { %s }\n", unsupported_win[i].body);
        write_file(src, prog);
        Result r = run_command_timeout((const char *const[]){
            compiler, "build", "--backend=native", "--target=x86_64-windows-msvc",
            "--no-review", "-o", out, src, nullptr
        }, 20);
        if (r.status == 0 || strstr(r.err.data, "SC0802") == nullptr ||
            strstr(r.err.data, "unavailable on native Windows") == nullptr) {
            fprintf(stderr, "FAIL Win64 SC0802 gate for %s: status=%d err=%s\n",
                    unsupported_win[i].label, r.status, r.err.data);
            exit(1);
        }
        free_result(r);
    }

    const char *objdump = find_llvm_objdump();

    /* Supported Win64 binary: verify no Linux `syscall`, x64_win_write DWORD_MAX clamp +
     * WriteFile BOOL failure branch, and mainCRTStartup checks. */
    snprintf(src, sizeof src, "%s/win_write.sc", dir);
    snprintf(out, sizeof out, "%s/win_write.exe", dir);
    write_file(src,
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    int64_t a = sc_write_stdout(\"ok\", 2u);\n"
        "    int64_t b = sc_write_stderr(\"er\", 2u);\n"
        "    return (a == 2 && b == 2) ? 0 : 1;\n"
        "}\n");
    build_prog(compiler, "--backend=native", "--target=x86_64-windows-msvc", nullptr, out, src);
    Result dis_win = run_command_timeout((const char *const[]){ objdump, "-d", out, nullptr }, 20);
    REQUIRE(dis_win.status == 0);
    REQUIRE(strstr(dis_win.out.data, "\tsyscall") == nullptr);
    REQUIRE(strstr(dis_win.out.data, "cmova") != nullptr);     /* DWORD_MAX clamp in x64_win_write */
    REQUIRE(strstr(dis_win.out.data, "testl\t%ecx, %ecx") != nullptr ||
            strstr(dis_win.out.data, "testl %ecx, %ecx") != nullptr);
    REQUIRE(strstr(dis_win.out.data, "testq\t%rax, %rax") != nullptr ||
            strstr(dis_win.out.data, "testq %rax, %rax") != nullptr); /* mainCRTStartup null checks */
    REQUIRE(strstr(dis_win.out.data, "ud2") != nullptr);
    free_result(dis_win);

    /* Linux AArch64 binary: verify stp xzr, xzr, [sp], smulh/adds overflow checks,
     * csinv error normalization, and trailing brk #0 on exit. */
    snprintf(src, sizeof src, "%s/a64_sys.sc", dir);
    snprintf(out, sizeof out, "%s/a64_sys.elf", dir);
    write_file(src,
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    int64_t t = sc_clock_ns();\n"
        "    int32_t fd = sc_open_read(\"/nonexistent\");\n"
        "    if (t < 0 || fd == -1) sc_exit(0);\n"
        "    return 1;\n"
        "}\n");
    build_prog(compiler, "--backend=native", "--target=aarch64-linux-gnu", nullptr, out, src);
    Result dis_a64 = run_command_timeout((const char *const[]){ objdump, "-d", out, nullptr }, 20);
    REQUIRE(dis_a64.status == 0);
    REQUIRE(strstr(dis_a64.out.data, "stp\txzr, xzr, [sp]") != nullptr ||
            strstr(dis_a64.out.data, "stp xzr, xzr, [sp]") != nullptr);
    REQUIRE(strstr(dis_a64.out.data, "smulh") != nullptr);
    REQUIRE(strstr(dis_a64.out.data, "csinv") != nullptr);
    REQUIRE(strstr(dis_a64.out.data, "brk\t#0") != nullptr ||
            strstr(dis_a64.out.data, "brk #0") != nullptr);
    free_result(dis_a64);

    puts("PASS [runtime-contract] Win64 7-syscall SC0802 gate, x64_win_write/CRT disassembly, AArch64 clock/exit/errno disassembly");
}

static void test_native_mmap_faults(const char *compiler, const char *dir) {
    char src[256], bin[256];
    snprintf(src, sizeof src, "%s/mmap_fault.sc", dir);
    snprintf(bin, sizeof bin, "%s/mmap_fault", dir);
    write_file(src,
        "#include <stdint.h>\n"
        "struct Large { uint8_t bytes[67108864]; };\n"
        "int main(void) {\n"
        "    sc_write_stdout(\"before\\n\", 7u);\n"
        "    arena A {\n"
        "        sc_write_stdout(\"open\\n\", 5u);\n"
        "        struct Large *p = arena_alloc(A, struct Large);\n"
        "        p->bytes[0u] = 42u;\n"
        "        return p->bytes[0u] == 42u ? 0 : 9;\n"
        "    }\n"
        "}\n");
    build_prog(compiler, "--backend=native", nullptr, "--static-syscall", bin, src);

    Result normal = run_command_timeout((const char *const[]){ bin, nullptr }, 10);
    REQUIRE(normal.status == 0 && strcmp(normal.out.data, "before\nopen\n") == 0);
    free_result(normal);

    Result grow_fail = run_command_timeout((const char *const[]){
        "prlimit", "--as=33554432:33554432", "--", bin, nullptr
    }, 10);
    REQUIRE(grow_fail.status == -SIGILL && strcmp(grow_fail.out.data, "before\nopen\n") == 0);
    free_result(grow_fail);

    Result init_fail = run_command_timeout((const char *const[]){
        "prlimit", "--data=0:0", "--", bin, nullptr
    }, 10);
    REQUIRE(init_fail.status == -SIGILL && strcmp(init_fail.out.data, "before\n") == 0);
    free_result(init_fail);

    puts("PASS [runtime-contract] Native Linux initial & growth mmap faults trap with SIGILL");
}

int main(int argc, char **argv) {
    const char *compiler = argc >= 2 ? argv[1] : "./build/safec23";
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);

    run_injected_runtime_faults();
    puts("PASS [runtime-contract] Injected Fil-C safec23.h & stdlib/arena.h fault probes");

    char dir[] = "build/tests/runtime-contract.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);

    test_backend_parity_and_error_contracts(compiler, dir);
    test_win64_gate_and_decoded_instructions(compiler, dir);
    test_native_mmap_faults(compiler, dir);
    puts("PASS [runtime_contract_test] all Rank #1 MSC-024 runtime & native failure contracts verified");
    return 0;
}
