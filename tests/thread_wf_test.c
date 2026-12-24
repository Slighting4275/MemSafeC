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
#include "driver/cbackend.h"
#include "driver/frontend.h"
#include "test_process.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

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

static void run_filc_sc_program(const char *label, const char *src) {
    ScTargetInfo target = sc_target_default();
    FILE *df = tmpfile();
    REQUIRE(df != nullptr);

    ScFrontendSource s = { .path = "<thread-wf-exec>", .text = src, .length = strlen(src) };
    ScFrontendOptions opts = {
        .sources = &s,
        .source_count = 1,
        .target = &target,
        .diagnostics = df,
    };
    ScFrontend fe = {};
    sc_frontend_init(&fe, &opts);
    ScFrontendStage stage = sc_frontend_run(&fe, SC_STAGE_CHECKED);
    if (stage != SC_STAGE_CHECKED || fe.failed || sc_diag_has_errors(&fe.diag)) {
        REQUIRE(fflush(df) == 0 && fseek(df, 0, SEEK_SET) == 0);
        char diag[4096] = {};
        size_t dn = fread(diag, 1, sizeof(diag) - 1, df);
        diag[dn] = '\0';
        fprintf(stderr, "FAIL [thread_wf_test] frontend failed for exec test %s:\n%s\n", label, diag);
        exit(1);
    }

    char out_path[256];
    char c_path[264];
    snprintf(out_path, sizeof out_path, "build/tests/sc_thread_wf_%ld_%s", (long)getpid(), label);
    snprintf(c_path, sizeof c_path, "%s.c", out_path);

    ScCBackendOptions cbo = {
        .compiler = "/opt/fil/bin/filcc",
        .output_path = out_path,
        .filc = true,
        .warnings_as_errors = true,
    };
    bool built = sc_cbackend_build(&fe, &cbo);
    sc_frontend_destroy(&fe);
    REQUIRE(fclose(df) == 0);
    if (!built) {
        fprintf(stderr, "FAIL [thread_wf_test] Fil-C build failed for %s\n", label);
        exit(1);
    }

    Result r = run_command_timeout((const char *const[]){ out_path, nullptr }, 15);
    (void)unlink(out_path);
    (void)unlink(c_path);
    if (r.status != 0) {
        fprintf(stderr, "FAIL [thread_wf_test] Fil-C execution failed for %s (status=%d)\nout=%s\nerr=%s\n",
                label, r.status, r.out.data, r.err.data);
        free_result(r);
        exit(1);
    }
    free_result(r);
}

/* -------------------------------------------------------------------------
 * Group 5: MSC-017 Wave B — Cell Copy-only, encapsulation, cell primitives,
 *          and flowck interior-mutable tag invalidation (Gap 17.6)
 * ------------------------------------------------------------------------- */
static void test_group5_cell_encapsulation_and_flow(void) {
    /* 5a. Copy-only payload invariant on [[sc::cell]] (SC0704) */
    expect_fail("cell with _Owned pointer field",
        "[[sc::cell]] struct BadOwned { int * _Owned _Nullable p; };\n"
        "int main(void) { return 0; }\n", "SC0704");

    expect_fail("cell with _Owned slice field",
        "[[sc::cell]] struct BadSlice { int s[_Slice] _Owned; };\n"
        "int main(void) { return 0; }\n", "SC0704");

    expect_fail("cell with [[sc::drop]]",
        "[[sc::cell]] [[sc::drop(drop_c)]] struct BadDrop { int v; };\n"
        "static void drop_c(struct BadDrop *c) { (void)c; }\n"
        "int main(void) { return 0; }\n", "SC0704");

    expect_fail("cell with [[sc::drop_ptr]]",
        "[[sc::cell]] [[sc::drop_ptr(drop_p)]] struct BadDropPtr { int v; };\n"
        "static void drop_p(struct BadDropPtr *c) { (void)c; }\n"
        "int main(void) { return 0; }\n", "SC0704");

    expect_fail("cell on tagged union",
        "enum K : int { K_A = 0, K_B = 1 };\n"
        "[[sc::cell]] [[sc::tagged_by(tag)]] struct BadTag {\n"
        "    enum K tag;\n"
        "    union { [[sc::when(K_A)]] int a; [[sc::when(K_B)]] int b; };\n"
        "};\n"
        "int main(void) { return 0; }\n", "SC0704");

    expect_fail("cell containing tagged union field",
        "enum K : int { K_A = 0, K_B = 1 };\n"
        "[[sc::tagged_by(tag)]] struct TU {\n"
        "    enum K tag;\n"
        "    union { [[sc::when(K_A)]] int a; [[sc::when(K_B)]] int b; };\n"
        "};\n"
        "[[sc::cell]] struct BadWrapTU { struct TU u; };\n"
        "int main(void) { return 0; }\n", "SC0704");

    expect_fail("cell containing const pointer reference",
        "[[sc::cell]] struct BadRef { const int * _Nullable p; };\n"
        "int main(void) { return 0; }\n", "SC0704");

    expect_fail("cell containing slice reference",
        "[[sc::cell]] struct BadSliceRef { const int s[_Slice]; };\n"
        "int main(void) { return 0; }\n", "SC0704");

    expect_fail("cell containing struct with reference",
        "struct RefWrap { const int * _Nullable p; };\n"
        "[[sc::cell]] struct BadNestedRef { struct RefWrap w; };\n"
        "int main(void) { return 0; }\n", "SC0704");

    expect_fail("cell containing ScMutex",
        "[[sc::cell]] struct BadMtxCell { ScMutex m; };\n"
        "int main(void) { return 0; }\n", "SC0704");

    /* 5b. Reject direct references & subslices into [[sc::cell]] storage (SC0704) */
    expect_fail("&c.field rejected",
        "[[sc::cell]] struct C { int v; };\n"
        "int main(void) { struct C c = { .v = 1 }; int *p = &c.v; return *p; }\n", "SC0704");

    expect_fail("&c->field rejected",
        "[[sc::cell]] struct C { int v; };\n"
        "static const int *bad(const struct C *c) { return &c->v; }\n"
        "int main(void) { struct C c = { .v = 1 }; return *bad(&c); }\n", "SC0704");

    expect_fail("&c.arr[0] rejected",
        "[[sc::cell]] struct C { int arr[4]; };\n"
        "int main(void) { struct C c = { .arr = { 1, 2, 3, 4 } }; int *p = &c.arr[0u]; return *p; }\n", "SC0704");

    expect_fail("&outer.c.v rejected",
        "[[sc::cell]] struct C { int v; };\n"
        "struct Outer { struct C c; int other; };\n"
        "int main(void) { struct Outer o = { .c = { .v = 1 }, .other = 2 }; int *p = &o.c.v; return *p; }\n", "SC0704");

    expect_fail("c.arr[0..2] subslice rejected",
        "[[sc::cell]] struct C { int arr[4]; };\n"
        "int main(void) { struct C c = { .arr = { 1, 2, 3, 4 } }; int s[_Slice] = c.arr[0..2]; return s[0u]; }\n", "SC0704");

    expect_fail("cp->arr[0..2] subslice rejected",
        "[[sc::cell]] struct C { int arr[4]; };\n"
        "static int bad(const struct C *cp) { const int s[_Slice] = cp->arr[0..2]; return s[0u]; }\n"
        "int main(void) { struct C c = { .arr = { 1, 2, 3, 4 } }; return bad(&c); }\n", "SC0704");

    expect_fail("c.arr pointer decay rejected",
        "[[sc::cell]] struct C { int arr[4]; };\n"
        "static int read_p(const int *p) { return *p; }\n"
        "int main(void) { struct C c = { .arr = { 1, 2, 3, 4 } }; return read_p(c.arr); }\n", "SC0704");

    /* 5c. Checked sc_cell_get / sc_cell_set / sc_cell_replace (Fil-C exec + Backend B LIR) */
    const char *cell_exec_src =
        "[[sc::cell]] struct Counter { int v; int steps; };\n"
        "struct Holder { struct Counter cell; int tag; };\n"
        "static int bump_shared(const struct Counter *c, int delta) {\n"
        "    struct Counter cur = sc_cell_get(c);\n"
        "    struct Counter next = { .v = cur.v + delta, .steps = cur.steps + 1 };\n"
        "    struct Counter prev = sc_cell_replace(c, next);\n"
        "    return prev.v;\n"
        "}\n"
        "int main(void) {\n"
        "    struct Holder h = { .cell = { .v = 10, .steps = 0 }, .tag = 99 };\n"
        "    const struct Counter *alias1 = &h.cell;\n"
        "    const struct Counter *alias2 = &h.cell;\n"
        "    int *tag_ref = &h.tag;\n"
        "    int old1 = bump_shared(alias1, 5);\n"
        "    int old2 = bump_shared(alias2, 7);\n"
        "    sc_cell_set(alias1, (struct Counter){ .v = sc_cell_get(alias2).v + *tag_ref, .steps = 3 });\n"
        "    struct Counter fin = sc_cell_get(&h.cell);\n"
        "    return (old1 == 10 && old2 == 15 && fin.v == 121 && fin.steps == 3) ? 0 : 1;\n"
        "}\n";
    run_filc_sc_program("cell_primitives", cell_exec_src);
    CheckResult cell_lir = run_frontend_case(cell_exec_src, false, true);
    REQUIRE(cell_lir.ok && cell_lir.lir_ok);

    /* Reject cell primitives on non-cell or unnarrowed nullable pointer */
    expect_fail("sc_cell_get on plain struct",
        "struct Plain { int v; };\n"
        "int main(void) { struct Plain p = { .v = 1 }; return sc_cell_get(&p).v; }\n", "SC0704");

    expect_fail("sc_cell_set wrong arity",
        "[[sc::cell]] struct C { int v; };\n"
        "int main(void) { struct C c = { .v = 1 }; sc_cell_set(&c); return 0; }\n", "SC0704");

    expect_fail("sc_cell_get on unnarrowed _Nullable cell ptr",
        "[[sc::cell]] struct C { int v; };\n"
        "static int bad(const struct C * _Nullable p) { return sc_cell_get(p).v; }\n"
        "int main(void) { return bad(nullptr); }\n", "SC0505");

    /* 5d. Gap 17.6: flowck interior-mutable tag invalidation across calls */
    expect_fail("flowck invalidates const ptr tag when pointee contains [[sc::cell]]",
        "enum Tag : int { T_INT = 0, T_CELL = 1 };\n"
        "[[sc::cell]] struct IntCell { int v; };\n"
        "[[sc::tagged_by(tag)]] struct MaybeCell {\n"
        "    enum Tag tag;\n"
        "    union { [[sc::when(T_INT)]] int n; [[sc::when(T_CELL)]] struct IntCell c; };\n"
        "};\n"
        "static void opaque_call(const struct MaybeCell *p) { (void)p; }\n"
        "static int bad(const struct MaybeCell *p) {\n"
        "    if (p->tag == T_CELL) {\n"
        "        opaque_call(p);\n"
        "        return p->c.v;\n"
        "    }\n"
        "    return 0;\n"
        "}\n"
        "int main(void) { return 0; }\n", "SC0504");

    expect_pass("flowck preserves const ptr tag for plain non-interior-mutable tagged union",
        "enum Tag : int { T_A = 0, T_B = 1 };\n"
        "[[sc::tagged_by(tag)]] struct PlainTU {\n"
        "    enum Tag tag;\n"
        "    union { [[sc::when(T_A)]] int a; [[sc::when(T_B)]] int b; };\n"
        "};\n"
        "static void opaque_call(const struct PlainTU *p) { (void)p; }\n"
        "static int ok(const struct PlainTU *p) {\n"
        "    if (p->tag == T_A) {\n"
        "        opaque_call(p);\n"
        "        return p->a;\n"
        "    }\n"
        "    return 0;\n"
        "}\n"
        "int main(void) { struct PlainTU u = { .tag = T_A, .a = 5 }; return ok(&u) == 5 ? 0 : 1; }\n");

    expect_pass("flowck accepts re-narrowed const ptr tag after call on interior-mutable tagged union",
        "enum Tag : int { T_INT = 0, T_CELL = 1 };\n"
        "[[sc::cell]] struct IntCell { int v; };\n"
        "[[sc::tagged_by(tag)]] struct MaybeCell {\n"
        "    enum Tag tag;\n"
        "    union { [[sc::when(T_INT)]] int n; [[sc::when(T_CELL)]] struct IntCell c; };\n"
        "};\n"
        "static void opaque_call(const struct MaybeCell *p) { (void)p; }\n"
        "static int ok(const struct MaybeCell *p) {\n"
        "    if (p->tag == T_CELL) {\n"
        "        opaque_call(p);\n"
        "        if (p->tag == T_CELL) return p->c.v;\n"
        "    }\n"
        "    return 0;\n"
        "}\n"
        "int main(void) { return 0; }\n");
}

/* -------------------------------------------------------------------------
 * Group 6: MSC-019 Wave B — Structural Send (SC0701) & Core 5 Parity
 * ------------------------------------------------------------------------- */
static void test_group6_send_matrix(void) {
    /* Core 5 positive controls: WORD, CELL_WORD, MUTEX_CELL, SHARED_WORD, EXCLUSIVE_WORD */
    expect_pass("Send positive matrix: primitives, _BitInt, enum, Cell by value, const int *, int *, Cell *, owned",
        "enum E : int { E_ONE = 1 };\n"
        "[[sc::cell]] struct IntCell { int v; };\n"
        "struct SendNode { int v; const struct SendNode * _Nullable next; };\n"
        "struct CellList { struct IntCell c; struct CellList * _Nullable next; };\n"
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_word = 1;\n"
        "[[sc::guarded_by(g_mtx)]] static _BitInt(24) g_bi = 2;\n"
        "[[sc::guarded_by(g_mtx)]] static enum E g_en = E_ONE;\n"
        "[[sc::guarded_by(g_mtx)]] static struct IntCell g_cell = { .v = 3 };\n"
        "[[sc::guarded_by(g_mtx)]] static const int * _Nullable g_shared_word = nullptr;\n"
        "[[sc::guarded_by(g_mtx)]] static int * _Nullable g_excl_word = nullptr;\n"
        "[[sc::guarded_by(g_mtx)]] static int * _Owned _Nullable g_owned_word = nullptr;\n"
        "[[sc::guarded_by(g_mtx)]] static struct IntCell * _Nullable g_excl_cell = nullptr;\n"
        "[[sc::guarded_by(g_mtx)]] static struct SendNode g_rec_ok = { .v = 1, .next = nullptr };\n"
        "[[sc::guarded_by(g_mtx)]] static struct CellList g_rec_cell_excl = { .c = { .v = 2 }, .next = nullptr };\n"
        "int main(void) { return 0; }\n");

    /* Gap 19.1: non-Send types inside [[sc::guarded_by]] -> SC0701 */
    expect_fail("guarded_by const Cell * rejected (SC0701, Core 5 SHARED_CELL)",
        "[[sc::cell]] struct IntCell { int v; };\n"
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static const struct IntCell * _Nullable g_p = nullptr;\n"
        "int main(void) { return 0; }\n", "SC0701");

    expect_fail("guarded_by struct holding const Cell * rejected (SC0701)",
        "[[sc::cell]] struct IntCell { int v; };\n"
        "struct Wrap { const struct IntCell * _Nullable p; };\n"
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static struct Wrap g_w = { .p = nullptr };\n"
        "int main(void) { return 0; }\n", "SC0701");

    expect_fail("guarded_by void * rejected (SC0701)",
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static void * _Nullable g_vp = nullptr;\n"
        "int main(void) { return 0; }\n", "SC0701");

    expect_fail("guarded_by const void * rejected (SC0701)",
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static const void * _Nullable g_cvp = nullptr;\n"
        "int main(void) { return 0; }\n", "SC0701");

    expect_fail("guarded_by const Cell[_Slice] rejected (SC0701)",
        "[[sc::cell]] struct IntCell { int v; };\n"
        "struct SliceWrap { const struct IntCell s[_Slice]; };\n"
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static struct SliceWrap * _Nullable g_sw = nullptr;\n"
        "int main(void) { return 0; }\n", "SC0701");

    expect_fail("guarded_by tagged union with non-Send variant rejected (SC0701)",
        "enum K : int { K_INT = 0, K_BAD = 1 };\n"
        "[[sc::cell]] struct IntCell { int v; };\n"
        "[[sc::tagged_by(tag)]] struct BadTU {\n"
        "    enum K tag;\n"
        "    union { [[sc::when(K_INT)]] int n; [[sc::when(K_BAD)]] const struct IntCell * _Nullable p; };\n"
        "};\n"
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static struct BadTU g_tu = { .tag = K_INT, .n = 1 };\n"
        "int main(void) { return 0; }\n", "SC0701");

    expect_fail("guarded_by recursive struct with Cell + const self-ptr rejected (SC0701)",
        "[[sc::cell]] struct IntCell { int v; };\n"
        "struct BadRec { struct IntCell c; const struct BadRec * _Nullable self; };\n"
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static struct BadRec g_r = { .c = { .v = 1 }, .self = nullptr };\n"
        "int main(void) { return 0; }\n", "SC0701");

    expect_fail("guarded_by ScLockGuard pointer rejected (SC0701)",
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static ScLockGuard * _Nullable g_gp = nullptr;\n"
        "int main(void) { return 0; }\n", "SC0701");

    expect_fail("guarded_by opaque forward struct pointer rejected (SC0701)",
        "struct Opaque;\n"
        "static ScMutex mtx = {};\n"
        "[[sc::guarded_by(mtx)]] static struct Opaque * _Nullable g_op = nullptr;\n"
        "int main(void) { return 0; }\n", "SC0701");
}

/* -------------------------------------------------------------------------
 * Group 7: MSC-020/MSC-021 Wave B — CFG Must-Hold Lock-Guard Dataflow,
 *          Loan Binding, Fil-C Execution & Backend B Fail-Closed SC0802
 * ------------------------------------------------------------------------- */
static void test_group7_cfg_lock_guards(void) {
    /* 7a. Valid RAII + defer lock acquisition calling [[sc::requires_lock]] from main() -> Fil-C exec */
    const char *valid_lock_exec_src =
        "[[sc::cell]] struct IntCell { int v; };\n"
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_counter = 0;\n"
        "[[sc::guarded_by(g_mtx)]] static struct IntCell g_cell = { .v = 10 };\n"
        "[[sc::requires_lock(g_mtx)]] static int bump_both(int delta) {\n"
        "    g_counter += delta;\n"
        "    struct IntCell cur = sc_cell_get(&g_cell);\n"
        "    sc_cell_set(&g_cell, (struct IntCell){ .v = cur.v + delta });\n"
        "    return g_counter;\n"
        "}\n"
        "int main(void) {\n"
        "    int v1 = 0;\n"
        "    {\n"
        "        ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "        v1 = bump_both(5);\n"
        "        const int *p = &g_counter;\n"
        "        if (*p != 5) return 2;\n"
        "    }\n"
        "    {\n"
        "        sc_mutex_lock(&g_mtx);\n"
        "        defer { sc_mutex_unlock(&g_mtx); }\n"
        "        defer { g_counter += 2; }\n"
        "        (void)bump_both(3);\n"
        "    }\n"
        "    int v2 = 0;\n"
        "    int cv = 0;\n"
        "    {\n"
        "        ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "        ScLockGuard g2 = g;\n"
        "        v2 = g_counter;\n"
        "        cv = sc_cell_get(&g_cell).v;\n"
        "        sc_lock_unlock(g2);\n"
        "    }\n"
        "    return (v1 == 5 && v2 == 10 && cv == 18) ? 0 : 1;\n"
        "}\n";
    run_filc_sc_program("raii_and_defer_locks", valid_lock_exec_src);

    /* Backend B must fail cleanly with SC0802 (never silently drop locks) */
    CheckResult lock_lir = run_frontend_case(valid_lock_exec_src, false, true);
    REQUIRE(lock_lir.ok);
    REQUIRE(!lock_lir.lir_ok);
    REQUIRE(strstr(lock_lir.diag, "SC0802") != nullptr);

    /* 7b. Access after guard move into helper */
    expect_fail("access after guard move to helper",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "static void consume_guard(ScLockGuard g) { (void)g; }\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    consume_guard(g);\n"
        "    g_val += 1;\n"
        "    return 0;\n"
        "}\n", "SC0703");

    /* 7c. Access after guard move into nested block that drops */
    expect_fail("access after guard move into inner block",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    { ScLockGuard g2 = g; }\n"
        "    g_val += 1;\n"
        "    return 0;\n"
        "}\n", "SC0703");

    /* 7d. Access after early sc_lock_unlock / sc_lock_release / RAII block exit */
    expect_fail("access after sc_lock_unlock(g)",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    sc_lock_unlock(g);\n"
        "    g_val += 1;\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_fail("access after sc_lock_release(&g)",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    sc_lock_release(&g);\n"
        "    g_val += 1;\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_fail("access after RAII guard block exit",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "int main(void) {\n"
        "    { ScLockGuard g = sc_lock_acquire(&g_mtx); g_val += 1; }\n"
        "    return g_val;\n"
        "}\n", "SC0703");

    /* 7e. CFG intersection at if/else and switch joins */
    expect_fail("lock acquired on only one if branch",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "static int bad(bool cond) {\n"
        "    if (cond) { sc_mutex_lock(&g_mtx); }\n"
        "    int x = g_val;\n"
        "    if (cond) { sc_mutex_unlock(&g_mtx); }\n"
        "    return x;\n"
        "}\n"
        "int main(void) { return bad(true); }\n", "SC0703");

    expect_fail("guard unlocked on only one if branch",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "static int bad(bool cond) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    if (cond) { sc_lock_unlock(g); }\n"
        "    return g_val;\n"
        "}\n"
        "int main(void) { return bad(false); }\n", "SC0703");

    expect_fail("lock acquired on only one switch case",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "static int bad(int k) {\n"
        "    switch (k) {\n"
        "        case 0: sc_mutex_lock(&g_mtx); break;\n"
        "        default: break;\n"
        "    }\n"
        "    return g_val;\n"
        "}\n"
        "int main(void) { return bad(0); }\n", "SC0703");

    /* 7f. Lock released inside loop body (loop-header intersection!) */
    expect_fail("lock released inside while loop body",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "int main(void) {\n"
        "    sc_mutex_lock(&g_mtx);\n"
        "    int i = 0;\n"
        "    while (i < 2) {\n"
        "        g_val += 1;\n"
        "        sc_mutex_unlock(&g_mtx);\n"
        "        i += 1;\n"
        "    }\n"
        "    return 0;\n"
        "}\n", "SC0703");

    /* 7g. defer LIFO ordering accessing guarded data AFTER unlock */
    expect_fail("defer LIFO runs guarded access after unlock",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "int main(void) {\n"
        "    sc_mutex_lock(&g_mtx);\n"
        "    defer { g_val += 1; }\n"
        "    defer { sc_mutex_unlock(&g_mtx); }\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_fail("defer accesses guarded data after early sc_lock_unlock(g)",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    defer { g_val += 1; }\n"
        "    sc_lock_unlock(g);\n"
        "    return 0;\n"
        "}\n", "SC0703");

    /* 7h. goto bypassing lock acquisition */
    expect_fail("goto bypassing sc_mutex_lock",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "static int bad(bool skip) {\n"
        "    if (skip) goto after_lock;\n"
        "    sc_mutex_lock(&g_mtx);\n"
        "after_lock:\n"
        "    return g_val;\n"
        "}\n"
        "int main(void) { return bad(true); }\n", "SC0703");

    /* 7i. Guarded-loan binding: borrowed pointer/subslice used after guard release */
    expect_fail("borrowed pointer to guarded data used after guard block exit",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 42;\n"
        "int main(void) {\n"
        "    const int * _Nullable p = nullptr;\n"
        "    {\n"
        "        ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "        p = &g_val;\n"
        "    }\n"
        "    if (p != nullptr) return *p;\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_fail("borrowed pointer to guarded data used after unlock + relock",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 42;\n"
        "int main(void) {\n"
        "    const int * _Nullable p = nullptr;\n"
        "    {\n"
        "        ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "        p = &g_val;\n"
        "    }\n"
        "    {\n"
        "        ScLockGuard g2 = sc_lock_acquire(&g_mtx);\n"
        "        if (p != nullptr) return *p;\n"
        "    }\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_fail("borrowed subslice of guarded array used after early unlock",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_arr[4] = { 1, 2, 3, 4 };\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    const int s[_Slice] = g_arr[0..4];\n"
        "    sc_lock_unlock(g);\n"
        "    return s[0u];\n"
        "}\n", "SC0703");

    /* 7j. Self-relock, leaked imperative lock, and forged guard rejected */
    expect_fail("self-relock deadlock rejected",
        "static ScMutex g_mtx = {};\n"
        "int main(void) {\n"
        "    ScLockGuard g1 = sc_lock_acquire(&g_mtx);\n"
        "    ScLockGuard g2 = sc_lock_acquire(&g_mtx);\n"
        "    (void)g1; (void)g2;\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_fail("leaked imperative lock on return rejected",
        "static ScMutex g_mtx = {};\n"
        "int main(void) {\n"
        "    sc_mutex_lock(&g_mtx);\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_fail("forged ScLockGuard brace initializer rejected",
        "int main(void) {\n"
        "    ScLockGuard g = {};\n"
        "    (void)g;\n"
        "    return 0;\n"
        "}\n", "SC0703");
}

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "--probe") == 0) {
        return run_trap_probe(argv[2]);
    }
    test_group1_restrict_and_aliasing();
    test_group2_sync_tls_atomic();
    test_group3_locks_and_escapes();
    test_group4_sync_traps_and_contention(argv[0]);
    test_group5_cell_encapsulation_and_flow();
    test_group6_send_matrix();
    test_group7_cfg_lock_guards();
    puts("PASS [thread_wf_test] MSC-017 restrict/alias, MSC-019 Sync/TLS/Atomic, MSC-020/021 locks/escapes, sync.h traps & contention");
    puts("PASS [thread_wf_test] Wave B: MSC-017 Cell/flowck, MSC-019 Send/Core5, MSC-020/021 CFG lock-guards/loans & Fil-C exec");
    return 0;
}
