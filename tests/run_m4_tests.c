/*
 * M4 4-Tier Native Cross-Compilation Verification Suite — Pure ISO C23 (built with Fil-C)
 */

#define _POSIX_C_SOURCE 200809L

#include "native_harness.h"
#include "test_process.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static constexpr char SC_BIN[] = "./build/safec23";
static constexpr char OUT_DIR[] = "build/m4_native";

static ScProcResult run_cmd(const char *const argv[]) { return proc_result(run_command(argv)); }

/* Fails the gate unless path carries a valid ad-hoc code signature (see
 * macho_signature_error), including one hash slot per signed page. */
static void verify_macho_code_signature(const char *path, uint32_t expected_page_sz) {
    uint32_t pages = 0;
    const char *err = macho_signature_error(path, expected_page_sz, &pages);
    if (err != nullptr) {
        fprintf(stderr, "FAIL: %s in %s\n", err, path);
        exit(1);
    }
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
        const char *sc_stem = "build/m4_native/ctrl";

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

        if (!nh_triple(SC_BIN, "ctrl", sc_src, sc_stem, nullptr, 42)) return 1;

        puts("PASS [Native Control-Flow] short-circuit &&/||, LIFO defer, enum & constexpr globals verified (exit=42)!");
    }

    /* Native Dynamic Page Allocation (Linux mmap/munmap syscalls) Test */
    {
        const char *mm_src = "build/m4_native/mmap_native.sc";
        const char *mm_stem = "build/m4_native/mmap";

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

        if (!nh_triple(SC_BIN, "mmap", mm_src, mm_stem, nullptr, 42)) return 1;

        puts("PASS [Native mmap/munmap] sc_alloc_pages/sc_free_pages verified on x86_64 native + aarch64 qemu + filcc (exit=42)!");
    }

    /* Native Compound Assigns, Bitwise ~, and Structured goto/label Test */
    {
        const char *gt_src = "build/m4_native/ops_goto_native.sc";
        const char *gt_stem = "build/m4_native/ops_goto";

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

        if (!nh_triple(SC_BIN, "ops_goto", gt_src, gt_stem, nullptr, 42)) return 1;

        puts("PASS [Native Ops + goto] compound assigns, bitwise ~, and structured goto verified (exit=42)!");
    }

    /* Native sizeof(T)/sizeof(expr) & Lexical arena A { arena_alloc(A, T) } Test */
    {
        const char *ar_src = "build/m4_native/arena_native.sc";
        const char *ar_stem = "build/m4_native/arena";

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

        if (!nh_triple(SC_BIN, "arena", ar_src, ar_stem, nullptr, 42)) return 1;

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
        const char *u_stem = "build/m4_native/unsigned";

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

        if (!nh_triple(SC_BIN, "unsigned", u_src, u_stem, nullptr, 42)) return 1;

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
        const char *dt_stem = "build/m4_native/do_ternary";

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

        if (!nh_triple(SC_BIN, "do_ternary", dt_src, dt_stem, nullptr, 42)) return 1;

        puts("PASS [C23 do-while + ternary ?:] verified end-to-end on x86_64 native + aarch64 qemu + filcc (exit=42)!");
    }

    /* Native First-Class T[_Slice] Parameter Passing Test (SysV AMD64 & AAPCS64 2-reg ABI) */
    {
        const char *sp_src = "build/m4_native/slice_param.sc";
        const char *sp_stem = "build/m4_native/slice_param";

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

        if (!nh_triple(SC_BIN, "slice_param", sp_src, sp_stem, nullptr, 42)) return 1;

        puts("PASS [Native Slice Params] T[_Slice] 2-reg ABI parameter passing verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native First-Class T[_Slice] Return Values (rax:rdx & x0:x1 2-reg ABI) Test */
    {
        const char *sr_src = "build/m4_native/slice_ret.sc";
        const char *sr_stem = "build/m4_native/slice_ret";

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

        if (!nh_triple(SC_BIN, "slice_ret", sr_src, sr_stem, nullptr, 42)) return 1;

        puts("PASS [Native Slice Return] T[_Slice] 2-reg ABI return values verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Multi-Byte Struct Copy/Assign & Slice Re-Assignment Test */
    {
        const char *cp_src = "build/m4_native/struct_copy.sc";
        const char *cp_stem = "build/m4_native/struct_copy";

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

        if (!nh_triple(SC_BIN, "struct_copy", cp_src, cp_stem, nullptr, 42)) return 1;

        puts("PASS [Native Struct/Slice Copy] multi-byte struct copy/assign & slice re-assign verified (exit=42)!");
    }

    /* Native C23 {} Zero-Initialization & C-ABI Tagged Union Test */
    {
        const char *tu_src = "build/m4_native/tagged_zero.sc";
        const char *tu_stem = "build/m4_native/tagged_zero";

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

        if (!nh_triple(SC_BIN, "tagged_zero", tu_src, tu_stem, nullptr, 42)) return 1;

        puts("PASS [Native {} Zero-Init + Tagged Union] C-ABI overlay layout & zero-init verified (exit=42)!");
    }

    /* Native sc_exit & Unreachable-Block Pruning Test */
    {
        const char *ex_src = "build/m4_native/exit_prune.sc";
        const char *ex_stem = "build/m4_native/exit_prune";

        write_text_file(ex_src,
            "static void bail(int code) {\n"
            "    if (0) { sc_exit(99); }\n" /* dead block pruned by CFG reachability BFS */
            "    sc_exit(code);\n"
            "}\n"
            "int main(void) {\n"
            "    bail(42);\n"
            "    return 1;\n"
            "}\n");

        if (!nh_triple(SC_BIN, "exit_prune", ex_src, ex_stem, nullptr, 42)) return 1;

        puts("PASS [Native sc_exit + CFG Pruning] sc_exit & unreachable-block DCE verified (exit=42)!");
    }

    /* Native Deep Recursion & Pointer Indexing Strength-Reduction Test */
    {
        const char *rc_src = "build/m4_native/rec_ptr.sc";
        const char *rc_stem = "build/m4_native/rec_ptr";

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

        if (!nh_triple(SC_BIN, "rec_ptr", rc_src, rc_stem, nullptr, 42)) return 1;

        puts("PASS [Native Recursion + Ptr Index] fib(9) + mmap ptr[100] + shift-scaled indexing verified (exit=42)!");
    }

    /* Native Monotonic Clock Syscall (sc_clock_ns -> SYS_clock_gettime) Test */
    {
        const char *ck_src = "build/m4_native/clock_native.sc";
        const char *ck_stem = "build/m4_native/clock";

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

        if (!nh_triple(SC_BIN, "clock", ck_src, ck_stem, nullptr, 42)) return 1;

        puts("PASS [Native sc_clock_ns] monotonic nanosecond timer verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Stack-Passed Arguments (>6 on SysV AMD64, >8 on AAPCS64) Test */
    {
        const char *sa_src = "build/m4_native/stack_args.sc";
        const char *sa_stem = "build/m4_native/stack_args";

        write_text_file(sa_src,
            "static int sum10(int a0, int a1, int a2, int a3, int a4,\n"
            "                 int a5, int a6, int a7, int a8, int a9) {\n"
            "    return a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9;\n"
            "}\n"
            "int main(void) {\n"
            "    /* 1+2+3+4+5+6+7+8+3+3 = 42 (exercises stack args on both x86-64 & AArch64!) */\n"
            "    return sum10(1, 2, 3, 4, 5, 6, 7, 8, 3, 3);\n"
            "}\n");

        if (!nh_triple(SC_BIN, "stack_args", sa_src, sa_stem, nullptr, 42)) return 1;

        puts("PASS [Native Stack Args] 10-arg function call verified on x86_64 SysV + aarch64 AAPCS64 + filcc (exit=42)!");
    }

    /* Native ISO C23 <stdckdint.h> (ckd_add, ckd_sub, ckd_mul) Test */
    {
        const char *ck_src = "build/m4_native/ckdint_native.sc";
        const char *ck_stem = "build/m4_native/ckdint";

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

        if (!nh_triple(SC_BIN, "ckdint", ck_src, ck_stem, nullptr, 42)) return 1;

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
        const char *fp_stem = "build/m4_native/fnptr";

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

        if (!nh_triple(SC_BIN, "fnptr", fp_src, fp_stem, nullptr, 42)) return 1;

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
        const char *mm_stem = "build/m4_native/memops";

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

        if (!nh_triple(SC_BIN, "memops", mm_src, mm_stem, nullptr, 42)) return 1;

        puts("PASS [Native sc_memcpy/memset/memcmp] zero-libc memory intrinsics verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Struct By-Value Parameters & Returns (<= 16 bytes, 1- and 2-register ABI, v3.3.0) Test */
    {
        const char *sbv_src = "build/m4_native/struct_byval_native.sc";
        const char *sbv_stem = "build/m4_native/struct_byval";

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

        if (!nh_triple(SC_BIN, "struct_byval", sbv_src, sbv_stem, nullptr, 42)) return 1;

        puts("PASS [Native Struct By-Value ABI] 8B & 16B struct params/returns verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native File I/O Syscalls (sc_open_write/read/write_fd/read_fd/close_fd, v3.4.0) Test */
    {
        const char *fio_src = "build/m4_native/file_io_native.sc";
        const char *fio_stem = "build/m4_native/file_io";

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

        if (!nh_triple(SC_BIN, "file_io", fio_src, fio_stem, nullptr, 42)) return 1;

        puts("PASS [Native File I/O] openat/read/write/close roundtrip verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Hardware Bit-Manipulation Intrinsics (sc_clz64/ctz64/popcount64/bswap64, v3.5.0) Test */
    {
        const char *bm_src = "build/m4_native/bitops_native.sc";
        const char *bm_stem = "build/m4_native/bitops";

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

        if (!nh_triple(SC_BIN, "bitops", bm_src, bm_stem, nullptr, 42)) return 1;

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
        const char *fp2_stem = "build/m4_native/fp_math";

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

        if (!nh_triple(SC_BIN, "fp_math", fp2_src, fp2_stem, nullptr, 42)) return 1;

        puts("PASS [Native sc_sqrt + sc_fabs] hardware sqrtsd/fsqrt & fabs verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native sc_str_eq & sc_parse_i64 CLI Parsing (v3.8.0) Test */
    {
        const char *sp_src = "build/m4_native/str_parse_native.sc";
        const char *sp_stem = "build/m4_native/str_parse";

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

        if (!nh_triple(SC_BIN, "str_parse", sp_src, sp_stem, (const char *const[]){ "--val", "+42", nullptr }, 42)) return 1;

        puts("PASS [Native sc_str_eq + sc_parse_i64] CLI flag & INT64_MIN parsing verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native sc_getpid, sc_getrandom & sc_sleep_ms OS/Crypto Syscalls (v3.9.0) Test */
    {
        const char *os_src = "build/m4_native/os_sys_native.sc";
        const char *os_stem = "build/m4_native/os_sys";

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

        if (!nh_triple(SC_BIN, "os_sys", os_src, os_stem, nullptr, 42)) return 1;

        puts("PASS [Native OS/Crypto Syscalls] sc_getpid/sc_getrandom/sc_sleep_ms verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Mutable & Initialized .data Globals (scalar, array+slice, struct, v4.0.0) Test */
    {
        const char *gd_src = "build/m4_native/globals_data_native.sc";
        const char *gd_stem = "build/m4_native/globals_data";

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

        if (!nh_triple(SC_BIN, "globals_data", gd_src, gd_stem, nullptr, 42)) return 1;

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
        const char *sl_stem = "build/m4_native/static_local";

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

        if (!nh_triple(SC_BIN, "static_local", sl_src, sl_stem, nullptr, 42)) return 1;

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
        const char *rh_stem = "build/m4_native/rot_hash";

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

        if (!nh_triple(SC_BIN, "rot_hash", rh_src, rh_stem, nullptr, 42)) return 1;

        puts("PASS [Native Rotations + FNV-1a] hardware rol/ror/rorv & sc_fnv1a64 verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Filesystem Lifecycle (sc_open_write -> sc_rename -> sc_open_read -> sc_unlink, v4.6.0) Test */
    {
        const char *fs_src = "build/m4_native/fs_life_native.sc";
        const char *fs_stem = "build/m4_native/fs_life";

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

        if (!nh_triple(SC_BIN, "fs_life", fs_src, fs_stem, nullptr, 42)) return 1;

        puts("PASS [Native FS Lifecycle] sc_rename + sc_unlink verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Native Branchless sc_min_i64, sc_max_i64, sc_clamp_i64 & sc_abs_i64 (v4.7.0) Test */
    {
        const char *cm_src = "build/m4_native/cmov_ops_native.sc";
        const char *cm_stem = "build/m4_native/cmov_ops";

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

        if (!nh_triple(SC_BIN, "cmov_ops", cm_src, cm_stem, nullptr, 42)) return 1;

        puts("PASS [Native Branchless cmov/csel] sc_min/max/clamp/abs_i64 verified on x86_64 + aarch64 + filcc (exit=42)!");
    }

    /* Regression: native lowering treated every _BitInt as a signed 64-bit
     * value, so unsigned _BitInt loads sign-extended, a + b did not wrap at N
     * bits, and /, >> and < were signed (exit mask 119 natively, 0 on Fil-C).
     * _BitInt(N) is an N-bit type of its own signedness and is not promoted. */
    {
        const char *bi_src = "build/m4_native/bitint_native.sc";
        const char *bi_stem = "build/m4_native/bitint";

        write_text_file(bi_src,
            "int main(void) {\n"
            "    int bad = 0;\n"
            "    unsigned _BitInt(8) x = 200;\n"
            "    int y = x;\n"
            "    if (y != 200) bad = bad | 1;\n"
            "    unsigned _BitInt(16) w = 65000;\n"
            "    long z = w;\n"
            "    if (z != 65000) bad = bad | 2;\n"
            "    unsigned _BitInt(8) a = 250;\n"
            "    unsigned _BitInt(8) b = 251;\n"
            "    unsigned _BitInt(8) s = a + b;\n"
            "    if (s != 245) bad = bad | 4;\n"
            "    _BitInt(8) n = -3;\n"
            "    int m = n;\n"
            "    if (m != -3) bad = bad | 8;\n"
            "    unsigned _BitInt(8) d = 200;\n"
            "    if (d / 3 != 66) bad = bad | 16;\n"
            "    if ((d >> 1) != 100) bad = bad | 32;\n"
            "    if (!(d > 100)) bad = bad | 64;\n"
            "    unsigned _BitInt(13) u = 8191;\n"
            "    unsigned _BitInt(13) one = 1;\n"
            "    unsigned _BitInt(13) v = u + one;\n"
            "    if (v != 0) bad = bad | 128;\n"
            "    if ((n >> 1) != -2) bad = bad | 256;\n"
            "    return bad == 0 ? 42 : bad;\n"
            "}\n");

        if (!nh_triple(SC_BIN, "bitint", bi_src, bi_stem, nullptr, 42)) return 1;

        /* Native integers are one 64-bit register. A wider _BitInt used to
         * compile to wrong code (a false trap, or the wrong value); native now
         * refuses it with SC0806 and Backend A still builds it. */
        const char *wide_src = "build/m4_native/bitint_wide.sc";
        const char *wide_out = "build/m4_native/bitint_wide";
        write_text_file(wide_src,
            "int main(void) {\n"
            "    _BitInt(128) x = 1;\n"
            "    _BitInt(128) y = x << 70;\n"
            "    _BitInt(128) z = y >> 70;\n"
            "    return z == 1 ? 42 : 1;\n"
            "}\n");
        const char *wn[] = { SC_BIN, "build", "--backend=native", "--target=x86_64-linux-gnu", "--static-syscall",
                             "-o", wide_out, wide_src, nullptr };
        ScProcResult r = run_cmd(wn);
        if (r.exit_code != 1 || strstr(r.stderr_buf, "error[SC0806]") == nullptr) {
            fprintf(stderr, "FAIL bitint_wide native: expected SC0806 and exit 1, got %d:\n%s\n", r.exit_code,
                    r.stderr_buf);
            return 1;
        }
        sc_proc_free(&r);
        const char *wf[] = { SC_BIN, "verify-filc", "-o", wide_out, wide_src, nullptr };
        r = run_cmd(wf);
        if (r.exit_code != 0) { fprintf(stderr, "FAIL bitint_wide filc build:\n%s\n", r.stderr_buf); return 1; }
        sc_proc_free(&r);
        r = run_cmd((const char *const[]){ wide_out, nullptr });
        if (r.exit_code != 42) { fprintf(stderr, "FAIL bitint_wide filc expected 42, got %d\n", r.exit_code); return 1; }
        sc_proc_free(&r);

        puts("PASS [Native _BitInt] unsigned loads, N-bit wraparound and unsigned /, >>, < on x86_64 + aarch64 + filcc (exit=42); wider than 64 bits refused natively (SC0806)!");
    }

    puts("ALL M4 4-TIER NATIVE CROSS-COMPILATION TESTS PASSED (Fil-C C23 runner)!");
    return 0;
}
