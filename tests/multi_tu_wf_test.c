#define _GNU_SOURCE

/*
 * Multi-TU Isolation & Driver Plumbing Test Suite (`multi-tu-wf-test`)
 *
 * Group 1: TU-private `static` function & global isolation on BOTH Backend A
 *          (--backend=filcc) and Backend B (--backend=native), including
 *          scalar const globals, .data array globals, forward static
 *          prototypes, mixed static vs non-static same-name symbols across
 *          TUs, emitted-name mangling verification, and cross-TU visibility
 *          rejection.
 * Group 2: Explicit compile-time sema diagnostics (SC0227) for duplicate
 *          non-static functions, duplicate non-static globals, duplicate
 *          same-TU static functions/globals, conflicting static/non-static
 *          linkage within one TU, colliding enum variants across distinct
 *          enum types, conflicting typedef redefinitions, and functions declared
 *          with one type and defined with another in either order (while preserving
 *          identical shared-header typedef/tag re-declarations).
 * Group 3: Per-TU include search root isolation (`ScFrontendSource.include_dirs`)
 *          resolving each TU's private `priv.h` without shadowing or leaking
 *          to sibling TUs, executed on both Backend A and Backend B.
 * Group 4: Lifted fixed driver caps (>64 input files and >32 -I include dirs)
 *          verified both in `sc_driver_parse` and end-to-end through the CLI
 *          compiler on both backends.
 * Group 6: A loop calling an extern function never uses the body of a
 *          same-named static from another TU, and native debug info names
 *          functions as the source does.
 * Group 7: Declarations repeated by a shared header, and definitions that add
 *          `const` to a by-value parameter, build and run on both backends.
 * Group 8: Resolved lock and destructor identities, cross-input effects,
 *          loan summaries and open-library contracts in both compiler stages.
 */

#include "backend/native.h"
#include "codegen/emit_c23.h"
#include "common/target.h"
#include "driver/cbackend.h"
#include "driver/frontend.h"
#include "driver/options.h"
#include "test_check.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void make_dir(const char *path) {
    REQUIRE(mkdir(path, 0700) == 0);
}

/* Builds the program from args (flags and sources) and requires that it ends with status 0. */
static void build_and_run(const char *compiler, const char *backend, const char *out, const char *const *args,
                          size_t arg_count) {
    const char **all = calloc(arg_count + 2, sizeof(*all));
    REQUIRE(all != nullptr);
    all[0] = backend;
    memcpy(all + 1, args, arg_count * sizeof(*all));
    compile_program(compiler, out, all);
    free(all);
    Result r = run_command_timeout((const char *const[]){ out, nullptr }, 30);
    if (r.status != 0) {
        fprintf(stderr, "FAIL [multi_tu_wf_test] exec (%s -> %s) exited %d:\nstdout:\n%s\nstderr:\n%s\n",
                backend, out, r.status, r.out.data, r.err.data);
        exit(1);
    }
    free_result(r);
}

/* Group 1: TU-private `static` isolation on Backend A (--backend=filcc) and Backend B (--backend=native). */
static void test_group1_static_isolation(const char *compiler) {
    char tmp[] = "build/multi-tu-g1.XXXXXX";
    REQUIRE(mkdtemp(tmp) != nullptr);

    char path_a[512], path_b[512], path_c[512], bin_filc[512], bin_native[512];
    snprintf(path_a, sizeof(path_a), "%s/tu_a.sc", tmp);
    snprintf(path_b, sizeof(path_b), "%s/tu_b.sc", tmp);
    snprintf(path_c, sizeof(path_c), "%s/tu_c.sc", tmp);
    snprintf(bin_filc, sizeof(bin_filc), "%s/prog_filc", tmp);
    snprintf(bin_native, sizeof(bin_native), "%s/prog_native", tmp);

    /* Three TUs:
     * - tu_a: static const k=17, static const table[2]={3,4}, forward static helper(), static shared_name()=11
     * - tu_b: static const k=200, static const table[2]={5,6}, static helper(), static shared_name()=22
     * - tu_c: non-static shared_name()=33, main() combines all three TUs and checks exact values. */
    const char *src_a =
        "static const int k = 17;\n"
        "static const int table[2] = { 3, 4 };\n"
        "static int helper(void);\n"
        "static int shared_name(void) { return 11; }\n"
        "int from_a(void) { return helper() + table[1u] + shared_name(); }\n"
        "static int helper(void) { return k + table[0u]; }\n";
    const char *src_b =
        "static const int k = 200;\n"
        "static const int table[2] = { 5, 6 };\n"
        "static int helper(void) { return k + table[0u]; }\n"
        "static int shared_name(void) { return 22; }\n"
        "int from_b(void) { return helper() + table[1u] + shared_name(); }\n";
    const char *src_c =
        "int from_a(void);\n"
        "int from_b(void);\n"
        "int shared_name(void) { return 33; }\n"
        "int main(void) {\n"
        "    int a = from_a();\n"
        "    int b = from_b();\n"
        "    int c = shared_name();\n"
        "    if (a != (17 + 3 + 4 + 11)) return 1;\n"
        "    if (b != (200 + 5 + 6 + 22)) return 2;\n"
        "    if (c != 33) return 3;\n"
        "    return 0;\n"
        "}\n";

    write_file(path_a, src_a);
    write_file(path_b, src_b);
    write_file(path_c, src_c);

    /* Verify emitted C mangles TU-private statics and keeps main / non-static unmangled. */
    ScFrontendSource mem_sources[3] = {
        { .path = "tu_a.sc", .text = src_a, .length = strlen(src_a) },
        { .path = "tu_b.sc", .text = src_b, .length = strlen(src_b) },
        { .path = "tu_c.sc", .text = src_c, .length = strlen(src_c) },
    };
    Checked em = check_program((CheckInput){ .sources = mem_sources, .source_count = 3, .want_c = true });
    REQUIRE(em.ok);
    REQUIRE(strstr(em.c_source.data, "__sc_tu0_helper") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu1_helper") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu0_k") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu1_k") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu0_shared_name") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu1_shared_name") != nullptr);
    REQUIRE(strstr(em.c_source.data, "int32_t shared_name(void)") != nullptr);
    REQUIRE(strstr(em.c_source.data, "int32_t main(void)") != nullptr);
    free_checked(em);

    /* Compile & execute on BOTH --backend=filcc and --backend=native. */
    const char *files[3] = { path_a, path_b, path_c };
    build_and_run(compiler, "--backend=filcc", bin_filc, files, 3);
    build_and_run(compiler, "--backend=native", bin_native, files, 3);

    /* Cross-TU reference to another TU's static function or global must fail with SC0212. */
    const char *priv_def = "static const int secret_val = 42;\nstatic int secret_fn(void) { return secret_val; }\n";
    const char *call_priv_fn = "int main(void) { return secret_fn(); }\n";
    const char *read_priv_val = "int main(void) { return secret_val; }\n";
    ScFrontendSource leak_fn[2] = {
        { .path = "a.sc", .text = priv_def, .length = strlen(priv_def) },
        { .path = "b.sc", .text = call_priv_fn, .length = strlen(call_priv_fn) },
    };
    expect_sources_fail("cross-TU static function visibility", leak_fn, 2, "SC0212");
    ScFrontendSource leak_val[2] = {
        { .path = "a.sc", .text = priv_def, .length = strlen(priv_def) },
        { .path = "b.sc", .text = read_priv_val, .length = strlen(read_priv_val) },
    };
    expect_sources_fail("cross-TU static global visibility", leak_val, 2, "SC0212");

    /* Cleanup temp files. */
    char bin_filc_c[520];
    snprintf(bin_filc_c, sizeof(bin_filc_c), "%s.c", bin_filc);
    unlink(path_a);
    unlink(path_b);
    unlink(path_c);
    unlink(bin_filc);
    REQUIRE(access(bin_filc_c, F_OK) != 0);
    unlink(bin_native);
    rmdir(tmp);
}

/* Group 2: Explicit compile-time sema rejections for duplicate / conflicting symbols. */
static void test_group2_duplicate_diagnostics(void) {
    /* 1. Duplicate non-static function across TUs */
    const char *dup_fn_a = "int foo(void) { return 1; }\n";
    const char *dup_fn_b = "int foo(void) { return 2; }\nint main(void) { return foo(); }\n";
    ScFrontendSource dup_fn[2] = {
        { .path = "a.sc", .text = dup_fn_a, .length = strlen(dup_fn_a) },
        { .path = "b.sc", .text = dup_fn_b, .length = strlen(dup_fn_b) },
    };
    expect_sources_fail("duplicate non-static function across TUs", dup_fn, 2, "SC0227");

    /* 2. Duplicate non-static global across TUs */
    const char *dup_g_a = "const int g_val = 1;\n";
    const char *dup_g_b = "const int g_val = 2;\nint main(void) { return g_val; }\n";
    ScFrontendSource dup_g[2] = {
        { .path = "a.sc", .text = dup_g_a, .length = strlen(dup_g_a) },
        { .path = "b.sc", .text = dup_g_b, .length = strlen(dup_g_b) },
    };
    expect_sources_fail("duplicate non-static global across TUs", dup_g, 2, "SC0227");

    /* 3. Duplicate static function within the SAME TU */
    const char *dup_sfn_src =
        "static int helper(void) { return 1; }\n"
        "static int helper(void) { return 2; }\n"
        "int main(void) { return helper(); }\n";
    ScFrontendSource dup_sfn[1] = {
        { .path = "same.sc", .text = dup_sfn_src, .length = strlen(dup_sfn_src) },
    };
    expect_sources_fail("duplicate static function in same TU", dup_sfn, 1, "SC0227");

    /* 4. Duplicate static global within the SAME TU */
    const char *dup_sg_src =
        "static const int k = 1;\n"
        "static const int k = 2;\n"
        "int main(void) { return k; }\n";
    ScFrontendSource dup_sg[1] = {
        { .path = "same.sc", .text = dup_sg_src, .length = strlen(dup_sg_src) },
    };
    expect_sources_fail("duplicate static global in same TU", dup_sg, 1, "SC0227");

    /* 5. Conflicting static and non-static function declaration in the SAME TU */
    const char *conflict_link_src =
        "static int f(void);\n"
        "int f(void) { return 1; }\n"
        "int main(void) { return f(); }\n";
    ScFrontendSource conflict_link[1] = {
        { .path = "same.sc", .text = conflict_link_src, .length = strlen(conflict_link_src) },
    };
    expect_sources_fail("conflicting static vs non-static in same TU", conflict_link, 1, "SC0227");

    /* 6. Colliding enum variant names across distinct enum types */
    const char *enum_a = "enum ColorA { SHARED_TAG = 1 };\n";
    const char *enum_b = "enum ColorB { SHARED_TAG = 2 };\nint main(void) { return (int)SHARED_TAG; }\n";
    ScFrontendSource dup_enum[2] = {
        { .path = "a.sc", .text = enum_a, .length = strlen(enum_a) },
        { .path = "b.sc", .text = enum_b, .length = strlen(enum_b) },
    };
    expect_sources_fail("colliding enum variants across distinct enums", dup_enum, 2, "SC0227");

    /* 7. Conflicting typedef redefinitions targeting different types */
    const char *td_a = "#include <stdint.h>\ntypedef int32_t Alias;\n";
    const char *td_b = "#include <stdint.h>\ntypedef uint32_t Alias;\nint main(void) { Alias x = 0; return (int)x; }\n";
    ScFrontendSource bad_td[2] = {
        { .path = "a.sc", .text = td_a, .length = strlen(td_a) },
        { .path = "b.sc", .text = td_b, .length = strlen(td_b) },
    };
    expect_sources_fail("conflicting typedef redefinition (int32_t vs uint32_t)", bad_td, 2, "SC0227");

    const char *td_sl_a = "#include <stdint.h>\ntypedef const int32_t[_Slice] View;\n";
    const char *td_sl_b = "#include <stdint.h>\ntypedef int32_t[_Slice] View;\nint main(void) { return 0; }\n";
    ScFrontendSource bad_td_sl[2] = {
        { .path = "a.sc", .text = td_sl_a, .length = strlen(td_sl_a) },
        { .path = "b.sc", .text = td_sl_b, .length = strlen(td_sl_b) },
    };
    expect_sources_fail("conflicting typedef redefinition (const slice vs mut slice)", bad_td_sl, 2, "SC0227");

    /* 8. Positive control: identical typedef and identical enum from a shared header across two TUs */
    const char *ok_a =
        "#include <stdint.h>\n"
        "enum SharedE { SE_ONE = 1, SE_TWO = 2 };\n"
        "typedef const int32_t[_Slice] View;\n"
        "int use_a(void) { return (int)SE_ONE; }\n";
    const char *ok_b =
        "#include <stdint.h>\n"
        "enum SharedE { SE_ONE = 1, SE_TWO = 2 };\n"
        "typedef const int32_t[_Slice] View;\n"
        "int use_a(void);\n"
        "int main(void) { return use_a() + (int)SE_TWO - 3; }\n";
    ScFrontendSource ok_shared[2] = {
        { .path = "a.sc", .text = ok_a, .length = strlen(ok_a) },
        { .path = "b.sc", .text = ok_b, .length = strlen(ok_b) },
    };
    expect_sources_pass("identical shared-header typedef and enum across TUs", ok_shared, 2);

    /* 9. A function declared in one TU and defined in another with a different type */
    static const struct { const char *label, *declared, *defined; } mismatches[] = {
        { "fewer parameters", "int f(int a);", "int f(int a, int b) { return a + b; }" },
        { "return type", "int f(int a);", "int64_t f(int a) { return a; }" },
        { "pointee", "int f(const int8_t *p);", "int f(const int64_t *p) { return (int)*p; }" },
        { "pointer to const", "int f(const int *p);", "int f(int *p) { *p = 1; return 0; }" },
        { "slice of const", "int f(const int32_t[_Slice] s);", "int f(int32_t[_Slice] s) { s[0] = 1; return 0; }" },
        { "const array elements", "int f(const int v[2]);", "int f(int v[2]) { v[0] = 1; return 0; }" },
        { "_Nullable parameter", "int f(const int *_Nullable p);", "int f(const int *p) { return *p; }" },
        { "_Owned parameter", "int f(int *p);", "int f(int *_Owned p) { return *p; }" },
        { "_Noescape parameter", "const int *f(const int *_Noescape p);", "const int *f(const int *p) { return p; }" },
        { "_Static result", "const int *_Static f(const int *p);", "const int *f(const int *p) { return p; }" },
        { "_BitInt width", "int f(_BitInt(8) n);", "int f(_BitInt(64) n) { return (int)n; }" },
        { "_BitInt sign", "int f(_BitInt(8) n);", "int f(unsigned _BitInt(8) n) { return (int)n; }" },
    };
    for (size_t i = 0; i < sizeof mismatches / sizeof mismatches[0]; ++i) {
        char user[256], owner[256];
        snprintf(user, sizeof user, "#include <stdint.h>\n%s\nint main(void) { return 0; }\n", mismatches[i].declared);
        snprintf(owner, sizeof owner, "#include <stdint.h>\n%s\n", mismatches[i].defined);
        ScFrontendSource tus[2] = {
            { .path = "user.sc", .text = user, .length = strlen(user) },
            { .path = "owner.sc", .text = owner, .length = strlen(owner) },
        };
        expect_sources_fail(mismatches[i].label, tus, 2, "SC0227");
        ScFrontendSource reversed[2] = { tus[1], tus[0] };
        expect_sources_fail(mismatches[i].label, reversed, 2, "SC0227");
    }

    const char *lock_a = "ScMutex m = {}; ScMutex n = {};\n[[sc::requires_lock(m)]] void f(void) {}\n";
    const char *lock_b = "[[sc::requires_lock(n)]] void f(void);\nint main(void) { return 0; }\n";
    ScFrontendSource locks[2] = {
        { .path = "a.sc", .text = lock_a, .length = strlen(lock_a) },
        { .path = "b.sc", .text = lock_b, .length = strlen(lock_b) },
    };
    expect_sources_fail("required locks", locks, 2, "SC0703");
}

/* Group 3: Per-TU include search root isolation (both Backend A and Backend B). */
static void test_group3_per_tu_include_roots(void) {
    char tmp[] = "build/multi-tu-g3.XXXXXX";
    REQUIRE(mkdtemp(tmp) != nullptr);

    char dir_a[512], dir_b[512], dir_g[512];
    char priv_a[540], priv_b[540], priv_g[540], pub_g[540], only_a[540];
    snprintf(dir_a, sizeof(dir_a), "%s/pkg_a", tmp);
    snprintf(dir_b, sizeof(dir_b), "%s/pkg_b", tmp);
    snprintf(dir_g, sizeof(dir_g), "%s/global", tmp);
    make_dir(dir_a);
    make_dir(dir_b);
    make_dir(dir_g);

    snprintf(priv_a, sizeof(priv_a), "%s/priv.h", dir_a);
    snprintf(only_a, sizeof(only_a), "%s/only_a.h", dir_a);
    snprintf(priv_b, sizeof(priv_b), "%s/priv.h", dir_b);
    snprintf(priv_g, sizeof(priv_g), "%s/priv.h", dir_g);
    snprintf(pub_g, sizeof(pub_g), "%s/pub.h", dir_g);

    write_file(priv_a, "#define PRIV_VAL 31\n");
    write_file(only_a, "#define ONLY_A_VAL 1\n");
    write_file(priv_b, "#define PRIV_VAL 69\n");
    write_file(priv_g, "#define PRIV_VAL 999\n");
    write_file(pub_g, "#define PUB_VAL 100\n");

    const char *tu_a_src =
        "#include \"priv.h\"\n"
        "#include \"pub.h\"\n"
        "#include \"only_a.h\"\n"
        "int get_a(void) { return PRIV_VAL + PUB_VAL + ONLY_A_VAL; }\n";
    const char *tu_b_src =
        "#include \"priv.h\"\n"
        "#include \"pub.h\"\n"
        "int get_a(void);\n"
        "int main(void) {\n"
        "    if (get_a() != 132) return 1;\n"
        "    if ((PRIV_VAL + PUB_VAL) != 169) return 2;\n"
        "    return 0;\n"
        "}\n";

    const char *inc_a[1] = { dir_a };
    const char *inc_b[1] = { dir_b };
    const char *inc_g[1] = { dir_g };
    ScFrontendSource sources[2] = {
        { .path = "tu_a.sc", .text = tu_a_src, .length = strlen(tu_a_src), .include_dirs = inc_a, .include_dir_count = 1 },
        { .path = "tu_b.sc", .text = tu_b_src, .length = strlen(tu_b_src), .include_dirs = inc_b, .include_dir_count = 1 },
    };

    /* Build and execute via Backend A (sc_cbackend_build) and Backend B (sc_native_compile). */
    ScTargetInfo target = sc_target_default();
    ScFrontend fe = {};
    ScFrontendOptions fopts = {
        .sources = sources,
        .source_count = 2,
        .include_dirs = inc_g,
        .include_dir_count = 1,
        .target = &target,
        .diagnostics = stderr,
    };
    sc_frontend_init(&fe, &fopts);
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);

    char bin_a[540], bin_a_c[550], bin_b[540];
    snprintf(bin_a, sizeof(bin_a), "%s/inc_filc", tmp);
    snprintf(bin_a_c, sizeof(bin_a_c), "%s.c", bin_a);
    snprintf(bin_b, sizeof(bin_b), "%s/inc_native", tmp);

    ScCBackendOptions cb = {
        .compiler = "/opt/fil/bin/filcc",
        .filc = true,
        .output_path = bin_a,
    };
    REQUIRE(sc_cbackend_build(&fe, &cb));
    Result ra = run_command_timeout((const char *const[]){ bin_a, nullptr }, 30);
    REQUIRE(ra.status == 0);
    free_result(ra);

    ScNativeOptions nopts = {};
    ScNativeImage image = {};
    char lerr[256] = {};
    REQUIRE(sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema, &fe.tu, &nopts, &image, lerr, sizeof(lerr)) == SC_NATIVE_OK);
    REQUIRE(sc_native_write_executable(&image, &target, &fe.intern, &fe.sources, false, bin_b));
    sc_native_image_destroy(&image);
    Result rb = run_command_timeout((const char *const[]){ bin_b, nullptr }, 30);
    REQUIRE(rb.status == 0);
    free_result(rb);
    sc_frontend_destroy(&fe);

    /* Negative control: TU B cannot include TU A's private header `only_a.h`. */
    const char *tu_b_leak = "#include \"only_a.h\"\nint main(void) { return ONLY_A_VAL; }\n";
    ScFrontendSource leak_sources[2] = {
        { .path = "tu_a.sc", .text = tu_a_src, .length = strlen(tu_a_src), .include_dirs = inc_a, .include_dir_count = 1 },
        { .path = "tu_b.sc", .text = tu_b_leak, .length = strlen(tu_b_leak), .include_dirs = inc_b, .include_dir_count = 1 },
    };
    Checked leak = check_program((CheckInput){ .sources = leak_sources, .source_count = 2, .include_dirs = inc_g, .include_dir_count = 1 });
    REQUIRE(!leak.ok && reports_error(&leak, "SC0025"));
    free_checked(leak);

    /* Cleanup temp files. */
    unlink(priv_a);
    unlink(only_a);
    unlink(priv_b);
    unlink(priv_g);
    unlink(pub_g);
    unlink(bin_a);
    REQUIRE(access(bin_a_c, F_OK) != 0);
    unlink(bin_b);
    rmdir(dir_a);
    rmdir(dir_b);
    rmdir(dir_g);
    rmdir(tmp);
}

/* Group 4: Lifted fixed caps (>64 inputs and >32 -I include dirs). */
static void test_group4_lifted_caps(const char *compiler) {
    /* 1. Direct sc_driver_parse check with 80 inputs and 48 -I dirs */
    static constexpr size_t N_INC = 48;
    static constexpr size_t N_IN = 80;
    size_t argc = 2 + 2 * N_INC + N_IN;
    char **argv = calloc(argc + 1, sizeof(*argv));
    REQUIRE(argv != nullptr);
    size_t k = 0;
    argv[k++] = (char *)"safec23";
    argv[k++] = (char *)"check";
    for (size_t i = 0; i < N_INC; ++i) {
        argv[k++] = (char *)"-I";
        argv[k++] = (char *)"inc_dir";
    }
    for (size_t i = 0; i < N_IN; ++i) argv[k++] = (char *)"file.sc";
    FILE *out = tmpfile(), *err = tmpfile();
    REQUIRE(out != nullptr && err != nullptr);
    ScDriverOptions opts = {};
    int status = sc_driver_parse((int)k, argv, &opts, out, err);
    REQUIRE(status == -1);
    REQUIRE(opts.include_dir_count == N_INC);
    REQUIRE(opts.input_count == N_IN);
    sc_driver_options_destroy(&opts);
    fclose(out);
    fclose(err);
    free(argv);

    /* 2. End-to-end 70-TU build with 36 -I directories on BOTH backends */
    char tmp[] = "build/multi-tu-g4.XXXXXX";
    REQUIRE(mkdtemp(tmp) != nullptr);

    static constexpr size_t N_HELPERS = 69;
    static constexpr size_t N_DIRS = 36;
    char dir_paths[N_DIRS][512];
    char file_paths[N_HELPERS + 1][512];
    for (size_t i = 0; i < N_DIRS; ++i) {
        snprintf(dir_paths[i], sizeof(dir_paths[i]), "%s/inc_%zu", tmp, i);
        make_dir(dir_paths[i]);
    }
    /* Put a header in the LAST include dir (index 35 > old cap 32) to prove it is searched! */
    char hdr_path[540];
    snprintf(hdr_path, sizeof(hdr_path), "%s/deep_inc.h", dir_paths[N_DIRS - 1]);
    write_file(hdr_path, "#define DEEP_BONUS 7\n");

    for (size_t i = 0; i < N_HELPERS; ++i) {
        snprintf(file_paths[i], sizeof(file_paths[i]), "%s/mod_%zu.sc", tmp, i);
        char src[256];
        snprintf(src, sizeof(src),
                 "static const int k = %zu;\n"
                 "static int helper(void) { return k + 1; }\n"
                 "int fn_%zu(void) { return helper(); }\n",
                 i, i);
        write_file(file_paths[i], src);
    }

    snprintf(file_paths[N_HELPERS], sizeof(file_paths[N_HELPERS]), "%s/main.sc", tmp);
    FILE *mfp = fopen(file_paths[N_HELPERS], "wb");
    REQUIRE(mfp != nullptr);
    fputs("#include \"deep_inc.h\"\n", mfp);
    for (size_t i = 0; i < N_HELPERS; ++i) fprintf(mfp, "int fn_%zu(void);\n", i);
    fputs("int main(void) {\n    int sum = DEEP_BONUS;\n", mfp);
    size_t expected = 7;
    for (size_t i = 0; i < N_HELPERS; ++i) {
        fprintf(mfp, "    sum += fn_%zu();\n", i);
        expected += i + 1;
    }
    fprintf(mfp, "    return sum == %zu ? 0 : 1;\n}\n", expected);
    REQUIRE(fclose(mfp) == 0);

    size_t extra_count = 2 * N_DIRS + (N_HELPERS + 1);
    const char **extra = calloc(extra_count, sizeof(*extra));
    REQUIRE(extra != nullptr);
    k = 0;
    for (size_t i = 0; i < N_DIRS; ++i) {
        extra[k++] = "-I";
        extra[k++] = dir_paths[i];
    }
    for (size_t i = 0; i <= N_HELPERS; ++i) extra[k++] = file_paths[i];

    char bin_filc[540], bin_filc_c[550], bin_native[540];
    snprintf(bin_filc, sizeof(bin_filc), "%s/many_filc", tmp);
    snprintf(bin_filc_c, sizeof(bin_filc_c), "%s.c", bin_filc);
    snprintf(bin_native, sizeof(bin_native), "%s/many_native", tmp);

    build_and_run(compiler, "--backend=filcc", bin_filc, extra, extra_count);
    build_and_run(compiler, "--backend=native", bin_native, extra, extra_count);
    free(extra);

    /* Cleanup temp tree */
    unlink(hdr_path);
    for (size_t i = 0; i < N_DIRS; ++i) rmdir(dir_paths[i]);
    for (size_t i = 0; i <= N_HELPERS; ++i) unlink(file_paths[i]);
    unlink(bin_filc);
    REQUIRE(access(bin_filc_c, F_OK) != 0);
    unlink(bin_native);
    rmdir(tmp);
}

/* Group 5: Multi-TU static function pointers, sc_thread_spawn/sc_thread_scope_spawn,
 * and static ScMutex / [[sc::guarded_by]] / [[sc::requires_lock]] / sc_lock_acquire. */
static void test_group5_static_concurrency_and_fnptrs(const char *compiler) {
    char tmp[] = "build/multi-tu-g5.XXXXXX";
    REQUIRE(mkdtemp(tmp) != nullptr);

    /* Part A: static function pointers across two TUs on BOTH --backend=filcc and --backend=native. */
    const char *fp_a =
        "static int transform(int x) { return x + 10; }\n"
        "int apply_a(int x) {\n"
        "    int (*fp)(int) = transform;\n"
        "    return fp(x);\n"
        "}\n";
    const char *fp_b =
        "static int transform(int x) { return x * 3; }\n"
        "int apply_a(int x);\n"
        "int main(void) {\n"
        "    int (*fp)(int) = transform;\n"
        "    if (apply_a(5) != 15) return 1;\n"
        "    if (fp(5) != 15) return 2;\n"
        "    if (apply_a(7) != 17) return 3;\n"
        "    if (fp(7) != 21) return 4;\n"
        "    return 0;\n"
        "}\n";

    char fp_path_a[512], fp_path_b[512], fp_bin_filc[512], fp_bin_filc_c[520], fp_bin_native[512];
    snprintf(fp_path_a, sizeof(fp_path_a), "%s/fp_a.sc", tmp);
    snprintf(fp_path_b, sizeof(fp_path_b), "%s/fp_b.sc", tmp);
    snprintf(fp_bin_filc, sizeof(fp_bin_filc), "%s/fp_filc", tmp);
    snprintf(fp_bin_filc_c, sizeof(fp_bin_filc_c), "%s.c", fp_bin_filc);
    snprintf(fp_bin_native, sizeof(fp_bin_native), "%s/fp_native", tmp);
    write_file(fp_path_a, fp_a);
    write_file(fp_path_b, fp_b);
    const char *fp_files[2] = { fp_path_a, fp_path_b };
    build_and_run(compiler, "--backend=filcc", fp_bin_filc, fp_files, 2);
    build_and_run(compiler, "--backend=native", fp_bin_native, fp_files, 2);

    /* Part B: static ScMutex + [[sc::guarded_by]] + [[sc::requires_lock]] + sc_lock_acquire +
     * static sc_thread_spawn / sc_thread_scope_spawn workers with colliding names across two TUs. */
    const char *conc_a =
        "#include <stdint.h>\n"
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static int state = 10;\n"
        "[[sc::requires_lock(mtx)]] static int read_state(void) { return state; }\n"
        "static int64_t worker(int x) { return (int64_t)(x + 100); }\n"
        "static void scoped_worker(int *p) { *p += 20; }\n"
        "int run_tu_a(void) {\n"
        "    int total = 0;\n"
        "    {\n"
        "        ScLockGuard g = sc_lock_acquire(&mtx);\n"
        "        state += 5;\n"
        "        total += read_state();\n"
        "        sc_lock_unlock(g);\n"
        "    }\n"
        "    ScJoinHandle h = sc_thread_spawn(worker, 7);\n"
        "    total += (int)sc_thread_join(h);\n"
        "    int local = 3;\n"
        "    {\n"
        "        ScThreadScope scope = sc_thread_scope();\n"
        "        sc_thread_scope_spawn(&scope, scoped_worker, &local);\n"
        "    }\n"
        "    total += local;\n"
        "    return total;\n" /* 15 + 107 + 23 = 145 */
        "}\n";
    const char *conc_b =
        "#include <stdint.h>\n"
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static int state = 40;\n"
        "[[sc::requires_lock(mtx)]] static int read_state(void) { return state; }\n"
        "static int64_t worker(int x) { return (int64_t)(x + 200); }\n"
        "static void scoped_worker(int *p) { *p += 50; }\n"
        "int run_tu_a(void);\n"
        "int main(void) {\n"
        "    int a = run_tu_a();\n"
        "    int b = 0;\n"
        "    {\n"
        "        ScLockGuard g = sc_lock_acquire(&mtx);\n"
        "        state += 2;\n"
        "        b += read_state();\n"
        "        sc_lock_unlock(g);\n"
        "    }\n"
        "    ScJoinHandle h = sc_thread_spawn(worker, 9);\n"
        "    b += (int)sc_thread_join(h);\n"
        "    int local = 4;\n"
        "    {\n"
        "        ScThreadScope scope = sc_thread_scope();\n"
        "        sc_thread_scope_spawn(&scope, scoped_worker, &local);\n"
        "    }\n"
        "    b += local;\n" /* 42 + 209 + 54 = 305 */
        "    if (a != 145) return 1;\n"
        "    if (b != 305) return 2;\n"
        "    return 0;\n"
        "}\n";

    ScFrontendSource conc_mem[2] = {
        { .path = "conc_a.sc", .text = conc_a, .length = strlen(conc_a) },
        { .path = "conc_b.sc", .text = conc_b, .length = strlen(conc_b) },
    };
    Checked em = check_program((CheckInput){ .sources = conc_mem, .source_count = 2, .want_c = true });
    if (!em.ok) {
        fprintf(stderr, "FAIL [multi_tu_wf_test] Group 5 concurrency check failed:\n%s\n", em.messages.data);
        exit(1);
    }
    REQUIRE(strstr(em.c_source.data, "__sc_tu0_mtx") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu1_mtx") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu0_state") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu1_state") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu0_read_state") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu1_read_state") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu0_worker") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu1_worker") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu0_scoped_worker") != nullptr);
    REQUIRE(strstr(em.c_source.data, "__sc_tu1_scoped_worker") != nullptr);
    free_checked(em);

    char conc_path_a[512], conc_path_b[512], conc_bin[512], conc_bin_c[520];
    snprintf(conc_path_a, sizeof(conc_path_a), "%s/conc_a.sc", tmp);
    snprintf(conc_path_b, sizeof(conc_path_b), "%s/conc_b.sc", tmp);
    snprintf(conc_bin, sizeof(conc_bin), "%s/conc_filc", tmp);
    snprintf(conc_bin_c, sizeof(conc_bin_c), "%s.c", conc_bin);
    write_file(conc_path_a, conc_a);
    write_file(conc_path_b, conc_b);
    const char *conc_files[2] = { conc_path_a, conc_path_b };
    build_and_run(compiler, "--backend=filcc", conc_bin, conc_files, 2);

    unlink(fp_path_a);
    unlink(fp_path_b);
    unlink(fp_bin_filc);
    REQUIRE(access(fp_bin_filc_c, F_OK) != 0);
    unlink(fp_bin_native);
    unlink(conc_path_a);
    unlink(conc_path_b);
    unlink(conc_bin);
    REQUIRE(access(conc_bin_c, F_OK) != 0);
    rmdir(tmp);
}

/* Group 6: a loop that calls a function must use that function's body, not a
 * same-named static from another TU, and debug info must use source names and
 * list only files that exist, not the buffer that holds the <stdint.h> limits. */
static void test_group6_static_name_clash_in_loops(const char *compiler) {
    char tmp[] = "build/multi-tu-g6.XXXXXX";
    REQUIRE(mkdtemp(tmp) != nullptr);
    char path_static[512], path_extern[512], path_main[512], bin[512];
    snprintf(path_static, sizeof(path_static), "%s/static.sc", tmp);
    snprintf(path_extern, sizeof(path_extern), "%s/extern.sc", tmp);
    snprintf(path_main, sizeof(path_main), "%s/main.sc", tmp);
    snprintf(bin, sizeof(bin), "%s/prog", tmp);

    /* Both statics have a shape that the native vectorizer inlines. */
    write_file(path_static,
        "#include <stdint.h>\n"
        "static float scale(float a) { return a * (float)10; }\n"
        "static uint8_t narrow(float v) {\n"
        "    int32_t whole = (int32_t)v;\n"
        "    int32_t lower = whole > 0 ? whole : 0;\n"
        "    int32_t bounded = lower < 255 ? lower : 255;\n"
        "    return (uint8_t)bounded;\n"
        "}\n"
        "float static_scale(float a) { return scale(a); }\n"
        "uint8_t static_narrow(float v) { return narrow(v); }\n");
    write_file(path_extern,
        "#include <stdint.h>\n"
        "float scale(float a) { return a + (float)1; }\n"
        "uint8_t narrow(float v) { return v > (float)0 ? 7 : 9; }\n");
    write_file(path_main,
        "#include <stdint.h>\n"
        "float scale(float a);\n"
        "uint8_t narrow(float v);\n"
        "float static_scale(float a);\n"
        "uint8_t static_narrow(float v);\n"
        "static void scale_all(float[_Slice] a, float[_Slice] b) {\n"
        "    for (size_t i = 0; i < a.len; ++i) {\n"
        "        float x = scale(a[i]);\n"
        "        float y = scale(b[i]);\n"
        "        a[i] = x;\n"
        "        b[i] = y;\n"
        "    }\n"
        "}\n"
        "static void narrow_all(uint8_t[_Slice] out, const float[_Slice] in) {\n"
        "    for (size_t i = 0; i < out.len; ++i) {\n"
        "        out[i] = narrow(in[i]);\n"
        "    }\n"
        "}\n"
        "int main(void) {\n"
        "    float a[37] = {};\n"
        "    float b[37] = {};\n"
        "    uint8_t bytes[37] = {};\n"
        "    for (size_t i = 0; i < 37; ++i) a[i] = (float)2;\n"
        "    narrow_all(bytes[0..37], a[0..37]);\n"
        "    scale_all(a[0..37], b[0..37]);\n"
        "    for (size_t i = 0; i < 37; ++i) {\n"
        "        if (a[i] != (float)3 || b[i] != (float)1) return 1;\n"
        "        if (bytes[i] != 7) return 2;\n"
        "    }\n"
        "    if (static_scale((float)2) != (float)20) return 3;\n"
        "    if (static_narrow((float)300) != 255) return 4;\n"
        "    return 0;\n"
        "}\n");

    /* The static comes first in one order and last in the other. */
    const char *const orders[2][4] = {
        { path_static, path_extern, path_main, "-g" },
        { path_main, path_extern, path_static, "-g" },
    };
    for (size_t i = 0; i < 2; ++i) {
        build_and_run(compiler, "--backend=filcc", bin, orders[i], 4);
        build_and_run(compiler, "--backend=native", bin, orders[i], 4);
        Blob image = read_file(bin);
        if (memmem(image.data, image.size, "scale_all", sizeof "scale_all") == nullptr ||
            memmem(image.data, image.size, "__sc_tu", strlen("__sc_tu")) != nullptr ||
            memmem(image.data, image.size, "<stdint.h>", strlen("<stdint.h>")) != nullptr) {
            fprintf(stderr, "FAIL [multi_tu_wf_test] native debug info does not use source names and files\n");
            exit(1);
        }
        free(image.data);
    }

    unlink(path_static);
    unlink(path_extern);
    unlink(path_main);
    unlink(bin);
    rmdir(tmp);
}

/* Group 7: a header that every TU includes repeats its declarations, `const` on
 * a by-value parameter differs from the definition, and TU-private functions
 * share a name but not a type. All of these are legal. */
static void test_group7_agreeing_declarations(const char *compiler) {
    char tmp[] = "build/multi-tu-g7.XXXXXX";
    REQUIRE(mkdtemp(tmp) != nullptr);
    char header[512], path_a[512], path_b[512], bin[512], bin_c[520];
    snprintf(header, sizeof(header), "%s/shared.h", tmp);
    snprintf(path_a, sizeof(path_a), "%s/a.sc", tmp);
    snprintf(path_b, sizeof(path_b), "%s/b.sc", tmp);
    snprintf(bin, sizeof(bin), "%s/prog", tmp);
    snprintf(bin_c, sizeof(bin_c), "%s.c", bin);

    write_file(header,
        "#include <stdint.h>\n"
        "struct Pair { int a; int b; };\n"
        "int triple(int n);\n"
        "int first(const struct Pair *_Noescape p);\n"
        "int total(const int32_t[_Slice] s);\n"
        "int corner(const int m[2][2]);\n"
        "const int *_Nullable _Static lookup(int n, const int *_Static two);\n"
        "int64_t widen(_BitInt(17) n);\n");
    write_file(path_a,
        "#include \"shared.h\"\n"
        "int triple(int n);\n"
        "static int helper(int n) { return n * 3; }\n"
        "int triple(const int n) { return helper(n); }\n"
        "int first(const struct Pair *_Noescape const p) { return p->a; }\n"
        "int total(const int32_t[_Slice] s) {\n"
        "    int n = 0;\n"
        "    for (size_t i = 0; i < s.len; ++i) n += s[i];\n"
        "    return n;\n"
        "}\n"
        "int corner(const int m[2][2]) { return m[1][1]; }\n"
        "const int *_Nullable _Static lookup(int n, const int *_Static two) { return n == *two ? two : nullptr; }\n"
        "int64_t widen(const _BitInt(17) n) { return (int64_t)n; }\n");
    write_file(path_b,
        "#include \"shared.h\"\n"
        "static int64_t helper(const int *p) { return (int64_t)*p + 1; }\n"
        "int main(void) {\n"
        "    struct Pair p = { .a = 4, .b = 5 };\n"
        "    int32_t v[3] = { 1, 2, 3 };\n"
        "    int m[2][2] = { { 1, 2 }, { 3, 4 } };\n"
        "    static const int two = 2;\n"
        "    if (triple(5) != 15 || first(&p) != 4 || total(v[0..3]) != 6 || corner(m) != 4) return 1;\n"
        "    const int *_Nullable found = lookup(2, &two);\n"
        "    if (found == nullptr) return 2;\n"
        "    if (*found != 2 || lookup(3, &two) != nullptr) return 3;\n"
        "    if (widen(-9) != -9 || helper(&two) != 3) return 4;\n"
        "    return 0;\n"
        "}\n");

    const char *files[2] = { path_a, path_b };
    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < 2; ++i) {
        build_and_run(compiler, backends[i], bin, files, 2);
        REQUIRE(unlink(bin) == 0);
    }
    unlink(bin_c);
    REQUIRE(unlink(header) == 0 && unlink(path_a) == 0 && unlink(path_b) == 0 && rmdir(tmp) == 0);
}

/* Group 8. Stage 0 only supports library emission. Check the same source
 * as one library and in both input orders, then add main for execution.
 * Colliding private definitions require separate namespaces. Some stores
 * are safe only when every caller is known, including the one in main. */
typedef enum { PARITY, SPLIT_ONLY, CLOSED_CONTROL, FILC_RUNTIME } ContractMode;

typedef struct {
    const char *name, *first, *second, *error;
    ContractMode mode;
} ContractCase;

static void check_contract(const ContractCase *c, const char *stage, const char *unit,
                           const char *first, const char *second) {
    Result r = run_command_timeout((const char *const[]){
        stage, "emit-c", "--lib", "-o", unit, first, second, nullptr
    }, 60);
    /* Compare every code, including secondary errors, ignoring file locations. */
    const char *expected = c->error ? c->error : "";
    bool ok = r.status == (c->error ? 1 : 0);
    for (const char *at = r.err.data; (at = strstr(at, "error[")) != nullptr; ) {
        at += strlen("error[");
        size_t length = strcspn(expected, " ");
        if (!length || strncmp(at, expected, length) != 0 || at[length] != ']') {
            ok = false;
            break;
        }
        expected += length;
        if (*expected == ' ') ++expected;
    }
    ok = ok && !*expected;
    if (!ok) {
        fprintf(stderr, "%s (%s, %s %s): expected %s, got status %d\n%s",
                c->name, stage, first, second ? second : "", c->error ? c->error : "success", r.status, r.err.data);
    }
    REQUIRE(ok);
    if (c->error) REQUIRE(access(unit, F_OK) != 0 && errno == ENOENT);
    else REQUIRE(unlink(unit) == 0);
    free_result(r);
}

static void test_group8_contracts(const char *compiler) {
    static const char private_lock[] =
        "static ScMutex m;\n"
        "[[sc::guarded_by(m)]] static int value = 0;\n"
        "[[sc::requires_lock(m)]] int bump(void) { return ++value; }\n";
    static const char shared_lock[] =
        "ScMutex m;\n"
        "[[sc::guarded_by(m)]] static int value = 0;\n"
        "[[sc::requires_lock(m)]] int bump(void) { return ++value; }\n";
    static const char relay[] =
        "int *relay(int *p, unsigned n) { if (n) return relay(p, n-1); return p; }\n";
    static const char left[] =
        "int *right(int *a, int *b, unsigned n);\n"
        "int *left(int *a, int *b, unsigned n) { if (n) return right(b,a,n-1); return a; }\n";
    static const char slot[] =
        "int *replace(int *'a *out, int *'a next) { *out = next; return *out; }\n";
    static const char job[] =
        "struct Pair { int x; int y; };\n"
        "[[sc::drop(clean)]] struct Job { struct Pair *p; };\n"
        "static void clean(struct Job *self) { self->p->x = 8; }\n";
    static const char worker[] = "void worker(int *p) { *p += 2; }\n";
    static const char global[] =
        "ScMutex m; [[sc::guarded_by(m)]] int g = 1;\n"
        "[[sc::requires_lock(m)]] static int read_leaf(void) { return g; }\n"
        "[[sc::requires_lock(m)]] static void write_leaf(void) { g = 2; }\n"
        "[[sc::requires_lock(m)]] int read_mid(void) { return read_leaf(); }\n"
        "[[sc::requires_lock(m)]] void write_mid(void) { write_leaf(); }\n";
    static const char observe[] = "void observe(const int **out, const int *p) { (void)out; (void)p; }\n";
    static const char use_store[] =
        "int run(void) { int x=1; int y=2; const int *p=&x; keep(&p,&y); return *p-2; }\n";
    static const ContractCase cases[] = {
        { "wrong private guard", private_lock,
          "static ScMutex m;\n"
          "[[sc::requires_lock(m)]] int bump(void);\n"
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); return bump(); }\n", "SC0703", SPLIT_ONLY },
        { "private lock without call", private_lock,
          "static ScMutex m; [[sc::requires_lock(m)]] int bump(void);\n", "SC0703", SPLIT_ONLY },
        { "different private drops",
          "[[sc::drop(clean)]] struct Item { int *p; };\n"
          "static void clean(struct Item *a) { *a->p=3; }\n",
          "[[sc::drop(clean)]] struct Item { int *p; };\n"
          "static void clean(struct Item *a) { *a->p=9; }\n"
          "int run(void) { int x=0; { struct Item a={&x}; } return x-9; }\n", "SC0227", SPLIT_ONLY },
        { "different private handle drops",
          "[[sc::drop_ptr(clean)]] struct Item { int v; };\n"
          "static void clean(struct Item *a) { (void)a; }\n",
          "[[sc::drop_ptr(clean)]] struct Item { int v; };\n"
          "static void clean(struct Item *a) { (void)a; }\n", "SC0227", SPLIT_ONLY },
        { "independent private drops",
          "[[sc::drop(clean)]] struct First { int *p; };\n"
          "static void clean(struct First *a) { *a->p=3; }\n"
          "int first(void) { int x=0; { struct First a={&x}; } return x; }\n",
          "[[sc::drop(clean)]] struct Second { int *p; };\n"
          "static void clean(struct Second *a) { *a->p=9; }\n"
          "int run(void) { int x=0; { struct Second a={&x}; } return first()!=3 || x!=9; }\n", nullptr, SPLIT_ONLY },
        { "shared drop definition",
          "[[sc::drop(clean)]] struct Item { int *p; };\n"
          "void clean(struct Item *a) { *a->p=3; }\n",
          "[[sc::drop(clean)]] struct Item { int *p; };\n"
          "void clean(struct Item *a);\n"
          "int run(void) { int x=0; { struct Item a={&x}; } return x-3; }\n", nullptr, SPLIT_ONLY },

        /* call_cases.h: propagate returned origins to the fixed point. */
        { "recursive result", relay,
          "int run(void) { int x=1; int y=2; int *q=relay(&x,2); y=3; return *q-1; }\n", nullptr, PARITY },
        { "recursive conflict", relay,
          "int run(void) { int x=1; int *q=relay(&x,2); x=3; return *q; }\n", "SC0401", PARITY },
        { "mutual result", left,
          "int *right(int *a, int *b, unsigned n) { if (n) return left(b,a,n-1); return a; }\n"
          "int run(void) { int x=1; int y=2; int z=3; int *q=left(&x,&y,3); z=4; return *q-2; }\n", nullptr, PARITY },
        { "mutual second origin", left,
          "int *right(int *a, int *b, unsigned n) { if (n) return left(b,a,n-1); return a; }\n"
          "int run(void) { int x=1; int y=2; int *q=left(&x,&y,3); y=4; return *q; }\n", "SC0401", PARITY },

        /* A definite replacement kills the old origin. A saved reference
         * survives an overwrite and must still protect its original cell. */
        { "overwritten origin", slot,
          "int run(void) { int x=1; int y=2; int *p=&x; int *q=replace(&p,&y); x=3; return *q-2; }\n", nullptr, PARITY },
        { "replacement conflict", slot,
          "int run(void) { int x=1; int y=2; int *p=&x; int *q=replace(&p,&y); y=3; return *q; }\n", "SC0401", PARITY },
        { "saved origin",
          "struct Box { int *p; };\n"
          "int *saved(struct Box b, int *next) { int *old=b.p; b.p=next; return old; }\n",
          "int run(void) { int x=1; int y=2; struct Box b={&x}; int *q=saved(b,&y); x=3; return *q; }\n", "SC0401", PARITY },
        { "inferred field store",
          "struct Box { int *p; };\n"
          "int *replace(struct Box *b, int *next) { b->p=next; return b->p; }\n",
          "int run(void) { int x=1; int y=2; struct Box b={&x}; int *q=replace(&b,&y); x=3; return *q-2; }\n",
          "SC0405", CLOSED_CONTROL },
        { "aliasing mutable arguments",
          "struct Box { int *p; };\n"
          "int *mix(struct Box *a, struct Box *b, int *p) { a->p=p; return b->p; }\n",
          "int run(void) { int x=1; int y=2; struct Box b={&x}; struct Box *u=&b; struct Box *v=u;"
          " int *q=mix(u,v,&y); x=3; return *q; }\n", "SC0405 SC0401", PARITY },
        { "drop disjoint field", job,
          "int run(void) { struct Pair a={1,2}; struct Pair *p=&a; int *q;"
          " { struct Job w={p}; q=&p->y; } return *q-2; }\n", nullptr, PARITY },
        { "drop invalidates survivor", job,
          "int run(void) { struct Pair a={1,2}; struct Pair *p=&a; int *q;"
          " { struct Job w={p}; q=&p->x; } return *q; }\n", "SC0401", PARITY },

        { "shared guard", shared_lock,
          "[[sc::requires_lock(m)]] int bump(void);\n"
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); return bump()-1; }\n", nullptr, FILC_RUNTIME },
        { "missing guard", shared_lock,
          "int run(void) { return bump(); }\n", "SC0703", PARITY },
        { "mutex pointer authority", "void release(ScMutex *p) { sc_mutex_unlock(p); }\n",
          "static ScMutex m; [[sc::guarded_by(m)]] static int g=1;\n"
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); release(&m); g=2; return 0; }\n", "SC0703", PARITY },
        { "joined capture", worker,
          "int run(void) { int x=1; { ScThreadScope s=sc_thread_scope();"
          " sc_thread_scope_spawn(&s,worker,&x); } return x-3; }\n", nullptr, FILC_RUNTIME },
        { "live capture", worker,
          "int run(void) { int x=1; int *p=&x; ScThreadScope s=sc_thread_scope();"
          " sc_thread_scope_spawn(&s,worker,p); *p=4; return 0; }\n", "SC0401", PARITY },
        { "transitive global read", global,
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); int *p=&g;"
          " int v=read_mid(); return *p-v; }\n", "SC0401", PARITY },
        { "transitive global write", global,
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); const int *p=&g;"
          " write_mid(); return *p; }\n", "SC0401", PARITY },
        { "global after last use", global,
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); const int *p=&g;"
          " int v=*p; write_mid(); return read_mid()-v-1; }\n", nullptr, FILC_RUNTIME },

        /* Without main an indirect call cannot assume the visible target set
         * is exhaustive, even when the only visible target does no stores. */
        { "open indirect store", observe,
          "int run(void) { void (*f)(const int **,const int *)=observe; int x=1; const int *p=&x;"
          " { int y=2; f(&p,&y); } return *p-1; }\n", "SC0405", CLOSED_CONTROL },
        { "visible direct call", observe,
          "int run(void) { int x=1; const int *p=&x; { int y=2; observe(&p,&y); } return *p-1; }\n", nullptr, PARITY },
        { "inferred export", "void keep(const int **out, const int *p) { *out=p; }\n",
          use_store, "SC0405", CLOSED_CONTROL },
        { "explicit export", "void keep(const int *'a *out, const int *'a p) { *out=p; }\n",
          use_store, nullptr, PARITY },
    };

    TestDir dir = make_test_dir("contracts");
    TestPath a = test_path(&dir, "a.sc"), b = test_path(&dir, "b.sc");
    TestPath unit = test_path(&dir, "unit.c"), exe = test_path(&dir, "run");
    const char *stages[] = { "./build/safec23-stage0", compiler };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const ContractCase *c = &cases[i];
        for (size_t split = c->mode == SPLIT_ONLY; split <= 1; ++split) {
            char source[2048];
            int n = snprintf(source, sizeof source, "%s%s", split ? "" : c->first, c->second);
            REQUIRE(n > 0 && (size_t)n < sizeof source);
            if (split) write_file(a.text, c->first);
            write_file(b.text, source);
            for (size_t k = 0; k < 2; ++k) {
                check_contract(c, stages[k], unit.text, b.text, split ? a.text : nullptr);
                if (split) check_contract(c, stages[k], unit.text, a.text, b.text);
            }
            if (c->error && c->mode != CLOSED_CONTROL) continue;
            static const char main_text[] = "int main(void) { return run(); }\n";
            REQUIRE((size_t)n + sizeof main_text <= sizeof source);
            memcpy(source + n, main_text, sizeof main_text);
            write_file(b.text, source);
            const char *files[] = { split ? a.text : b.text, split ? b.text : nullptr };
            build_and_run(compiler, "--backend=filcc", exe.text, files, split + 1);
            if (c->mode == FILC_RUNTIME) {
                /* Native lowering must refuse mutex and thread runtime types. */
                Result r = run_command_timeout((const char *const[]){
                    compiler, "build", "--backend=native", "--no-review", "-o", exe.text, files[0], files[1], nullptr
                }, 60);
                REQUIRE(r.status == 1 && strstr(r.err.data, "error[SC0802]"));
                free_result(r);
            } else {
                build_and_run(compiler, "--backend=native", exe.text, files, split + 1);
            }
        }
        printf("PASS contract %s (%s)\n", c->name, c->error ? c->error : "accepted");
    }
    remove_test_dir(&dir);
}

int main(int argc, char **argv) {
    const char *compiler = argc > 1 ? argv[1] : "./build/safec23";
    test_group1_static_isolation(compiler);
    test_group2_duplicate_diagnostics();
    test_group3_per_tu_include_roots();
    test_group4_lifted_caps(compiler);
    test_group5_static_concurrency_and_fnptrs(compiler);
    test_group6_static_name_clash_in_loops(compiler);
    test_group7_agreeing_declarations(compiler);
    test_group8_contracts(compiler);
    printf("PASS [multi_tu_wf_test] TU-private static isolation (filcc+native), duplicate diagnostics, per-TU include roots, lifted caps, same-named statics in vector loops, source names in debug info, function declarations that agree across TUs\n");
    return 0;
}
