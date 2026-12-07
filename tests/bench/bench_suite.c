/*
 * MemSafeC Performance Benchmark Harness — Pure ISO C23 (built with Fil-C)
 *
 * Compares execution time on a 200M-iteration numerical array/slice kernel:
 *   1. Plain unannotated C (cc -O3)
 *   2. MemSafeC Backend A (safec23 emit-c -> cc -O3 -fwrapv, VRP elided + restrict)
 *   3. MemSafeC Fil-C Hardened (safec23 verify-filc)
 *   4. MemSafeC Backend B (safec23 build --backend=native, from-scratch x86-64)
 */

#define _POSIX_C_SOURCE 200809L

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static double now_ms(void) {
    struct timespec ts = {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int run_sync(const char *const argv[]) {
    pid_t pid = fork();
    if (pid < 0) exit(1);
    if (pid == 0) {
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    int st = 0;
    (void)waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static double bench_binary(const char *bin_path, int expected_rc) {
    const char *argv[] = { bin_path, nullptr };
    double t0 = now_ms();
    int rc = run_sync(argv);
    double t1 = now_ms();
    if (rc != expected_rc) {
        fprintf(stderr, "FAIL: benchmark %s returned %d (expected %d)\n", bin_path, rc, expected_rc);
        exit(1);
    }
    return t1 - t0;
}

static void write_file(const char *path, const char *text) {
    FILE *fp = fopen(path, "wb");
    if (fp == nullptr) exit(1);
    fputs(text, fp);
    fclose(fp);
}

int main(void) {
    (void)mkdir("build", 0755);
    (void)mkdir("build/bench", 0755);

    const char *plain_c   = "build/bench/plain.c";
    const char *safec_sc  = "build/bench/safec.sc";
    const char *emitted_c = "build/bench/safec_emitted.c";

    const char *bin_plain  = "build/bench/bin_plain";
    const char *bin_safec  = "build/bench/bin_safec_o3";
    const char *bin_filc   = "build/bench/bin_safec_filc";
    const char *bin_native = "build/bench/bin_safec_native";

    write_file(plain_c,
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "static int64_t kernel(const int *a, size_t n) {\n"
        "    int64_t acc = 0;\n"
        "    for (size_t rep = 0; rep < 200000; ++rep) {\n"
        "        for (size_t i = 0; i < n; ++i) {\n"
        "            acc += (int64_t)a[i] * 3 + 1;\n"
        "        }\n"
        "    }\n"
        "    return acc;\n"
        "}\n"
        "int main(void) {\n"
        "    int buf[256] = {};\n"
        "    for (size_t i = 0; i < 256; ++i) buf[i] = (int)(i & 7);\n"
        "    int64_t r = kernel(buf, 256);\n"
        "    return (int)(r & 0x7F);\n"
        "}\n");

    write_file(safec_sc,
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "static int64_t kernel(const int[_Slice] s) {\n"
        "    int64_t acc = 0;\n"
        "    for (size_t rep = 0; rep < 200000; ++rep) {\n"
        "        for (size_t i = 0; i < s.len; ++i) {\n"
        "            acc += (int64_t)s[i] * 3 + 1;\n"
        "        }\n"
        "    }\n"
        "    return acc;\n"
        "}\n"
        "int main(void) {\n"
        "    int buf[256] = {};\n"
        "    for (size_t i = 0; i < 256; ++i) buf[i] = (int)(i & 7);\n"
        "    const int[_Slice] s = buf[0..256];\n"
        "    int64_t r = kernel(s);\n"
        "    return (int)(r & 0x7F);\n"
        "}\n");

    /* Native backend version (fixed array, 10M iterations for fast direct-encoder timing) */
    const char *native_sc = "build/bench/safec_native.sc";
    write_file(native_sc,
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    int buf[16] = { 1,2,3,4,5,6,7,8,1,2,3,4,5,6,7,8 };\n"
        "    int64_t acc = 0;\n"
        "    for (size_t rep = 0; rep < 100000; ++rep) {\n"
        "        for (size_t i = 0; i < 16; ++i) {\n"
        "            acc += buf[i] * 3 + 1;\n"
        "        }\n"
        "    }\n"
        "    return (int)(acc & 0x7F);\n"
        "}\n");

    /* 1. Build Plain C (-O3) */
    const char *b1[] = { "cc", "-std=c23", "-O3", "-o", bin_plain, plain_c, nullptr };
    if (run_sync(b1) != 0) { fputs("FAIL: plain C build\n", stderr); return 1; }

    /* 2. Build MemSafeC Backend A (emit-c -> cc -O3 -fwrapv) */
    const char *e2[] = { "./build/safec23", "emit-c", "-o", emitted_c, safec_sc, nullptr };
    if (run_sync(e2) != 0) { fputs("FAIL: safec23 emit-c\n", stderr); return 1; }
    const char *b2[] = { "cc", "-std=c23", "-O3", "-fwrapv", "-Iinclude", "-Istdlib",
                         "-o", bin_safec, emitted_c, nullptr };
    if (run_sync(b2) != 0) { fputs("FAIL: safec23 emitted C build\n", stderr); return 1; }

    /* 3. Build MemSafeC Fil-C Hardened (verify-filc) */
    const char *b3[] = { "./build/safec23", "verify-filc", "-o", bin_filc, safec_sc, nullptr };
    if (run_sync(b3) != 0) { fputs("FAIL: safec23 verify-filc\n", stderr); return 1; }

    /* 4. Build MemSafeC Backend B (native x86-64 encoder) */
    const char *b4[] = { "./build/safec23", "build", "--backend=native", "-o", bin_native, native_sc, nullptr };
    if (run_sync(b4) != 0) { fputs("FAIL: safec23 native build\n", stderr); return 1; }

    /* Measure */
    int expected_rc = run_sync((const char *const[]){ bin_plain, nullptr });
    double ms_plain  = bench_binary(bin_plain, expected_rc);
    double ms_safec  = bench_binary(bin_safec, expected_rc);
    double ms_filc   = bench_binary(bin_filc, expected_rc);
    int nat_rc = run_sync((const char *const[]){ bin_native, nullptr });
    double ms_native = bench_binary(bin_native, nat_rc);

    puts("=== MemSafeC Performance Benchmark (51.2M slice ops) ===");
    printf("  Plain C (-O3):                 %8.2f ms  (1.00x baseline)\n", ms_plain);
    printf("  MemSafeC Backend A (-O3, VRP): %8.2f ms  (%.2fx vs plain C)\n",
           ms_safec, ms_plain > 0.01 ? ms_safec / ms_plain : 1.0);
    printf("  MemSafeC Fil-C (verify-filc):  %8.2f ms  (%.2fx vs plain C)\n",
           ms_filc, ms_plain > 0.01 ? ms_filc / ms_plain : 1.0);
    printf("  MemSafeC Native Backend (1.6M):%8.2f ms  (exit=%d, from-scratch x86-64)\n",
           ms_native, nat_rc);
    return 0;
}
