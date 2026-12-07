/*
 * M1 / M1.5 / M2 / M3 End-to-End Test Runner — Pure ISO C23 (built with Fil-C)
 */

#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

        /* 3. Native build & run */
        char nat_bin[256] = {};
        snprintf(nat_bin, sizeof(nat_bin), "%s/%s_native", OUT_DIR, base);
        const char *nat_argv[] = { SC_BIN, "build", "-o", nat_bin, f, nullptr };
        r = run_cmd(nat_argv);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [build native] %s:\n%s\n", f, r.stderr_buf);
            exit(1);
        }
        sc_proc_free(&r);

        const char *run_nat[] = { nat_bin, nullptr };
        r = run_cmd(run_nat);
        if (r.exit_code != 0) {
            fprintf(stderr, "FAIL [run native] %s: exit %d\n%s\n", f, r.exit_code, r.stderr_buf);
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

        printf("PASS [pass + native + filc] %s\n", f);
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

int main(void) {
    (void)mkdir("build", 0755);
    (void)mkdir(OUT_DIR, 0755);

    test_pass_suite();
    test_fail_suite();
    test_slice_oob_trap();
    test_target_abi_bit_cast();
    test_bindgen();
    puts("ALL M1/M1.5/M2/M3 END-TO-END TESTS PASSED (Fil-C C23 runner)!");
    return 0;
}
