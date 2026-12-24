#define _POSIX_C_SOURCE 200809L

/*
 * Wave A Concurrency & Interior-Mutability Soundness Test Suite (`thread-wf-test`)
 *
 * Group 1: MSC-017 restrict matrix (nested Cell, void *, positive control,
 *          misplaced attributes, aliased mutable global borrows).
 * Group 2: MSC-019 Send/Sync, function-local static const, static const T[_Slice]
 *          reassignment, &g_tls escape rejection, _Atomic Backend A emission,
 *          Backend B fail-closed SC0802 on _Atomic and thread_local.
 * Group 3: MSC-020/MSC-021 requires_lock call sites, main(), function pointers,
 *          proto/def mismatch, global initializers, &g_guarded escapes,
 *          undeclared/duplicate/malformed lock attributes.
 * Group 4: stdlib/sync.h child-process trap probes (nullptr, double-unlock,
 *          non-owner unlock, self-relock, use-after-destroy, double-destroy,
 *          destroy-while-locked) + multi-threaded Fil-C contention test.
 */

#include "sync.h"
#include "backend/lir.h"
#include "codegen/emit_c23.h"
#include "common/target.h"
#include "driver/frontend.h"
#include "test_process.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

typedef struct CheckResult {
    bool ok;
    bool lir_ok;
    char diag[4096];
    char emitted[16384];
} CheckResult;

static CheckResult run_frontend_case(const char *src, bool do_emit_c, bool do_lir) {
    CheckResult res = {};
    ScTargetInfo target = sc_target_default();
    FILE *df = tmpfile();
    REQUIRE(df != nullptr);

    ScFrontendSource s = { .path = "<thread-wf>", .text = src, .length = strlen(src) };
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

    if (res.ok && do_emit_c) {
        FILE *cf = tmpfile();
        REQUIRE(cf != nullptr);
        ScEmitOptions eopts = {};
        bool emitted = sc_emit_c23(&fe.intern, &fe.sema, &fe.tu, &eopts, cf);
        REQUIRE(emitted);
        REQUIRE(fflush(cf) == 0 && fseek(cf, 0, SEEK_SET) == 0);
        size_t cn = fread(res.emitted, 1, sizeof(res.emitted) - 1, cf);
        res.emitted[cn] = '\0';
        REQUIRE(fclose(cf) == 0);
    }

    if (res.ok && do_lir) {
        ScLirProgram lir = {};
        res.lir_ok = sc_lir_lower(&fe.arena, &fe.intern, &fe.diag, &target, &fe.sema, &fe.tu, &lir);
        sc_lir_destroy(&lir);
    }

    REQUIRE(fflush(df) == 0 && fseek(df, 0, SEEK_SET) == 0);
    size_t dn = fread(res.diag, 1, sizeof(res.diag) - 1, df);
    res.diag[dn] = '\0';
    REQUIRE(fclose(df) == 0);

    sc_frontend_destroy(&fe);
    return res;
}

static void expect_pass(const char *label, const char *src) {
    CheckResult r = run_frontend_case(src, false, false);
    if (!r.ok) {
        fprintf(stderr, "FAIL [thread_wf_test] expected PASS for %s:\n%s\n", label, r.diag);
        exit(1);
    }
}

static void expect_fail(const char *label, const char *src, const char *code) {
    CheckResult r = run_frontend_case(src, false, false);
    if (r.ok || strstr(r.diag, code) == nullptr) {
        fprintf(stderr, "FAIL [thread_wf_test] expected %s for %s (ok=%d):\n%s\n",
                code, label, (int)r.ok, r.diag);
        exit(1);
    }
}

static const char *find_line_containing(const char *haystack, const char *needle) {
    const char *p = strstr(haystack, needle);
    if (p == nullptr) return nullptr;
    while (p > haystack && p[-1] != '\n') --p;
    return p;
}

static bool line_has(const char *line_start, const char *sub) {
    if (line_start == nullptr) return false;
    const char *eol = strchr(line_start, '\n');
    size_t len = eol != nullptr ? (size_t)(eol - line_start) : strlen(line_start);
    const char *hit = strstr(line_start, sub);
    return hit != nullptr && (size_t)(hit - line_start) < len;
}

/* -------------------------------------------------------------------------
 * Group 1: MSC-017 restrict matrix, misplaced attributes & global aliasing
 * ------------------------------------------------------------------------- */
static void test_group1_restrict_and_aliasing(void) {
    /* 1a. Emit-C restrict matrix: plain gets restrict; Cell, nested Cell,
     *     void *, and structs containing void * / const void * / Cell * do NOT. */
    const char *matrix_src =
        "[[sc::cell]] struct Cell { int v; };\n"
        "struct NestedCell { struct Cell arr[2]; };\n"
        "struct PtrToCell { struct Cell *c; };\n"
        "struct HasVoid { void *p; };\n"
        "struct HasConstVoid { const void *p; };\n"
        "struct Plain { int x; int y; };\n"
        "int fn_plain(struct Plain *p) { return p->x; }\n"
        "int fn_cell(struct Cell *p) { return p->v; }\n"
        "int fn_nested_cell(struct NestedCell *p) { return p->arr[0u].v; }\n"
        "int fn_ptr_cell(struct PtrToCell *p) { return p->c->v; }\n"
        "void fn_void(void *p) { (void)p; }\n"
        "void fn_has_void(struct HasVoid *p) { (void)p; }\n"
        "void fn_has_cvoid(struct HasConstVoid *p) { (void)p; }\n"
        "int main(void) { return 0; }\n";
    CheckResult em = run_frontend_case(matrix_src, true, false);
    REQUIRE(em.ok);
    REQUIRE(line_has(find_line_containing(em.emitted, "fn_plain("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.emitted, "fn_cell("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.emitted, "fn_nested_cell("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.emitted, "fn_ptr_cell("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.emitted, "fn_void("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.emitted, "fn_has_void("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.emitted, "fn_has_cvoid("), "restrict"));

    /* 1b. Misplaced [[sc::cell]], [[sc::guarded_by]], [[sc::requires_lock]] -> SC0110 */
    expect_fail("cell on func", "[[sc::cell]] int f(void) { return 0; }\n", "SC0110");
    expect_fail("cell on global", "[[sc::cell]] static const int g = 1;\n", "SC0110");
    expect_fail("cell on local", "int main(void) { [[sc::cell]] int x = 1; return x; }\n", "SC0110");
    expect_fail("cell on field", "struct S { [[sc::cell]] int x; };\n", "SC0110");
    expect_fail("cell on forward struct", "[[sc::cell]] struct Fwd;\n", "SC0110");
    expect_fail("cell with args", "[[sc::cell(1)]] struct S { int x; };\n", "SC0110");
    expect_fail("duplicate cell", "[[sc::cell]] [[sc::cell]] struct S { int x; };\n", "SC0110");
    expect_fail("cell on typedef alias", "[[sc::cell]] typedef int MyInt;\n", "SC0110");
    expect_fail("guarded_by on func", "static const int m = 0; [[sc::guarded_by(m)]] int f(void) { return 0; }\n", "SC0110");
    expect_fail("guarded_by on struct", "static const int m = 0; [[sc::guarded_by(m)]] struct S { int x; };\n", "SC0110");
    expect_fail("guarded_by on field", "static const int m = 0; struct S { [[sc::guarded_by(m)]] int x; };\n", "SC0110");
    expect_fail("guarded_by on local", "static const int m = 0; int main(void) { [[sc::guarded_by(m)]] int x = 0; return x; }\n", "SC0110");
    expect_fail("requires_lock on global", "static const int m = 0; [[sc::requires_lock(m)]] static int g = 0;\n", "SC0110");
    expect_fail("requires_lock on struct", "static const int m = 0; [[sc::requires_lock(m)]] struct S { int x; };\n", "SC0110");
    expect_fail("requires_lock on field", "static const int m = 0; struct S { [[sc::requires_lock(m)]] int x; };\n", "SC0110");
    expect_fail("requires_lock on local", "static const int m = 0; int main(void) { [[sc::requires_lock(m)]] int x = 0; return x; }\n", "SC0110");

    /* 1c. Aliased mutable global borrows -> SC0401 (two_mut, alias_global, intra-fn) */
    expect_fail("two_mut(&g_guarded, &g_guarded)",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g = 0;\n"
        "static void two_mut(int *a, int *b) { *a = 1; *b = 2; }\n"
        "[[sc::requires_lock(m)]] static void bad(void) { two_mut(&g, &g); }\n"
        "int main(void) { return 0; }\n", "SC0401");

    expect_fail("two_mut(&g_tls, &g_tls)",
        "static thread_local int g = 0;\n"
        "static void two_mut(int *a, int *b) { *a = 1; *b = 2; }\n"
        "int main(void) { two_mut(&g, &g); return g; }\n", "SC0401");

    expect_fail("intra-fn double mut global borrow",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g = 0;\n"
        "[[sc::requires_lock(m)]] static int bad(void) {\n"
        "    int *p = &g;\n"
        "    int *q = &g;\n"
        "    *p = 1;\n"
        "    *q = 2;\n"
        "    return *p;\n"
        "}\n"
        "int main(void) { return 0; }\n", "SC0401");

    expect_fail("global write invalidates live borrow",
        "static thread_local int g = 0;\n"
        "int main(void) {\n"
        "    int *p = &g;\n"
        "    g = 9;\n"
        "    return *p;\n"
        "}\n", "SC0401");

    expect_fail("alias_global(&g) direct callee access",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g = 0;\n"
        "[[sc::requires_lock(m)]] static void alias_global(int *p) { *p = 1; g = 2; }\n"
        "[[sc::requires_lock(m)]] static void caller(void) { alias_global(&g); }\n"
        "int main(void) { return 0; }\n", "SC0401");

    expect_fail("alias_global(&g) transitive callee access",
        "static thread_local int g = 0;\n"
        "static void leaf(void) { g = 3; }\n"
        "static void mid(int *p) { *p = 1; leaf(); }\n"
        "int main(void) { mid(&g); return g; }\n", "SC0401");

    /* Positive controls: non-aliasing global borrow & disjoint fields */
    expect_pass("non-aliasing global borrow",
        "static thread_local int g = 0;\n"
        "static void bump(int *p) { *p += 1; }\n"
        "int main(void) { bump(&g); return g - 1; }\n");

    expect_pass("disjoint global struct fields",
        "struct Pair { int a; int b; };\n"
        "static thread_local struct Pair gp = { .a = 1, .b = 2 };\n"
        "static void swap_fields(int *x, int *y) { int t = *x; *x = *y; *y = t; }\n"
        "int main(void) { swap_fields(&gp.a, &gp.b); return gp.a - 2; }\n");
}

/* -------------------------------------------------------------------------
 * Group 2: MSC-019 Sync, static const locals/slices, TLS escape, _Atomic
 * ------------------------------------------------------------------------- */
static void test_group2_sync_tls_atomic(void) {
    /* 2a. Fail-closed Sync on const globals (SC0702) */
    expect_fail("const global non-const ptr",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g_val = 1;\n"
        "static int * const g_bad = &g_val;\n"
        "int main(void) { return 0; }\n", "SC0702");

    expect_fail("const global void *",
        "static void * _Nullable const g_vp = nullptr;\n"
        "int main(void) { return 0; }\n", "SC0702");

    expect_fail("const global const void *",
        "static const void * _Nullable const g_cvp = nullptr;\n"
        "int main(void) { return 0; }\n", "SC0702");

    expect_fail("const global struct with mutable slice",
        "struct MutSliceWrap { int s[_Slice]; };\n"
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g_buf[2] = { 1, 2 };\n"
        "static const struct MutSliceWrap g_bad = { .s = g_buf[0..2] };\n"
        "int main(void) { return 0; }\n", "SC0702");

    expect_fail("const global const Cell *",
        "[[sc::cell]] struct C { int v; };\n"
        "static const struct C * _Nullable const g_cp = nullptr;\n"
        "int main(void) { return 0; }\n", "SC0702");

    /* Positive Sync controls including _BitInt and const T[_Slice] */
    expect_pass("Sync const globals: int, _BitInt, const ptr, const slice",
        "static const int g_i = 42;\n"
        "static const _BitInt(24) g_bi = 7;\n"
        "static const int * const g_cp = &g_i;\n"
        "static const int g_arr[2] = { 1, 2 };\n"
        "static const int g_cs[_Slice] = g_arr[0..2];\n"
        "int main(void) { return (*g_cp == 42 && g_bi == 7 && g_cs[1u] == 2) ? 0 : 1; }\n");

    /* 2b. Function-local static const checked for SC0702 */
    expect_fail("function-local static const Cell",
        "[[sc::cell]] struct C { int v; };\n"
        "int main(void) {\n"
        "    static const struct C c = { .v = 1 };\n"
        "    return c.v;\n"
        "}\n", "SC0702");

    expect_fail("function-local static const void *",
        "int main(void) {\n"
        "    static const void * _Nullable const p = nullptr;\n"
        "    (void)p;\n"
        "    return 0;\n"
        "}\n", "SC0702");

    /* 2c. static const T[_Slice] reassignment closed (SC0229) */
    expect_fail("global static const slice reassignment",
        "static const int g_arr[2] = { 1, 2 };\n"
        "static const int g_s[_Slice] = g_arr[0..2];\n"
        "int main(void) {\n"
        "    g_s = g_arr[0..1];\n"
        "    return (int)g_s.len;\n"
        "}\n", "SC0229");

    expect_fail("local static const slice reassignment",
        "static const int g_arr[2] = { 1, 2 };\n"
        "int main(void) {\n"
        "    static const int s[_Slice] = g_arr[0..2];\n"
        "    s = g_arr[0..1];\n"
        "    return (int)s.len;\n"
        "}\n", "SC0229");

    expect_fail("global static const slice address-of mutation bypass",
        "static const int g_arr[2] = { 1, 2 };\n"
        "static const int g_s[_Slice] = g_arr[0..2];\n"
        "static void set_view(const int[_Slice] *out, const int[_Slice] r) { *out = r; }\n"
        "int main(void) { set_view(&g_s, g_arr[0..1]); return (int)g_s.len; }\n", "SC0229");

    expect_pass("automatic local const slice re-slice and out-param allowed",
        "static const int g_arr[2] = { 1, 2 };\n"
        "static void set_view(const int[_Slice] *out, const int[_Slice] r) { *out = r; }\n"
        "int main(void) {\n"
        "    const int s[_Slice] = g_arr[0..2];\n"
        "    set_view(&s, s[1..2]);\n"
        "    return s[0u] == 2 ? 0 : 1;\n"
        "}\n");

    /* 2d. &g_tls escape rejection (SC0402 / SC0405) */
    expect_fail("return &g_tls",
        "static thread_local int g_tls = 7;\n"
        "static int *bad(void) { return &g_tls; }\n"
        "int main(void) { return *bad(); }\n", "SC0402");

    expect_fail("return copied local &g_tls",
        "static thread_local int g_tls = 7;\n"
        "static int *bad(void) { int *p = &g_tls; return p; }\n"
        "int main(void) { return *bad(); }\n", "SC0402");

    expect_fail("return g_tls_arr subslice",
        "static thread_local int g_tls_arr[4] = { 1, 2, 3, 4 };\n"
        "static int[_Slice] bad(void) { return g_tls_arr[0..4]; }\n"
        "int main(void) { return bad()[0u]; }\n", "SC0402");

    expect_fail("store &g_tls to out-param",
        "static thread_local int g_tls = 7;\n"
        "static void bad(const int **out) { *out = &g_tls; }\n"
        "int main(void) { int x = 0; const int *p = &x; bad(&p); return *p; }\n", "SC0405");

    expect_fail("store &g_tls to global",
        "static const int m = 0;\n"
        "static thread_local int g_tls = 7;\n"
        "[[sc::guarded_by(m)]] static const int * _Nullable g_slot = nullptr;\n"
        "[[sc::requires_lock(m)]] static void bad(void) { g_slot = &g_tls; }\n"
        "int main(void) { return 0; }\n", "SC0405");

    expect_fail("global init &g_tls",
        "static thread_local int g_tls = 7;\n"
        "static const int * const g_leak = &g_tls;\n"
        "int main(void) { return *g_leak; }\n", "SC0405");

    expect_fail("pass &g_tls to _Static param",
        "static thread_local int g_tls = 7;\n"
        "static int take_static(const int * _Static p) { return *p; }\n"
        "int main(void) { return take_static(&g_tls); }\n", "SC0405");

    expect_pass("non-escaping &g_tls borrow allowed",
        "static thread_local int g_tls = 7;\n"
        "static int read_it(const int *p) { return *p; }\n"
        "int main(void) { return read_it(&g_tls) == 7 ? 0 : 1; }\n");

    /* 2e. _Atomic Backend A emission & scalar-only / no-&g_atomic restrictions */
    const char *atomic_ok_src =
        "static _Atomic int g_count = 3;\n"
        "static _Atomic bool g_flag = false;\n"
        "int main(void) {\n"
        "    g_count = 5;\n"
        "    g_flag = true;\n"
        "    return (g_count == 5 && g_flag) ? 0 : 1;\n"
        "}\n";
    CheckResult aem = run_frontend_case(atomic_ok_src, true, true);
    REQUIRE(aem.ok);
    REQUIRE(strstr(aem.emitted, "_Atomic int32_t g_count") != nullptr);
    REQUIRE(strstr(aem.emitted, "_Atomic bool g_flag") != nullptr);
    /* 2f. Backend B must fail-closed with SC0802 on _Atomic globals */
    REQUIRE(!aem.lir_ok);
    REQUIRE(strstr(aem.diag, "SC0802") != nullptr);

    /* Backend B must fail-closed with SC0802 on thread_local globals */
    CheckResult tls_lir = run_frontend_case(
        "static thread_local int g_t = 4;\n"
        "int main(void) { return g_t - 4; }\n", false, true);
    REQUIRE(tls_lir.ok);
    REQUIRE(!tls_lir.lir_ok);
    REQUIRE(strstr(tls_lir.diag, "SC0802") != nullptr);

    expect_fail("_Atomic struct rejected",
        "struct S { int x; };\n"
        "static _Atomic struct S g_s = { .x = 1 };\n"
        "int main(void) { return g_s.x; }\n", "SC0702");

    expect_fail("_Atomic Cell rejected",
        "[[sc::cell]] struct C { int x; };\n"
        "static _Atomic struct C g_c = { .x = 1 };\n"
        "int main(void) { return g_c.x; }\n", "SC0702");

    expect_fail("_Atomic array rejected",
        "static _Atomic int g_a[2] = { 1, 2 };\n"
        "int main(void) { return g_a[0u]; }\n", "SC0702");

    expect_fail("&g_atomic rejected",
        "static _Atomic int g_a = 1;\n"
        "int main(void) { int *p = &g_a; return *p; }\n", "SC0702");
}

/* -------------------------------------------------------------------------
 * Group 3: MSC-020/MSC-021 locks, main(), fn ptrs, inits, escapes, attrs
 * ------------------------------------------------------------------------- */
static void test_group3_locks_and_escapes(void) {
    /* 3a. Interprocedural requires_lock call-site enforcement */
    expect_fail("unlocked call to requires_lock callee",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g = 0;\n"
        "[[sc::requires_lock(m)]] static int inc(void) { g += 1; return g; }\n"
        "int main(void) { return inc(); }\n", "SC0703");

    expect_fail("partial multi-lock call rejected",
        "static const int m1 = 0;\n"
        "static const int m2 = 0;\n"
        "[[sc::guarded_by(m1)]] static int g1 = 0;\n"
        "[[sc::guarded_by(m2)]] static int g2 = 0;\n"
        "[[sc::requires_lock(m1)]] [[sc::requires_lock(m2)]] static int both(void) { return g1 + g2; }\n"
        "[[sc::requires_lock(m1)]] static int only_one(void) { return both(); }\n"
        "int main(void) { return 0; }\n", "SC0703");

    expect_pass("multi-lock call with matching lock set (any order)",
        "static const int m1 = 0;\n"
        "static const int m2 = 0;\n"
        "[[sc::guarded_by(m1)]] static int g1 = 1;\n"
        "[[sc::guarded_by(m2)]] static int g2 = 2;\n"
        "[[sc::requires_lock(m1)]] [[sc::requires_lock(m2)]] static int both(void);\n"
        "[[sc::requires_lock(m2)]] [[sc::requires_lock(m1)]] static int both(void) { return g1 + g2; }\n"
        "[[sc::requires_lock(m2)]] [[sc::requires_lock(m1)]] static int caller(void) { return both(); }\n"
        "int main(void) { return 0; }\n");

    /* 3b. requires_lock on main() rejected */
    expect_fail("requires_lock on main()",
        "static const int m = 0;\n"
        "[[sc::requires_lock(m)]] int main(void) { return 0; }\n", "SC0703");

    /* 3c. Prototype vs. definition lock-attribute mismatch rejected */
    expect_fail("proto omits requires_lock present on def",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g = 0;\n"
        "static int get_g(void);\n"
        "[[sc::requires_lock(m)]] static int get_g(void) { return g; }\n"
        "int main(void) { return 0; }\n", "SC0703");

    expect_fail("proto has requires_lock missing on def",
        "static const int m = 0;\n"
        "[[sc::requires_lock(m)]] static int get_z(void);\n"
        "static int get_z(void) { return 0; }\n"
        "int main(void) { return 0; }\n", "SC0703");

    /* 3d. Erasing requires_lock into a plain function pointer rejected */
    expect_fail("function pointer from requires_lock fn",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g = 0;\n"
        "[[sc::requires_lock(m)]] static int inc(void) { g += 1; return g; }\n"
        "int main(void) { int (*fp)(void) = inc; return fp(); }\n", "SC0703");

    expect_fail("address-of requires_lock fn",
        "static const int m = 0;\n"
        "[[sc::requires_lock(m)]] static int f(void) { return 0; }\n"
        "int main(void) { int (*fp)(void) = &f; return fp(); }\n", "SC0703");

    /* 3e. Global initializer accessing guarded global rejected */
    expect_fail("global init taking address of guarded global",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g_secret = 42;\n"
        "static const int * const g_leak = &g_secret;\n"
        "int main(void) { return *g_leak; }\n", "SC0703");

    /* 3f. Escaping &g_guarded or subslice via return / out-param / global store */
    expect_fail("return &g_guarded",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g = 7;\n"
        "[[sc::requires_lock(m)]] static int *bad(void) { return &g; }\n"
        "int main(void) { return 0; }\n", "SC0703");

    expect_fail("return subslice of guarded array",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g_arr[4] = { 1, 2, 3, 4 };\n"
        "[[sc::requires_lock(m)]] static const int[_Slice] bad(void) { return g_arr[0..4]; }\n"
        "int main(void) { return 0; }\n", "SC0703");

    expect_fail("escape &g_guarded via out-param",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g = 7;\n"
        "[[sc::requires_lock(m)]] static void bad(const int **out) { *out = &g; }\n"
        "int main(void) { return 0; }\n", "SC0703");

    expect_fail("escape &g_guarded via another global",
        "static const int m1 = 0;\n"
        "static const int m2 = 0;\n"
        "[[sc::guarded_by(m1)]] static int g = 7;\n"
        "[[sc::guarded_by(m2)]] static const int * _Nullable g_slot = nullptr;\n"
        "[[sc::requires_lock(m1)]] [[sc::requires_lock(m2)]] static void bad(void) { g_slot = &g; }\n"
        "int main(void) { return 0; }\n", "SC0703");

    /* 3g. Undeclared / self-referential mutex names rejected */
    expect_fail("undeclared guarded_by mutex",
        "[[sc::guarded_by(missing_mtx)]] static int g = 0;\n"
        "int main(void) { return 0; }\n", "SC0703");

    expect_fail("undeclared requires_lock mutex",
        "[[sc::requires_lock(missing_mtx)]] static int f(void) { return 0; }\n"
        "int main(void) { return 0; }\n", "SC0703");

    expect_fail("self-guarded variable",
        "[[sc::guarded_by(g_self)]] static int g_self = 0;\n"
        "int main(void) { return 0; }\n", "SC0703");

    /* 3h. Malformed and duplicate lock attributes rejected with SC0110 */
    expect_fail("guarded_by missing parens", "[[sc::guarded_by]] static int g = 0;\n", "SC0110");
    expect_fail("guarded_by empty parens", "[[sc::guarded_by()]] static int g = 0;\n", "SC0110");
    expect_fail("guarded_by non-ident", "[[sc::guarded_by(123)]] static int g = 0;\n", "SC0110");
    expect_fail("guarded_by extra tokens", "static const int m = 0; [[sc::guarded_by(m, m)]] static int g = 0;\n", "SC0110");
    expect_fail("duplicate guarded_by", "static const int m1 = 0; static const int m2 = 0; [[sc::guarded_by(m1)]] [[sc::guarded_by(m2)]] static int g = 0;\n", "SC0110");
    expect_fail("requires_lock missing parens", "[[sc::requires_lock]] static int f(void) { return 0; }\n", "SC0110");
    expect_fail("requires_lock empty parens", "[[sc::requires_lock()]] static int f(void) { return 0; }\n", "SC0110");
    expect_fail("requires_lock extra tokens", "static const int m = 0; [[sc::requires_lock(m, m)]] static int f(void) { return 0; }\n", "SC0110");
    expect_fail("duplicate requires_lock same mutex", "static const int m = 0; [[sc::requires_lock(m)]] [[sc::requires_lock(m)]] static int f(void) { return 0; }\n", "SC0110");
}

/* -------------------------------------------------------------------------
 * Group 4: stdlib/sync.h child-process trap probes + contention test
 * ------------------------------------------------------------------------- */
static void *non_owner_unlock_thread(void *arg) {
    ScMutex *m = (ScMutex *)arg;
    sc_mutex_unlock(m);
    return nullptr;
}

static int run_trap_probe(const char *probe) {
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    if (strcmp(probe, "null-init") == 0) {
        sc_mutex_init(nullptr);
        return 0;
    }
    if (strcmp(probe, "null-lock") == 0) {
        sc_mutex_lock(nullptr);
        return 0;
    }
    if (strcmp(probe, "null-trylock") == 0) {
        (void)sc_mutex_trylock(nullptr);
        return 0;
    }
    if (strcmp(probe, "null-unlock") == 0) {
        sc_mutex_unlock(nullptr);
        return 0;
    }
    if (strcmp(probe, "null-destroy") == 0) {
        sc_mutex_destroy(nullptr);
        return 0;
    }
    if (strcmp(probe, "double-unlock") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_lock(&m);
        sc_mutex_unlock(&m);
        sc_mutex_unlock(&m);
        return 0;
    }
    if (strcmp(probe, "non-owner-unlock") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_lock(&m);
        pthread_t t;
        REQUIRE(pthread_create(&t, nullptr, non_owner_unlock_thread, &m) == 0);
        REQUIRE(pthread_join(t, nullptr) == 0);
        return 0;
    }
    if (strcmp(probe, "self-relock") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_lock(&m);
        sc_mutex_lock(&m);
        return 0;
    }
    if (strcmp(probe, "use-after-destroy-lock") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_lock(&m);
        sc_mutex_unlock(&m);
        sc_mutex_destroy(&m);
        sc_mutex_lock(&m);
        return 0;
    }
    if (strcmp(probe, "use-after-destroy-trylock") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_destroy(&m);
        (void)sc_mutex_trylock(&m);
        return 0;
    }
    if (strcmp(probe, "use-after-destroy-unlock") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_destroy(&m);
        sc_mutex_unlock(&m);
        return 0;
    }
    if (strcmp(probe, "double-destroy") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_destroy(&m);
        sc_mutex_destroy(&m);
        return 0;
    }
    if (strcmp(probe, "destroy-while-locked") == 0) {
        ScMutex m = SC_MUTEX_INIT;
        sc_mutex_lock(&m);
        sc_mutex_destroy(&m);
        return 0;
    }
    return 2;
}

typedef struct ContentionState {
    ScMutex mutex;
    uint64_t counter;
    uint64_t trylock_wins;
} ContentionState;

enum { CONTENTION_THREADS = 4, CONTENTION_ITERS = 2000 };

static void *contention_worker(void *arg) {
    ContentionState *st = (ContentionState *)arg;
    for (int i = 0; i < CONTENTION_ITERS; ++i) {
        if ((i & 3) == 0 && sc_mutex_trylock(&st->mutex)) {
            st->counter += 1;
            st->trylock_wins += 1;
            sc_mutex_unlock(&st->mutex);
        } else {
            sc_mutex_lock(&st->mutex);
            st->counter += 1;
            sc_mutex_unlock(&st->mutex);
        }
    }
    return nullptr;
}

static void test_group4_sync_traps_and_contention(const char *self) {
    static const char *const probes[] = {
        "null-init",
        "null-lock",
        "null-trylock",
        "null-unlock",
        "null-destroy",
        "double-unlock",
        "non-owner-unlock",
        "self-relock",
        "use-after-destroy-lock",
        "use-after-destroy-trylock",
        "use-after-destroy-unlock",
        "double-destroy",
        "destroy-while-locked",
    };
    const int trap_status = target_trap_status(TEST_RUN_FILC);
    for (size_t i = 0; i < sizeof(probes) / sizeof(probes[0]); ++i) {
        Result r = run_command_timeout((const char *const[]){ self, "--probe", probes[i], nullptr }, 10);
        /* Fil-C traps via __builtin_trap() (SIGILL/SIGTRAP or Fil-C panic status). */
        bool trapped = (r.status == trap_status || r.status < 0);
        if (!trapped) {
            fprintf(stderr, "FAIL [thread_wf_test] sync probe '%s' did not trap (status=%d)\nerr=%s\n",
                    probes[i], r.status, r.err.data);
            free_result(r);
            exit(1);
        }
        free_result(r);
    }

    /* Multi-threaded contention on static SC_MUTEX_INIT (concurrent lazy init) */
    {
        static ContentionState static_st = { .mutex = SC_MUTEX_INIT, .counter = 0, .trylock_wins = 0 };
        pthread_t threads[CONTENTION_THREADS];
        for (int t = 0; t < CONTENTION_THREADS; ++t) {
            REQUIRE(pthread_create(&threads[t], nullptr, contention_worker, &static_st) == 0);
        }
        for (int t = 0; t < CONTENTION_THREADS; ++t) {
            REQUIRE(pthread_join(threads[t], nullptr) == 0);
        }
        REQUIRE(static_st.counter == (uint64_t)CONTENTION_THREADS * CONTENTION_ITERS);
        sc_mutex_destroy(&static_st.mutex);
    }

    /* Multi-threaded contention on dynamic sc_mutex_init */
    {
        ContentionState dyn_st = { .counter = 0, .trylock_wins = 0 };
        sc_mutex_init(&dyn_st.mutex);
        pthread_t threads[CONTENTION_THREADS];
        for (int t = 0; t < CONTENTION_THREADS; ++t) {
            REQUIRE(pthread_create(&threads[t], nullptr, contention_worker, &dyn_st) == 0);
        }
        for (int t = 0; t < CONTENTION_THREADS; ++t) {
            REQUIRE(pthread_join(threads[t], nullptr) == 0);
        }
        REQUIRE(dyn_st.counter == (uint64_t)CONTENTION_THREADS * CONTENTION_ITERS);
        sc_mutex_destroy(&dyn_st.mutex);
    }
}

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "--probe") == 0) {
        return run_trap_probe(argv[2]);
    }
    test_group1_restrict_and_aliasing();
    test_group2_sync_tls_atomic();
    test_group3_locks_and_escapes();
    test_group4_sync_traps_and_contention(argv[0]);
    puts("PASS [thread_wf_test] MSC-017 restrict/alias, MSC-019 Sync/TLS/Atomic, MSC-020/021 locks/escapes, sync.h traps & contention");
    return 0;
}
