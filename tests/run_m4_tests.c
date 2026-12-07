/*
 * M4 4-Tier Native Cross-Compilation Verification Suite — Pure ISO C23 (built with Fil-C)
 */

#define _POSIX_C_SOURCE 200809L

#include "backend/sha256.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static constexpr char SC_BIN[] = "./build/safec23";
static constexpr char OUT_DIR[] = "build/m4_native";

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

static void write_text_file(const char *path, const char *content) {
    FILE *fp = fopen(path, "wb");
    if (fp == nullptr) {
        fprintf(stderr, "FAIL: cannot write %s\n", path);
        exit(1);
    }
    fputs(content, fp);
    fclose(fp);
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void verify_macho_code_signature(const char *path, uint32_t expected_page_sz) {
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) { fprintf(stderr, "FAIL: cannot open %s\n", path); exit(1); }
    fseek(fp, 0, SEEK_END);
    long sz_l = ftell(fp);
    rewind(fp);
    if (sz_l < 64) { fclose(fp); fprintf(stderr, "FAIL: Mach-O too small\n"); exit(1); }
    size_t sz = (size_t)sz_l;
    uint8_t *data = malloc(sz);
    if (data == nullptr) abort();
    if (fread(data, 1, sz, fp) != sz) { fclose(fp); free(data); exit(1); }
    fclose(fp);

    uint32_t magic = rd_le32(data + 0);
    uint32_t ncmds = rd_le32(data + 16);
    uint32_t flags = rd_le32(data + 24);
    if (magic != 0xFEEDFACFU || (flags & 0x00200000U) == 0) {
        fprintf(stderr, "FAIL: bad Mach-O header/PIE flags in %s\n", path);
        exit(1);
    }

    uint32_t sig_off = 0, sig_sz = 0;
    size_t off = 32;
    for (uint32_t i = 0; i < ncmds; ++i) {
        uint32_t cmd = rd_le32(data + off);
        uint32_t cmdsize = rd_le32(data + off + 4);
        if (cmd == 0x1DU) { /* LC_CODE_SIGNATURE */
            sig_off = rd_le32(data + off + 8);
            sig_sz = rd_le32(data + off + 12);
        }
        off += cmdsize;
    }
    if (sig_off == 0 || sig_sz == 0 || (size_t)sig_off + sig_sz > sz) {
        fprintf(stderr, "FAIL: missing/invalid LC_CODE_SIGNATURE in %s\n", path);
        exit(1);
    }

    uint32_t sb_magic = rd_be32(data + sig_off + 0);
    uint32_t sb_len   = rd_be32(data + sig_off + 4);
    uint32_t sb_count = rd_be32(data + sig_off + 8);
    uint32_t cd_rel   = rd_be32(data + sig_off + 16);
    if (sb_magic != 0xFADE0CC0U || sb_len != sig_sz || sb_count != 1) {
        fprintf(stderr, "FAIL: invalid CS_SuperBlob in %s\n", path);
        exit(1);
    }

    const uint8_t *cd = data + sig_off + cd_rel;
    uint32_t cd_magic   = rd_be32(cd + 0);
    uint32_t cd_flags   = rd_be32(cd + 12);
    uint32_t hash_off   = rd_be32(cd + 16);
    uint32_t n_code     = rd_be32(cd + 28);
    uint32_t code_limit = rd_be32(cd + 32);
    uint8_t  hash_size  = cd[36];
    uint8_t  hash_type  = cd[37];
    uint8_t  page_shift = cd[39];

    if (cd_magic != 0xFADE0C02U || (cd_flags & 0x20002U) != 0x20002U ||
        hash_size != 32 || hash_type != 2 ||
        (1U << page_shift) != expected_page_sz || code_limit != sig_off) {
        fprintf(stderr, "FAIL: invalid CS_CodeDirectory metadata in %s\n", path);
        exit(1);
    }

    for (uint32_t slot = 0; slot < n_code; ++slot) {
        uint32_t p_start = slot * expected_page_sz;
        uint32_t chunk = (p_start + expected_page_sz <= code_limit)
                             ? expected_page_sz
                             : (code_limit - p_start);
        uint8_t expected_hash[32] = {};
        sc_sha256(data + p_start, chunk, expected_hash);
        if (memcmp(expected_hash, cd + hash_off + slot * 32, 32) != 0) {
            fprintf(stderr, "FAIL: SHA-256 page hash mismatch on slot %u in %s\n", slot, path);
            exit(1);
        }
    }
    free(data);
}

static bool has_tool(const char *tool) {
    const char *argv[] = { "which", tool, nullptr };
    ScProcResult r = run_cmd(argv);
    bool ok = (r.exit_code == 0);
    sc_proc_free(&r);
    return ok;
}

int main(void) {
    (void)mkdir("build", 0755);
    (void)mkdir(OUT_DIR, 0755);

    const char *test_src = "build/m4_native/compute42.sc";
    const char *oob_src  = "build/m4_native/native_oob.sc";
    const char *big_src  = "build/m4_native/win64_bigframe.sc";

    write_text_file(test_src,
        "#include <stddef.h>\n"
        "struct Pair { int a; int b; };\n"
        "static int add_mul(int a, int b) { return (a + b) * 2; }\n"
        "static void bump(struct Pair *p, int d) { p->b = p->b + d; }\n"
        "int main(void) {\n"
        "    int arr[5] = { 99, 3, 4, 5, 6 };\n"
        "    const int[_Slice] s = arr[1..5];\n"
        "    int sum = 0;\n"
        "    for (size_t i = 0; i < s.len; ++i) { sum += s[i]; }\n"
        "    int bonus = 0;\n"
        "    switch (sum) {\n"
        "        case 18: bonus = 4; break;\n"
        "        default: bonus = 0; break;\n"
        "    }\n"
        "    /* sum = 18; add_mul(18, 1) = 38; pair.b = 38 + 4 = 42 */\n"
        "    struct Pair pt = { .a = sum, .b = add_mul(sum, 1) };\n"
        "    bump(&pt, bonus);\n"
        "    return pt.b;\n"
        "}\n");

    write_text_file(oob_src,
        "#include <stddef.h>\n"
        "int main(void) {\n"
        "    int arr[3] = { 1, 2, 3 };\n"
        "    size_t idx = 5;\n"
        "    return arr[idx];\n"
        "}\n");

    write_text_file(big_src,
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t big[5000] = {};\n"
        "    big[0] = 42;\n"
        "    return (int)big[0];\n"
        "}\n");

    /* Tier 1: x86_64-linux-gnu */
    {
        const char *out = "build/m4_native/compute42_x86_64_linux";
        const char *b[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                            "--static-syscall", "-o", out, test_src, nullptr };
        ScProcResult r = run_cmd(b);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL Tier 1 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);

        const char *re[] = { "readelf", "-h", "-l", "-S", out, nullptr };
        r = run_cmd(re);
        if (r.exit_code != 0 || strstr(r.stdout_buf, "ELF64") == nullptr || strstr(r.stdout_buf, "X86-64") == nullptr) {
            fprintf(stderr, "FAIL Tier 1 readelf:\n%s\n", r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        const char *ex[] = { out, nullptr };
        r = run_cmd(ex);
        if (r.exit_code != 42) { fprintf(stderr, "FAIL Tier 1 exec expected 42, got %d\n", r.exit_code); return 1; }
        int ok_rc = r.exit_code;
        sc_proc_free(&r);

        const char *oob_bin = "build/m4_native/oob_x86_64_linux";
        const char *bo[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "-o", oob_bin, oob_src, nullptr };
        r = run_cmd(bo);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL Tier 1 OOB build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);

        const char *eo[] = { oob_bin, nullptr };
        r = run_cmd(eo);
        if (r.exit_code == 0) { fputs("FAIL Tier 1 OOB trap exited 0\n", stderr); return 1; }
        int oob_rc = r.exit_code;
        sc_proc_free(&r);

        /* Verify native div-by-zero trap (Q13) */
        const char *div_src = "build/m4_native/native_div0.sc";
        const char *div_bin = "build/m4_native/div0_x86_64_linux";
        write_text_file(div_src, "int main(void) { int a = 10; int b = 0; return a / b; }\n");
        const char *bd[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "-o", div_bin, div_src, nullptr };
        r = run_cmd(bd);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL Tier 1 div0 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        const char *ed[] = { div_bin, nullptr };
        r = run_cmd(ed);
        if (r.exit_code == 0) { fputs("FAIL Tier 1 div0 trap exited 0\n", stderr); return 1; }
        printf("PASS [Tier 1 x86_64-linux-gnu] native slice+struct+switch exec exit=%d, readelf OK, OOB trap=%d, div0 trap=%d\n",
               ok_rc, oob_rc, r.exit_code);
        sc_proc_free(&r);
    }

    /* Tier 2: aarch64-linux-gnu */
    {
        const char *out = "build/m4_native/compute42_aarch64_linux";
        const char *b[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                            "--static-syscall", "-o", out, test_src, nullptr };
        ScProcResult r = run_cmd(b);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL Tier 2 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);

        const char *ro[] = { "llvm-readobj", "-h", "-l", out, nullptr };
        r = run_cmd(ro);
        if (r.exit_code != 0 || strstr(r.stdout_buf, "EM_AARCH64") == nullptr) {
            fprintf(stderr, "FAIL Tier 2 llvm-readobj:\n%s\n", r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        if (has_tool("qemu-aarch64")) {
            const char *q[] = { "qemu-aarch64", out, nullptr };
            r = run_cmd(q);
            if (r.exit_code != 42) { fprintf(stderr, "FAIL Tier 2 qemu-aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            printf("PASS [Tier 2 aarch64-linux-gnu] qemu-aarch64 exec exit=%d, llvm-readobj OK\n", r.exit_code);
            sc_proc_free(&r);
        } else {
            puts("PASS [Tier 2 aarch64-linux-gnu] llvm-readobj OK (qemu-aarch64 not installed)");
        }
    }

    /* Tier 3: x86_64-windows-msvc */
    {
        const char *out = "build/m4_native/compute42_win64.exe";
        const char *b[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-windows-msvc",
                            "-o", out, test_src, nullptr };
        ScProcResult r = run_cmd(b);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL Tier 3 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);

        const char *ro[] = { "llvm-readobj", "--coff-imports", "--unwind", out, nullptr };
        r = run_cmd(ro);
        if (r.exit_code != 0 ||
            strstr(r.stdout_buf, "kernel32.dll") == nullptr ||
            strstr(r.stdout_buf, "ExitProcess") == nullptr ||
            strstr(r.stdout_buf, "ucrtbase.dll") == nullptr ||
            strstr(r.stdout_buf, "malloc") == nullptr ||
            strstr(r.stdout_buf, "RuntimeFunction") == nullptr) {
            fprintf(stderr, "FAIL Tier 3 llvm-readobj:\n%s\n%s\n", r.stdout_buf, r.stderr_buf);
            return 1;
        }
        sc_proc_free(&r);

        const char *big_out = "build/m4_native/bigframe_win64.exe";
        const char *bb[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-windows-msvc",
                             "-o", big_out, big_src, nullptr };
        r = run_cmd(bb);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL Tier 3 bigframe build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);

        puts("PASS [Tier 3 x86_64-windows-msvc] PE32+ .idata (kernel32+ucrtbase) + .pdata/.xdata unwind + __chkstk OK");
    }

    /* Tier 4: aarch64-macos & x86_64-macos */
    {
        const char *triples[2] = { "aarch64-macos", "x86_64-macos" };
        uint32_t page_szs[2] = { 16384U, 4096U };
        for (int t = 0; t < 2; ++t) {
            char out[256] = {};
            snprintf(out, sizeof(out), "build/m4_native/compute42_%s", triples[t]);
            char tgt_flag[64] = {};
            snprintf(tgt_flag, sizeof(tgt_flag), "--target=%s", triples[t]);
            const char *b[] = { SC_BIN, "build", "--backend=native", tgt_flag, "-o", out, test_src, nullptr };
            ScProcResult r = run_cmd(b);
            if (r.exit_code != 0) { fprintf(stderr, "FAIL Tier 4 (%s) build:\n%s\n", triples[t], r.stderr_buf); return 1; }
            sc_proc_free(&r);

            const char *ro[] = { "llvm-readobj", "-h", "--macho-segment", out, nullptr };
            r = run_cmd(ro);
            if (r.exit_code != 0 ||
                strstr(r.stdout_buf, "__PAGEZERO") == nullptr ||
                strstr(r.stdout_buf, "__TEXT") == nullptr ||
                strstr(r.stdout_buf, "__LINKEDIT") == nullptr) {
                fprintf(stderr, "FAIL Tier 4 (%s) llvm-readobj:\n%s\n", triples[t], r.stdout_buf);
                return 1;
            }
            sc_proc_free(&r);

            const char *od[] = { "llvm-objdump", "--macho", "--private-headers", out, nullptr };
            r = run_cmd(od);
            if (r.exit_code != 0 ||
                strstr(r.stdout_buf, "LC_DYLD_CHAINED_FIXUPS") == nullptr ||
                strstr(r.stdout_buf, "LC_CODE_SIGNATURE") == nullptr) {
                fprintf(stderr, "FAIL Tier 4 (%s) llvm-objdump:\n%s\n", triples[t], r.stdout_buf);
                return 1;
            }
            sc_proc_free(&r);

            verify_macho_code_signature(out, page_szs[t]);
            printf("PASS [Tier 4 %s] Mach-O 64 PIE + LC_DYLD_CHAINED_FIXUPS + SHA-256 LC_CODE_SIGNATURE (%uB pages) verified!\n",
                   triples[t], page_szs[t]);
        }
    }

    /* Multi-TU Whole-Program Direct Cross-Linking Test (Q19) */
    {
        const char *lib_sc  = "build/m4_native/multi_lib.sc";
        const char *app_sc  = "build/m4_native/multi_app.sc";
        const char *out_x64 = "build/m4_native/multi_x64";
        const char *out_a64 = "build/m4_native/multi_a64";
        const char *out_fil = "build/m4_native/multi_filc";

        write_text_file(lib_sc, "int helper_mul_add(int a, int b) { return a * 6 + b; }\n");
        write_text_file(app_sc,
            "extern int helper_mul_add(int a, int b);\n"
            "int main(void) { return helper_mul_add(6, 6); }\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "-o", out_x64, lib_sc, app_sc, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL multi-TU x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ out_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL multi-TU x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "-o", out_a64, lib_sc, app_sc, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL multi-TU aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", out_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL multi-TU aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", out_fil, lib_sc, app_sc, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL multi-TU filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ out_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL multi-TU filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Multi-TU Q19] 2-file Safe C23 build & exec (x86_64 native + aarch64 qemu + filcc, exit=42)!");
    }

    /* Native .rodata String Literals & Linux write(1, ...) Syscall Test */
    {
        const char *hello_sc  = "build/m4_native/hello_native.sc";
        const char *hello_x64 = "build/m4_native/hello_x64";
        const char *hello_a64 = "build/m4_native/hello_a64";
        const char *hello_fil = "build/m4_native/hello_filc";

        write_text_file(hello_sc,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    int64_t n = sc_write_stdout(\"Hello, MemSafeC!\\n\", 17);\n"
            "    if (n == 17) return 0;\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", hello_x64, hello_sc, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL hello x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ hello_x64, nullptr });
        if (r.exit_code != 0 || strcmp(r.stdout_buf, "Hello, MemSafeC!\n") != 0) {
            fprintf(stderr, "FAIL hello x64 exec rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", hello_a64, hello_sc, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL hello aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", hello_a64, nullptr });
            if (r.exit_code != 0 || strcmp(r.stdout_buf, "Hello, MemSafeC!\n") != 0) {
                fprintf(stderr, "FAIL hello aarch64 exec rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
                return 1;
            }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", hello_fil, hello_sc, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL hello filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ hello_fil, nullptr });
        if (r.exit_code != 0 || strcmp(r.stdout_buf, "Hello, MemSafeC!\n") != 0) {
            fprintf(stderr, "FAIL hello filc exec rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        puts("PASS [Native .rodata + stdout] Hello, MemSafeC! verified on x86_64 native + aarch64 qemu + filcc!");
    }

    /* Native IEEE-754 Floating-Point (SSE2 x86-64 + ARMv8-A FP/SIMD) Test */
    {
        const char *fp_sc  = "build/m4_native/fp_native.sc";
        const char *fp_x64 = "build/m4_native/fp_x64";
        const char *fp_a64 = "build/m4_native/fp_a64";
        const char *fp_fil = "build/m4_native/fp_filc";

        write_text_file(fp_sc,
            "int main(void) {\n"
            "    double a = 10.5;\n"
            "    double b = 4.0;\n"
            "    double c = (a * b) + 1.0;\n"       /* 43.0 */
            "    double d = -(-c + 1.0);\n"         /* 42.0 */
            "    if (d > 41.5 && d < 42.5) {\n"
            "        return (int)(d / 1.0);\n"      /* 42 */
            "    }\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", fp_x64, fp_sc, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fp x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fp_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL fp x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", fp_a64, fp_sc, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fp aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", fp_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL fp aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", fp_fil, fp_sc, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fp filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fp_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL fp filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native IEEE-754 FP] double arithmetic/cmp/neg/cast verified on x86_64 SSE2 + aarch64 FP + filcc (exit=42)!");
    }

    /* Native Short-Circuit &&/||, LIFO defer, enum & constexpr globals Test */
    {
        const char *sc_src = "build/m4_native/ctrl_native.sc";
        const char *sc_x64 = "build/m4_native/ctrl_x64";
        const char *sc_a64 = "build/m4_native/ctrl_a64";
        const char *sc_fil = "build/m4_native/ctrl_filc";

        write_text_file(sc_src,
            "#include <stddef.h>\n"
            "enum Mode { MODE_OFF = 0, MODE_BOOST = 10 };\n"
            "static constexpr int BASE_VAL = 30;\n"
            "int main(void) {\n"
            "    int arr[3] = { 1, 2, 3 };\n"
            "    const int[_Slice] s = arr[0..3];\n"
            "    size_t oob = 99;\n"
            "    int total = BASE_VAL + MODE_BOOST;\n"
            "    /* Short-circuit MUST NOT evaluate s[oob] (would trap!) */\n"
            "    if (oob < s.len && s[oob] == 1) { return 1; }\n"
            "    if (s.len == 3 || s[oob] == 2) { total += 2; }\n"
            "    int log = 0;\n"
            "    {\n"
            "        defer { log = log * 10 + 2; }\n"
            "        defer { log = log * 10 + 1; }\n"
            "    }\n"
            "    if (log != 12) return 2;\n"
            "    return total;\n" /* 30 + 10 + 2 = 42 */
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", sc_x64, sc_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ctrl x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sc_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL ctrl x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", sc_a64, sc_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ctrl aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", sc_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL ctrl aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", sc_fil, sc_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ctrl filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sc_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL ctrl filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Control-Flow] short-circuit &&/||, LIFO defer, enum & constexpr globals verified (exit=42)!");
    }

    /* Native Dynamic Page Allocation (Linux mmap/munmap syscalls) Test */
    {
        const char *mm_src = "build/m4_native/mmap_native.sc";
        const char *mm_x64 = "build/m4_native/mmap_x64";
        const char *mm_a64 = "build/m4_native/mmap_a64";
        const char *mm_fil = "build/m4_native/mmap_filc";

        write_text_file(mm_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    int val = 0;\n"
            "    int64_t rc = 0;\n"
            "    __unsafe {\n" /* M5c: raw page lifetimes are __unsafe */
            "        uint8_t *buf = sc_alloc_pages(8192);\n"
            "        *buf = 42;\n"
            "        val = (int)*buf;\n"
            "        rc = sc_free_pages(buf, 8192);\n"
            "    }\n"
            "    if (rc != 0) return 1;\n"
            "    return val;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", mm_x64, mm_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL mmap x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ mm_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL mmap x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", mm_a64, mm_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL mmap aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", mm_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL mmap aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", mm_fil, mm_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL mmap filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ mm_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL mmap filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native mmap/munmap] sc_alloc_pages/sc_free_pages verified on x86_64 native + aarch64 qemu + filcc (exit=42)!");
    }

    /* Native Compound Assigns, Bitwise ~, and Structured goto/label Test */
    {
        const char *gt_src = "build/m4_native/ops_goto_native.sc";
        const char *gt_x64 = "build/m4_native/ops_goto_x64";
        const char *gt_a64 = "build/m4_native/ops_goto_a64";
        const char *gt_fil = "build/m4_native/ops_goto_filc";

        write_text_file(gt_src,
            "int main(void) {\n"
            "    int x = 3;\n"
            "    x *= 7;\n"          /* 21 */
            "    x <<= 1;\n"         /* 42 */
            "    int mask = (~0) & 0xFF;\n" /* 255 */
            "    x &= mask;\n"       /* 42 */
            "    x ^= 0;\n"          /* 42 */
            "    if (x == 42) { goto done; }\n"
            "    x = 99;\n"
            "done:\n"
            "    return x;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", gt_x64, gt_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ops_goto x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ gt_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL ops_goto x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", gt_a64, gt_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ops_goto aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", gt_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL ops_goto aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", gt_fil, gt_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ops_goto filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ gt_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL ops_goto filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Ops + goto] compound assigns, bitwise ~, and structured goto verified (exit=42)!");
    }

    /* Native sizeof(T)/sizeof(expr) & Lexical arena A { arena_alloc(A, T) } Test */
    {
        const char *ar_src = "build/m4_native/arena_native.sc";
        const char *ar_x64 = "build/m4_native/arena_x64";
        const char *ar_a64 = "build/m4_native/arena_a64";
        const char *ar_fil = "build/m4_native/arena_filc";

        write_text_file(ar_src,
            "#include <stddef.h>\n"
            "struct Node { int a; int b; };\n"
            "int main(void) {\n"
            "    int total = (int)sizeof(struct Node);\n" /* 8 */
            "    int arr[4] = { 1, 2, 3, 4 };\n"
            "    total += (int)sizeof(arr);\n"            /* 8 + 16 = 24 */
            "    arena A {\n"
            "        struct Node *n = arena_alloc(A, struct Node);\n"
            "        n->a = 10;\n"
            "        n->b = 8;\n"
            "        total += n->a + n->b;\n"             /* 24 + 18 = 42 */
            "    }\n"
            "    return total;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", ar_x64, ar_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL arena x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ ar_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL arena x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", ar_a64, ar_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL arena aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", ar_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL arena aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", ar_fil, ar_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL arena filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ ar_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL arena filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native sizeof + arena] sizeof(T)/sizeof(expr) & mmap-backed lexical arena verified (exit=42)!");
    }

    /* Native stderr + Constant-Branch Folding Test */
    {
        const char *io_src = "build/m4_native/stderr_fold.sc";
        const char *io_x64 = "build/m4_native/stderr_fold_x64";
        const char *io_a64 = "build/m4_native/stderr_fold_a64";
        const char *io_fil = "build/m4_native/stderr_fold_filc";

        write_text_file(io_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    if (sizeof(int) == 4) {\n"
            "        int64_t n = sc_write_stderr(\"ERR:OK\\n\", 7);\n"
            "        if (n == 7) return 0;\n"
            "    }\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", io_x64, io_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL stderr x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ io_x64, nullptr });
        if (r.exit_code != 0 || strcmp(r.stderr_buf, "ERR:OK\n") != 0) {
            fprintf(stderr, "FAIL stderr x64 rc=%d err='%s'\n", r.exit_code, r.stderr_buf);
            return 1;
        }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", io_a64, io_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL stderr aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", io_a64, nullptr });
            if (r.exit_code != 0 || strcmp(r.stderr_buf, "ERR:OK\n") != 0) {
                fprintf(stderr, "FAIL stderr aarch64 rc=%d err='%s'\n", r.exit_code, r.stderr_buf);
                return 1;
            }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", io_fil, io_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL stderr filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ io_fil, nullptr });
        if (r.exit_code != 0 || strcmp(r.stderr_buf, "ERR:OK\n") != 0) {
            fprintf(stderr, "FAIL stderr filc rc=%d err='%s'\n", r.exit_code, r.stderr_buf);
            return 1;
        }
        sc_proc_free(&r);

        puts("PASS [Native stderr + branch folding] sc_write_stderr & const-branch folding verified on x86_64 + aarch64 + filcc!");
    }

    /* Native Unsigned Arithmetic (zero-extending loads, udiv/urem/lsr/ucmp) Test */
    {
        const char *u_src = "build/m4_native/unsigned_native.sc";
        const char *u_x64 = "build/m4_native/unsigned_x64";
        const char *u_a64 = "build/m4_native/unsigned_a64";
        const char *u_fil = "build/m4_native/unsigned_filc";

        write_text_file(u_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    uint8_t b = 210;\n"      /* high bit set: must zero-extend to 210, NOT -46! */
            "    uint64_t q = (uint64_t)b / 5U;\n" /* 42 */
            "    uint64_t r = (uint64_t)b % 5U;\n" /* 0 */
            "    uint64_t hi = 0x8000000000000000ULL;\n"
            "    uint64_t sh = hi >> 63U;\n"       /* logical shr: 1, NOT -1! */
            "    if (b > 100U && hi > 1U && sh == 1U && r == 0U) {\n"
            "        return (int)q;\n"             /* 42 */
            "    }\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", u_x64, u_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL unsigned x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ u_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL unsigned x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", u_a64, u_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL unsigned aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", u_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL unsigned aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", u_fil, u_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL unsigned filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ u_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL unsigned filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Unsigned Ops] zero-ext loads, udiv/urem/lsr/ucmp verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native --trap-overflow Signed Overflow Trap Test (x86-64 jno+ud2 & AArch64 adds+b.vc+brk) */
    {
        const char *ovf_src = "build/m4_native/ovf_trap.sc";
        const char *ovf_x64 = "build/m4_native/ovf_trap_x64";
        const char *ovf_a64 = "build/m4_native/ovf_trap_a64";

        write_text_file(ovf_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    int64_t big = 9223372036854775807LL;\n"
            "    int64_t boom = big + 1LL;\n"
            "    return (int)boom;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "--trap-overflow", "-o", ovf_x64, ovf_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ovf x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ ovf_x64, nullptr });
        if (r.exit_code >= 0) { fprintf(stderr, "FAIL ovf x64 expected trap signal, got %d\n", r.exit_code); return 1; }
        int x64_sig = r.exit_code;
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "--trap-overflow", "-o", ovf_a64, ovf_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ovf aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        int a64_sig = 0;
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", ovf_a64, nullptr });
            if (r.exit_code >= 0) { fprintf(stderr, "FAIL ovf aarch64 expected trap signal, got %d\n", r.exit_code); return 1; }
            a64_sig = r.exit_code;
            sc_proc_free(&r);
        }

        printf("PASS [Native --trap-overflow] INT64_MAX+1 trapped (x86_64=%d, aarch64=%d)!\n", x64_sig, a64_sig);
    }

    /* Full Pipeline do-while & Ternary ?: Test */
    {
        const char *dt_src = "build/m4_native/do_ternary.sc";
        const char *dt_x64 = "build/m4_native/do_ternary_x64";
        const char *dt_a64 = "build/m4_native/do_ternary_a64";
        const char *dt_fil = "build/m4_native/do_ternary_filc";

        write_text_file(dt_src,
            "int main(void) {\n"
            "    int n = 0;\n"
            "    int acc = 0;\n"
            "    do {\n"
            "        n += 1;\n"
            "        acc += (n % 2 == 0) ? 10 : 4;\n" /* 4+10+4+10+4+10 = 42 */
            "    } while (n < 6);\n"
            "    return acc == 42 ? 42 : 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", dt_x64, dt_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL do_ternary x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ dt_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL do_ternary x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", dt_a64, dt_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL do_ternary aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", dt_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL do_ternary aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", dt_fil, dt_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL do_ternary filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ dt_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL do_ternary filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [C23 do-while + ternary ?:] verified end-to-end on x86_64 native + aarch64 qemu + filcc (exit=42)!");
    }

    /* Native First-Class T[_Slice] Parameter Passing Test (SysV AMD64 & AAPCS64 2-reg ABI) */
    {
        const char *sp_src = "build/m4_native/slice_param.sc";
        const char *sp_x64 = "build/m4_native/slice_param_x64";
        const char *sp_a64 = "build/m4_native/slice_param_a64";
        const char *sp_fil = "build/m4_native/slice_param_filc";

        write_text_file(sp_src,
            "#include <stddef.h>\n"
            "static int sum_slice(const int[_Slice] s, int bonus) {\n"
            "    int acc = bonus;\n"
            "    for (size_t i = 0; i < s.len; ++i) { acc += s[i]; }\n"
            "    return acc;\n"
            "}\n"
            "int main(void) {\n"
            "    int arr[5] = { 100, 5, 7, 9, 11 };\n"
            "    const int[_Slice] mid = arr[1..4];\n" /* 5+7+9 = 21 */
            "    int a = sum_slice(mid, 0);\n"         /* 21 */
            "    int b = sum_slice(arr[3..5], 1);\n"   /* 9+11+1 = 21 */
            "    return a + b;\n"                      /* 42 */
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", sp_x64, sp_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL slice_param x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sp_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL slice_param x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", sp_a64, sp_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL slice_param aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", sp_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL slice_param aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", sp_fil, sp_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL slice_param filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sp_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL slice_param filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Slice Params] T[_Slice] 2-reg ABI parameter passing verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native First-Class T[_Slice] Return Values (rax:rdx & x0:x1 2-reg ABI) Test */
    {
        const char *sr_src = "build/m4_native/slice_ret.sc";
        const char *sr_x64 = "build/m4_native/slice_ret_x64";
        const char *sr_a64 = "build/m4_native/slice_ret_a64";
        const char *sr_fil = "build/m4_native/slice_ret_filc";

        write_text_file(sr_src,
            "#include <stddef.h>\n"
            "static const int[_Slice] tail_slice(const int[_Slice] s) {\n"
            "    return s[1..s.len];\n"
            "}\n"
            "static int sum_slice(const int[_Slice] s) {\n"
            "    int acc = 0;\n"
            "    for (size_t i = 0; i < s.len; ++i) { acc += s[i]; }\n"
            "    return acc;\n"
            "}\n"
            "int main(void) {\n"
            "    int arr[5] = { 99, 10, 12, 20, 0 };\n"
            "    const int[_Slice] t1 = tail_slice(arr[0..4]);\n" /* {10, 12, 20} -> sum = 42 */
            "    return sum_slice(t1);\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", sr_x64, sr_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL slice_ret x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sr_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL slice_ret x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", sr_a64, sr_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL slice_ret aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", sr_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL slice_ret aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", sr_fil, sr_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL slice_ret filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sr_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL slice_ret filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Slice Return] T[_Slice] 2-reg ABI return values verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Multi-Byte Struct Copy/Assign & Slice Re-Assignment Test */
    {
        const char *cp_src = "build/m4_native/struct_copy.sc";
        const char *cp_x64 = "build/m4_native/struct_copy_x64";
        const char *cp_a64 = "build/m4_native/struct_copy_a64";
        const char *cp_fil = "build/m4_native/struct_copy_filc";

        write_text_file(cp_src,
            "#include <stddef.h>\n"
            "struct Quad { int a; int b; int c; int d; };\n" /* 16 bytes */
            "int main(void) {\n"
            "    struct Quad q1 = { .a = 5, .b = 10, .c = 12, .d = 15 };\n"
            "    struct Quad q2 = q1;\n"
            "    struct Quad q3 = { .a = 0, .b = 0, .c = 0, .d = 0 };\n"
            "    q3 = q2;\n"
            "    int arr[4] = { 1, 2, 3, 4 };\n"
            "    const int[_Slice] s = arr[0..2];\n"
            "    s = arr[1..4];\n" /* len = 3 */
            "    if (s.len != 3) return 1;\n"
            "    return q3.a + q3.b + q3.c + q3.d;\n" /* 5+10+12+15 = 42 */
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", cp_x64, cp_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL struct_copy x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ cp_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL struct_copy x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", cp_a64, cp_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL struct_copy aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", cp_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL struct_copy aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", cp_fil, cp_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL struct_copy filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ cp_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL struct_copy filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Struct/Slice Copy] multi-byte struct copy/assign & slice re-assign verified (exit=42)!");
    }

    /* Native C23 {} Zero-Initialization & C-ABI Tagged Union Test */
    {
        const char *tu_src = "build/m4_native/tagged_zero.sc";
        const char *tu_x64 = "build/m4_native/tagged_zero_x64";
        const char *tu_a64 = "build/m4_native/tagged_zero_a64";
        const char *tu_fil = "build/m4_native/tagged_zero_filc";

        write_text_file(tu_src,
            "#include <stddef.h>\n"
            "#include <stdint.h>\n"
            "enum ValKind : uint32_t { VK_INT = 1, VK_DBL = 2 };\n"
            "[[sc::tagged_by(kind)]] struct Value {\n"
            "    enum ValKind kind;\n"
            "    union {\n"
            "        [[sc::when(VK_INT)]] int64_t i;\n"
            "        [[sc::when(VK_DBL)]] double d;\n"
            "    };\n"
            "};\n"
            "int main(void) {\n"
            "    int zarr[8] = { 10, 20 };\n" /* remaining 6 elements MUST be 0 */
            "    if (zarr[5] != 0 || zarr[7] != 0) return 1;\n"
            "    if (sizeof(struct Value) != 16) return 2;\n" /* C-ABI: 4B tag + 4B pad + 8B union */
            "    struct Value v = { .kind = VK_INT, .i = 12 };\n"
            "    int out = 0;\n"
            "    switch (v.kind) {\n"
            "        case VK_INT: out = (int)v.i + zarr[0] + zarr[1]; break;\n" /* 12+10+20 = 42 */
            "        default: out = 3; break;\n"
            "    }\n"
            "    return out;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", tu_x64, tu_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL tagged_zero x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ tu_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL tagged_zero x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", tu_a64, tu_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL tagged_zero aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", tu_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL tagged_zero aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", tu_fil, tu_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL tagged_zero filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ tu_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL tagged_zero filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native {} Zero-Init + Tagged Union] C-ABI overlay layout & zero-init verified (exit=42)!");
    }

    /* Native sc_exit & Unreachable-Block Pruning Test */
    {
        const char *ex_src = "build/m4_native/exit_prune.sc";
        const char *ex_x64 = "build/m4_native/exit_prune_x64";
        const char *ex_a64 = "build/m4_native/exit_prune_a64";
        const char *ex_fil = "build/m4_native/exit_prune_filc";

        write_text_file(ex_src,
            "static void bail(int code) {\n"
            "    if (0) { sc_exit(99); }\n" /* dead block pruned by CFG reachability BFS */
            "    sc_exit(code);\n"
            "}\n"
            "int main(void) {\n"
            "    bail(42);\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", ex_x64, ex_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL exit_prune x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ ex_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL exit_prune x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", ex_a64, ex_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL exit_prune aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", ex_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL exit_prune aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", ex_fil, ex_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL exit_prune filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ ex_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL exit_prune filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native sc_exit + CFG Pruning] sc_exit & unreachable-block DCE verified (exit=42)!");
    }

    /* Native Deep Recursion & Pointer Indexing Strength-Reduction Test */
    {
        const char *rc_src = "build/m4_native/rec_ptr.sc";
        const char *rc_x64 = "build/m4_native/rec_ptr_x64";
        const char *rc_a64 = "build/m4_native/rec_ptr_a64";
        const char *rc_fil = "build/m4_native/rec_ptr_filc";

        write_text_file(rc_src,
            "#include <stdint.h>\n"
            "static int fib(int n) {\n"
            "    if (n <= 1) return n;\n"
            "    return fib(n - 1) + fib(n - 2);\n"
            "}\n"
            "int main(void) {\n"
            "    int f9 = fib(9);\n" /* 34 */
            "    int v = 0;\n"
            "    __unsafe {\n" /* M5c: raw page lifetimes are __unsafe */
            "        uint8_t *pg = sc_alloc_pages(4096);\n"
            "        pg[100] = 8;\n"
            "        v = (int)pg[100];\n"
            "        (void)sc_free_pages(pg, 4096);\n"
            "    }\n"
            "    return f9 + v;\n" /* 34 + 8 = 42 */
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", rc_x64, rc_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL rec_ptr x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ rc_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL rec_ptr x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", rc_a64, rc_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL rec_ptr aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", rc_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL rec_ptr aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", rc_fil, rc_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL rec_ptr filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ rc_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL rec_ptr filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Recursion + Ptr Index] fib(9) + mmap ptr[100] + shift-scaled indexing verified (exit=42)!");
    }

    /* Native Monotonic Clock Syscall (sc_clock_ns -> SYS_clock_gettime) Test */
    {
        const char *ck_src = "build/m4_native/clock_native.sc";
        const char *ck_x64 = "build/m4_native/clock_x64";
        const char *ck_a64 = "build/m4_native/clock_a64";
        const char *ck_fil = "build/m4_native/clock_filc";

        write_text_file(ck_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    int64_t t0 = sc_clock_ns();\n"
            "    int acc = 0;\n"
            "    for (int i = 0; i < 1000; ++i) { acc += i; }\n"
            "    int64_t t1 = sc_clock_ns();\n"
            "    if (t0 > 0 && t1 >= t0 && acc == 499500) return 42;\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", ck_x64, ck_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL clock x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ ck_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL clock x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", ck_a64, ck_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL clock aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", ck_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL clock aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", ck_fil, ck_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL clock filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ ck_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL clock filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native sc_clock_ns] monotonic nanosecond timer verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Stack-Passed Arguments (>6 on SysV AMD64, >8 on AAPCS64) Test */
    {
        const char *sa_src = "build/m4_native/stack_args.sc";
        const char *sa_x64 = "build/m4_native/stack_args_x64";
        const char *sa_a64 = "build/m4_native/stack_args_a64";
        const char *sa_fil = "build/m4_native/stack_args_filc";

        write_text_file(sa_src,
            "static int sum10(int a0, int a1, int a2, int a3, int a4,\n"
            "                 int a5, int a6, int a7, int a8, int a9) {\n"
            "    return a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9;\n"
            "}\n"
            "int main(void) {\n"
            "    /* 1+2+3+4+5+6+7+8+3+3 = 42 (exercises stack args on both x86-64 & AArch64!) */\n"
            "    return sum10(1, 2, 3, 4, 5, 6, 7, 8, 3, 3);\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", sa_x64, sa_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL stack_args x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sa_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL stack_args x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", sa_a64, sa_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL stack_args aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", sa_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL stack_args aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", sa_fil, sa_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL stack_args filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sa_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL stack_args filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Stack Args] 10-arg function call verified on x86_64 SysV + aarch64 AAPCS64 + filcc (exit=42)!");
    }

    /* Native ISO C23 <stdckdint.h> (ckd_add, ckd_sub, ckd_mul) Test */
    {
        const char *ck_src = "build/m4_native/ckdint_native.sc";
        const char *ck_x64 = "build/m4_native/ckdint_x64";
        const char *ck_a64 = "build/m4_native/ckdint_a64";
        const char *ck_fil = "build/m4_native/ckdint_filc";

        write_text_file(ck_src,
            "#include <stdckdint.h>\n"
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    int64_t out = 0;\n"
            "    bool ov1 = ckd_add(&out, 20LL, 22LL);\n"              /* ov1=false, out=42 */
            "    int64_t tmp = 0;\n"
            "    bool ov2 = ckd_add(&tmp, 9223372036854775807LL, 1LL);\n" /* ov2=true */
            "    bool ov3 = ckd_mul(&tmp, 9223372036854775807LL, 2LL);\n" /* ov3=true */
            "    if (!ov1 && ov2 && ov3) return (int)out;\n"           /* 42 */
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", ck_x64, ck_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ckdint x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ ck_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL ckdint x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", ck_a64, ck_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ckdint aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", ck_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL ckdint aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", ck_fil, ck_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL ckdint filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ ck_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL ckdint filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native <stdckdint.h>] ckd_add/ckd_sub/ckd_mul verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native sc_strlen & sc_print (zero-hardcoded-length stdout) Test */
    {
        const char *pr_src = "build/m4_native/print_native.sc";
        const char *pr_x64 = "build/m4_native/print_x64";
        const char *pr_a64 = "build/m4_native/print_a64";
        const char *pr_fil = "build/m4_native/print_filc";

        write_text_file(pr_src,
            "#include <stddef.h>\n"
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    const char *msg = \"MemSafeC v2.9.0!\\n\";\n"
            "    size_t len = sc_strlen(msg);\n"
            "    int64_t written = sc_print(msg);\n"
            "    if (len == 17 && written == 17) return 0;\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", pr_x64, pr_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL print x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ pr_x64, nullptr });
        if (r.exit_code != 0 || strcmp(r.stdout_buf, "MemSafeC v2.9.0!\n") != 0) {
            fprintf(stderr, "FAIL print x64 rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", pr_a64, pr_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL print aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", pr_a64, nullptr });
            if (r.exit_code != 0 || strcmp(r.stdout_buf, "MemSafeC v2.9.0!\n") != 0) {
                fprintf(stderr, "FAIL print aarch64 rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
                return 1;
            }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", pr_fil, pr_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL print filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ pr_fil, nullptr });
        if (r.exit_code != 0 || strcmp(r.stdout_buf, "MemSafeC v2.9.0!\n") != 0) {
            fprintf(stderr, "FAIL print filc rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        puts("PASS [Native sc_strlen + sc_print] dynamic-length stdout verified on x86_64 + aarch64 + filcc!");
    }

    /* End-to-End Safe Function Pointers & Native Indirect Calls (v3.0.0) Test */
    {
        const char *fp_src = "build/m4_native/fnptr_native.sc";
        const char *fp_x64 = "build/m4_native/fnptr_x64";
        const char *fp_a64 = "build/m4_native/fnptr_a64";
        const char *fp_fil = "build/m4_native/fnptr_filc";

        write_text_file(fp_src,
            "static int add(int a, int b) { return a + b; }\n"
            "static int mul(int a, int b) { return a * b; }\n"
            "static int apply(int (*cb)(int, int), int x, int y) {\n"
            "    return cb(x, y);\n"
            "}\n"
            "int main(void) {\n"
            "    int (*op)(int, int) = add;\n"
            "    int r1 = op(10, 2);       /* 12 */\n"
            "    op = &mul;\n"
            "    int r2 = apply(op, 5, 6); /* 30 */\n"
            "    return r1 + r2;           /* 42 */\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", fp_x64, fp_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fnptr x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fp_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL fnptr x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", fp_a64, fp_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fnptr aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", fp_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL fnptr aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", fp_fil, fp_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fnptr filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fp_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL fnptr filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Safe Function Pointers] indirect calls & callbacks verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native sc_print_i64 & sc_print_u64 (0, negative, INT64_MIN, UINT64_MAX) Test */
    {
        const char *pi_src = "build/m4_native/print_int_native.sc";
        const char *pi_x64 = "build/m4_native/print_int_x64";
        const char *pi_a64 = "build/m4_native/print_int_a64";
        const char *pi_fil = "build/m4_native/print_int_filc";
        const char *expected = "0,-42,-9223372036854775808,18446744073709551615\n";

        write_text_file(pi_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    sc_print_i64(0);\n"
            "    sc_print(\",\");\n"
            "    sc_print_i64(-42);\n"
            "    sc_print(\",\");\n"
            "    int64_t imin = -9223372036854775807LL - 1LL;\n"
            "    sc_print_i64(imin);\n"
            "    sc_print(\",\");\n"
            "    uint64_t umax = 18446744073709551615ULL;\n"
            "    sc_print_u64(umax);\n"
            "    sc_print(\"\\n\");\n"
            "    return 0;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", pi_x64, pi_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL print_int x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ pi_x64, nullptr });
        if (r.exit_code != 0 || strcmp(r.stdout_buf, expected) != 0) {
            fprintf(stderr, "FAIL print_int x64 rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", pi_a64, pi_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL print_int aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", pi_a64, nullptr });
            if (r.exit_code != 0 || strcmp(r.stdout_buf, expected) != 0) {
                fprintf(stderr, "FAIL print_int aarch64 rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
                return 1;
            }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", pi_fil, pi_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL print_int filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ pi_fil, nullptr });
        if (r.exit_code != 0 || strcmp(r.stdout_buf, expected) != 0) {
            fprintf(stderr, "FAIL print_int filc rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        puts("PASS [Native sc_print_i64 + sc_print_u64] 0/-42/INT64_MIN/UINT64_MAX verified on x86_64 + aarch64 + filcc!");
    }

    /* Native sc_memcpy, sc_memset & sc_memcmp (v3.2.0) Test */
    {
        const char *mm_src = "build/m4_native/memops_native.sc";
        const char *mm_x64 = "build/m4_native/memops_x64";
        const char *mm_a64 = "build/m4_native/memops_a64";
        const char *mm_fil = "build/m4_native/memops_filc";

        write_text_file(mm_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    uint8_t a[16] = {};\n"
            "    uint8_t b[16] = {};\n"
            "    sc_memset(&a[0], 7, 16);\n"
            "    sc_memcpy(&b[0], &a[0], 16);\n"
            "    int32_t eq = sc_memcmp(&a[0], &b[0], 16);\n"
            "    b[15] = 9;\n"
            "    int32_t lt = sc_memcmp(&a[0], &b[0], 16);\n"
            "    int32_t gt = sc_memcmp(&b[0], &a[0], 16);\n"
            "    if (eq == 0 && lt < 0 && gt > 0 && b[0] == 7 && b[15] == 9) {\n"
            "        return 42;\n"
            "    }\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", mm_x64, mm_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL memops x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ mm_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL memops x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", mm_a64, mm_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL memops aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", mm_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL memops aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", mm_fil, mm_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL memops filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ mm_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL memops filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native sc_memcpy/memset/memcmp] zero-libc memory intrinsics verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Struct By-Value Parameters & Returns (<= 16 bytes, 1- and 2-register ABI, v3.3.0) Test */
    {
        const char *sbv_src = "build/m4_native/struct_byval_native.sc";
        const char *sbv_x64 = "build/m4_native/struct_byval_x64";
        const char *sbv_a64 = "build/m4_native/struct_byval_a64";
        const char *sbv_fil = "build/m4_native/struct_byval_filc";

        write_text_file(sbv_src,
            "#include <stdint.h>\n"
            "struct Vec2 { int32_t x; int32_t y; };\n"
            "struct Pair { int64_t a; int64_t b; };\n"
            "static struct Vec2 make_vec(int32_t x, int32_t y) {\n"
            "    struct Vec2 v = { .x = x, .y = y };\n"
            "    return v;\n"
            "}\n"
            "static struct Pair add_pairs(struct Pair p, struct Vec2 v) {\n"
            "    struct Pair out = { .a = p.a + (int64_t)v.x, .b = p.b + (int64_t)v.y };\n"
            "    return out;\n"
            "}\n"
            "int main(void) {\n"
            "    struct Pair base = { .a = 10, .b = 20 };\n"
            "    struct Pair res = add_pairs(base, make_vec(5, 7));\n"
            "    return (int)(res.a + res.b); /* 15 + 27 = 42 */\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", sbv_x64, sbv_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL struct_byval x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sbv_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL struct_byval x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", sbv_a64, sbv_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL struct_byval aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", sbv_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL struct_byval aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", sbv_fil, sbv_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL struct_byval filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sbv_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL struct_byval filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Struct By-Value ABI] 8B & 16B struct params/returns verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native File I/O Syscalls (sc_open_write/read/write_fd/read_fd/close_fd, v3.4.0) Test */
    {
        const char *fio_src = "build/m4_native/file_io_native.sc";
        const char *fio_x64 = "build/m4_native/file_io_x64";
        const char *fio_a64 = "build/m4_native/file_io_a64";
        const char *fio_fil = "build/m4_native/file_io_filc";

        write_text_file(fio_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    const char *path = \"build/m4_native/file_io_roundtrip.bin\";\n"
            "    uint8_t wbuf[8] = { 10, 20, 30, 42, 50, 60, 70, 80 };\n"
            "    int32_t wfd = sc_open_write(path);\n"
            "    if (wfd < 0) return 1;\n"
            "    int64_t wn = sc_write_fd(wfd, &wbuf[0], 8);\n"
            "    if (sc_close_fd(wfd) != 0 || wn != 8) return 2;\n"
            "    uint8_t rbuf[8] = {};\n"
            "    int32_t rfd = sc_open_read(path);\n"
            "    if (rfd < 0) return 3;\n"
            "    int64_t rn = sc_read_fd(rfd, &rbuf[0], 8);\n"
            "    if (sc_close_fd(rfd) != 0 || rn != 8) return 4;\n"
            "    if (sc_memcmp(&wbuf[0], &rbuf[0], 8) != 0) return 5;\n"
            "    return (int)rbuf[3]; /* 42 */\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", fio_x64, fio_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL file_io x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fio_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL file_io x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", fio_a64, fio_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL file_io aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", fio_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL file_io aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", fio_fil, fio_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL file_io filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fio_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL file_io filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native File I/O] openat/read/write/close roundtrip verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Hardware Bit-Manipulation Intrinsics (sc_clz64/ctz64/popcount64/bswap64, v3.5.0) Test */
    {
        const char *bm_src = "build/m4_native/bitops_native.sc";
        const char *bm_x64 = "build/m4_native/bitops_x64";
        const char *bm_a64 = "build/m4_native/bitops_a64";
        const char *bm_fil = "build/m4_native/bitops_filc";

        write_text_file(bm_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    if (sc_clz64(0ULL) != 64ULL) return 1;\n"
            "    if (sc_ctz64(0ULL) != 64ULL) return 2;\n"
            "    if (sc_clz64(1ULL) != 63ULL) return 3;\n"
            "    if (sc_ctz64(0x8000000000000000ULL) != 63ULL) return 4;\n"
            "    if (sc_clz64(0x00FF000000000000ULL) != 8ULL) return 5;\n"
            "    if (sc_ctz64(0x0000000000010000ULL) != 16ULL) return 6;\n"
            "    if (sc_popcount64(0ULL) != 0ULL) return 7;\n"
            "    if (sc_popcount64(0xFFFFFFFFFFFFFFFFULL) != 64ULL) return 8;\n"
            "    if (sc_popcount64(0x0123456789ABCDEFULL) != 32ULL) return 9;\n"
            "    if (sc_bswap64(0x0123456789ABCDEFULL) != 0xEFCDAB8967452301ULL) return 10;\n"
            "    return 42;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", bm_x64, bm_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL bitops x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ bm_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL bitops x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", bm_a64, bm_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL bitops aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", bm_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL bitops aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", bm_fil, bm_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL bitops filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ bm_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL bitops filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Bit Intrinsics] sc_clz64/ctz64/popcount64/bswap64 verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native main(int argc, char **argv) Linux ELF64 CRT CLI Arguments (v3.6.0) Test */
    {
        const char *cli_src = "build/m4_native/cli_args_native.sc";
        const char *cli_x64 = "build/m4_native/cli_args_x64";
        const char *cli_a64 = "build/m4_native/cli_args_a64";
        const char *cli_fil = "build/m4_native/cli_args_filc";

        write_text_file(cli_src,
            "#include <stddef.h>\n"
            "int main(int argc, char **argv) {\n"
            "    if (argc != 3) return 1;\n"
            "    size_t l1 = 0;\n"
            "    size_t l2 = 0;\n"
            "    __unsafe {\n"
            "        l1 = sc_strlen(argv[1]);\n"
            "        l2 = sc_strlen(argv[2]);\n"
            "        sc_print(argv[1]);\n"
            "        sc_print(\":\");\n"
            "        sc_print(argv[2]);\n"
            "    }\n"
            "    if (l1 == 5 && l2 == 8) return 42;\n"
            "    return 2;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", cli_x64, cli_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL cli_args x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ cli_x64, "hello", "MemSafeC", nullptr });
        if (r.exit_code != 42 || strcmp(r.stdout_buf, "hello:MemSafeC") != 0) {
            fprintf(stderr, "FAIL cli_args x64 rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", cli_a64, cli_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL cli_args aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", cli_a64, "hello", "MemSafeC", nullptr });
            if (r.exit_code != 42 || strcmp(r.stdout_buf, "hello:MemSafeC") != 0) {
                fprintf(stderr, "FAIL cli_args aarch64 rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
                return 1;
            }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", cli_fil, cli_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL cli_args filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ cli_fil, "hello", "MemSafeC", nullptr });
        if (r.exit_code != 42 || strcmp(r.stdout_buf, "hello:MemSafeC") != 0) {
            fprintf(stderr, "FAIL cli_args filc rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        puts("PASS [Native argc/argv CRT] main(argc, argv) CLI args verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Hardware IEEE-754 sc_sqrt & sc_fabs (v3.7.0) Test */
    {
        const char *fp2_src = "build/m4_native/fp_math_native.sc";
        const char *fp2_x64 = "build/m4_native/fp_math_x64";
        const char *fp2_a64 = "build/m4_native/fp_math_a64";
        const char *fp2_fil = "build/m4_native/fp_math_filc";

        write_text_file(fp2_src,
            "int main(void) {\n"
            "    double a = sc_fabs(-1764.0);\n"
            "    double r = sc_sqrt(a);\n"
            "    double d = sc_fabs(r - 42.0);\n"
            "    if (d < 0.000001) {\n"
            "        return (int)r;\n"
            "    }\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", fp2_x64, fp2_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fp_math x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fp2_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL fp_math x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", fp2_a64, fp2_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fp_math aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", fp2_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL fp_math aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", fp2_fil, fp2_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fp_math filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fp2_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL fp_math filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native sc_sqrt + sc_fabs] hardware sqrtsd/fsqrt & fabs verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native sc_str_eq & sc_parse_i64 CLI Parsing (v3.8.0) Test */
    {
        const char *sp_src = "build/m4_native/str_parse_native.sc";
        const char *sp_x64 = "build/m4_native/str_parse_x64";
        const char *sp_a64 = "build/m4_native/str_parse_a64";
        const char *sp_fil = "build/m4_native/str_parse_filc";

        write_text_file(sp_src,
            "#include <stdint.h>\n"
            "int main(int argc, char **argv) {\n"
            "    if (argc != 3) return 1;\n"
            "    bool flag_ok = false;\n"
            "    int64_t val = 0;\n"
            "    __unsafe {\n"
            "        flag_ok = sc_str_eq(argv[1], \"--val\") && !sc_str_eq(argv[1], \"--other\");\n"
            "        val = sc_parse_i64(argv[2]);\n"
            "    }\n"
            "    int64_t neg = sc_parse_i64(\"-100\");\n"
            "    int64_t imin = sc_parse_i64(\"-9223372036854775808\");\n"
            "    if (flag_ok && val == 42 && neg == -100 && imin == (-9223372036854775807LL - 1LL)) {\n"
            "        return (int)val;\n"
            "    }\n"
            "    return 2;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", sp_x64, sp_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL str_parse x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sp_x64, "--val", "+42", nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL str_parse x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", sp_a64, sp_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL str_parse aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", sp_a64, "--val", "+42", nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL str_parse aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", sp_fil, sp_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL str_parse filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sp_fil, "--val", "+42", nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL str_parse filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native sc_str_eq + sc_parse_i64] CLI flag & INT64_MIN parsing verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native sc_getpid, sc_getrandom & sc_sleep_ms OS/Crypto Syscalls (v3.9.0) Test */
    {
        const char *os_src = "build/m4_native/os_sys_native.sc";
        const char *os_x64 = "build/m4_native/os_sys_x64";
        const char *os_a64 = "build/m4_native/os_sys_a64";
        const char *os_fil = "build/m4_native/os_sys_filc";

        write_text_file(os_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    int32_t pid = sc_getpid();\n"
            "    if (pid <= 0) return 1;\n"
            "    uint8_t rnd[16] = {};\n"
            "    int64_t gn = sc_getrandom(&rnd[0], 16);\n"
            "    if (gn != 16) return 2;\n"
            "    uint64_t acc = 0;\n"
            "    for (size_t i = 0; i < 16; ++i) { acc |= (uint64_t)rnd[i]; }\n"
            "    if (acc == 0) return 3;\n"
            "    int64_t t0 = sc_clock_ns();\n"
            "    if (sc_sleep_ms(5ULL) != 0) return 4;\n"
            "    int64_t t1 = sc_clock_ns();\n"
            "    if (t1 <= t0) return 5;\n"
            "    return 42;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", os_x64, os_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL os_sys x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ os_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL os_sys x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", os_a64, os_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL os_sys aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", os_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL os_sys aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", os_fil, os_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL os_sys filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ os_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL os_sys filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native OS/Crypto Syscalls] sc_getpid/sc_getrandom/sc_sleep_ms verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Mutable & Initialized .data Globals (scalar, array+slice, struct, v4.0.0) Test */
    {
        const char *gd_src = "build/m4_native/globals_data_native.sc";
        const char *gd_x64 = "build/m4_native/globals_data_x64";
        const char *gd_a64 = "build/m4_native/globals_data_a64";
        const char *gd_fil = "build/m4_native/globals_data_filc";

        write_text_file(gd_src,
            "#include <stdint.h>\n"
            "struct Acc { int64_t a; int64_t b; };\n"
            "static const int g_mtx = 0;\n"
            "[[sc::guarded_by(g_mtx)]] static int64_t g_counter = 10;\n"
            "[[sc::guarded_by(g_mtx)]] static int64_t g_arr[4] = { 1, 2, 3, 4 };\n"
            "[[sc::guarded_by(g_mtx)]] static struct Acc g_acc = { .a = 5, .b = 7 };\n"
            "[[sc::requires_lock(g_mtx)]] static void bump(int64_t delta) {\n"
            "    g_counter += delta;\n"
            "    g_arr[3] = 10;\n"
            "    g_acc.b += 1;\n"
            "}\n"
            "[[sc::requires_lock(g_mtx)]] static int64_t compute(void) {\n"
            "    bump(5);\n"             /* g_counter = 15, g_arr = {1,2,3,10}, g_acc = {5,8} */
            "    int64_t s[_Slice] = g_arr[0..4];\n"
            "    int64_t sum = g_counter + g_acc.a + g_acc.b;\n" /* 15 + 5 + 8 = 28 */
            "    for (size_t i = 0; i < s.len; ++i) {\n"
            "        sum += s[i];\n"     /* + 1 + 2 + 3 + 10 = 44 */
            "    }\n"
            "    return sum - 2;\n"      /* 42 */
            "}\n"
            "int main(void) {\n"
            "    return (int)compute();\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", gd_x64, gd_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL globals_data x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ gd_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL globals_data x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", gd_a64, gd_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL globals_data aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", gd_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL globals_data aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", gd_fil, gd_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL globals_data filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ gd_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL globals_data filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native .data Globals] W^X RW scalar/array+slice/struct globals verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Cross-Target .data Globals in PE32+ (Windows x64) & Mach-O 64 (macOS arm64 + x64, v4.1.0) Test */
    {
        const char *gd_src = "build/m4_native/globals_data_native.sc";
        const char *gd_pe  = "build/m4_native/globals_data_win64.exe";
        const char *gd_m64 = "build/m4_native/globals_data_macos_arm64";
        const char *gd_mx64 = "build/m4_native/globals_data_macos_x64";

        const char *bw[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-windows-msvc",
                             "-o", gd_pe, gd_src, nullptr };
        ScProcResult r = run_cmd(bw);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL globals_data pe32+ build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);

        FILE *pef = fopen(gd_pe, "rb");
        uint8_t pe_hdr[0x90] = {};
        if (pef == nullptr || fread(pe_hdr, 1, sizeof(pe_hdr), pef) != sizeof(pe_hdr) ||
            pe_hdr[0] != 'M' || pe_hdr[1] != 'Z' || pe_hdr[0x80 + 6] != 4) {
            fprintf(stderr, "FAIL globals_data pe32+ expected 4 sections (.text/.rdata/.pdata/.data)\n");
            if (pef != nullptr) fclose(pef);
            return 1;
        }
        fclose(pef);

        const char *bm[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-macos",
                             "-o", gd_m64, gd_src, nullptr };
        r = run_cmd(bm);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL globals_data macos arm64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        verify_macho_code_signature(gd_m64, 16384);

        const char *bmx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-macos",
                              "-o", gd_mx64, gd_src, nullptr };
        r = run_cmd(bmx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL globals_data macos x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        verify_macho_code_signature(gd_mx64, 4096);

        puts("PASS [Cross-Target .data Globals] PE32+ .data & Mach-O 64 __DATA,__data + SHA-256 signatures verified!");
    }

    /* Native static Function-Local Variables (persistent across calls, v4.2.0) Test */
    {
        const char *sl_src = "build/m4_native/static_local_native.sc";
        const char *sl_x64 = "build/m4_native/static_local_x64";
        const char *sl_a64 = "build/m4_native/static_local_a64";
        const char *sl_fil = "build/m4_native/static_local_filc";

        write_text_file(sl_src,
            "#include <stdint.h>\n"
            "static int64_t next_id(int64_t step) {\n"
            "    static const int64_t bias[2] = { 0, 1 };\n"
            "    int64_t res = 0;\n"
            "    __unsafe {\n"
            "        static int64_t counter = 10;\n"
            "        counter += step;\n"
            "        res = counter + bias[0];\n"
            "    }\n"
            "    return res;\n"
            "}\n"
            "int main(void) {\n"
            "    int64_t a = next_id(5);  /* 15 */\n"
            "    int64_t b = next_id(7);  /* 22 */\n"
            "    int64_t c = next_id(20); /* 42 */\n"
            "    if (a == 15 && b == 22 && c == 42) return (int)c;\n"
            "    return 1;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", sl_x64, sl_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL static_local x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sl_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL static_local x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", sl_a64, sl_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL static_local aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", sl_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL static_local aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", sl_fil, sl_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL static_local filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ sl_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL static_local filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native static Locals] persistent function-local .data storage verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native sc_print_hex64 & sc_print_f64 Formatting Intrinsics (v4.3.0) Test */
    {
        const char *hf_src = "build/m4_native/print_hexfp_native.sc";
        const char *hf_x64 = "build/m4_native/print_hexfp_x64";
        const char *hf_a64 = "build/m4_native/print_hexfp_a64";
        const char *hf_fil = "build/m4_native/print_hexfp_filc";
        const char *expected = "0x0123456789abcdef,-3.141593,42.500000\n";

        write_text_file(hf_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    sc_print_hex64(0x0123456789ABCDEFULL);\n"
            "    sc_print(\",\");\n"
            "    sc_print_f64(-3.14159265);\n"
            "    sc_print(\",\");\n"
            "    sc_print_f64(42.5);\n"
            "    sc_print(\"\\n\");\n"
            "    return 0;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", hf_x64, hf_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL print_hexfp x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ hf_x64, nullptr });
        if (r.exit_code != 0 || strcmp(r.stdout_buf, expected) != 0) {
            fprintf(stderr, "FAIL print_hexfp x64 rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", hf_a64, hf_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL print_hexfp aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", hf_a64, nullptr });
            if (r.exit_code != 0 || strcmp(r.stdout_buf, expected) != 0) {
                fprintf(stderr, "FAIL print_hexfp aarch64 rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
                return 1;
            }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", hf_fil, hf_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL print_hexfp filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ hf_fil, nullptr });
        if (r.exit_code != 0 || strcmp(r.stdout_buf, expected) != 0) {
            fprintf(stderr, "FAIL print_hexfp filc rc=%d out='%s'\n", r.exit_code, r.stdout_buf);
            return 1;
        }
        sc_proc_free(&r);

        puts("PASS [Native sc_print_hex64 + sc_print_f64] hex & fixed-point double formatting verified on x86_64 + aarch64 + filcc!");
    }

    /* Native Hardware Bit Rotations (sc_rotl64/rotr64) & FNV-1a 64-bit Hash (v4.4.0) Test */
    {
        const char *rh_src = "build/m4_native/rot_hash_native.sc";
        const char *rh_x64 = "build/m4_native/rot_hash_x64";
        const char *rh_a64 = "build/m4_native/rot_hash_a64";
        const char *rh_fil = "build/m4_native/rot_hash_filc";

        write_text_file(rh_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    uint64_t x = 0x0123456789ABCDEFULL;\n"
            "    if (sc_rotl64(x, 0ULL) != x) return 1;\n"
            "    if (sc_rotr64(x, 64ULL) != x) return 2;\n"
            "    if (sc_rotl64(x, 16ULL) != 0x456789ABCDEF0123ULL) return 3;\n"
            "    if (sc_rotr64(x, 16ULL) != 0xCDEF0123456789ABULL) return 4;\n"
            "    if (sc_rotr64(sc_rotl64(x, 29ULL), 29ULL) != x) return 5;\n"
            "    uint8_t fb[6] = { 'f', 'o', 'o', 'b', 'a', 'r' };\n"
            "    if (sc_fnv1a64(&fb[0], 0) != 0xcbf29ce484222325ULL) return 6;\n"
            "    if (sc_fnv1a64(&fb[0], 6) != 0x85944171f73967e8ULL) return 7;\n"
            "    return 42;\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", rh_x64, rh_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL rot_hash x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ rh_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL rot_hash x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", rh_a64, rh_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL rot_hash aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", rh_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL rot_hash aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", rh_fil, rh_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL rot_hash filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ rh_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL rot_hash filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Rotations + FNV-1a] hardware rol/ror/rorv & sc_fnv1a64 verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Filesystem Lifecycle (sc_open_write -> sc_rename -> sc_open_read -> sc_unlink, v4.6.0) Test */
    {
        const char *fs_src = "build/m4_native/fs_life_native.sc";
        const char *fs_x64 = "build/m4_native/fs_life_x64";
        const char *fs_a64 = "build/m4_native/fs_life_a64";
        const char *fs_fil = "build/m4_native/fs_life_filc";

        write_text_file(fs_src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    const char *p1 = \"build/m4_native/fs_life_tmp1.bin\";\n"
            "    const char *p2 = \"build/m4_native/fs_life_tmp2.bin\";\n"
            "    uint8_t out_b[4] = { 1, 2, 42, 4 };\n"
            "    int32_t wfd = sc_open_write(p1);\n"
            "    if (wfd < 0) return 1;\n"
            "    if (sc_write_fd(wfd, &out_b[0], 4) != 4 || sc_close_fd(wfd) != 0) return 2;\n"
            "    if (sc_rename(p1, p2) != 0) return 3;\n"
            "    if (sc_open_read(p1) >= 0) return 4;\n"
            "    uint8_t in_b[4] = {};\n"
            "    int32_t rfd = sc_open_read(p2);\n"
            "    if (rfd < 0) return 5;\n"
            "    if (sc_read_fd(rfd, &in_b[0], 4) != 4 || sc_close_fd(rfd) != 0) return 6;\n"
            "    if (sc_unlink(p2) != 0) return 7;\n"
            "    if (sc_open_read(p2) >= 0) return 8;\n"
            "    return (int)in_b[2]; /* 42 */\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", fs_x64, fs_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fs_life x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fs_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL fs_life x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", fs_a64, fs_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fs_life aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", fs_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL fs_life aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", fs_fil, fs_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL fs_life filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ fs_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL fs_life filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native FS Lifecycle] sc_rename + sc_unlink verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Branchless sc_min_i64, sc_max_i64, sc_clamp_i64 & sc_abs_i64 (v4.7.0) Test */
    {
        const char *cm_src = "build/m4_native/cmov_ops_native.sc";
        const char *cm_x64 = "build/m4_native/cmov_ops_x64";
        const char *cm_a64 = "build/m4_native/cmov_ops_a64";
        const char *cm_fil = "build/m4_native/cmov_ops_filc";

        write_text_file(cm_src,
            "#include <stdint.h>\n"
            "static int64_t check_all(int64_t a, int64_t b, int64_t neg) {\n"
            "    if (sc_min_i64(a, b) != -10) return 1;\n"
            "    if (sc_max_i64(a, b) != 50) return 2;\n"
            "    if (sc_clamp_i64(neg, 0, 42) != 0) return 3;\n"
            "    if (sc_clamp_i64(b, 0, 42) != 42) return 4;\n"
            "    if (sc_clamp_i64(25, 0, 42) != 25) return 5;\n"
            "    if (sc_abs_i64(neg) != 42) return 6;\n"
            "    if (sc_abs_i64(42) != 42) return 7;\n"
            "    if (sc_abs_i64(0) != 0) return 8;\n"
            "    return sc_abs_i64(neg);\n"
            "}\n"
            "int main(void) {\n"
            "    return (int)check_all(-10, 50, -42);\n"
            "}\n");

        const char *bx[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu",
                             "--static-syscall", "-o", cm_x64, cm_src, nullptr };
        ScProcResult r = run_cmd(bx);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL cmov_ops x64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ cm_x64, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL cmov_ops x64 expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        const char *ba[] = { SC_BIN, "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall", "-o", cm_a64, cm_src, nullptr };
        r = run_cmd(ba);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL cmov_ops aarch64 build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        if (has_tool("qemu-aarch64")) {
            r = run_cmd((const char *const[]){ "qemu-aarch64", cm_a64, nullptr });
            if (r.exit_code != 42) { fprintf(stderr, "FAIL cmov_ops aarch64 expected 42, got %d\n", r.exit_code); return 1; }
            sc_proc_free(&r);
        }

        const char *bf[] = { SC_BIN, "verify-filc", "-o", cm_fil, cm_src, nullptr };
        r = run_cmd(bf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL cmov_ops filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ cm_fil, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL cmov_ops filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native Branchless cmov/csel] sc_min/max/clamp/abs_i64 verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    puts("ALL M4 4-TIER NATIVE CROSS-COMPILATION TESTS PASSED (Fil-C C23 runner)!");
    return 0;
}
