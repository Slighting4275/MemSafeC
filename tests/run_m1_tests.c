/*
 * M1 / M1.5 / M2 / M3 End-to-End Test Runner — Pure ISO C23 (built with Fil-C)
 */

#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static constexpr char SC_BIN[] = "./build/safec23";
static constexpr char OUT_DIR[] = "build/m1_tests";

typedef struct ScProcResult {
    int exit_code;
    int term_sig;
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
    size_t cap = 4096;
    size_t len = 0;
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
    int out_p[2] = {};
    int err_p[2] = {};
    if (pipe(out_p) != 0 || pipe(err_p) != 0) {
        perror("pipe");
        exit(1);
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        exit(1);
    }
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
    if (WIFEXITED(status)) {
        res.exit_code = WEXITSTATUS(status);
        res.term_sig = 0;
    } else if (WIFSIGNALED(status)) {
        res.exit_code = -WTERMSIG(status);
        res.term_sig = WTERMSIG(status);
    } else {
        res.exit_code = -1;
    }
    return res;
}

static char *read_file_text(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) return nullptr;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    rewind(fp);
    if (sz < 0) { fclose(fp); return nullptr; }
    char *buf = malloc((size_t)sz + 1);
    if (buf == nullptr) abort();
    size_t n = sz > 0 ? fread(buf, 1, (size_t)sz, fp) : 0;
    buf[n] = '\0';
    fclose(fp);
    return buf;
}

static int cmp_str_ptr(const void *a, const void *b) {
    const char *const *sa = a;
    const char *const *sb = b;
    return strcmp(*sa, *sb);
}

static size_t list_sc_files(const char *dir_path, char ***out_paths) {
    DIR *d = opendir(dir_path);
    if (d == nullptr) {
        fprintf(stderr, "FAIL: cannot open directory %s\n", dir_path);
        exit(1);
    }
    char **list = nullptr;
    size_t count = 0, cap = 0;
    struct dirent *ent = nullptr;
    while ((ent = readdir(d)) != nullptr) {
        size_t nlen = strlen(ent->d_name);
        if (nlen < 4 || strcmp(ent->d_name + nlen - 3, ".sc") != 0) continue;
        size_t full_len = strlen(dir_path) + 1 + nlen + 1;
        char *full = malloc(full_len);
        if (full == nullptr) abort();
        snprintf(full, full_len, "%s/%s", dir_path, ent->d_name);
        if (count >= cap) {
            cap = cap == 0 ? 16 : cap * 2;
            char **nl = realloc(list, cap * sizeof(char *));
            if (nl == nullptr) abort();
            list = nl;
        }
        list[count++] = full;
    }
    closedir(d);
    if (count > 1) {
        qsort(list, count, sizeof(char *), cmp_str_ptr);
    }
    *out_paths = list;
    return count;
}

static void get_basename_no_ext(const char *path, char *out, size_t cap) {
    const char *slash = strrchr(path, '/');
    const char *base = slash != nullptr ? slash + 1 : path;
    const char *dot = strrchr(base, '.');
    size_t len = dot != nullptr ? (size_t)(dot - base) : strlen(base);
    if (len >= cap) len = cap - 1;
    memcpy(out, base, len);
    out[len] = '\0';
}

static void test_pass_suite(void) {
    char **files = nullptr;
    size_t n = list_sc_files("tests/pass", &files);
    if (n == 0) {
        fputs("FAIL: no pass tests found\n", stderr);
        exit(1);
    }

    for (size_t i = 0; i < n; ++i) {
        const char *f = files[i];
        char base[128] = {};
        get_basename_no_ext(f, base, sizeof(base));

        /* 1. safec23 check */
        const char *chk_argv[] = { SC_BIN, "check", f, nullptr };
        ScProcResult r = run_cmd(chk_argv);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [check] %s:\n%s\n", f, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);

        /* 2. safec23 emit-c + emitted code assertions */
        char c_out[256] = {};
        snprintf(c_out, sizeof(c_out), "%s/%s.emitted.c", OUT_DIR, base);
        const char *emit_argv[] = { SC_BIN, "emit-c", "-o", c_out, f, nullptr };
        r = run_cmd(emit_argv);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [emit-c] %s:\n%s\n", f, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);

        char *code = read_file_text(c_out);
        if (code == nullptr) {
            fprintf(stderr, "FAIL [emit-c] could not read %s\n", c_out);
            exit(1);
        }
        if (strcmp(base, "02_polonius_nll_fields") == 0 && strstr(code, "restrict") == nullptr) {
            fprintf(stderr, "FAIL [emit-c] expected `restrict` on exclusive mut borrow in %s\n", f);
            exit(1);
        }
        if (strcmp(base, "05_lifetimes_and_cell") == 0 &&
            strstr(code, "struct IntCell *restrict") != nullptr) {
            fprintf(stderr, "FAIL [emit-c] Q7 violation: `restrict` emitted on [[sc::cell]] in %s\n", f);
            exit(1);
        }
        if (strcmp(base, "08_vrp_elision_and_c23") == 0) {
            const char *fn_s = strstr(code, "sum_fast");
            const char *fn_e = fn_s != nullptr ? strstr(fn_s, "int32_t main") : nullptr;
            if (fn_s == nullptr || fn_e == nullptr) {
                fprintf(stderr, "FAIL [VRP] could not locate sum_fast in %s\n", c_out);
                exit(1);
            }
            const char *trap = strstr(fn_s, "SC_TRAP");
            if (trap != nullptr && trap < fn_e) {
                fprintf(stderr, "FAIL [VRP] expected bounds check elided in sum_fast() in %s\n", f);
                exit(1);
            }
        }
        free(code);

        const char *gcc_argv[] = { "gcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Werror",
                                   "-Iinclude", "-Istdlib", "-fsyntax-only", c_out, nullptr };
        r = run_cmd(gcc_argv);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [GCC Backend A] %s:\n%s\n", f, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);

        /* 3. Build and run through the default CLI backend. */
        char default_bin[256] = {};
        snprintf(default_bin, sizeof(default_bin), "%s/%s_default", OUT_DIR, base);
        const char *default_argv[] = { SC_BIN, "build", "-o", default_bin, f, nullptr };
        r = run_cmd(default_argv);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [default build] %s:\n%s\n", f, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);

        const char *run_default[] = { default_bin, nullptr };
        r = run_cmd(run_default);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [run default build] %s: exit %d\n%s\n", f, r.exit_code, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);

        /* 4. Fil-C verify-filc build & run */
        char fil_bin[256] = {};
        snprintf(fil_bin, sizeof(fil_bin), "%s/%s_filc", OUT_DIR, base);
        const char *fil_argv[] = { SC_BIN, "verify-filc", "-o", fil_bin, f, nullptr };
        r = run_cmd(fil_argv);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [verify-filc] %s:\n%s\n", f, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);

        const char *run_fil[] = { fil_bin, nullptr };
        r = run_cmd(run_fil);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [run filc] %s: exit %d\n%s\n", f, r.exit_code, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);

        printf("PASS [GCC + default build + verify-filc] %s\n", f);
        free(files[i]);
    }
    free(files);
}

static void test_fail_suite(void) {
    char **files = nullptr;
    size_t n = list_sc_files("tests/fail", &files);
    if (n == 0) {
        fputs("FAIL: no fail tests found\n", stderr);
        exit(1);
    }

    for (size_t i = 0; i < n; ++i) {
        const char *f = files[i];
        FILE *fp = fopen(f, "rb");
        if (fp == nullptr) exit(1);
        char line[128] = {};
        if (fgets(line, sizeof(line), fp) == nullptr) exit(1);
        fclose(fp);

        if (strncmp(line, "// EXPECT:", 10) != 0) {
            fprintf(stderr, "FAIL: missing // EXPECT: header in %s\n", f);
            exit(1);
        }
        char *code = line + 10;
        while (*code == ' ' || *code == '\t') code++;
        size_t clen = strlen(code);
        while (clen > 0 && (code[clen - 1] == '\n' || code[clen - 1] == '\r' || code[clen - 1] == ' ')) {
            code[--clen] = '\0';
        }

        const char *chk_argv[] = { SC_BIN, "check", f, nullptr };
        ScProcResult r = run_cmd(chk_argv);
        if (r.exit_code == 0) {
            fprintf(stderr, "FAIL [expected rejection %s] %s: compiler succeeded!\n", code, f);
            exit(1);
        }
        if (strstr(r.stderr_buf, code) == nullptr) {
            fprintf(stderr, "FAIL [wrong diagnostic] %s: expected %s, got:\n%s\n", f, code, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);
        printf("PASS [rejected %s] %s\n", code, f);
        free(files[i]);
    }
    free(files);
}

static void test_slice_oob_trap(void) {
    const char *f = "tests/filc_oracle/slice_oob_trap.sc";
    const char *modes[2][2] = {
        { "build", "native" },
        { "verify-filc", "filc" },
    };
    for (int m = 0; m < 2; ++m) {
        char out_bin[256] = {};
        snprintf(out_bin, sizeof(out_bin), "%s/slice_oob_trap_%s", OUT_DIR, modes[m][1]);
        const char *b_argv[] = { SC_BIN, modes[m][0], "-o", out_bin, f, nullptr };
        ScProcResult r = run_cmd(b_argv);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [%s] %s:\n%s\n", modes[m][0], f, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);

        const char *run_argv[] = { out_bin, nullptr };
        r = run_cmd(run_argv);
        if (r.exit_code == 0) {
            fprintf(stderr, "FAIL [oob trap %s] %s: expected trap, got exit 0\n", modes[m][1], f);
            exit(1);
        }
        printf("PASS [oob trap %s exit=%d] %s\n", modes[m][1], r.exit_code, f);
        sc_proc_free(&r);
    }
}

static void test_vrp_reassignment_traps(void) {
    const char *const cases[] = {
        "tests/filc_oracle/vrp_index_reassignment.sc",
        "tests/filc_oracle/vrp_slice_reassignment.sc",
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char emitted[256], bin[256];
        snprintf(emitted, sizeof emitted, "%s/vrp_reassignment_%zu.c", OUT_DIR, i);
        snprintf(bin, sizeof bin, "%s/vrp_reassignment_%zu", OUT_DIR, i);
        const char *emit[] = { SC_BIN, "emit-c", "-o", emitted, cases[i], nullptr };
        ScProcResult r = run_cmd(emit);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [VRP emit-c] %s:\n%s\n", cases[i], r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);
        const char *cc[] = { "cc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib",
                             "-o", bin, emitted, nullptr };
        r = run_cmd(cc);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [VRP C -O3] %s:\n%s\n", cases[i], r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);
        const char *run[] = { bin, nullptr };
        r = run_cmd(run);
        if (r.term_sig != SIGILL) {
            fprintf(stderr, "FAIL [VRP bounds trap] %s: expected SIGILL, got exit %d signal %d\n",
                    cases[i], r.exit_code, r.term_sig);
            exit(1);
        }
        sc_proc_free(&r);
        printf("PASS [VRP bounds trap, Backend A -O3] %s\n", cases[i]);
    }
}

static void test_vrp_address_taken(void) {
    const char *out = "build/m1_tests/vrp_address_taken.c";
    const char *emit[] = { SC_BIN, "emit-c", "-o", out, "tests/filc_oracle/vrp_address_taken.sc", nullptr };
    ScProcResult r = run_cmd(emit);
    if (r.exit_code != 0) {
        fprintf(stderr, "FAIL [VRP mutable borrow]:\n%s\n", r.stderr_buf);
        exit(1);
    }
    sc_proc_free(&r);
    char *code = read_file_text(out);
    const char *index_fn = code != nullptr ? strstr(code, " index_borrow(") : nullptr;
    const char *slice_fn = index_fn != nullptr ? strstr(index_fn, " slice_borrow(") : nullptr;
    const char *index_trap = index_fn != nullptr ? strstr(index_fn, "SC_TRAP()") : nullptr;
    if (slice_fn == nullptr || index_trap == nullptr || index_trap >= slice_fn ||
        strstr(slice_fn, "SC_TRAP()") == nullptr) {
        fprintf(stderr, "FAIL [VRP mutable borrow]: both loops must retain a bounds check\n");
        exit(1);
    }
    free(code);
    puts("PASS [VRP mutable borrow] both loops retain bounds checks");
}

static void expect_command_result(const char *const argv[], int exit_code, int signal, const char *name) {
    ScProcResult r = run_cmd(argv);
    if (r.exit_code != exit_code || r.term_sig != signal) {
        fprintf(stderr, "FAIL [%s]: exit %d, signal %d\n%s\n", name, r.exit_code, r.term_sig, r.stderr_buf);
        exit(1);
    }
    sc_proc_free(&r);
}

static void test_vrp_cfg(void) {
    const char *positive = "tests/vrp/cfg_positive.sc";
    const char *checked = "tests/vrp/cfg_checked.sc";
    const char *positive_c = "build/m1_tests/cfg_positive.c";
    const char *checked_c = "build/m1_tests/cfg_checked.c";
    const char *emit_pos[] = { SC_BIN, "emit-c", "-o", positive_c, positive, nullptr };
    const char *emit_checked[] = { SC_BIN, "emit-c", "-o", checked_c, checked, nullptr };
    expect_command_result(emit_pos, 0, 0, "emit proven indices");
    expect_command_result(emit_checked, 0, 0, "emit retained checks");

    char *text = read_file_text(positive_c);
    char *main_fn = text != nullptr ? strstr(text, " main(") : nullptr;
    char *check = text != nullptr ? strstr(text, "if (_sc_i >=") : nullptr;
    if (main_fn == nullptr || check != nullptr) {
        fputs("FAIL [M6a]: an index check remains in the positive corpus\n", stderr);
        exit(1);
    }
    free(text);

    static const char *const retained[] = {
        "checked_join", "checked_alias", "checked_narrowing", "checked_goto",
        "checked_do_loop", "checked_defer", "checked_short_circuit",
    };
    text = read_file_text(checked_c);
    for (size_t i = 0; i < sizeof retained / sizeof retained[0]; ++i) {
        char name[64];
        snprintf(name, sizeof name, " %s(", retained[i]);
        const char *fn = text != nullptr ? strstr(text, name) : nullptr;
        const char *end = fn != nullptr ? strstr(fn, "\n}") : nullptr;
        const char *trap = fn != nullptr ? strstr(fn, "if (_sc_i >=") : nullptr;
        if (end == nullptr || trap == nullptr || trap >= end) {
            fprintf(stderr, "FAIL [M6a %s]: an index check was elided\n", retained[i]);
            exit(1);
        }
    }
    free(text);

    const char *native = "build/m1_tests/cfg_positive_native";
    const char *oracle = "build/m1_tests/cfg_positive_filc";
    const char *gcc = "build/m1_tests/cfg_positive_gcc";
    const char *trap = "build/m1_tests/cfg_checked_gcc";
    const char *build_native[] = { SC_BIN, "build", "--backend=native", "-o", native, positive, nullptr };
    const char *build_oracle[] = { SC_BIN, "verify-filc", "-o", oracle, positive, nullptr };
    const char *build_gcc[] = { "gcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib",
                                "-o", gcc, positive_c, nullptr };
    const char *build_trap[] = { "gcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib",
                                 "-o", trap, checked_c, nullptr };
    expect_command_result(build_native, 0, 0, "native build");
    expect_command_result(build_oracle, 0, 0, "Fil-C build");
    expect_command_result(build_gcc, 0, 0, "GCC build");
    expect_command_result(build_trap, 0, 0, "GCC build with retained checks");
    const char *const bins[] = { native, oracle, gcc };
    for (size_t i = 0; i < sizeof bins / sizeof bins[0]; ++i) {
        const char *run[] = { bins[i], nullptr };
        expect_command_result(run, 0, 0, bins[i]);
    }
    const char *run_trap[] = { trap, nullptr };
    expect_command_result(run_trap, -SIGILL, SIGILL, "bounds trap after an aliasing write");

    const char *invalid[] = { SC_BIN, "check", "tests/vrp/invalid_extent.sc", nullptr };
    ScProcResult r = run_cmd(invalid);
    size_t extents = 0;
    const char *error = r.stderr_buf;
    while ((error = strstr(error, "error[SC0225]")) != nullptr) {
        ++extents;
        ++error;
    }
    if (r.exit_code != 1 || extents != 13) {
        fprintf(stderr, "FAIL [M6a unproven extents]: expected 13 SC0225 errors, found %zu\n%s\n",
                extents, r.stderr_buf);
        exit(1);
    }
    sc_proc_free(&r);
    puts("PASS [M6a CFG VRP] joins, loops, aliases, conversions and dynamic C buffer extents");
}

static void test_native_loops(void) {
    const char *src = "tests/native_loops.sc";
    const char *x64 = "build/m1_tests/native_loops_x64";
    const char *a64 = "build/m1_tests/native_loops_a64";
    const char *filc = "build/m1_tests/native_loops_filc";
    const char *build_x64[] = { SC_BIN, "build", "--backend=native", "-o", x64, src, nullptr };
    const char *build_a64[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                                "--static-syscall", "-o", a64, src, nullptr };
    const char *build_filc[] = { SC_BIN, "verify-filc", "-o", filc, src, nullptr };
    const char *run_x64[] = { x64, nullptr };
    const char *run_a64[] = { "qemu-aarch64", a64, nullptr };
    const char *run_filc[] = { filc, nullptr };
    expect_command_result(build_x64, 0, 0, "x86-64 loop build");
    expect_command_result(build_a64, 0, 0, "AArch64 loop build");
    expect_command_result(build_filc, 0, 0, "Fil-C loop build");
    expect_command_result(run_x64, 0, 0, "x86-64 loops");
    expect_command_result(run_a64, 0, 0, "AArch64 loops");
    expect_command_result(run_filc, 0, 0, "Fil-C loops");

    const struct {
        const char *label;
        int signal;
        const char *cmd[5];
    } traps[] = {
        { "x86-64 bounds", SIGILL, { x64, "bounds", nullptr } },
        { "x86-64 division", SIGILL, { x64, "divide", "by-zero", nullptr } },
        { "AArch64 bounds", SIGTRAP, { "qemu-aarch64", a64, "bounds", nullptr } },
        { "AArch64 division", SIGTRAP, { "qemu-aarch64", a64, "divide", "by-zero", nullptr } },
    };
    for (size_t i = 0; i < sizeof traps / sizeof traps[0]; ++i) {
        ScProcResult r = run_cmd(traps[i].cmd);
        if (r.term_sig != traps[i].signal || strcmp(r.stdout_buf, "loop entered\n") != 0) {
            fprintf(stderr, "FAIL [%s loop trap order]: signal %d, output %s\n", traps[i].label, r.term_sig, r.stdout_buf);
            exit(1);
        }
        sc_proc_free(&r);
    }
    puts("PASS [M6b native loops] zero trips, aliasing writes, bounds and division trap order on x86-64 and AArch64");
}

static void test_target_abi_bit_cast(void) {
    char src_path[256] = {};
    snprintf(src_path, sizeof(src_path), "%s/target_long_bitcast.sc", OUT_DIR);
    FILE *fp = fopen(src_path, "wb");
    if (fp == nullptr) exit(1);
    fputs("#include <stdint.h>\n"
          "int main(void) {\n"
          "    int32_t x = 42;\n"
          "    long y = sc_bit_cast(long, x);\n"
          "    return (int)y - 42;\n"
          "}\n", fp);
    fclose(fp);

    const char *win_argv[] = { SC_BIN, "check", "--target=x86_64-windows-msvc", src_path, nullptr };
    ScProcResult r = run_cmd(win_argv);
    if (r.exit_code != 0) {
        fprintf(stderr, "FAIL [target win64 bit_cast]:\n%s\n", r.stderr_buf);
        exit(1);
    }
    sc_proc_free(&r);

    const char *lin_argv[] = { SC_BIN, "check", "--target=x86_64-linux-gnu", src_path, nullptr };
    r = run_cmd(lin_argv);
    if (r.exit_code == 0 || strstr(r.stderr_buf, "SC0209") == nullptr) {
        fprintf(stderr, "FAIL [target linux64 bit_cast expected SC0209]: rc=%d\n%s\n",
                r.exit_code, r.stderr_buf);
        exit(1);
    }
    sc_proc_free(&r);
    puts("PASS [target ABI --target=x86_64-windows-msvc vs x86_64-linux-gnu] sc_bit_cast(long, int32_t)");
}

static void test_bindgen(void) {
    char hdr_path[256] = {};
    snprintf(hdr_path, sizeof(hdr_path), "%s/sample_c.h", OUT_DIR);
    FILE *fp = fopen(hdr_path, "wb");
    if (fp == nullptr) exit(1);
    fputs("extern int c_sum(const int *buf, size_t n);\n"
          "extern void *c_open(const char *path);\n", fp);
    fclose(fp);

    const char *bg_argv[] = { SC_BIN, "bindgen", hdr_path, nullptr };
    ScProcResult r = run_cmd(bg_argv);
    if (r.exit_code != 0 ||
        strstr(r.stdout_buf, "sc::ffi_contract") == nullptr ||
        strstr(r.stdout_buf, "_Nullable") == nullptr) {
        fprintf(stderr, "FAIL [bindgen]: rc=%d\n%s\n%s\n", r.exit_code, r.stdout_buf, r.stderr_buf);
        exit(1);
    }
    sc_proc_free(&r);
    puts("PASS [bindgen] generated draft FFI contracts from C23 header");
}

static void expect_recursion_result(const char *path, const char *option, const char *diagnostic) {
    const char *argv[] = { SC_BIN, "check", path, option, nullptr };
    ScProcResult r = run_cmd(argv);
    const char *first_line_end = strchr(r.stderr_buf, '\n');
    if (r.exit_code != (diagnostic == nullptr ? 0 : 1) ||
        (diagnostic != nullptr &&
         (strstr(r.stderr_buf, diagnostic) == nullptr || strstr(r.stderr_buf, path) == nullptr ||
          first_line_end == nullptr || strstr(first_line_end, "error[") != nullptr))) {
        fprintf(stderr, "FAIL [recursion limit] %s (%s): rc=%d\n%s\n",
                path, option == nullptr ? "default" : option, r.exit_code, r.stderr_buf);
        exit(1);
    }
    sc_proc_free(&r);
}

static void test_recursion_limits(void) {
    const struct {
        const char *name;
        const char *prefix;
        const char *open;
        const char *body;
        const char *close;
        const char *suffix;
    } cases[] = {
        { "parentheses", "int main(void) { return\n", "(\n", "0\n", ")\n", "; }\n" },
        { "unary", "int main(void) { return\n", "!\n", "0\n", "", "; }\n" },
        { "conditional", "int main(void) { return\n", "1 ? 0 :\n", "0\n", "", "; }\n" },
        { "blocks", "int main(void) {\n", "{\n", "return 0;\n", "}\n", "}\n" },
        { "statements", "int main(void) {\n", "if (1)\n", "return 0;\n", "", "return 1; }\n" },
        { "typeof", "", "typeof(\n", "int\n", ")\n", "main(void) { return 0; }\n" },
        { "pointers", "int main(void) { int\n", "*\n", "p;\n", "", "return 0; }\n" },
        { "binary", "int main(void) { return 0\n", "+ 1\n", "", "", "; }\n" },
        { "bitwidth", "struct Bits { unsigned int bit : 1\n", "+ 0\n", "", "", "; };\n" },
    };
    const char *exceeded = "error[SC0011]: compiler recursion depth limit exceeded";
    char path[256];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        snprintf(path, sizeof path, "%s/recursion_%s.sc", OUT_DIR, cases[i].name);
        FILE *fp = fopen(path, "wb");
        if (fp == nullptr) exit(1);
        fputs(cases[i].prefix, fp);
        for (size_t n = 0; n < 1024; ++n) fputs(cases[i].open, fp);
        fputs(cases[i].body, fp);
        for (size_t n = 0; n < 1024; ++n) fputs(cases[i].close, fp);
        fputs(cases[i].suffix, fp);
        if (fclose(fp) != 0) exit(1);
        expect_recursion_result(path, nullptr, exceeded);
    }

#ifdef __linux__
    struct rlimit stack = {};
    if (getrlimit(RLIMIT_STACK, &stack) != 0) exit(1);
    struct rlimit reduced = stack;
    if (reduced.rlim_cur > 1024 * 1024) reduced.rlim_cur = 1024 * 1024;
    if (setrlimit(RLIMIT_STACK, &reduced) != 0) exit(1);
    expect_recursion_result("build/m1_tests/recursion_parentheses.sc", "--recursion-limit=256", "error[SC0011]");
    if (setrlimit(RLIMIT_STACK, &stack) != 0) exit(1);
#endif

    const char *aliases = "build/m1_tests/recursion_typedefs.sc";
    FILE *fp = fopen(aliases, "wb");
    if (fp == nullptr) exit(1);
    fputs("typedef int T0;\n", fp);
    for (size_t n = 1; n <= 150; ++n) fprintf(fp, "typedef T%zu *T%zu;\n", n - 1, n);
    fputs("int main(void) { T150 p; return 0; }\n", fp);
    if (fclose(fp) != 0) exit(1);
    expect_recursion_result(aliases, nullptr,
                            "error[SC0011]: compiler recursion depth limit exceeded (limit 128)");
    expect_recursion_result(aliases, "--recursion-limit=256", nullptr);

    const char *records = "build/m1_tests/recursion_records.sc";
    fp = fopen(records, "wb");
    if (fp == nullptr) exit(1);
    fputs("struct R0 { int value; };\n", fp);
    for (size_t n = 1; n <= 150; ++n) {
        fprintf(fp, "struct R%zu { struct R%zu member; };\n", n, n - 1);
    }
    if (fclose(fp) != 0) exit(1);
    expect_recursion_result(records, nullptr, exceeded);
    expect_recursion_result(records, "--recursion-limit=256", nullptr);

    const char *recursive_record = "build/m1_tests/recursion_record_cycle.sc";
    fp = fopen(recursive_record, "wb");
    if (fp == nullptr) exit(1);
    fputs("struct Node { const struct Node *_Nullable next; };\n"
          "const struct Node root = { .next = nullptr };\n", fp);
    if (fclose(fp) != 0) exit(1);
    expect_recursion_result(recursive_record, nullptr, nullptr);

    const char *member = "build/m1_tests/recursion_mir_place.sc";
    fp = fopen(member, "wb");
    if (fp == nullptr) exit(1);
    fputs("struct Pair { int value; };\n"
          "int main(void) { struct Pair p = { .value = 0 }; return p.value; }\n", fp);
    if (fclose(fp) != 0) exit(1);
    expect_recursion_result(member, "--recursion-limit=4",
                            "error[SC0011]: compiler recursion depth limit exceeded (limit 4)");
    expect_recursion_result(member, "--recursion-limit=8", nullptr);
    puts("PASS [recursion limit] parser, type checker, constant evaluation and MIR lowering");
}

int main(void) {
    (void)mkdir("build", 0755);
    (void)mkdir(OUT_DIR, 0755);

    test_pass_suite();
    test_fail_suite();
    test_slice_oob_trap();
    test_vrp_reassignment_traps();
    test_vrp_address_taken();
    test_vrp_cfg();
    test_native_loops();
    test_target_abi_bit_cast();
    test_bindgen();
    test_recursion_limits();
    puts("ALL M1/M1.5/M2/M3 END-TO-END TESTS PASSED (Fil-C C23 runner)!");
    return 0;
}
