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
#include "sema/builtins.h"
#include "sema/checks.h"
#include "test_check.h"

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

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
    write_file(src,
        "#include <stdint.h>\n"
        "static int64_t custom_fn(int64_t x) { return x + 100; }\n"
        "int main(void) {\n"
        "    int64_t (*sc_abs_i64)(int64_t) = custom_fn;\n"
        "    return sc_abs_i64(-5) == 95 ? 0 : 1;\n"
        "}\n");
    compile_program(compiler, bin_fil, (const char *const[]){ "--backend=filcc", src, nullptr });
    compile_program(compiler, bin_nat, (const char *const[]){ "--backend=native", src, nullptr });
    compile_program(compiler, bin_ret, (const char *const[]){ "--backend=native", "--retain-bounds-checks", src, nullptr });
    const char *bins[3] = { bin_fil, bin_nat, bin_ret };
    for (size_t i = 0; i < 3; ++i) {
        Result r = run_command_timeout((const char *const[]){ bins[i], nullptr }, 10);
        REQUIRE(r.status == 0);
        free_result(r);
    }

    /* Native file-scope user function shadowing sc_abs_i64 with a different arity */
    snprintf(src, sizeof src, "%s/shadow_file.sc", dir);
    snprintf(bin_nat, sizeof bin_nat, "%s/shadow_file_nat", dir);
    write_file(src,
        "#include <stdint.h>\n"
        "static int64_t sc_abs_i64(int64_t a, int64_t b) { return a * 10 + b; }\n"
        "int main(void) {\n"
        "    return sc_abs_i64(4, 2) == 42 ? 0 : 1;\n"
        "}\n");
    compile_program(compiler, bin_nat, (const char *const[]){ "--backend=native", src, nullptr });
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

    write_file(src,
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

    compile_program(compiler, bin_fil, (const char *const[]){ "--backend=filcc", src, nullptr });
    compile_program(compiler, bin_nat, (const char *const[]){ "--backend=native", src, nullptr });
    compile_program(compiler, bin_ret, (const char *const[]){ "--backend=native", "--retain-bounds-checks", src, nullptr });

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
    write_file(win_src,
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
    write_file(tmp_data, "ABCD");
    write_file(tmp_in, "WXYZ");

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
                if (CASES[c].needs_file) write_file(tmp_data, "ABCD");
                res[k] = run_command_options((const char *const[]){ bins[k], arg1, nullptr }, (RunOptions){ .stdin_path = in_file });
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
        write_file(ctx.paths[i], "initial-payload");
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
        write_file(src,
            "#include <stdint.h>\n"
            "int main(void) {\n"
            "    int64_t n1 = sc_write_stdout(\"ABCDEFG\", 7u);\n"
            "    int64_t n2 = sc_write_stdout(\"XYZ\", 3u);\n"
            "    if (n1 != 3) return 10;\n"
            "    if (n2 != -1) return 11;\n"
            "    return 0;\n"
            "}\n");
        compile_program(compiler, bin_fil, (const char *const[]){ "--backend=filcc", src, nullptr });
        compile_program(compiler, bin_nat, (const char *const[]){ "--backend=native", src, nullptr });

        const char *bins[2] = { bin_fil, bin_nat };
        for (size_t k = 0; k < 2; ++k) {
            snprintf(out_f, sizeof out_f, "%s/stdout_fsize_%zu.bin", dir, k);
            Result r = run_command_options((const char *const[]){ bins[k], nullptr },
                                           (RunOptions){ .file_limit = 3, .stdout_path = out_f });
            if (r.status != 0) {
                fprintf(stderr, "FAIL [builtins_wf_test] redirected stdout RLIMIT_FSIZE backend %zu failed (status=%d)\n",
                        k, r.status);
                exit(1);
            }
            free_result(r);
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
        write_file(src,
            "#include <stdint.h>\n"
            "int main(int argc, char **argv) {\n"
            "    if (argc != 3) return 2;\n"
            "    if (sc_unlink(argv[1]) != -1) return 10;\n"
            "    if (sc_unlink(argv[2]) != 0) return 11;\n"
            "    if (sc_unlink(argv[2]) != -1) return 12;\n"
            "    return 0;\n"
            "}\n");
        compile_program(compiler, bin_fil, (const char *const[]){ "--backend=filcc", src, nullptr });
        compile_program(compiler, bin_nat, (const char *const[]){ "--backend=native", src, nullptr });

        const char *bins[2] = { bin_fil, bin_nat };
        for (size_t k = 0; k < 2; ++k) {
            snprintf(empty_dir, sizeof empty_dir, "%s/empty_dir_%zu", dir, k);
            snprintf(reg_file, sizeof reg_file, "%s/reg_file_%zu.tmp", dir, k);
            REQUIRE(mkdir(empty_dir, 0755) == 0);
            write_file(reg_file, "ok");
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
        write_file(src, GUARDS_ACCEPTED);
        compile_program(compiler, bin, (const char *const[]){ BACKENDS[b], src, nullptr });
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
            write_file(src, program);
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
        write_file(src, EQUAL_LENGTHS);
        compile_program(compiler, bin, (const char *const[]){ BACKENDS[b], src, nullptr });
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
            write_file(src, program);
            compile_program(compiler, bin, (const char *const[]){ BACKENDS[b], src, nullptr });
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

/* ---------------------------------------------------------------------------
 * Group 4: every row of the built-in table, run on each backend. A row is a
 * statement that prints a result or that is refused. `@` in it is
 * the test's directory.
 * ------------------------------------------------------------------------- */
typedef struct RowCase {
    const char *body;
    const char *out; /* what it prints, or the code that refuses it */
} RowCase;

static const RowCase ROWS[] = {
    [SC_BI_CKD_ADD] = { "int8_t r = 0; sc_print_i64(ckd_add(&r, 100, 100) ? 1 : 0); sc_print_i64(r);", "1-56" },
    [SC_BI_CKD_MUL] = { "int32_t r = 0; sc_print_i64(ckd_mul(&r, 6, 7) ? 1 : 0); sc_print_i64(r);", "042" },
    [SC_BI_CKD_SUB] = { "uint8_t r = 0; sc_print_i64(ckd_sub(&r, 1, 2) ? 1 : 0); sc_print_i64(r);", "1255" },
    [SC_BI_ABS_I64] = { "sc_print_i64(sc_abs_i64(-7));", "7" },
    [SC_BI_ALLOC_PAGES] = { "(void)sc_alloc_pages(1);", "SC0225" },
    [SC_BI_BSWAP64] = { "sc_print_hex64(sc_bswap64(0x0102030405060708));", "0x0807060504030201" },
    [SC_BI_CELL_GET] = { "struct Cell c = { 1, 2 }; sc_print_i64(sc_cell_get(&c).b);", "2" },
    [SC_BI_CELL_REPLACE] = { "struct Cell c = { 1, 2 }; struct Cell old = sc_cell_replace(&c, (struct Cell){ 3, 4 }); "
                             "sc_print_i64(old.a); sc_print_i64(sc_cell_get(&c).a);", "13" },
    [SC_BI_CELL_SET] = { "struct Cell c = { 1, 2 }; sc_cell_set(&c, (struct Cell){ 5, 6 }); "
                         "sc_print_i64(sc_cell_get(&c).b);", "6" },
    [SC_BI_CLAMP_I64] = { "sc_print_i64(sc_clamp_i64(9, 1, 5)); sc_print_i64(sc_clamp_i64(0, 1, 5));", "51" },
    [SC_BI_CLOCK_NS] = { "sc_print_i64(sc_clock_ns() > 0 ? 1 : 0);", "1" },
    [SC_BI_CLOSE_FD] = { "sc_print_i64(sc_close_fd(sc_open_write(\"@/close\")));", "0" },
    [SC_BI_CLZ64] = { "sc_print_u64(sc_clz64(1)); sc_print_u64(sc_clz64(0));", "6364" },
    [SC_BI_CTZ64] = { "sc_print_u64(sc_ctz64(8)); sc_print_u64(sc_ctz64(0));", "364" },
    [SC_BI_EXIT] = { "sc_print_i64(sc_getpid() > 0 ? 1 : 0); if (sc_getpid() < 0) sc_exit(3);", "1" },
    [SC_BI_FABS] = { "sc_print_f64(sc_fabs(-1.5));", "1.500000" },
    [SC_BI_FNV1A64] = { "uint8_t a[1] = { 97 }; sc_print_hex64(sc_fnv1a64(&a[0], 1));", "0xaf63dc4c8601ec8c" },
    [SC_BI_FREE_PAGES] = { "uint8_t a[1] = { 0 }; (void)sc_free_pages(&a[0], 1);", "SC0225" },
    [SC_BI_GETPID] = { "sc_print_i64(sc_getpid() > 1 ? 1 : 0);", "1" },
    [SC_BI_GETRANDOM] = { "uint8_t a[8] = {}; sc_print_i64(sc_getrandom(&a[0], 8));", "8" },
    [SC_BI_LOCK_ACQUIRE] = { "ScLockGuard g = sc_lock_acquire(&m); shared = 4; sc_print_i64(shared);", "4" },
    [SC_BI_LOCK_RELEASE] = { "ScLockGuard g = sc_lock_acquire(&m); shared = 5; sc_lock_release(&g); "
                             "ScLockGuard h = sc_lock_acquire(&m); sc_print_i64(shared);", "5" },
    [SC_BI_LOCK_UNLOCK] = { "ScLockGuard g = sc_lock_acquire(&m); shared = 6; sc_lock_unlock(g); "
                            "ScLockGuard h = sc_lock_acquire(&m); sc_print_i64(shared);", "6" },
    [SC_BI_MAX_I64] = { "sc_print_i64(sc_max_i64(-3, 2));", "2" },
    [SC_BI_MEMCMP] = { "uint8_t a[2] = { 1, 2 }; uint8_t b[2] = { 1, 3 }; "
                       "sc_print_i64(sc_memcmp(&a[0], &b[0], 2) < 0 ? 1 : 0); sc_print_i64(sc_memcmp(&a[0], &b[0], 1));", "10" },
    [SC_BI_MEMCPY] = { "uint8_t a[2] = { 1, 2 }; uint8_t b[2] = {}; sc_memcpy(&b[0], &a[0], 2); sc_print_i64(b[1]);", "2" },
    [SC_BI_MEMSET] = { "uint8_t a[2] = {}; sc_memset(&a[0], 7, 2); sc_print_i64(a[0] + a[1]);", "14" },
    [SC_BI_MIN_I64] = { "sc_print_i64(sc_min_i64(-3, 2));", "-3" },
    [SC_BI_MUTEX_LOCK] = { "sc_mutex_lock(&m); shared = 7; sc_print_i64(shared); sc_mutex_unlock(&m);", "7" },
    [SC_BI_MUTEX_UNLOCK] = { "sc_mutex_lock(&m); sc_mutex_unlock(&m); sc_mutex_lock(&m); shared = 8; "
                             "sc_print_i64(shared); sc_mutex_unlock(&m);", "8" },
    [SC_BI_OPEN_READ] = { "sc_print_i64(sc_open_read(\"@/missing\"));", "-1" },
    [SC_BI_OPEN_WRITE] = { "int32_t fd = sc_open_write(\"@/open\"); sc_print_i64(fd >= 0 ? 1 : 0); sc_close_fd(fd);", "1" },
    [SC_BI_PARSE_I64] = { "sc_print_i64(sc_parse_i64(\"-42\"));", "-42" },
    [SC_BI_POPCOUNT64] = { "sc_print_u64(sc_popcount64(0xff));", "8" },
    [SC_BI_PRINT] = { "sc_print(\"text\");", "text" },
    [SC_BI_PRINT_F64] = { "sc_print_f64(0.25);", "0.250000" },
    [SC_BI_PRINT_HEX64] = { "sc_print_hex64(255);", "0x00000000000000ff" },
    [SC_BI_PRINT_I64] = { "sc_print_i64(-1);", "-1" },
    [SC_BI_PRINT_U64] = { "sc_print_u64(18446744073709551615u);", "18446744073709551615" },
    [SC_BI_READ_FD] = { "int32_t w = sc_open_write(\"@/read\"); uint8_t a[3] = { 1, 2, 3 }; uint8_t b[3] = {}; "
                        "sc_write_fd(w, &a[0], 3); sc_close_fd(w); int32_t r = sc_open_read(\"@/read\"); "
                        "sc_print_i64(sc_read_fd(r, &b[0], 3)); sc_print_i64(b[2]); sc_close_fd(r);", "33" },
    [SC_BI_READ_STDIN] = { "uint8_t a[4] = {}; sc_print_i64(sc_read_stdin(&a[0], 4)); sc_print_i64(a[0]);", "265" },
    [SC_BI_RENAME] = { "sc_close_fd(sc_open_write(\"@/from\")); sc_print_i64(sc_rename(\"@/from\", \"@/to\")); "
                       "sc_print_i64(sc_rename(\"@/from\", \"@/to\"));", "0-1" },
    [SC_BI_ROTL64] = { "sc_print_hex64(sc_rotl64(0x8000000000000001, 4));", "0x0000000000000018" },
    [SC_BI_ROTR64] = { "sc_print_hex64(sc_rotr64(0x18, 4));", "0x8000000000000001" },
    [SC_BI_SLEEP_MS] = { "sc_print_i64(sc_sleep_ms(1));", "0" },
    [SC_BI_SQRT] = { "sc_print_f64(sc_sqrt(2.25));", "1.500000" },
    [SC_BI_STR_EQ] = { "sc_print_i64(sc_str_eq(\"a\", \"a\") ? 1 : 0); sc_print_i64(sc_str_eq(\"a\", \"b\") ? 1 : 0);", "10" },
    [SC_BI_STRLEN] = { "sc_print_u64(sc_strlen(\"four\"));", "4" },
    [SC_BI_THREAD_DROP_HANDLE] = { "ScJoinHandle h = sc_thread_spawn(twice, 4); sc_thread_drop_handle(&h); "
                                   "sc_print_i64(1);", "1" },
    [SC_BI_THREAD_JOIN] = { "ScJoinHandle h = sc_thread_spawn(twice, 21); sc_print_i64(sc_thread_join(h));", "42" },
    [SC_BI_THREAD_SCOPE] = { "ScThreadScope s = sc_thread_scope(); sc_print_i64(1);", "1" },
    [SC_BI_THREAD_SCOPE_DROP] = { "ScThreadScope s = sc_thread_scope(); sc_thread_scope_drop(&s);", "SC0703" },
    [SC_BI_THREAD_SCOPE_SPAWN] = { "int32_t n = 5; { ScThreadScope s = sc_thread_scope(); "
                                   "sc_thread_scope_spawn(&s, add_one, &n); } sc_print_i64(n);", "6" },
    [SC_BI_THREAD_SPAWN] = { "sc_print_i64(sc_thread_join(sc_thread_spawn(twice, 4))); "
                             "sc_print_i64(sizeof(sc_thread_spawn(twice, 4)) > 0 ? 1 : 0);", "81" },
    [SC_BI_UNLINK] = { "sc_close_fd(sc_open_write(\"@/gone\")); sc_print_i64(sc_unlink(\"@/gone\")); "
                       "sc_print_i64(sc_unlink(\"@/gone\"));", "0-1" },
    [SC_BI_WRITE_FD] = { "int32_t fd = sc_open_write(\"@/write\"); uint8_t a[2] = { 1, 2 }; "
                         "sc_print_i64(sc_write_fd(fd, &a[0], 2)); sc_close_fd(fd);", "2" },
    [SC_BI_WRITE_STDERR] = { "sc_print_i64(sc_write_stderr(\"problem\", 7));", "7" },
    [SC_BI_WRITE_STDOUT] = { "sc_write_stdout(\"output\", 6);", "output" },
};
static_assert(sizeof ROWS / sizeof ROWS[0] == SC_BI_NONE, "every built-in has a case");

static constexpr char ROW_PRELUDE[] =
    "#include <stdckdint.h>\n#include <stdint.h>\n"
    "[[sc::cell]] struct Cell { int32_t a; int32_t b; };\n";
static constexpr char SYNC_PRELUDE[] =
    "static ScMutex m = {};\n[[sc::guarded_by(m)]] static int32_t shared = 0;\n"
    "static int32_t twice(int32_t x) { return 2 * x; }\nstatic void add_one(int32_t *x) { *x += 1; }\n";

/* A function row_N for each row in range of the program under test, and what it prints. */
typedef struct RowProgram {
    char text[32768], calls[8192], out[4096];
} RowProgram;

static void append(char *to, size_t size, const char *format, ...) {
    size_t used = strlen(to);
    va_list args;
    va_start(args, format);
    int n = vsnprintf(to + used, size - used, format, args);
    va_end(args);
    REQUIRE(n >= 0 && (size_t)n < size - used);
}

static void add_row(RowProgram *p, const char *dir, size_t id) {
    append(p->text, sizeof p->text, "static void row_%zu(void) { ", id);
    for (const char *at = ROWS[id].body; *at != '\0'; ++at) {
        if (*at == '@') append(p->text, sizeof p->text, "%s", dir);
        else append(p->text, sizeof p->text, "%c", *at);
    }
    append(p->text, sizeof p->text, " }\n");
    append(p->calls, sizeof p->calls, "    sc_print(\"%s=\"); row_%zu(); sc_print(\"\\n\");\n", SC_BUILTINS[id].name, id);
    append(p->out, sizeof p->out, "%s=%s\n", SC_BUILTINS[id].name, ROWS[id].out);
}

static void run_rows(const char *path, const char *build, const char *input, const RowProgram *p, const char *err) {
    Result r = run_command_options((const char *const[]){ path, nullptr }, (RunOptions){ .seconds = 60, .stdin_path = input });
    if (r.status != 0 || strcmp(r.out.data, p->out) != 0 || strcmp(r.err.data, err) != 0) {
        fprintf(stderr, "FAIL [builtins_wf_test] rows on %s: exit %d\nexpected:\n%s\nprinted:\n%s\n%s\n", build, r.status,
                p->out, r.out.data, r.err.data);
        exit(1);
    }
    free_result(r);
}

static void test_every_row(const char *compiler) {
    static RowProgram both, sync;
    TestDir dir = make_test_dir("rows");
    append(both.text, sizeof both.text, "%s", ROW_PRELUDE);
    append(sync.text, sizeof sync.text, "%s%s", ROW_PRELUDE, SYNC_PRELUDE);
    for (size_t id = 0; id < SC_BI_NONE; ++id) {
        const ScBuiltin *row = &SC_BUILTINS[id];
        if (strncmp(ROWS[id].out, "SC0", 3) == 0) {
            RowProgram refused = {};
            append(refused.text, sizeof refused.text, "%sint main(void) { %s return 0; }\n", ROW_PRELUDE, ROWS[id].body);
            expect_fail(row->name, refused.text, ROWS[id].out);
        } else if (row->home == SC_BH_SYNC) {
            RowProgram alone = {};
            append(alone.text, sizeof alone.text, "%s%s", ROW_PRELUDE, SYNC_PRELUDE);
            add_row(&alone, dir.path, id);
            append(alone.text, sizeof alone.text, "int main(void) { row_%zu(); return 0; }\n", id);
            expect_no_native(row->name, alone.text, "SC0802");
            add_row(&sync, dir.path, id);
        } else {
            add_row(&both, dir.path, id);
        }
    }
    append(both.text, sizeof both.text, "int main(void) {\n%s    sc_exit(0);\n    return 1;\n}\n", both.calls);
    append(sync.text, sizeof sync.text, "int main(void) {\n%s    return 0;\n}\n", sync.calls);

    TestPath input = test_path(&dir, "input"), source = test_path(&dir, "sync.sc"), threads = test_path(&dir, "sync");
    write_file(input.text, "AB");
    TestBuilds builds = compile_each_way(compiler, &dir, "rows", both.text);
    for (size_t i = 0; i < TEST_BUILDS; ++i) run_rows(builds.path[i].text, test_build_names[i], input.text, &both, "problem");
    write_file(source.text, sync.text);
    compile_program(compiler, threads.text, (const char *const[]){ source.text, nullptr });
    run_rows(threads.text, "filcc", input.text, &sync, "");

    /* What a pointer may hold, and what only a call may name. */
    expect_no_native("address of a built-in",
                     "int main(void) { int32_t (*p)(void) = sc_getpid; return p() > 0 ? 0 : 1; }\n", "SC0802");
    expect_fail("checked arithmetic as a value",
                "#include <stdckdint.h>\nint main(void) { bool (*p)(void) = ckd_add; return p() ? 1 : 0; }\n", "SC0225");
    remove_test_dir(&dir);
    printf("PASS [builtins-wf] each of the %d built-ins does the same on every backend that has it\n", (int)SC_BI_NONE);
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
    test_every_row(compiler);

    puts("PASS [builtins_wf_test] MSC-023 ckd_* precision, 10 EXTENT guards, sc_memcpy aliasing, arity/shadowing & FD concurrency");
    return 0;
}
