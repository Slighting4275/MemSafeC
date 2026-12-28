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
#include "test_check.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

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
    Checked em = check_program((CheckInput){ .name = "restrict.sc", .text = matrix_src, .want_c = true });
    REQUIRE(em.ok);
    REQUIRE(line_has(find_line_containing(em.c_source.data, "fn_plain("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.c_source.data, "fn_cell("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.c_source.data, "fn_nested_cell("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.c_source.data, "fn_ptr_cell("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.c_source.data, "fn_void("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.c_source.data, "fn_has_void("), "restrict"));
    REQUIRE(!line_has(find_line_containing(em.c_source.data, "fn_has_cvoid("), "restrict"));
    free_checked(em);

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

    /* A local of a `switch` ends with it: the write after it is to the global. */
    expect_fail("global write after a switch with a local of the same name",
        "static thread_local int g = 0;\n"
        "static void w(int n) {\n"
        "    switch (n) { case 0: int g = 1; (void)g; break; default: break; }\n"
        "    g = 9;\n"
        "}\n"
        "static int f(void) { int *p = &g; *p = 1; w(0); return *p; }\n"
        "int main(void) { return f(); }\n", "SC0401");

    /* A call through a pointer may reach every function whose address is
     * taken, wherever the pointer is kept. */
    expect_fail("global borrow passed through a function pointer in a global",
        "static thread_local int g = 0;\n"
        "static void clobber(int *p) { *p = 1; g = 9; }\n"
        "static thread_local void (*tf)(int *) = clobber;\n"
        "int main(void) { tf(&g); return 0; }\n", "SC0401");

    expect_fail("global borrow passed to a callee that calls a global function pointer",
        "static thread_local int g = 0;\n"
        "static void clobber(void) { g = 9; }\n"
        "static thread_local void (*tf)(void) = clobber;\n"
        "static void via(int *p) { *p = 1; tf(); }\n"
        "int main(void) { via(&g); return 0; }\n", "SC0401");

    expect_fail("one of two global borrows passed beside a callback",
        "static thread_local int g = 0;\n"
        "static thread_local int h = 0;\n"
        "static void clobber(void) { g = 9; }\n"
        "static void via(int *p, void (*cb)(void)) { *p = 1; cb(); }\n"
        "int main(int argc, char **argv) { (void)argv; int *p = argc > 1 ? &g : &h; via(p, clobber); return 0; }\n",
        "SC0401");

    expect_fail("live global borrow across a call of a parameter",
        "static thread_local int g = 0;\n"
        "static void clobber(void) { g = 9; }\n"
        "static int f(void (*cb)(void)) { int *p = &g; *p = 1; cb(); return *p; }\n"
        "int main(void) { return f(clobber); }\n", "SC0401");

    expect_fail("live global borrow across a call of a global function pointer",
        "static thread_local int g = 0;\n"
        "static void clobber(void) { g = 9; }\n"
        "static thread_local void (*tf)(void) = clobber;\n"
        "static int f(void) { int *p = &g; *p = 1; tf(); return *p; }\n"
        "int main(void) { return f(); }\n", "SC0401");

    expect_fail("live global borrow across a callee that calls its parameter",
        "static thread_local int g = 0;\n"
        "static void clobber(void) { g = 9; }\n"
        "static void via(void (*cb)(void)) { cb(); }\n"
        "static int f(void) { int *p = &g; *p = 1; via(clobber); return *p; }\n"
        "int main(void) { return f(); }\n", "SC0401");

    expect_pass("function pointers that cannot reach the borrowed global",
        "static thread_local int g = 0;\n"
        "static thread_local int h = 0;\n"
        "static void other(int *p) { *p = 1; h = 9; }\n"
        "static thread_local void (*tf)(int *) = other;\n"
        "static int f(void) { int *p = &g; *p = 1; tf(&g); return g; }\n"
        "static int k(int *q) { int *p = &g; *p = 1; tf(q); return *p; }\n"
        "int main(void) { int x = 0; return f() + k(&x); }\n");

    /* The compiler calls destructors: at the end of a scope, for a value that
     * is replaced, and for one that nothing takes. */
#define DROPS_WRITE_G \
        "static thread_local int g = 0;\n" \
        "[[sc::drop(rdrop)]] struct R { int v; };\n" \
        "struct O { struct R r; int n; };\n" \
        "static void rdrop(struct R *r) { g = 9 + r->v; }\n" \
        "static struct R mk(void) { return (struct R){ .v = 1 }; }\n"
    static const struct { const char *label, *body; } DROPS[] = {
        { "end of a block", "int *p = &g; *p = 1; { struct R r = mk(); (void)r.v; } return *p;" },
        { "field of a record", "int *p = &g; *p = 1; { struct O o = { .r = mk(), .n = 1 }; (void)o.n; } return *p;" },
        { "break out of a loop", "int *p = &g; *p = 1; while (true) { struct R r = mk(); if (r.v == 1) break; } return *p;" },
        { "replaced value", "struct R r = mk(); int *p = &g; *p = 1; r = mk(); return *p + r.v;" },
        { "unused result", "int *p = &g; *p = 1; mk(); return *p;" },
        { "temporary in a condition", "int *p = &g; *p = 1; if (mk().v == 1) return *p; return 0;" },
        { "temporary in an initializer", "int *p = &g; *p = 1; int v = mk().v; return *p + v;" },
    };
    for (size_t i = 0; i < sizeof DROPS / sizeof DROPS[0]; ++i) {
        char label[96], source[1024];
        snprintf(label, sizeof label, "live global borrow across a drop: %s", DROPS[i].label);
        snprintf(source, sizeof source, DROPS_WRITE_G "static int f(void) { %s }\nint main(void) { return f(); }\n", DROPS[i].body);
        expect_fail(label, source, "SC0401");
    }
    expect_fail("global borrow passed to a function that drops a local",
        DROPS_WRITE_G
        "static int f(int *p) { *p = 1; { struct R r = mk(); (void)r.v; } return *p; }\n"
        "int main(void) { return f(&g); }\n", "SC0401");
    expect_fail("global borrow passed to a function that drops its parameter",
        DROPS_WRITE_G
        "static int f(int *p, struct R r) { return *p + r.v; }\n"
        "int main(void) { return f(&g, mk()); }\n", "SC0401");

    expect_pass("drops that a global borrow does not live across",
        DROPS_WRITE_G
        "static thread_local int h = 0;\n"
        "static int leaves(int n) { int *p = &g; *p = 1; if (n > 0) { struct R r = mk(); return r.v; } return *p; }\n"
        "static int before(void) { { struct R r = mk(); (void)r.v; } int *p = &g; *p = 1; return *p; }\n"
        "static int after(void) { struct R r = mk(); int *p = &g; *p = 1; return *p + r.v; }\n"
        "static int other(void) { int *p = &h; *p = 1; { struct R r = mk(); (void)r.v; } return *p; }\n"
        "int main(void) { return leaves(0) + before() + after() + other() - 5; }\n");

    expect_fail("destructor that requires a lock",
        "static const int m = 0;\n"
        "[[sc::guarded_by(m)]] static int g = 0;\n"
        "[[sc::drop(rdrop)]] struct R { int v; };\n"
        "[[sc::requires_lock(m)]] static void rdrop(struct R *r) { g = r->v; }\n"
        "int main(void) { struct R r = { .v = 1 }; return r.v - 1; }\n", "SC0703");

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

    /* Positive Sync controls including _BitInt */
    expect_pass("Sync const globals: int, _BitInt, const ptr",
        "static const int g_i = 42;\n"
        "static const _BitInt(24) g_bi = 7;\n"
        "static const int * const g_cp = &g_i;\n"
        "int main(void) { return (*g_cp == 42 && g_bi == 7) ? 0 : 1; }\n");

    /* A const slice is Sync too, but no backend can make one with static storage. */
    expect_fail("const slice global",
        "static const int g_arr[2] = { 1, 2 };\n"
        "static const int g_cs[_Slice] = g_arr[0..2];\n"
        "int main(void) { return g_cs[1u] == 2 ? 0 : 1; }\n", "SC0214");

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
    Checked aem = check_program((CheckInput){ .name = "atomic.sc", .text = atomic_ok_src, .want_c = true });
    REQUIRE(aem.ok);
    REQUIRE(strstr(aem.c_source.data, "_Atomic int32_t g_count") != nullptr);
    REQUIRE(strstr(aem.c_source.data, "_Atomic bool g_flag") != nullptr);
    free_checked(aem);
    /* 2f. Backend B must fail-closed with SC0802 on _Atomic globals */
    expect_no_native("_Atomic globals", atomic_ok_src, "SC0802");

    /* Backend B must fail-closed with SC0802 on thread_local globals */
    expect_no_native("thread_local global",
        "static thread_local int g_t = 4;\n"
        "int main(void) { return g_t - 4; }\n", "SC0802");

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
    if (strcmp(probe, "thread-join-empty") == 0) {
        ScJoinHandle h = SC_JOIN_HANDLE_EMPTY;
        (void)sc_thread_join(h);
        return 0;
    }
    if (strcmp(probe, "thread-drop-null") == 0) {
        sc_thread_drop_handle(nullptr);
        return 0;
    }
    if (strcmp(probe, "thread-spawn-null-entry") == 0) {
        (void)sc_thread_spawn_raw(nullptr, nullptr);
        return 0;
    }
    if (strcmp(probe, "scope-drop-null") == 0) {
        sc_thread_scope_drop(nullptr);
        return 0;
    }
    if (strcmp(probe, "scope-spawn-null") == 0) {
        sc_thread_scope_spawn_raw(nullptr, nullptr, nullptr);
        return 0;
    }
    return 2;
}

static int64_t thread_probe_noop(void *p) {
    (void)p;
    return 123;
}

static int run_thread_trap_probe(const char *probe) {
    if (strcmp(probe, "thread-double-join") == 0) {
        ScJoinHandle h = sc_thread_spawn_raw(thread_probe_noop, nullptr);
        sc_thread_drop_handle(&h);
        (void)sc_thread_join(h);
        return 0;
    }
    if (strcmp(probe, "thread-double-join-copy") == 0) {
        ScJoinHandle h1 = sc_thread_spawn_raw(thread_probe_noop, nullptr);
        ScJoinHandle h2 = h1;
        (void)sc_thread_join(h1);
        (void)sc_thread_join(h2);
        return 0;
    }
    if (strcmp(probe, "scope-spawn-closed") == 0) {
        ScThreadScope s = sc_thread_scope();
        sc_thread_scope_drop(&s);
        sc_thread_scope_spawn_raw(&s, thread_probe_noop, nullptr);
        return 0;
    }
    return run_trap_probe(probe);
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

/* For programs native code refuses: builds with filcc and runs, expecting status 0. */
static void expect_filcc_runs(const char *compiler, const TestDir *dir, const char *label, const char *src) {
    TestPath source = test_path(dir, "exec.sc"), program = test_path(dir, "exec");
    write_file(source.text, src);
    compile_program(compiler, program.text, (const char *const[]){ "--backend=filcc", source.text, nullptr });
    Result r = run_command_timeout((const char *const[]){ program.text, nullptr }, 15);
    if (r.status != 0) {
        fprintf(stderr, "FAIL [thread_wf_test] Fil-C execution failed for %s (status=%d)\nout=%s\nerr=%s\n",
                label, r.status, r.out.data, r.err.data);
        exit(1);
    }
    free_result(r);
}

/* -------------------------------------------------------------------------
 * Group 5: MSC-017 Wave B — Cell Copy-only, encapsulation, cell primitives,
 *          and flowck interior-mutable tag invalidation (Gap 17.6)
 * ------------------------------------------------------------------------- */
static void test_group5_cell_encapsulation_and_flow(const char *compiler, const TestDir *dir) {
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
    expect_output(compiler, dir, "cell_primitives", cell_exec_src, "");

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
static void test_group7_cfg_lock_guards(const char *compiler, const TestDir *dir) {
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
    expect_filcc_runs(compiler, dir, "raii_and_defer_locks", valid_lock_exec_src);

    /* Backend B must fail cleanly with SC0802 (never silently drop locks) */
    expect_no_native("locks", valid_lock_exec_src, "SC0802");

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

    /* 7h'. A function of the program that has a lock built-in's name is not that built-in. */
    expect_fail("the program's own sc_mutex_lock takes no lock",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "static void sc_mutex_lock(ScMutex *p) { (void)p; }\n"
        "static void sc_mutex_unlock(ScMutex *p) { (void)p; }\n"
        "int main(void) {\n"
        "    sc_mutex_lock(&g_mtx);\n"
        "    g_val += 1;\n"
        "    sc_mutex_unlock(&g_mtx);\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_pass("the program's own sc_mutex_unlock releases no lock",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "static void sc_mutex_unlock(ScMutex *p) { (void)p; }\n"
        "int main(void) {\n"
        "    ScLockGuard held = sc_lock_acquire(&g_mtx);\n"
        "    sc_mutex_unlock(&g_mtx);\n"
        "    g_val += 1;\n"
        "    sc_lock_unlock(held);\n"
        "    return 0;\n"
        "}\n");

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

/* -------------------------------------------------------------------------
 * Group 8: MSC-019 Wave C — Checked Thread Spawning (`sc_thread_spawn`),
 *          RAII `ScJoinHandle`, Lexical `ScThreadScope`, and Trap Probes
 * ------------------------------------------------------------------------- */
static void test_group8_thread_spawn_and_scope(const char *self, const char *compiler, const TestDir *dir) {
    /* 8a. Fil-C compile-and-run: detached sc_thread_spawn with Copy + _Owned
     *     payloads, ScMutex + [[sc::guarded_by]] + ScLockGuard synchronization,
     *     explicit sc_thread_join return values, and RAII auto-join on drop. */
    const char *spawn_exec_src =
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int64_t g_sum = 0;\n"
        "[[sc::guarded_by(g_mtx)]] static int64_t g_drops = 0;\n"
        "[[sc::guarded_by(g_mtx)]] static int64_t g_drop_count = 0;\n"
        "[[sc::drop(drop_work)]] struct OwnedWork { int64_t val; int64_t mult; };\n"
        "static void drop_work(struct OwnedWork *w) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    g_drops += w->val;\n"
        "    g_drop_count += 1;\n"
        "}\n"
        "static int64_t copy_worker(int64_t x) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    g_sum += x;\n"
        "    return x * 2;\n"
        "}\n"
        "static int64_t owned_worker(struct OwnedWork w) {\n"
        "    int64_t v = w.val * w.mult;\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    g_sum += v;\n"
        "    return v;\n"
        "}\n"
        "static void auto_join_worker(int64_t delta) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    g_sum += delta;\n"
        "}\n"
        "static ScJoinHandle spawn_helper(int64_t x) {\n"
        "    return sc_thread_spawn(copy_worker, x);\n"
        "}\n"
        "static int64_t maybe_spawn_owned(bool send_it, int64_t val) {\n"
        "    struct OwnedWork cw = { .val = val, .mult = 2 };\n"
        "    int64_t res = 0;\n"
        "    if (send_it) {\n"
        "        ScJoinHandle hc = sc_thread_spawn(owned_worker, cw);\n"
        "        res = sc_thread_join(hc);\n"
        "    }\n"
        "    return res;\n"
        "}\n"
        "int main(void) {\n"
        "    ScJoinHandle h1 = spawn_helper(10);\n"
        "    struct OwnedWork w = { .val = 7, .mult = 3 };\n"
        "    ScJoinHandle h2 = sc_thread_spawn(owned_worker, w);\n"
        "    int64_t r1 = sc_thread_join(h1);\n"
        "    int64_t r2 = sc_thread_join(h2);\n"
        "    int64_t r3 = maybe_spawn_owned(true, 13);\n"
        "    int64_t r4 = maybe_spawn_owned(false, 19);\n"
        "    {\n"
        "        ScJoinHandle h3 = sc_thread_spawn(auto_join_worker, 100);\n"
        "        ScJoinHandle h4 = h3;\n"
        "        (void)h4;\n"
        "    }\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    int64_t total = g_sum;\n"
        "    int64_t drops = g_drops;\n"
        "    int64_t drop_count = g_drop_count;\n"
        "    sc_lock_unlock(g);\n"
        "    return (r1 == 20 && r2 == 21 && r3 == 26 && r4 == 0 && total == 157 && drops == 39 && drop_count == 3) ? 0 : 1;\n"
        "}\n";
    Checked spawn_em = check_program((CheckInput){ .name = "spawn.sc", .text = spawn_exec_src, .want_c = true });
    REQUIRE(spawn_em.ok);
    REQUIRE(strstr(spawn_em.c_source.data, "free(_sc_box);") != nullptr);
    const char *worker_body = strstr(spawn_em.c_source.data, "owned_worker(");
    const char *main_body = strstr(spawn_em.c_source.data, "int32_t main(void)");
    REQUIRE(worker_body != nullptr && main_body != nullptr && strstr(worker_body, "drop_work(&w);") < main_body);
    REQUIRE(strstr(spawn_em.c_source.data, "_sc_live_cw = false") != nullptr);
    free_checked(spawn_em);
    expect_filcc_runs(compiler, dir, "thread_spawn_owned_and_autojoin", spawn_exec_src);

    /* 8b. Fil-C compile-and-run: lexical ScThreadScope concurrently reading
     *     shared Sync stack data and mutating disjoint stack slices + outer arena. */
    const char *scope_exec_src =
        "static ScMutex g_smtx = {};\n"
        "[[sc::guarded_by(g_smtx)]] static int64_t g_read_sum = 0;\n"
        "struct DisjointWork {\n"
        "    int left[4];\n"
        "    int right[4];\n"
        "};\n"
        "static void reader_worker(const int *cfg) {\n"
        "    int v = *cfg;\n"
        "    ScLockGuard g = sc_lock_acquire(&g_smtx);\n"
        "    g_read_sum += (int64_t)v;\n"
        "}\n"
        "static void scale_slice(int s[_Slice]) {\n"
        "    for (size_t i = 0; i < s.len; ++i) {\n"
        "        s[i] = s[i] * 3;\n"
        "    }\n"
        "}\n"
        "static void bump_arena_int(int *p) {\n"
        "    *p += 50;\n"
        "}\n"
        "int main(void) {\n"
        "    int shared_cfg = 11;\n"
        "    struct DisjointWork w = { .left = { 1, 2, 3, 4 }, .right = { 5, 6, 7, 8 } };\n"
        "    arena Scratch {\n"
        "        int *ap = arena_alloc(Scratch, int);\n"
        "        *ap = 5;\n"
        "        {\n"
        "            ScThreadScope scope = sc_thread_scope();\n"
        "            sc_thread_scope_spawn(&scope, reader_worker, &shared_cfg);\n"
        "            sc_thread_scope_spawn(&scope, reader_worker, &shared_cfg);\n"
        "            sc_thread_scope_spawn(&scope, scale_slice, w.left[0..4]);\n"
        "            sc_thread_scope_spawn(&scope, scale_slice, w.right[0..4]);\n"
        "            sc_thread_scope_spawn(&scope, bump_arena_int, ap);\n"
        "        }\n"
        "        if (*ap != 55) return 2;\n"
        "    }\n"
        "    int sum = 0;\n"
        "    for (size_t i = 0; i < 4; ++i) sum += w.left[i] + w.right[i];\n"
        "    ScLockGuard g = sc_lock_acquire(&g_smtx);\n"
        "    int64_t rsum = g_read_sum;\n"
        "    sc_lock_unlock(g);\n"
        "    return (sum == 108 && rsum == 22) ? 0 : 1;\n"
        "}\n";
    expect_filcc_runs(compiler, dir, "thread_scope_shared_and_disjoint", scope_exec_src);

    /* 8c. Positive control: 'static globals (&g_const, &g_mtx) allowed in sc_thread_spawn */
    expect_pass("sc_thread_spawn allows 'static const global and ScMutex pointers",
        "static const int g_cfg = 9;\n"
        "static ScMutex g_mtx = {};\n"
        "struct StaticArgs { const int *cfg; ScMutex *mtx; };\n"
        "static int64_t worker(struct StaticArgs a) {\n"
        "    ScLockGuard g = sc_lock_acquire(a.mtx);\n"
        "    int v = *a.cfg;\n"
        "    sc_lock_unlock(g);\n"
        "    return (int64_t)v;\n"
        "}\n"
        "int main(void) {\n"
        "    ScJoinHandle h = sc_thread_spawn(worker, (struct StaticArgs){ .cfg = &g_cfg, .mtx = &g_mtx });\n"
        "    return sc_thread_join(h) == 9 ? 0 : 1;\n"
        "}\n");

    /* 8d. Compile-fail: non-Send arguments into sc_thread_spawn -> SC0701 */
    expect_fail("sc_thread_spawn rejects const Cell * (SC0701)",
        "[[sc::cell]] struct IntCell { int v; };\n"
        "static void bad(const struct IntCell *p) { (void)p; }\n"
        "int main(void) {\n"
        "    const struct IntCell * _Nullable p = nullptr;\n"
        "    ScJoinHandle h = sc_thread_spawn(bad, p);\n"
        "    (void)sc_thread_join(h);\n"
        "    return 0;\n"
        "}\n", "SC0701");

    expect_fail("sc_thread_spawn rejects void * (SC0701)",
        "static void bad(void * _Nullable p) { (void)p; }\n"
        "int main(void) {\n"
        "    ScJoinHandle h = sc_thread_spawn(bad, nullptr);\n"
        "    (void)sc_thread_join(h);\n"
        "    return 0;\n"
        "}\n", "SC0701");

    expect_fail("sc_thread_spawn rejects ScLockGuard (SC0701)",
        "static ScMutex g_mtx = {};\n"
        "static void bad(ScLockGuard g) { sc_lock_unlock(g); }\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    ScJoinHandle h = sc_thread_spawn(bad, g);\n"
        "    (void)sc_thread_join(h);\n"
        "    return 0;\n"
        "}\n", "SC0701");

    /* 8e. Compile-fail: non-'static borrows into sc_thread_spawn */
    expect_fail("sc_thread_spawn rejects stack local pointer (SC0402)",
        "static void worker(const int *p) { (void)*p; }\n"
        "int main(void) {\n"
        "    int x = 42;\n"
        "    ScJoinHandle h = sc_thread_spawn(worker, &x);\n"
        "    (void)sc_thread_join(h);\n"
        "    return 0;\n"
        "}\n", "SC0402");

    expect_fail("sc_thread_spawn rejects stack subslice (SC0402)",
        "static void worker(const int s[_Slice]) { (void)s.len; }\n"
        "int main(void) {\n"
        "    int arr[4] = { 1, 2, 3, 4 };\n"
        "    ScJoinHandle h = sc_thread_spawn(worker, arr[0..4]);\n"
        "    (void)sc_thread_join(h);\n"
        "    return 0;\n"
        "}\n", "SC0402");

    expect_fail("sc_thread_spawn rejects non-'static parameter pointer (SC0402)",
        "static void worker(const int *p) { (void)*p; }\n"
        "static ScJoinHandle launch(const int *p) {\n"
        "    return sc_thread_spawn(worker, p);\n"
        "}\n"
        "int main(void) { int x = 1; ScJoinHandle h = launch(&x); (void)sc_thread_join(h); return 0; }\n", "SC0402");

    expect_fail("sc_thread_spawn rejects lexical arena pointer (SC0403)",
        "static void worker(int *p) { *p = 1; }\n"
        "int main(void) {\n"
        "    arena A {\n"
        "        int *p = arena_alloc(A, int);\n"
        "        ScJoinHandle h = sc_thread_spawn(worker, p);\n"
        "        (void)sc_thread_join(h);\n"
        "    }\n"
        "    return 0;\n"
        "}\n", "SC0403");

    expect_fail("sc_thread_spawn rejects thread_local pointer (SC0405)",
        "static thread_local int g_tls = 7;\n"
        "static void worker(int *p) { *p = 8; }\n"
        "int main(void) {\n"
        "    ScJoinHandle h = sc_thread_spawn(worker, &g_tls);\n"
        "    (void)sc_thread_join(h);\n"
        "    return 0;\n"
        "}\n", "SC0405");

    expect_fail("sc_thread_spawn rejects guarded_by pointer (SC0703)",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 1;\n"
        "static void worker(int *p) { *p = 2; }\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    ScJoinHandle h = sc_thread_spawn(worker, &g_val);\n"
        "    (void)sc_thread_join(h);\n"
        "    sc_lock_unlock(g);\n"
        "    return 0;\n"
        "}\n", "SC0703");

    /* 8f. Compile-fail: [[sc::requires_lock]] callee rejected in spawn & scope_spawn */
    expect_fail("sc_thread_spawn rejects [[sc::requires_lock]] callee (SC0703)",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "[[sc::requires_lock(g_mtx)]] static void locked_fn(int x) { g_val += x; }\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    ScJoinHandle h = sc_thread_spawn(locked_fn, 1);\n"
        "    (void)sc_thread_join(h);\n"
        "    sc_lock_unlock(g);\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_fail("sc_thread_scope_spawn rejects [[sc::requires_lock]] callee (SC0703)",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 0;\n"
        "[[sc::requires_lock(g_mtx)]] static void locked_fn(int x) { g_val += x; }\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    sc_thread_scope_spawn(&scope, locked_fn, 1);\n"
        "    return 0;\n"
        "}\n", "SC0703");

    /* 8g. Compile-fail: ScThreadScope soundness (non-Sync shared borrow,
     *     shorter-lived variable, inner arena, arena reset, TLS/guarded,
     *     conflicting mutable borrows, parent conflict, and scope escape) */
    expect_fail("sc_thread_scope_spawn rejects non-Sync shared borrow const Cell * (SC0701)",
        "[[sc::cell]] struct IntCell { int v; };\n"
        "static void bad_reader(const struct IntCell *p) { (void)sc_cell_get(p).v; }\n"
        "int main(void) {\n"
        "    struct IntCell c = { .v = 1 };\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    sc_thread_scope_spawn(&scope, bad_reader, &c);\n"
        "    return 0;\n"
        "}\n", "SC0701");

    expect_fail("sc_thread_scope_spawn rejects borrowing variable declared after scope (SC0405)",
        "static void worker(const int *p) { (void)*p; }\n"
        "int main(void) {\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    int later = 42;\n"
        "    sc_thread_scope_spawn(&scope, worker, &later);\n"
        "    return 0;\n"
        "}\n", "SC0405");

    expect_fail("sc_thread_scope_spawn rejects borrowing inner-block variable (SC0405)",
        "static void worker(const int *p) { (void)*p; }\n"
        "int main(void) {\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    {\n"
        "        int inner = 99;\n"
        "        sc_thread_scope_spawn(&scope, worker, &inner);\n"
        "    }\n"
        "    return 0;\n"
        "}\n", "SC0405");

    expect_fail("sc_thread_scope_spawn rejects inner arena shorter-lived than scope (SC0403)",
        "static void worker(int *p) { *p = 1; }\n"
        "int main(void) {\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    arena Inner {\n"
        "        int *p = arena_alloc(Inner, int);\n"
        "        sc_thread_scope_spawn(&scope, worker, p);\n"
        "    }\n"
        "    return 0;\n"
        "}\n", "SC0403");

    expect_fail("arena reset while live ScThreadScope borrows arena rejected (SC0406)",
        "static void worker(int *p) { *p = 1; }\n"
        "int main(void) {\n"
        "    arena A {\n"
        "        int *p = arena_alloc(A, int);\n"
        "        ScThreadScope scope = sc_thread_scope();\n"
        "        sc_thread_scope_spawn(&scope, worker, p);\n"
        "        arena reset A;\n"
        "    }\n"
        "    return 0;\n"
        "}\n", "SC0406");

    expect_fail("sc_thread_scope_spawn rejects thread_local pointer (SC0405)",
        "static thread_local int g_tls = 1;\n"
        "static void worker(int *p) { *p = 2; }\n"
        "int main(void) {\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    sc_thread_scope_spawn(&scope, worker, &g_tls);\n"
        "    return 0;\n"
        "}\n", "SC0405");

    expect_fail("sc_thread_scope_spawn rejects guarded_by pointer (SC0703)",
        "static ScMutex g_mtx = {};\n"
        "[[sc::guarded_by(g_mtx)]] static int g_val = 1;\n"
        "static void worker(int *p) { *p = 2; }\n"
        "int main(void) {\n"
        "    ScLockGuard g = sc_lock_acquire(&g_mtx);\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    sc_thread_scope_spawn(&scope, worker, &g_val);\n"
        "    return 0;\n"
        "}\n", "SC0703");

    expect_fail("sc_thread_scope_spawn rejects two overlapping mutable borrows (SC0401)",
        "static void writer(int *p) { *p += 1; }\n"
        "int main(void) {\n"
        "    int x = 0;\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    sc_thread_scope_spawn(&scope, writer, &x);\n"
        "    sc_thread_scope_spawn(&scope, writer, &x);\n"
        "    return 0;\n"
        "}\n", "SC0401");

    expect_fail("parent mutation while live ScThreadScope child holds const T * rejected (SC0401)",
        "static void reader(const int *p) { (void)*p; }\n"
        "int main(void) {\n"
        "    int x = 1;\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    sc_thread_scope_spawn(&scope, reader, &x);\n"
        "    x = 2;\n"
        "    return 0;\n"
        "}\n", "SC0401");

    expect_fail("parent read while live ScThreadScope child holds mutable T * rejected (SC0401)",
        "static void writer(int *p) { *p += 1; }\n"
        "int main(void) {\n"
        "    int x = 1;\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    sc_thread_scope_spawn(&scope, writer, &x);\n"
        "    int v = x;\n"
        "    return v;\n"
        "}\n", "SC0401");

    expect_fail("parent write while live ScThreadScope child holds mutable T * rejected (SC0401)",
        "static void writer(int *p) { *p += 1; }\n"
        "int main(void) {\n"
        "    int x = 1;\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    sc_thread_scope_spawn(&scope, writer, &x);\n"
        "    x = 9;\n"
        "    return 0;\n"
        "}\n", "SC0401");

    expect_fail("sc_thread_scope_spawn rejects mutable borrow in loop into outer scope (SC0401)",
        "static void writer(int *p) { *p += 1; }\n"
        "int main(void) {\n"
        "    int x = 0;\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    for (int i = 0; i < 2; ++i) {\n"
        "        sc_thread_scope_spawn(&scope, writer, &x);\n"
        "    }\n"
        "    return 0;\n"
        "}\n", "SC0401");

    expect_fail("sc_thread_scope_spawn rejects const Cell[_Slice] (SC0701)",
        "[[sc::cell]] struct IntCell { int v; };\n"
        "static void bad_slice(const struct IntCell s[_Slice]) { (void)s.len; }\n"
        "int main(void) {\n"
        "    struct IntCell arr[2] = { { .v = 1 }, { .v = 2 } };\n"
        "    ScThreadScope scope = sc_thread_scope();\n"
        "    sc_thread_scope_spawn(&scope, bad_slice, arr[0..2]);\n"
        "    return 0;\n"
        "}\n", "SC0701");

    expect_fail("ScThreadScope cannot escape via function return (SC0703)",
        "static ScThreadScope make_scope(void) { return sc_thread_scope(); }\n"
        "int main(void) { (void)make_scope; return 0; }\n", "SC0703");

    expect_fail("ScThreadScope cannot be stored in a struct field (SC0703)",
        "struct HoldScope { ScThreadScope s; };\n"
        "int main(void) { return 0; }\n", "SC0703");

    expect_fail("ScThreadScope cannot be passed as a parameter (SC0703)",
        "static void take_scope(ScThreadScope *s) { (void)s; }\n"
        "int main(void) { (void)take_scope; return 0; }\n", "SC0703");

    expect_fail("ScThreadScope cannot be forged with brace initializer (SC0703)",
        "int main(void) { ScThreadScope s = {}; (void)s; return 0; }\n", "SC0703");

    /* 8h. Compile-fail: ScJoinHandle moveck (double-join, use-after-join, forgery) */
    expect_fail("double sc_thread_join on same ScJoinHandle rejected (SC0302)",
        "static int64_t worker(int x) { return (int64_t)x; }\n"
        "int main(void) {\n"
        "    ScJoinHandle h = sc_thread_spawn(worker, 5);\n"
        "    (void)sc_thread_join(h);\n"
        "    (void)sc_thread_join(h);\n"
        "    return 0;\n"
        "}\n", "SC0302");

    expect_fail("use-after-join move of ScJoinHandle rejected (SC0302)",
        "static int64_t worker(int x) { return (int64_t)x; }\n"
        "int main(void) {\n"
        "    ScJoinHandle h = sc_thread_spawn(worker, 5);\n"
        "    (void)sc_thread_join(h);\n"
        "    ScJoinHandle h2 = h;\n"
        "    (void)sc_thread_join(h2);\n"
        "    return 0;\n"
        "}\n", "SC0302");

    expect_fail("forged ScJoinHandle brace initializer rejected (SC0703)",
        "int main(void) { ScJoinHandle h = {}; (void)h; return 0; }\n", "SC0703");

    /* 8i. Backend B fail-closed SC0802 on sc_thread_spawn / ScThreadScope */
    {
        expect_no_native("sc_thread_spawn and sc_thread_join",
            "static int64_t worker(int x) { return (int64_t)x; }\n"
            "int main(void) {\n"
            "    ScJoinHandle h = sc_thread_spawn(worker, 1);\n"
            "    return (int)sc_thread_join(h) == 1 ? 0 : 1;\n"
            "}\n", "SC0802");
        expect_no_native("ScThreadScope",
            "static void worker(const int *p) { (void)*p; }\n"
            "int main(void) {\n"
            "    int x = 1;\n"
            "    ScThreadScope scope = sc_thread_scope();\n"
            "    sc_thread_scope_spawn(&scope, worker, &x);\n"
            "    return 0;\n"
            "}\n", "SC0802");
    }

    /* 8j. Runtime fault probes in stdlib/sync.h (child-process traps) */
    static const char *const thread_probes[] = {
        "thread-join-empty",
        "thread-double-join",
        "thread-double-join-copy",
        "thread-drop-null",
        "thread-spawn-null-entry",
        "scope-drop-null",
        "scope-spawn-null",
        "scope-spawn-closed",
    };
    const int trap_status = target_trap_status(TEST_RUN_FILC);
    for (size_t i = 0; i < sizeof(thread_probes) / sizeof(thread_probes[0]); ++i) {
        Result r = run_command_timeout((const char *const[]){ self, "--probe", thread_probes[i], nullptr }, 10);
        bool trapped = (r.status == trap_status || r.status < 0);
        if (!trapped) {
            fprintf(stderr, "FAIL [thread_wf_test] thread probe '%s' did not trap (status=%d)\nerr=%s\n",
                    thread_probes[i], r.status, r.err.data);
            free_result(r);
            exit(1);
        }
        free_result(r);
    }
}

/* -------------------------------------------------------------------------
 * Group 9: Locks in the order the program evaluates (ADR 0009)
 * ------------------------------------------------------------------------- */
static constexpr char LOCK_PRELUDE[] =
    "#include <stddef.h>\n"
    "#include <stdint.h>\n"
    "static ScMutex m;\n"
    "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
    "[[sc::guarded_by(m)]] static int32_t ga[4] = { 1, 2, 3, 4 };\n"
    "[[sc::requires_lock(m)]] static int32_t need(int32_t x) { return g + x; }\n"
    "static int32_t rel(ScLockGuard k) { (void)k; return 1; }\n"
    "static size_t relz(ScLockGuard k) { (void)k; return 1; }\n"
    "static int32_t rd(const int32_t *p, int32_t x) { return *p + x; }\n"
    "static const int32_t *same(const int32_t *p) { return p; }\n"
    "static void put(const int32_t **d, const int32_t *s) { *d = s; }\n"
    "static void end(ScLockGuard *q) { sc_lock_release(q); }\n"
    "static void look(const ScLockGuard *q) { (void)q; }\n"
    "struct Ref { const int32_t *p; };\n"
    "struct Box { ScLockGuard k; };\n"
    "struct View;\n"
    "static void peek(struct View *v);\n"
    "[[sc::drop(peek)]] struct View { const int32_t *p; };\n"
    "static void peek(struct View *v) { (void)*v->p; }\n";

static void test_group9_lock_order(void) {
#define LOCK "ScLockGuard k = sc_lock_acquire(&m); "
    static const struct { const char *label, *body; bool valid; } cases[] = {
        /* An operand gives the guard away before the guarded data is used. */
        { "argument of a locked call", LOCK "return need(rel(k));", false },
        { "value of a compound assignment", LOCK "g += rel(k); return 0;", false },
        { "index that is read", LOCK "return ga[relz(k)];", false },
        { "index that is written", LOCK "ga[relz(k)] = 5; return 0;", false },
        { "index of a slice", LOCK "const int32_t[_Slice] s = ga[..]; return s[relz(k)];", false },
        { "index of a selected array", "int32_t la[4] = { 0 }; " LOCK "return (z > 1 ? ga : la)[relz(k)];", false },
        { "later argument", LOCK "return rd(&g, rel(k));", false },
        { "store through a pointer", LOCK "int32_t *p = &g; *p = rel(k); return 0;", false },
        { "compound store through a pointer", LOCK "int32_t *p = &g; *p += rel(k); return 0;", false },
        { "condition", LOCK "if (z > 1 && rel(k) == 1) { g = 1; } return 0;", false },
        /* The guarded data is read first. */
        { "read before the guard goes", LOCK "return g + rel(k);", true },
        { "read through a callee before the guard goes", LOCK "return *same(&g) + rel(k);", true },

        /* A guard changes hands. */
        { "release through a pointer", LOCK "ScLockGuard *q = &k; sc_lock_release(q); g = 2; return 0;", false },
        { "release in a callee", LOCK "end(&k); g = 2; return 0;", false },
        { "guard moved to an inner scope", LOCK "{ ScLockGuard j = k; } g = 3; return 0;", false },
        { "guard moved into a struct", "struct Box b = { sc_lock_acquire(&m) }; g = 1; return 0;", false },
        { "guard shown to a callee", LOCK "look(&k); g = 2; return 0;", true },
        { "guard moved in the same scope", LOCK "ScLockGuard j = k; g = 3; return 0;", true },
        { "lock on each turn of a loop",
          "while (true) { sc_mutex_lock(&m); g = 1; sc_mutex_unlock(&m); break; } return 0;", true },

        /* A reference to guarded data outlives the lock. */
        { "stored through a pointer",
          "const int32_t *p = &z; const int32_t **pp = &p; { " LOCK "*pp = &g; } return *p;", false },
        { "loaded through a pointer",
          "const int32_t *p = &z; const int32_t **pp = &p; { " LOCK "*pp = &g; } return **pp;", false },
        { "stored by a callee", "const int32_t *p = &z; { " LOCK "put(&p, &g); } return *p;", false },
        { "array given back by a callee",
          "const int32_t *_Nullable p = nullptr; { " LOCK "p = same(ga); } return *p;", false },
        { "stored in a field", "struct Ref r = { &z }; { " LOCK "r.p = &g; } return *r.p;", false },
        { "other data given back by a callee", "const int32_t *p = &z; { " LOCK "p = same(&z); } return *p;", true },

        /* A destructor reads the reference. */
        { "destructor after the release", LOCK "struct View v = { &g }; sc_lock_release(&k); return 0;", false },
        { "destructor after the guard's own", "struct View v = { &z }; " LOCK "v.p = &g; return 0;", false },
        { "destructor before the guard's own", LOCK "struct View v = { &g }; return 0;", true },
    };
#undef LOCK
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        char text[4096];
        const int len = snprintf(text, sizeof text, "%sint main(void) { int32_t z = 0; (void)z; %s }\n",
                                 LOCK_PRELUDE, cases[i].body);
        REQUIRE(len > 0 && (size_t)len < sizeof text);
        if (cases[i].valid) expect_pass(cases[i].label, text);
        else expect_fail(cases[i].label, text, "SC0703");
    }
}

/* ------------------------------------------------------------------------- *
 * Group 10: References at any depth, and mutexes behind pointers (ADR 0010)
 * ------------------------------------------------------------------------- */
typedef struct ReferenceCase {
    const char *label, *code, *body; /* No code if the program is valid. */
} ReferenceCase;

typedef struct ReferenceGroup {
    const char *label, *prelude;
    const ReferenceCase *cases;
    size_t count;
} ReferenceGroup;

#include "reference_cases.inc"

static void test_group10_references(void) {
    size_t refused = 0, valid = 0;
    for (size_t g = 0; g < sizeof reference_groups / sizeof *reference_groups; ++g) {
        const ReferenceGroup *group = &reference_groups[g];
        for (size_t i = 0; i < group->count; ++i) {
            const ReferenceCase *c = &group->cases[i];
            char text[8192], label[128];
            const int len = snprintf(text, sizeof text, "%s%s", group->prelude, c->body);
            REQUIRE(len > 0 && (size_t)len < sizeof text);
            const int name = snprintf(label, sizeof label, "%s: %s", group->label, c->label);
            REQUIRE(name > 0 && (size_t)name < sizeof label);
            if (c->code == nullptr) { expect_pass(label, text); ++valid; }
            else { expect_fail(label, text, c->code); ++refused; }
        }
    }
    printf("PASS [thread_wf_test] ADR 0010: %zu refused and %zu valid programs with references at depth\n", refused, valid);
}

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "--probe") == 0) {
        return run_thread_trap_probe(argv[2]);
    }
    REQUIRE(argc == 2);
    TestDir dir = make_test_dir("thread");
    test_group1_restrict_and_aliasing();
    test_group2_sync_tls_atomic();
    test_group3_locks_and_escapes();
    test_group4_sync_traps_and_contention(argv[0]);
    test_group5_cell_encapsulation_and_flow(argv[1], &dir);
    test_group6_send_matrix();
    test_group7_cfg_lock_guards(argv[1], &dir);
    test_group8_thread_spawn_and_scope(argv[0], argv[1], &dir);
    test_group9_lock_order();
    test_group10_references();
    remove_test_dir(&dir);
    puts("PASS [thread_wf_test] MSC-017 restrict/alias, MSC-019 Sync/TLS/Atomic, MSC-020/021 locks/escapes, sync.h traps & contention");
    puts("PASS [thread_wf_test] Wave B: MSC-017 Cell/flowck, MSC-019 Send/Core5, MSC-020/021 CFG lock-guards/loans & Fil-C exec");
    puts("PASS [thread_wf_test] Wave C: MSC-019 sc_thread_spawn, RAII ScJoinHandle, lexical ScThreadScope, traps & Fil-C exec");
    puts("PASS [thread_wf_test] MSC-020/021 locks in evaluation order, moved guards, references and destructors after a release");
    return 0;
}
