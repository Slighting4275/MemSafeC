/* Programs with references in structures, below other references, in locks and in threads
 * (ADR 0010). Each has the code of the error that refuses it, or none if it is valid. */

static constexpr char reference_prelude1[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "#include <string.h>\n"
    "static ScMutex m;\n"
    "static ScMutex n;\n"
    "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
    "struct H { ScMutex mu; int32_t v; };\n";

static const ReferenceCase reference_group1[] = {
    { "g09_fnptr", "SC0703",
        "static void u(ScMutex *p) { sc_mutex_unlock(p); } int main(void) { void (*f)(ScMutex *) = u; "
        "ScLockGuard k = sc_lock_acquire(&m); f(&m); g = 2; return 0; }\n" },
    { "t01_tls", "SC0703",
        "static thread_local ScMutex t; [[sc::guarded_by(t)]] static int32_t tg = 1; int main(void) { "
        "ScLockGuard k = sc_lock_acquire(&t); tg = 2; return 0; }\n" },
    { "u01_callee_ptr", "SC0703",
        "static void u(ScMutex *p) { sc_mutex_unlock(p); } int main(void) { "
        "ScLockGuard k = sc_lock_acquire(&m); u(&m); g = 2; return 0; }\n" },
    { "u02_local_ptr", "SC0703",
        "int main(void) { ScLockGuard k = sc_lock_acquire(&m); ScMutex *p = &m; sc_mutex_unlock(p); "
        "g = 2; return 0; }\n" },
    { "u03_deref", "SC0703",
        "int main(void) { ScLockGuard k = sc_lock_acquire(&m); ScMutex *p = &m; sc_mutex_unlock(&*p); "
        "g = 2; return 0; }\n" },
    { "u05_ternary", "SC0703",
        "int main(void) { ScLockGuard k = sc_lock_acquire(&m); sc_mutex_unlock(g == 1 ? &m : &n); g = 2; "
        "return 0; }\n" },
    { "u08_field_ptr", "SC0703",
        "struct Q { ScMutex *p; }; int main(void) { struct Q q = { &m }; "
        "ScLockGuard k = sc_lock_acquire(&m); sc_mutex_unlock(q.p); g = 2; return 0; }\n" },
    { "u09_retptr", "SC0703",
        "static ScMutex *id(ScMutex *p) { return p; } int main(void) { "
        "ScLockGuard k = sc_lock_acquire(&m); sc_mutex_unlock(id(&m)); g = 2; return 0; }\n" },
    { "u10_requires", "SC0703",
        "static void u(ScMutex *p) { sc_mutex_unlock(p); } [[sc::requires_lock(m)]] static void f(void) { "
        "u(&m); g = 2; } int main(void) { ScLockGuard k = sc_lock_acquire(&m); f(); return 0; }\n" },
    { "w01_assign", "SC0703",
        "int main(void) { ScLockGuard k = sc_lock_acquire(&m); m = n; g = 2; return 0; }\n" },
    { "w02_assignlit", "SC0703",
        "int main(void) { ScLockGuard k = sc_lock_acquire(&m); m = (ScMutex){}; g = 2; return 0; }\n" },
    { "w03_ptrwrite", "SC0703",
        "static void z(ScMutex *p) { *p = (ScMutex){}; } int main(void) { "
        "ScLockGuard k = sc_lock_acquire(&m); z(&m); g = 2; return 0; }\n" },
    { "w04_copylocal", "SC0703",
        "int main(void) { ScLockGuard k = sc_lock_acquire(&m); ScMutex c = {}; m = c; g = 2; return 0; }\n" },
    { "w09_mutcopy", "SC0703",
        "int main(void) { ScMutex c = m; ScLockGuard k = sc_lock_acquire(&c); return 0; }\n" },
    { "w10_byval", "SC0703",
        "static void t(ScMutex x) { ScLockGuard k = sc_lock_acquire(&x); } int main(void) { t(m); "
        "return 0; }\n" },
    { "w11_init", "SC0703",
        "int main(void) { ScMutex c = (ScMutex){ 1 }; (void)&c; return 0; }\n" },
};

static constexpr char reference_prelude2[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "static ScMutex m;\n"
    "static ScMutex n;\n"
    "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
    "struct H { ScMutex mu; int32_t v; };\n"
    "struct N { int32_t v; };\n"
    "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n";

static const ReferenceCase reference_group2[] = {
    { "l01_guard_outlives", "SC0405",
        "int main(void) { ScMutex y = {}; ScLockGuard k = sc_lock_acquire(&y); { ScMutex x = {}; "
        "k = sc_lock_acquire(&x); } return 0; }\n" },
    { "l02_guard_ret", "SC0402",
        "static ScLockGuard f(void) { ScMutex x = {}; return sc_lock_acquire(&x); } int main(void) { "
        "ScLockGuard k = f(); return 0; }\n" },
    { "l03_guard_arena", "SC0406",
        "int main(void) { arena A { struct H *h = arena_alloc(A, struct H); "
        "ScLockGuard k = sc_lock_acquire(&h->mu); arena reset A; sc_lock_unlock(k); } return 0; }\n" },
    { "l04_guard_then_write", "SC0703",
        "int main(void) { struct H h = { .v = 1 }; ScLockGuard k = sc_lock_acquire(&h.mu); "
        "h = (struct H){ .v = 2 }; return 0; }\n" },
    { "l05_guard_box", "SC0402",
        "struct B { ScLockGuard k; }; static struct B f(void) { ScMutex x = {}; struct B b = { "
        "sc_lock_acquire(&x) }; return b; } int main(void) { struct B b = f(); return 0; }\n" },
    { "w08_structassign", "SC0703",
        "int main(void) { struct H a = { .v = 1 }; struct H c = { .v = 2 }; a = c; return a.v; }\n" },
    { "w12_structinit", "SC0703",
        "int main(void) { struct H a = { .v = 1 }; struct H c = a; return c.v; }\n" },
    { "w13_structparam", "SC0703",
        "static int32_t f(struct H h) { return h.v; } int main(void) { struct H a = { .v = 1 }; "
        "return f(a); }\n" },
    { "w14_structret", "SC0703",
        "static struct H f(struct H *h) { return *h; } int main(void) { struct H a = { .v = 1 }; "
        "struct H c = f(&a); return c.v; }\n" },
    { "w15_ptrstruct", "SC0703",
        "static void z(struct H *h) { *h = (struct H){ .v = 0 }; } int main(void) { struct H a = { "
        ".v = 1 }; ScLockGuard k = sc_lock_acquire(&a.mu); z(&a); return 0; }\n" },
    { "w16_arrayelem", "SC0703",
        "struct S { ScMutex a[2]; }; int main(void) { struct S s = {}; s.a[0] = s.a[1]; return 0; }\n" },
    { "w17_loopdecl", "SC0703",
        "static ScMutex mk(void) { ScMutex x = {}; return x; } int main(void) { ScMutex y = mk(); "
        "(void)&y; return 0; }\n" },
};

static constexpr char reference_prelude3[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "static ScMutex m;\n"
    "static ScMutex n = {};\n";

static const ReferenceCase reference_group3[] = {
    { "b04_passwhole", "SC0401",
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void bump(struct H *h) { h->v += 1; } int32_t f(struct H *h) { "
        "ScLockGuard k = sc_lock_acquire(&h->mu); bump(h); return h->v; }\n" },
    { "k01_outparam", "SC0405",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "static void put(ScLockGuard *o, ScMutex *p) { *o = sc_lock_acquire(p); } int main(void) { "
        "ScLockGuard k = sc_lock_acquire(&n); { ScMutex x = {}; put(&k, &x); } return 0; }\n" },
    { "k02_field", "SC0405",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "int main(void) { struct B b = { sc_lock_acquire(&n) }; { ScMutex x = {}; "
        "b.k = sc_lock_acquire(&x); } return 0; }\n" },
    { "k03_wholebox", "SC0405",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "int main(void) { struct B b = { sc_lock_acquire(&n) }; { ScMutex x = {}; b = (struct B){ "
        "sc_lock_acquire(&x) }; } return 0; }\n" },
    { "k04_helper", "SC0402",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "static ScLockGuard lk(ScMutex *p) { return sc_lock_acquire(p); } static ScLockGuard f(void) { "
        "ScMutex x = {}; return lk(&x); } int main(void) { ScLockGuard k = f(); return 0; }\n" },
    { "k05_fnptr", "SC0405",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "static ScLockGuard lk(ScMutex *p) { return sc_lock_acquire(p); } int main(void) { "
        "ScLockGuard (*f)(ScMutex *) = lk; ScLockGuard k = sc_lock_acquire(&n); { ScMutex x = {}; "
        "k = f(&x); } return 0; }\n" },
    { "k06_ternary", "SC0405",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "int main(int argc, char **argv) { ScLockGuard k = sc_lock_acquire(&n); { ScMutex x = {}; "
        "k = argc > 1 ? sc_lock_acquire(&x) : sc_lock_acquire(&m); } return 0; }\n" },
    { "k07_param", "SC0402",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "static ScLockGuard f(struct H h) { return sc_lock_acquire(&h.mu); } int main(void) { return 0; }\n" },
    { "k08_arena_ret", "SC0403",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "static ScLockGuard f(void) { arena A { struct H *h = arena_alloc(A, struct H); "
        "return sc_lock_acquire(&h->mu); } } int main(void) { ScLockGuard k = f(); return 0; }\n" },
    { "k09_arena_exit", "SC0403",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "int main(void) { ScLockGuard k = sc_lock_acquire(&n); arena A { struct H *h = arena_alloc(A, "
        "struct H); k = sc_lock_acquire(&h->mu); } return 0; }\n" },
    { "k10_arr", "SC0405",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "int main(void) { ScLockGuard ks[2] = { sc_lock_acquire(&n), sc_lock_acquire(&m) }; { "
        "ScMutex x = {}; ks[0] = sc_lock_acquire(&x); } return 0; }\n" },
    { "k11_goto", "SC0405",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "int main(int argc, char **argv) { int32_t i = 0; ScLockGuard k = sc_lock_acquire(&n); "
        "while (i < 2) { ScMutex x = {}; k = sc_lock_acquire(&x); i = i + 1; continue; } return 0; }\n" },
    { "k12_literal", "SC0405",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "int main(void) { ScLockGuard k = sc_lock_acquire(&n); { k = sc_lock_acquire(&(ScMutex){}); } "
        "return 0; }\n" },
    { "k15_staticparam", "SC0405",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "struct Q { ScLockGuard *o; }; static void put(struct Q q, ScMutex *p) { "
        "*q.o = sc_lock_acquire(p); } int main(void) { ScLockGuard k = sc_lock_acquire(&n); "
        "struct Q q = { &k }; { ScMutex x = {}; put(q, &x); } return 0; }\n" },
    { "k16_heapmove", "SC0401",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "static void sink(struct H *_Owned h) { } int32_t f(struct H *_Owned h) { "
        "ScLockGuard k = sc_lock_acquire(&h->mu); sink(h); return 0; }\n" },
    { "k17_heaporder", "SC0401",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "int32_t f(struct H *_Owned h) { ScLockGuard k = sc_lock_acquire(&n); struct H *_Owned q = h; "
        "k = sc_lock_acquire(&q->mu); return 0; }\n" },
    { "k18_heapassign", "SC0401",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "int32_t f(struct H *_Owned h, struct H *_Owned i) { ScLockGuard k = sc_lock_acquire(&h->mu); "
        "h = i; return 0; }\n" },
    { "k19_heapret", "SC0402",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "ScLockGuard f(struct H *_Owned h) { return sc_lock_acquire(&h->mu); }\n" },
    { "k20_innerowner", "SC0401",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "struct O { struct H *_Owned h; }; static void sink(struct O o) { } int32_t f(struct O o) { "
        "ScLockGuard k = sc_lock_acquire(&o.h->mu); sink(o); return 0; }\n" },
    { "k21_temporary", "SC0401",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "static struct H *_Owned id(struct H *_Owned h) { return h; } int32_t f(struct H *_Owned h) { "
        "ScLockGuard k = sc_lock_acquire(&id(h)->mu); return 0; }\n" },
    { "k22_take", "SC0401",
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct B { ScLockGuard k; };\n"
        "struct O { struct H *_Owned _Nullable h; }; static void sink(struct H *_Owned _Nullable o) { } "
        "int32_t f(struct O o) { if (o.h != nullptr) { ScLockGuard k = sc_lock_acquire(&o.h->mu); "
        "sink(_Take(o.h)); } return 0; }\n" },
};

static constexpr char reference_prelude4[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "static ScMutex m;\n";

static const ReferenceCase reference_group4[] = {
    { "valid a01_guardptr", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void t(ScMutex *p) { ScLockGuard k = sc_lock_acquire(p); } int main(void) { t(&m); "
        "ScMutex x = {}; t(&x); return 0; }\n" },
    { "valid a02_manual", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int main(void) { sc_mutex_lock(&m); g = 2; need(); sc_mutex_unlock(&m); return 0; }\n" },
    { "valid a03_field", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void t(struct H *h) { sc_mutex_lock(&h->mu); h->v += 1; sc_mutex_unlock(&h->mu); } "
        "int main(void) { struct H h = { .v = 1 }; sc_mutex_lock(&h.mu); sc_mutex_unlock(&h.mu); t(&h); "
        "return 0; }\n" },
    { "valid a04_fieldguard", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void t(struct H *h) { ScLockGuard k = sc_lock_acquire(&h->mu); h->v += 1; } "
        "int main(void) { struct H h = { .mu = {}, .v = 1 }; t(&h); return h.v - 2; }\n" },
    { "valid a05_retguard", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static ScLockGuard lk(ScMutex *p) { return sc_lock_acquire(p); } int main(void) { "
        "ScLockGuard k = lk(&n); return 0; }\n" },
    { "valid a06_retguardlocal", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static ScLockGuard lk(ScMutex *p) { return sc_lock_acquire(p); } int main(void) { "
        "ScMutex x = {}; ScLockGuard k = lk(&x); sc_lock_unlock(k); return 0; }\n" },
    { "valid a07_moveguard", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void eat(ScLockGuard k) { } int main(void) { ScMutex x = {}; "
        "ScLockGuard k = sc_lock_acquire(&x); eat(k); return 0; }\n" },
    { "valid a08_arena", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int main(void) { arena A { struct H *h = arena_alloc(A, struct H); { "
        "ScLockGuard k = sc_lock_acquire(&h->mu); h->v = 1; } arena reset A; } return 0; }\n" },
    { "valid a09_innermutex", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int main(void) { for (int32_t i = 0; i < 3; ++i) { ScMutex x = {}; "
        "ScLockGuard k = sc_lock_acquire(&x); } return 0; }\n" },
    { "valid a10_relock", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int main(void) { ScMutex x = {}; { ScLockGuard k = sc_lock_acquire(&x); } "
        "ScLockGuard k = sc_lock_acquire(&x); return 0; }\n" },
    { "valid a11_use_while_held", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int32_t rd(const struct H *h) { return h->v; } int main(void) { struct H h = { .v = 1 }; "
        "ScLockGuard k = sc_lock_acquire(&h.mu); h.v = 2; int32_t *q = &h.v; *q = 3; return h.v - 3; }\n" },
    { "valid a12_guardbox", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "struct B { ScLockGuard k; }; int main(void) { ScMutex x = {}; struct B b = { "
        "sc_lock_acquire(&x) }; return 0; }\n" },
    { "valid a13_nested", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int main(void) { ScMutex x = {}; ScMutex y = {}; ScLockGuard k = sc_lock_acquire(&x); "
        "ScLockGuard j = sc_lock_acquire(&y); return 0; }\n" },
    { "valid a14_reassign", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int main(void) { ScMutex x = {}; ScLockGuard k = sc_lock_acquire(&x); sc_lock_unlock(k); "
        "k = sc_lock_acquire(&x); return 0; }\n" },
    { "valid a16_cond", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int main(int argc, char **argv) { ScMutex x = {}; "
        "ScLockGuard k = argc > 1 ? sc_lock_acquire(&x) : sc_lock_acquire(&n); return 0; }\n" },
    { "valid a17_release", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void end(ScLockGuard *q) { sc_lock_release(q); } int main(void) { ScMutex x = {}; "
        "ScLockGuard k = sc_lock_acquire(&x); end(&k); return 0; }\n" },
    { "valid a18_guard_nullable", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void t(ScMutex *_Nullable p) { if (p != nullptr) { ScLockGuard k = sc_lock_acquire(p); } "
        "} int main(void) { t(&m); return 0; }\n" },
    { "valid b01_heap", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int32_t f(struct H *_Owned h) { ScLockGuard k = sc_lock_acquire(&h->mu); h->v = 2; return h->v; "
        "}\n" },
    { "valid b02_heapdone", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void sink(struct H *_Owned h) { } int32_t f(struct H *_Owned h) { { "
        "ScLockGuard k = sc_lock_acquire(&h->mu); h->v = 2; } sink(h); return 0; }\n" },
    { "valid b03_heapunlock", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void sink(struct H *_Owned h) { } int32_t f(struct H *_Owned h) { "
        "ScLockGuard k = sc_lock_acquire(&h->mu); h->v = 2; sc_lock_unlock(k); sink(h); return 0; }\n" },
    { "valid b05_passconst", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int32_t rd(const struct H *h) { return h->v; } int32_t f(struct H *h) { "
        "ScLockGuard k = sc_lock_acquire(&h->mu); return rd(h); }\n" },
    { "valid b06_early", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int32_t f(struct H *h) { ScLockGuard k = sc_lock_acquire(&h->mu); if (h->v == 1) { return 1; } "
        "h->v = 2; return h->v; }\n" },
    { "valid b07_ptrlater", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int32_t f(ScMutex *p) { { ScLockGuard k = sc_lock_acquire(p); } "
        "ScLockGuard j = sc_lock_acquire(p); return 0; }\n" },
    { "valid b08_mutexptrvar", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int main(void) { ScMutex x = {}; ScMutex *p = &x; ScLockGuard k = sc_lock_acquire(p); return 0; "
        "}\n" },
    { "valid b09_manualpass", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static void bump(struct H *h) { h->v += 1; } int32_t f(struct H *h) { sc_mutex_lock(&h->mu); "
        "bump(h); sc_mutex_unlock(&h->mu); return 0; }\n" },
    { "valid l06_local_declorder", nullptr,
        "static ScMutex n;\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "struct N { int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "int main(void) { ScLockGuard k = sc_lock_acquire(&n); ScMutex x = {}; k = sc_lock_acquire(&x); "
        "return 0; }\n" },
    { "valid s01_scope", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t w(struct H *h) { ScLockGuard k = sc_lock_acquire(&h->mu); h->v += 1; return 0; } "
        "int main(void) { struct H h = { .v = 0 }; { ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, w, &h); } return h.v - 1; }\n" },
    { "valid s02_sharedreaders", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t r(const int32_t *p) { return *p; } int main(void) { int32_t x = 1; "
        "ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, r, &x); sc_thread_scope_spawn(&s, "
        "r, &x); return x - 1; }\n" },
    { "valid s03_sharedptr", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t r(const int32_t *p) { return *p; } int main(void) { int32_t x = 1; "
        "const int32_t *p = &x; ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, r, p); "
        "sc_thread_scope_spawn(&s, r, p); return *p - 1; }\n" },
    { "valid s04_mutexptr", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t r(ScMutex *p) { ScLockGuard k = sc_lock_acquire(p); return 0; } int main(void) { "
        "ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, r, &m); sc_thread_scope_spawn(&s, "
        "r, &m); return 0; }\n" },
    { "valid s05_afterscope", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t w(int32_t *p) { *p += 1; return 0; } int main(void) { int32_t x = 1; "
        "int32_t *p = &x; { ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, w, p); } "
        "*p = 3; x = 4; return x - 4; }\n" },
    { "valid s06_two_fields", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "struct P { int32_t a; int32_t b; }; static int64_t w(int32_t *p) { *p += 1; return 0; } "
        "int main(void) { struct P q = { 1, 2 }; ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, w, &q.a); sc_thread_scope_spawn(&s, w, &q.b); return 0; }\n" },
    { "valid s07_structshared", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "struct A { const int32_t *p; }; static int64_t r(struct A *a) { return *a->p; } "
        "static int64_t r2(const int32_t *p) { return *p; } int main(void) { int32_t x = 1; "
        "struct A a = { &x }; struct A b = { &x }; ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, r, &a); sc_thread_scope_spawn(&s, r, &b); return x - 1; }\n" },
    { "valid s08_spawn", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t r(ScMutex *p) { ScLockGuard k = sc_lock_acquire(p); return 0; } int main(void) { "
        "ScJoinHandle h = sc_thread_spawn(r, &m); return (int)sc_thread_join(h); }\n" },
    { "valid s09_param", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t w(int32_t *p) { *p += 1; return 0; } int32_t f(int32_t *p) { { "
        "ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, w, p); } *p = 2; return *p; }\n" },
    { "valid s10_split", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t ws(int32_t[_Slice] v) { if (v.len > 0) { v[0] = 1; } return 0; } int main(void) { "
        "int32_t a[4] = { 0 }; int32_t b[4] = { 0 }; { ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, ws, a[..]); sc_thread_scope_spawn(&s, ws, b[..]); } "
        "return a[0] + b[0] - 2; }\n" },
    { "valid s11_value", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t v(int32_t x) { return x; } int main(void) { int32_t x = 1; "
        "ScThreadScope s = sc_thread_scope(); for (int32_t i = 0; i < 3; ++i) { sc_thread_scope_spawn(&s, "
        "v, i); x += i; } return x - 4; }\n" },
    { "valid s12_localmutex", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t r(ScMutex *p) { ScLockGuard k = sc_lock_acquire(p); return 0; } int main(void) { "
        "ScMutex x = {}; { ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, r, &x); "
        "sc_thread_scope_spawn(&s, r, &x); ScLockGuard k = sc_lock_acquire(&x); } return 0; }\n" },
    { "valid s13_readwhile", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t r(const int32_t *p) { return *p; } int32_t f(const int32_t *p) { "
        "ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, r, p); return *p; }\n" },
    { "valid s14_loopread", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t r(const int32_t *p) { return *p; } int main(void) { int32_t x = 1; "
        "ScThreadScope s = sc_thread_scope(); for (int32_t i = 0; i < 2; ++i) { sc_thread_scope_spawn(&s, "
        "r, &x); } return x - 1; }\n" },
    { "valid s15_arena", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t w(int32_t *p) { *p += 1; return 0; } int main(void) { arena A { "
        "int32_t *q = arena_alloc(A, int32_t); { ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, w, q); } arena reset A; } return 0; }\n" },
    { "valid s16_heap", nullptr,
        "static ScMutex n = {};\n"
        "[[sc::guarded_by(m)]] static int32_t g = 1;\n"
        "struct H { ScMutex mu; int32_t v; };\n"
        "[[sc::requires_lock(m)]] static void need(void) { g = 3; }\n"
        "static int64_t w(int32_t *p) { *p += 1; return 0; } static void sink(int32_t *_Owned h) { } "
        "int32_t f(int32_t *_Owned h) { { ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, "
        "w, &*h); } sink(h); return 0; }\n" },
};

static constexpr char reference_prelude5[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct H { ScMutex mu; int32_t v; };\n"
    "static void sink(struct H *_Owned h) { }\n"
    "static ScLockGuard lk(ScMutex *p) { return sc_lock_acquire(p); }\n"
    "static void use(ScLockGuard *k) { }\n"
    "static ScMutex n;\n";

static const ReferenceCase reference_group5[] = {
    { "q1_wrapped", "SC0401",
        "int32_t f(struct H *_Owned h) { ScLockGuard k = lk(&h->mu); sink(h); return 0; }\n" },
    { "q2_use", "SC0401",
        "int32_t f(struct H *_Owned h) { ScLockGuard k = sc_lock_acquire(&h->mu); sink(h); use(&k); "
        "return 0; }\n" },
    { "q3_unlock", "SC0401",
        "int32_t f(struct H *_Owned h) { ScLockGuard k = sc_lock_acquire(&h->mu); sink(h); "
        "sc_lock_unlock(k); return 0; }\n" },
    { "q4_release", "SC0401",
        "int32_t f(struct H *_Owned h) { ScLockGuard k = sc_lock_acquire(&h->mu); sink(h); "
        "sc_lock_release(&k); return 0; }\n" },
};

static constexpr char reference_prelude6[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "static ScMutex m;\n"
    "struct H { ScMutex mu; int32_t v; };\n"
    "static int64_t e(const int32_t *p) { return *p; }\n";

static const ReferenceCase reference_group6[] = {
    { "h09_handle_ptrs", "SC0401",
        "static int64_t w(int32_t *p) { *p += 1; return 0; } int main(void) { int32_t x = 1; "
        "ScThreadScope s = sc_thread_scope(); int32_t *p = &x; sc_thread_scope_spawn(&s, w, p); *p = 3; "
        "return 0; }\n" },
    { "h10_struct_payload", "SC0401",
        "struct A { int32_t *p; }; static int64_t w(struct A *a) { *a->p = 1; return 0; } "
        "int main(void) { int32_t x = 1; struct A a = { &x }; ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, w, &a); x = 4; return 0; }\n" },
    { "i02_initfield", "SC0703",
        "int main(void) { struct H a = { { 1 }, 2 }; ScLockGuard k = sc_lock_acquire(&a.mu); return 0; }\n" },
    { "i03_globalinit", "SC0703",
        "static ScMutex z = { 7 }; int main(void) { ScLockGuard k = sc_lock_acquire(&z); return 0; }\n" },
};

static constexpr char reference_prelude7[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct H { ScMutex mu; int32_t v; };\n"
    "struct A { int32_t *p; };\n"
    "struct O { int32_t *_Owned _Nullable o; };\n"
    "static int64_t e(const int32_t *p) { return *p; }\n"
    "static int64_t w(int32_t *p) { *p += 1; return 0; }\n"
    "static int64_t wa(struct A *a) { *a->p = 1; return 0; }\n"
    "static int64_t wh(struct H *h) { ScLockGuard k = sc_lock_acquire(&h->mu); h->v += 1; return 0; }\n"
    "static void sink(int32_t *_Owned h) { }\n";

static const ReferenceCase reference_group7[] = {
    { "t01_ptrwrite", "SC0401",
        "int main(void) { int32_t x = 1; ScThreadScope s = sc_thread_scope(); int32_t *p = &x; "
        "sc_thread_scope_spawn(&s, w, p); *p = 3; return 0; }\n" },
    { "t02_ptrread", "SC0401",
        "int main(void) { int32_t x = 1; ScThreadScope s = sc_thread_scope(); int32_t *p = &x; "
        "sc_thread_scope_spawn(&s, w, p); int32_t y = *p; return y; }\n" },
    { "t04_structwrite", "SC0401",
        "int main(void) { int32_t x = 1; struct A a = { &x }; ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, wa, &a); x = 4; return 0; }\n" },
};

static constexpr char reference_prelude8[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct A { int32_t *p; };\n"
    "struct J { const int32_t *in; int32_t *out; };\n"
    "struct N { int32_t *_Owned _Nullable o; };\n"
    "struct V { struct N *n; };\n"
    "static int64_t w(int32_t *p) { *p += 1; return 0; }\n"
    "static int64_t wa(struct A *a) { *a->p = 1; return 0; }\n"
    "static int64_t wj(struct J *j) { *j->out = *j->in; return 0; }\n"
    "static int64_t wv(struct A a) { *a.p = 1; return 0; }\n"
    "static int64_t wjv(struct J j) { *j.out = *j.in; return 0; }\n"
    "static void sink(int32_t *_Owned _Nullable h) { }\n"
    "static void wipe(struct V v) { sink(_Take(v.n->o)); }\n"
    "static void wipep(struct V *v) { sink(_Take(v->n->o)); }\n"
    "static void wipen(struct N *n) { sink(_Take(n->o)); }\n";

static const ReferenceCase reference_group8[] = {
    { "t19", "SC0401",
        "int main(void) { int32_t x = 1; int32_t *p = &x; struct A a = { p }; "
        "ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, wa, &a); *p = 4; return 0; }\n" },
    { "t20", "SC0401",
        "int main(void) { int32_t x = 1; int32_t *p = &x; struct A a = { p }; "
        "ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, wv, a); return *p; }\n" },
    { "t21", "SC0401",
        "int main(void) { int32_t x = 1; int32_t *p = &x; struct A a = { p }; "
        "ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, wv, a); *a.p = 1; return 0; }\n" },
    { "t23", "SC0401",
        "int main(void) { int32_t x = 1; int32_t y = 0; int32_t z = 0; struct J a = { &x, &y }; "
        "struct J b = { &y, &z }; ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, wj, &a); "
        "sc_thread_scope_spawn(&s, wj, &b); return 0; }\n" },
    { "t26", "SC0401",
        "int32_t f(int32_t *p) { int32_t *q = p; ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, w, p); *q = 1; return 0; }\n" },
    { "v2", "SC0401",
        "int32_t f(struct N *n) { if (n->o != nullptr) { struct V v = { n }; int32_t *p = &*n->o; "
        "wipe(v); return *p; } return 0; }\n" },
    { "valid j1", nullptr,
        "int main(void) { int32_t x = 1; int32_t y = 0; int32_t z = 0; struct J a = { &x, &y }; "
        "struct J b = { &x, &z }; { ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, wj, "
        "&a); sc_thread_scope_spawn(&s, wj, &b); } return x + y + z - 3; }\n" },
    { "valid j3", nullptr,
        "int main(void) { int32_t x = 1; int32_t y = 0; int32_t r = 0; { struct J a = { &x, &y }; "
        "ScThreadScope s = sc_thread_scope(); sc_thread_scope_spawn(&s, wjv, a); r = x; } y = 2; "
        "return r - 1; }\n" },
    { "valid j4", nullptr,
        "int main(void) { int32_t x = 1; struct A a = { &x }; { ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, wa, &a); } *a.p = 2; { ScThreadScope s = sc_thread_scope(); "
        "sc_thread_scope_spawn(&s, wa, &a); } return x - 1; }\n" },
    { "valid j5", nullptr,
        "static struct A mk(int32_t *p) { return (struct A){ p }; } int main(void) { "
        "struct A (*g)(int32_t *) = mk; int32_t x = 0; struct A a = g(&x); *a.p = 1; a = g(&x); *a.p = 2; "
        "x = 3; return x - 3; }\n" },
    { "valid j6", nullptr,
        "static struct A mk(int32_t *p) { return (struct A){ p }; } int main(void) { "
        "struct A (*g)(int32_t *) = mk; int32_t x = 0; for (int32_t i = 0; i < 3; ++i) { "
        "struct A a = g(&x); *a.p += 1; x += 1; } return x - 6; }\n" },
};

static constexpr char reference_prelude9[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct H { int32_t mu; int32_t v; };\n"
    "static void sink(struct H *_Owned h) { }\n"
    "struct P { int32_t *q; };\n"
    "struct C { const int32_t *q; int32_t z; };\n"
    "static struct P mk(int32_t *p) { return (struct P){ p }; }\n"
    "static struct C mc(const int32_t *p) { return (struct C){ p, 1 }; }\n"
    "static int32_t *id(int32_t *p) { return p; }\n"
    "static void put(struct P *o, int32_t *p) { o->q = p; }\n"
    "static void putp(int32_t **o, int32_t *p) { *o = p; }\n"
    "static struct P thru(struct P x) { return x; }\n";

static const ReferenceCase reference_group9[] = {
    { "o10_loadthru", "SC0401",
        "static int32_t *ld(struct P *p) { return p->q; } int32_t f(struct H *_Owned h) { "
        "int32_t *(*g)(struct P *) = ld; struct P a = { &h->mu }; int32_t *k = g(&a); sink(h); return *k; "
        "}\n" },
    { "o11_loadthru2", "SC0401",
        "static struct P ld(struct P *p) { return *p; } int32_t f(struct H *_Owned h) { "
        "struct P (*g)(struct P *) = ld; struct P a = { &h->mu }; struct P k = g(&a); sink(h); "
        "return *k.q; }\n" },
    { "o12_byvalptr", "SC0401",
        "static int32_t *ld(struct P p) { return p.q; } int32_t f(struct H *_Owned h) { "
        "int32_t *(*g)(struct P) = ld; struct P a = { &h->mu }; int32_t *k = g(a); sink(h); return *k; }\n" },
    { "o13_slice", "SC0401",
        "struct S { int32_t[_Slice] s; }; static struct S ms(int32_t[_Slice] s) { return (struct S){ s }; "
        "} static void ss(int32_t[_Slice] _Owned h) { } int32_t f(int32_t[_Slice] _Owned h) { "
        "struct S (*g)(int32_t[_Slice]) = ms; struct S k = g(h[0..h.len]); ss(h); "
        "return k.s.len > 0 ? k.s[0] : 0; }\n" },
    { "o1_retstruct", "SC0401",
        "int32_t f(struct H *_Owned h) { struct P (*g)(int32_t *) = mk; struct P k = g(&h->mu); sink(h); "
        "return *k.q; }\n" },
    { "o5_param", "SC0401",
        "int32_t f(struct H *_Owned h, struct P (*g)(int32_t *)) { struct P k = g(&h->mu); sink(h); "
        "return *k.q; }\n" },
    { "o6_mutalias", "SC0401",
        "int32_t f(struct P (*g)(int32_t *)) { int32_t x = 1; struct P k = g(&x); x = 2; return *k.q; }\n" },
    { "o7_thru", "SC0401",
        "int32_t f(struct H *_Owned h, struct P (*g)(struct P)) { struct P a = { &h->mu }; "
        "struct P k = g(a); sink(h); return *k.q; }\n" },
    { "o8_const", "SC0401",
        "int32_t f(struct H *_Owned h) { struct C (*g)(const int32_t *) = mc; struct C k = g(&h->mu); "
        "sink(h); return *k.q; }\n" },
    { "o9_member", "SC0401",
        "int32_t f(struct H *_Owned h) { struct P (*g)(int32_t *) = mk; int32_t *q = g(&h->mu).q; "
        "sink(h); return *q; }\n" },
};

static constexpr char reference_prelude10[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct H { int32_t mu; int32_t v; };\n"
    "struct A { int32_t *p; };\n"
    "struct W { struct A *a; };\n"
    "struct N { int32_t *_Owned _Nullable o; };\n"
    "struct V { struct N *n; };\n"
    "struct Self { int32_t x; int32_t *p; };\n"
    "static void sink(int32_t *_Owned _Nullable h) { }\n"
    "static void sinkh(struct H *_Owned h) { }\n"
    "static void wipe(struct V v) { sink(_Take(v.n->o)); }\n"
    "static void wipep(struct V *v) { sink(_Take(v->n->o)); }\n"
    "static int32_t *deep(struct W *w) { return w->a->p; }\n"
    "static struct A deeps(struct W *w) { return *w->a; }\n"
    "static void wipew(struct V v, int32_t k) { if (k > 0) { wipe(v); } }\n"
    "static void selfp(struct Self *s) { s->p = &s->x; }\n"
    "static void ga(struct A *a) { *a->p = 1; }\n";

static const ReferenceCase reference_group10[] = {
    { "y10", "SC0401",
        "int32_t f(struct V *v) { struct N *n = v->n; if (n->o != nullptr) { int32_t *p = &*n->o; "
        "wipep(v); return *p; } return 0; }\n" },
    { "y12", "SC0401",
        "int32_t f(int32_t *_Owned h) { void (*g)(struct Self *) = selfp; struct Self s = { 1, &*h }; "
        "g(&s); int32_t *k = s.p; s.x = 2; return *k; }\n" },
    { "y1", "SC0401",
        "int32_t f(struct N *n) { if (n->o != nullptr) { struct V v = { n }; int32_t *p = &*n->o; "
        "sink(_Take(v.n->o)); return *p; } return 0; }\n" },
    { "y2", "SC0401",
        "int32_t f(struct N *n) { if (n->o != nullptr) { struct V v = { n }; int32_t *p = &*n->o; "
        "wipep(&v); return *p; } return 0; }\n" },
    { "y3", "SC0401",
        "int32_t f(struct H *_Owned h) { int32_t *(*g)(struct W *) = deep; struct A a = { &h->mu }; "
        "struct W w = { &a }; int32_t *k = g(&w); sinkh(h); return *k; }\n" },
    { "y4", "SC0401",
        "int32_t f(struct H *_Owned h) { struct A (*g)(struct W *) = deeps; struct A a = { &h->mu }; "
        "struct W w = { &a }; struct A k = g(&w); sinkh(h); return *k.p; }\n" },
    { "y5", "SC0406",
        "int main(void) { arena A { int32_t *q = arena_alloc(A, int32_t); "
        "int32_t *(*g)(struct W *) = deep; struct A a = { q }; struct W w = { &a }; int32_t *k = g(&w); "
        "arena reset A; return *k; } }\n" },
    { "y6", "SC0401",
        "int32_t f(struct N *n) { if (n->o != nullptr) { struct V v = { n }; int32_t *p = &*n->o; "
        "wipew(v, 1); return *p; } return 0; }\n" },
    { "y7", "SC0401",
        "int32_t f(struct N *n) { void (*g)(struct V) = wipe; if (n->o != nullptr) { struct V v = { n }; "
        "int32_t *p = &*n->o; g(v); return *p; } return 0; }\n" },
    { "y8", "SC0401",
        "int32_t f(struct N *n) { void (*g)(struct V *) = wipep; if (n->o != nullptr) { struct V v = { "
        "n }; int32_t *p = &*n->o; g(&v); return *p; } return 0; }\n" },
    { "y9", "SC0401",
        "int32_t f(struct V *v) { struct N *n = v->n; if (n->o != nullptr) { int32_t *p = &*n->o; "
        "sink(_Take(v->n->o)); return *p; } return 0; }\n" },
    { "valid z1", nullptr,
        "int main(void) { void (*g)(struct A *) = ga; int32_t x = 0; struct A a = { &x }; g(&a); g(&a); "
        "*a.p = 2; g(&a); return x - 1; }\n" },
    { "valid z2", nullptr,
        "int32_t f(struct N *n) { struct V v = { n }; if (n->o != nullptr) { int32_t *p = &*n->o; *p = 1; "
        "wipe(v); } n->o = nullptr; return 0; }\n" },
    { "valid z3", nullptr,
        "int32_t f(struct V *v) { if (v->n->o != nullptr) { *v->n->o = 3; wipep(v); wipep(v); } return 0; "
        "}\n" },
    { "valid z4", nullptr,
        "static int32_t rd(struct A a) { return *a.p; } int32_t f(void) { int32_t x = 1; struct A a = { "
        "&x }; int32_t *p = &x; int32_t t = *p; return rd((struct A){ p }) + t; }\n" },
    { "valid z5", nullptr,
        "static int32_t rd(struct A a) { return *a.p; } int32_t f(int32_t *p) { struct A a = { p }; "
        "int32_t *q = p; int32_t t = rd(a); return *q + t; }\n" },
    { "d10", "SC0406",
        "static void wipedeep(struct V **v) { sink(_Take((*v)->n->o)); }\n"
        "struct X { struct V *v; };\n"
        "static void wipex(struct X x) { sink(_Take(x.v->n->o)); }\n"
        "int main(void) { arena A { int32_t *q = arena_alloc(A, int32_t); struct A a = { q }; "
        "struct W w = { &a }; struct A k = deeps(&w); arena reset A; return *k.p; } }\n" },
    { "d1", "SC0401",
        "static void wipedeep(struct V **v) { sink(_Take((*v)->n->o)); }\n"
        "struct X { struct V *v; };\n"
        "static void wipex(struct X x) { sink(_Take(x.v->n->o)); }\n"
        "int32_t f(struct H *_Owned h) { struct A a = { &h->mu }; struct W w = { &a }; "
        "int32_t *k = deep(&w); sinkh(h); return *k; }\n" },
    { "d2", "SC0401",
        "static void wipedeep(struct V **v) { sink(_Take((*v)->n->o)); }\n"
        "struct X { struct V *v; };\n"
        "static void wipex(struct X x) { sink(_Take(x.v->n->o)); }\n"
        "int32_t f(struct H *_Owned h) { struct A a = { &h->mu }; struct W w = { &a }; "
        "struct A k = deeps(&w); sinkh(h); return *k.p; }\n" },
    { "d3", "SC0406",
        "static void wipedeep(struct V **v) { sink(_Take((*v)->n->o)); }\n"
        "struct X { struct V *v; };\n"
        "static void wipex(struct X x) { sink(_Take(x.v->n->o)); }\n"
        "int main(void) { arena A { int32_t *q = arena_alloc(A, int32_t); struct A a = { q }; "
        "struct W w = { &a }; int32_t *k = deep(&w); arena reset A; return *k; } }\n" },
    { "d7", "SC0401",
        "static void wipedeep(struct V **v) { sink(_Take((*v)->n->o)); }\n"
        "struct X { struct V *v; };\n"
        "static void wipex(struct X x) { sink(_Take(x.v->n->o)); }\n"
        "int32_t f(struct N *n) { struct V v = { n }; struct V *pv = &v; if (n->o != nullptr) { "
        "int32_t *p = &*n->o; wipedeep(&pv); return *p; } return 0; }\n" },
    { "d8", "SC0401",
        "static void wipedeep(struct V **v) { sink(_Take((*v)->n->o)); }\n"
        "struct X { struct V *v; };\n"
        "static void wipex(struct X x) { sink(_Take(x.v->n->o)); }\n"
        "int32_t f(struct N *n) { struct V v = { n }; struct X x = { &v }; if (n->o != nullptr) { "
        "int32_t *p = &*n->o; wipex(x); return *p; } return 0; }\n" },
};

static constexpr char reference_prelude11[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct N { int32_t *_Owned _Nullable o; };\n"
    "struct V { struct N *n; };\n"
    "struct T { struct N *a; struct N *b; };\n"
    "static void sink(int32_t *_Owned _Nullable h) { }\n"
    "static int32_t nn(struct N *a, struct N *b) { if (a->o != nullptr) { int32_t *p = &*a->o; "
    "sink(_Take(b->o)); return *p; } return 0; }\n"
    "static int32_t cc(const struct N *a, struct N *b) { if (a->o != nullptr) { "
    "const int32_t *p = &*a->o; sink(_Take(b->o)); return *p; } return 0; }\n"
    "static int32_t vv(struct V *a, struct V *b) { if (a->n->o != nullptr) { int32_t *p = &*a->n->o; "
    "sink(_Take(b->n->o)); return *p; } return 0; }\n"
    "static int32_t vs(struct V a, struct V b) { if (a.n->o != nullptr) { int32_t *p = &*a.n->o; "
    "sink(_Take(b.n->o)); return *p; } return 0; }\n"
    "static int32_t nv(struct N *n, struct V v) { if (n->o != nullptr) { int32_t *p = &*n->o; "
    "sink(_Take(v.n->o)); return *p; } return 0; }\n"
    "static int32_t tt(struct T t) { if (t.a->o != nullptr) { int32_t *p = &*t.a->o; "
    "sink(_Take(t.b->o)); return *p; } return 0; }\n"
    "static int32_t ttp(struct T *t) { if (t->a->o != nullptr) { int32_t *p = &*t->a->o; "
    "sink(_Take(t->b->o)); return *p; } return 0; }\n";

static const ReferenceCase reference_group11[] = {
    { "m0b", "SC0401",
        "int32_t f(struct N *n) { struct N *m = n; return nn(n, m); }\n" },
    { "m0e", "SC0401",
        "int main(void) { struct N x = {}; struct N *a = &x; struct N *b = a; return nn(a, b); }\n" },
    { "m0", "SC0401",
        "int32_t f(struct N *n) { return nn(n, n); }\n" },
    { "m1", "SC0401",
        "int32_t f(struct N *n) { struct V a = { n }; struct V b = { n }; return vv(&a, &b); }\n" },
    { "m2", "SC0401",
        "int32_t f(struct N *n) { struct V a = { n }; struct V b = { n }; return vs(a, b); }\n" },
    { "m3", "SC0401",
        "int32_t f(struct N *n) { struct V b = { n }; return nv(n, b); }\n" },
    { "m5", "SC0401",
        "int32_t f(struct N *n) { struct T t = { n, n }; return tt(t); }\n" },
    { "m6", "SC0401",
        "int32_t f(struct N *n) { struct T t = { n, n }; return ttp(&t); }\n" },
    { "m7", "SC0401",
        "int32_t f(struct N *n) { struct T t = { n, n }; if (t.a->o != nullptr) { int32_t *p = &*t.a->o; "
        "sink(_Take(t.b->o)); return *p; } return 0; }\n" },
};

static constexpr char reference_prelude12[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct N { int32_t *_Owned _Nullable o; };\n"
    "struct V { struct N *n; };\n"
    "struct P { int32_t *p; };\n"
    "struct L { int32_t v; struct L *_Nullable next; };\n"
    "struct R { struct L *l; struct L *r; };\n"
    "static void sink(int32_t *_Owned _Nullable h) { }\n"
    "static int32_t nn(struct N *a, struct N *b) { if (a->o != nullptr) { int32_t *p = &*a->o; "
    "sink(_Take(b->o)); return *p; } return 0; }\n"
    "static struct N *get(const struct V *v) { return v->n; }\n"
    "static struct P mk(struct N *n, int32_t *d) { if (n->o != nullptr) { return (struct P){ "
    "&*n->o }; } return (struct P){ d }; }\n"
    "static void put(struct P *out, struct N *n) { if (n->o != nullptr) { out->p = &*n->o; } }\n"
    "static void link(struct L *a, struct L *b) { a->next = b; b->v = 1; }\n"
    "static void two(struct L *a, struct L *b) { a->v = 2; b->v = 1; }\n"
    "static int32_t rr(struct R *r) { r->l->v = 1; r->r->v = 2; return r->l->v; }\n";

static const ReferenceCase reference_group12[] = {
    { "k1", "SC0401",
        "int32_t f(struct N *n) { int32_t d = 0; struct P s = mk(n, &d); sink(_Take(n->o)); return *s.p; "
        "}\n" },
    { "k2", "SC0401",
        "int32_t f(struct N *n) { int32_t d = 0; struct P s = { &d }; put(&s, n); sink(_Take(n->o)); "
        "return *s.p; }\n" },
    { "k3b", "SC0401",
        "int32_t f(struct V *v) { struct N *a = get(v); struct N *b = get(v); if (a->o != nullptr) { "
        "int32_t *p = &*a->o; sink(_Take(b->o)); return *p; } return 0; }\n" },
    { "k3", "SC0401",
        "int32_t f(struct V *v) { struct N *a = get(v); struct N *b = get(v); return nn(a, b); }\n" },
    { "k5", "SC0401",
        "int32_t f(struct N *n) { struct V v = { n }; struct N *b = v.n; return nn(n, b); }\n" },
    { "k6", "SC0401",
        "int32_t f(struct V *v) { struct N *b = v->n; return nn(b, v->n); }\n" },
    { "valid g1", nullptr,
        "int main(void) { arena A { struct L *_Nullable prev = nullptr; for (int32_t i = 0; i < 4; ++i) { "
        "struct L *n = arena_alloc(A, struct L); if (prev != nullptr) { two(prev, n); } prev = n; } } "
        "return 0; }\n" },
    { "valid g2", nullptr,
        "int main(void) { arena A { struct L *a = arena_alloc(A, struct L); struct L *b = arena_alloc(A, "
        "struct L); two(a, b); link(a, b); } return 0; }\n" },
    { "valid g3", nullptr,
        "int32_t f(struct V *v) { struct N *a = get(v); struct N *b = get(v); a->o = nullptr; "
        "b->o = nullptr; a->o = nullptr; return 0; }\n" },
    { "valid g4", nullptr,
        "int main(void) { arena A { struct L *a = arena_alloc(A, struct L); struct L *b = arena_alloc(A, "
        "struct L); struct R r = { a, b }; int32_t x = rr(&r); x += rr(&r); return x; } }\n" },
    { "valid g5", nullptr,
        "int main(void) { struct L a = {}; struct L b = {}; struct R r = { &a, &b }; int32_t x = rr(&r); "
        "x += rr(&r); return x; }\n" },
};

static constexpr char reference_prelude13[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct M { int32_t *_Owned _Nullable o; int32_t v; };\n"
    "struct L { struct M *a; struct M *b; };\n"
    "struct W { struct L *l; };\n"
    "struct X { struct W *w; };\n"
    "struct D { int32_t v; struct D *_Nullable next; int32_t *_Owned _Nullable o; };\n"
    "static void sink(int32_t *_Owned _Nullable h) { }\n"
    "static int32_t two(struct M *a, struct M *b) { if (a->o != nullptr) { int32_t *p = &*a->o; "
    "sink(_Take(b->o)); return *p; } return 0; }\n"
    "static int32_t g(struct L *l) { if (l->a->o != nullptr) { int32_t *p = &*l->a->o; "
    "sink(_Take(l->b->o)); return *p; } return 0; }\n";

static const ReferenceCase reference_group13[] = {
    { "s1", "SC0401",
        "int32_t f(struct M *m) { struct L l = { m, m }; return g(&l); }\n" },
    { "s2", "SC0401",
        "static int32_t h(struct W *w) { return g(w->l); } int32_t f(struct M *m) { struct L l = { m, "
        "m }; struct W w = { &l }; return h(&w); }\n" },
    { "s3", "SC0401",
        "static int32_t h(struct W *w) { return two(w->l->a, w->l->b); } int32_t f(struct M *m, "
        "struct M *n) { struct L l = { m, n }; struct W w = { &l }; return h(&w); }\n" },
    { "s4", "SC0401",
        "static int32_t h(struct W *w) { return g(w->l); } static int32_t i(struct X *x) { "
        "return h(x->w); } int32_t f(struct M *m) { struct L l = { m, m }; struct W w = { &l }; "
        "struct X x = { &w }; return i(&x); }\n" },
    { "s8", "SC0401",
        "static int32_t h(struct W *w) { return g(w->l); } int32_t f(struct M *m) { struct L l = { m, "
        "m }; struct W w = { &l }; int32_t (*q)(struct W *) = h; return q(&w); }\n" },
    { "s9", "SC0401",
        "static int32_t h(struct W *w) { struct L k = { w->l->a, w->l->b }; return g(&k); } "
        "int32_t f(struct M *m, struct M *n) { struct L l = { m, n }; struct W w = { &l }; return h(&w); "
        "}\n" },
    { "t1", "SC0401",
        "static int32_t h(struct W *w) { if (w->l->a->o != nullptr) { int32_t *p = &*w->l->a->o; "
        "sink(_Take(w->l->b->o)); return *p; } return 0; } int32_t f(struct M *m) { struct L l = { m, "
        "m }; struct W w = { &l }; return h(&w); }\n" },
    { "t2", "SC0401",
        "static struct M *pick(struct W *w) { return w->l->a; } int32_t f(struct W *w) { "
        "struct M *m = pick(w); if (m->o != nullptr) { int32_t *p = &*m->o; sink(_Take(pick(w)->o)); "
        "return *p; } return 0; }\n" },
    { "t5", "SC0401",
        "struct S { struct M *a; }; static int32_t h(struct S s, struct W *w) { return two(s.a, w->l->a); "
        "} int32_t f(struct M *m, struct M *n) { struct L l = { m, n }; struct W w = { &l }; "
        "struct S s = { m }; return h(s, &w); }\n" },
    { "t9", "SC0401",
        "static void mv(struct X *x) { x->w->l->a = x->w->l->b; } int32_t f(struct M *_Nullable q) { "
        "struct M n = {}; struct M m = {}; struct L l = { &n, &m }; struct W w = { &l }; struct X x = { "
        "&w }; mv(&x); return two(l.a, l.b); }\n" },
    { "valid s1", nullptr,
        "int32_t f(struct M *m, struct M *n) { struct L l = { m, n }; return g(&l); }\n" },
    { "valid s2", nullptr,
        "static int32_t h(struct W *w) { return g(w->l); } int32_t f(struct M *m, struct M *n) { "
        "struct L l = { m, n }; struct W w = { &l }; return h(&w); }\n" },
    { "valid s4", nullptr,
        "static int32_t h(struct W *w) { return g(w->l); } static int32_t i(struct X *x) { "
        "return h(x->w); } int32_t f(struct M *m, struct M *n) { struct L l = { m, n }; struct W w = { "
        "&l }; struct X x = { &w }; return i(&x); }\n" },
    { "valid t2", nullptr,
        "static struct M *pick(struct W *w) { return w->l->a; } int32_t f(struct W *w) { "
        "struct M *m = pick(w); m->v = 1; struct M *n = pick(w); n->v = 2; return n->v; }\n" },
    { "valid t7", nullptr,
        "static void put(struct X *x, struct M *m) { x->w->l->a = m; } int main(void) { struct M n = {}; "
        "struct M k = {}; struct M m = {}; struct L l = { &n, &k }; struct W w = { &l }; struct X x = { "
        "&w }; put(&x, &m); return l.a->v; }\n" },
};

static constexpr char reference_prelude14[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct M { int32_t *_Owned _Nullable o; int32_t v; int32_t k[4]; int32_t *_Owned _Nullable t[2]; "
    "};\n"
    "struct B { struct M *m; int32_t[_Slice] s; struct M[_Slice] ms; };\n"
    "static void sink(int32_t *_Owned _Nullable h) { }\n"
    "static struct M *one(struct B *w) { return w->m; }\n"
    "static int32_t[_Slice] sl(struct B *w) { return w->s; }\n"
    "static struct M[_Slice] msl(struct B *w) { return w->ms; }\n"
    "static struct B rec(struct B *w) { return *w; }\n";

static const ReferenceCase reference_group14[] = {
    { "a1", "SC0401",
        "int32_t f(struct B *w) { struct M *m = one(w); if (m->o != nullptr) { int32_t *p = &*m->o; "
        "sink(_Take(one(w)->o)); return *p; } return 0; }\n" },
    { "a7", "SC0401",
        "int32_t f(struct B *w, struct M *x, int32_t c) { struct M *m = one(w); if (m->o != nullptr) { "
        "int32_t *p = &*m->o; sink(_Take((c > 0 ? one(w) : x)->o)); return *p; } return 0; }\n" },
    { "a8", "SC0401",
        "int32_t f(struct M *w, struct M *x, int32_t c) { if (w->o != nullptr) { int32_t *p = &*w->o; "
        "sink(_Take((c > 0 ? w : x)->o)); return *p; } return 0; }\n" },
    { "b2", "SC0401",
        "int32_t f(struct B *w) { struct M *m = one(w); if (m->o != nullptr) { int32_t *p = &*m->o; "
        "sink(_Take(rec(w).m->o)); return *p; } return 0; }\n" },
    { "b5", "SC0401",
        "int32_t f(struct B *w) { int32_t[_Slice] a = w->s; if (a.len < 1) return 0; int32_t *p = &a[0]; "
        "w->s[0] = 3; return *p; }\n" },
    { "b6", "SC0401",
        "int32_t f(struct B *w) { struct M[_Slice] a = w->ms; if (a.len < 1) return 0; "
        "if (a[0].o != nullptr) { int32_t *p = &*a[0].o; sink(_Take(w->ms[0].o)); return *p; } return 0; "
        "}\n" },
    { "valid a1", nullptr,
        "int32_t f(struct B *w) { sink(_Take(one(w)->o)); one(w)->v = 2; sl(w)[0] = 3; msl(w)[0].v = 4; "
        "rec(w).m->v = 3; return one(w)->v; }\n" },
};

static constexpr char reference_prelude15[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct Node { int32_t v; struct Node *_Nullable next; };\n"
    "struct Tree { int32_t key; struct Tree *_Nullable left; struct Tree *_Nullable right; };\n"
    "struct List { struct Node *_Nullable head; int32_t n; };\n"
    "struct Owner { struct List *list; int32_t id; };\n"
    "struct Text { const char *s; }; struct Entry { struct Text *t; struct Entry *_Nullable next; };\n";

static const ReferenceCase reference_group15[] = {
    { "valid l1", nullptr,
        "static void bump(struct Node *n) { n->v += 1; struct Node *_Nullable k = n->next; "
        "if (k != nullptr) bump(k); } int main(void) { arena A { struct Node *h = arena_alloc(A, "
        "struct Node); struct Node *n1 = arena_alloc(A, struct Node); struct Node *n2 = arena_alloc(A, "
        "struct Node); struct Node *n3 = arena_alloc(A, struct Node); n2->next = n3; n1->next = n2; "
        "h->next = n1; bump(h); return h->v; } }\n" },
    { "l2", "SC0401",
        "static void bump(struct Node *n) { n->v += 1; struct Node *_Nullable k = n->next; "
        "if (k != nullptr) bump(k); } int main(void) { arena A { struct Node *h = arena_alloc(A, "
        "struct Node); for (int32_t i = 0; i < 5; ++i) { struct Node *n = arena_alloc(A, struct Node); "
        "n->v = i; n->next = h; h = n; } bump(h); return h->v; } }\n" },
    { "valid l3", nullptr,
        "static int32_t sum(const struct Node *n) { const struct Node *_Nullable k = n->next; "
        "if (k != nullptr) return n->v + sum(k); return n->v; } int main(void) { arena A { "
        "struct Node *h = arena_alloc(A, struct Node); for (int32_t i = 0; i < 5; ++i) { "
        "struct Node *n = arena_alloc(A, struct Node); n->v = i; n->next = h; h = n; } return sum(h); } }\n" },
    { "valid l4", nullptr,
        "static void two(struct Node *a) { struct Node *_Nullable b = a->next; if (b != nullptr) { "
        "b->v = 1; struct Node *_Nullable c = b->next; if (c != nullptr) c->v = 2; } a->v = 0; } "
        "int main(void) { arena A { struct Node *h = arena_alloc(A, struct Node); "
        "struct Node *n1 = arena_alloc(A, struct Node); struct Node *n2 = arena_alloc(A, struct Node); "
        "struct Node *n3 = arena_alloc(A, struct Node); n2->next = n3; n1->next = n2; h->next = n1; "
        "two(h); return h->v; } }\n" },
    { "l5", "SC0401",
        "static void two(struct Node *a) { struct Node *_Nullable b = a->next; if (b != nullptr) { "
        "b->v = 1; struct Node *_Nullable c = b->next; if (c != nullptr) c->v = 2; } a->v = 0; } "
        "int main(void) { arena A { struct Node *h = arena_alloc(A, struct Node); for (int32_t i = 0; "
        "i < 5; ++i) { struct Node *n = arena_alloc(A, struct Node); n->v = i; n->next = h; h = n; } "
        "two(h); return h->v; } }\n" },
    { "valid l6", nullptr,
        "static void bump(struct Node *n) { n->v += 1; struct Node *_Nullable k = n->next; "
        "if (k != nullptr) bump(k); } static void own(struct Owner *o) { "
        "struct Node *_Nullable n = o->list->head; if (n != nullptr) bump(n); o->list->n += 1; } "
        "int main(void) { arena A { struct Node *h = arena_alloc(A, struct Node); "
        "struct Node *n1 = arena_alloc(A, struct Node); struct Node *n2 = arena_alloc(A, struct Node); "
        "struct Node *n3 = arena_alloc(A, struct Node); n2->next = n3; n1->next = n2; h->next = n1; "
        "struct List l = { h, 5 }; struct Owner o = { &l, 1 }; own(&o); own(&o); return l.n; } }\n" },
    { "valid l7", nullptr,
        "static struct Node *last(struct Node *n) { struct Node *_Nullable k = n->next; "
        "if (k != nullptr) return last(k); return n; } int main(void) { arena A { "
        "struct Node *h = arena_alloc(A, struct Node); struct Node *n1 = arena_alloc(A, struct Node); "
        "struct Node *n2 = arena_alloc(A, struct Node); struct Node *n3 = arena_alloc(A, struct Node); "
        "n2->next = n3; n1->next = n2; h->next = n1; struct Node *e = last(h); e->v = 3; return h->v; } }\n" },
    { "valid l8", nullptr,
        "static const char *name(const struct Entry *e) { const struct Entry *_Nullable k = e->next; "
        "if (k != nullptr) return k->t->s; return e->t->s; } int main(void) { struct Text t = { \"a\" }; "
        "struct Text u = { \"b\" }; struct Entry b = { &u, nullptr }; struct Entry a = { &t, &b }; "
        "const char *k = name(&a); u.s = \"c\"; return *k; }\n" },
    { "valid l9", nullptr,
        "static void neg(struct Tree *t) { t->key = -1; struct Tree *_Nullable l = t->left; "
        "if (l != nullptr) neg(l); struct Tree *_Nullable r = t->right; if (r != nullptr) neg(r); } "
        "int main(void) { arena A { struct Tree *a = arena_alloc(A, struct Tree); "
        "struct Tree *b = arena_alloc(A, struct Tree); struct Tree *c = arena_alloc(A, struct Tree); "
        "struct Tree *d = arena_alloc(A, struct Tree); b->left = d; a->left = b; a->right = c; neg(a); "
        "return a->key; } }\n" },
    { "valid m1", nullptr,
        "static void add(struct Tree *t, int32_t k) { if (k < t->key) { "
        "struct Tree *_Nullable l = t->left; if (l != nullptr) add(l, k); } else { "
        "struct Tree *_Nullable r = t->right; if (r != nullptr) add(r, k); } t->key += 1; } "
        "int main(void) { arena A { struct Tree *a = arena_alloc(A, struct Tree); "
        "struct Tree *b = arena_alloc(A, struct Tree); b->left = arena_alloc(A, struct Tree); "
        "a->left = b; add(a, 3); return a->key; } }\n" },
    { "valid m2", nullptr,
        "static void len(struct Owner *o) { o->list->n = 3; o->id = 2; } "
        "static void outer(struct Owner *o) { len(o); o->id = o->list->n; } int main(void) { "
        "struct List l = { nullptr, 0 }; struct Owner o = { &l, 1 }; outer(&o); return o.id; }\n" },
    { "valid m3", nullptr,
        "struct Deep { struct Owner *o; }; static void set(struct List *l) { l->n = 4; } "
        "static void go(struct Deep *d) { set(d->o->list); d->o->id = 3; } int main(void) { "
        "struct List l = { nullptr, 0 }; struct Owner o = { &l, 1 }; struct Deep d = { &o }; go(&d); "
        "return l.n; }\n" },
    { "valid m4", nullptr,
        "struct Deep { struct Owner *o; }; static void set(struct Owner *l) { l->list->n = 4; l->id = 1; "
        "} static void go(struct Deep *d) { set(d->o); d->o->id = 3; } static void top(struct Deep *d) { "
        "go(d); } int main(void) { struct List l = { nullptr, 0 }; struct Owner o = { &l, 1 }; "
        "struct Deep d = { &o }; top(&d); return l.n; }\n" },
    { "valid n1", nullptr,
        "static struct Node *last(struct Node *n) { struct Node *_Nullable k = n->next; "
        "if (k != nullptr) return last(k); return n; } int main(void) { arena A { "
        "struct Node *h = arena_alloc(A, struct Node); for (int32_t i = 0; i < 5; ++i) { "
        "struct Node *n = arena_alloc(A, struct Node); n->v = i; n->next = h; h = n; } "
        "struct Node *e = last(h); e->v = 3; return 0; } }\n" },
    { "valid n2", nullptr,
        "static void one(struct Node *n) { n->v = 2; } int main(void) { arena A { "
        "struct Node *h = arena_alloc(A, struct Node); for (int32_t i = 0; i < 5; ++i) { "
        "struct Node *n = arena_alloc(A, struct Node); n->v = i; n->next = h; h = n; } one(h); "
        "return h->v; } }\n" },
    { "valid n3", nullptr,
        "static void one(struct Node *n) { struct Node *_Nullable k = n->next; "
        "if (k != nullptr) k->v = 2; } int main(void) { arena A { struct Node *h = arena_alloc(A, "
        "struct Node); for (int32_t i = 0; i < 5; ++i) { struct Node *n = arena_alloc(A, struct Node); "
        "n->v = i; n->next = h; h = n; } one(h); return h->v; } }\n" },
    { "valid n4", nullptr,
        "static int32_t peek(struct Node *n) { struct Node *_Nullable k = n->next; "
        "if (k != nullptr) return k->v; return 0; } int main(void) { arena A { "
        "struct Node *h = arena_alloc(A, struct Node); for (int32_t i = 0; i < 5; ++i) { "
        "struct Node *n = arena_alloc(A, struct Node); n->v = i; n->next = h; h = n; } return peek(h); } "
        "}\n" },
};

static constexpr char reference_prelude16[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct H { int32_t mu; int32_t v; };\n"
    "struct A { int32_t *p; };\n"
    "struct W { struct A *a; };\n"
    "struct Box { struct A *_Owned a; };\n"
    "struct Sx { int32_t *_Static p; };\n"
    "struct Wx { struct Sx *a; };\n"
    "struct N { int32_t *_Owned _Nullable o; };\n"
    "static void sink(int32_t *_Owned _Nullable h) { }\n"
    "static void sinkh(struct H *_Owned h) { }\n"
    "static void sinka(struct A *_Owned a) { }\n";

static const ReferenceCase reference_group16[] = {
    { "a1", "SC0405",
        "int32_t f(struct A *_Owned a, struct H *_Owned h) { a->p = &h->mu; sinkh(h); int32_t *k = a->p; "
        "int32_t r = *k; sinka(a); return r; }\n" },
    { "a3", "SC0405",
        "int32_t f(struct A *_Owned a, struct H *_Owned h) { struct A *b = &*a; b->p = &h->mu; sinkh(h); "
        "int32_t r = *b->p; sinka(a); return r; }\n" },
    { "a4", "SC0405",
        "int32_t f(struct A *_Owned a, struct H *_Owned h) { a->p = &h->mu; sinkh(h); struct A c = *a; "
        "int32_t r = *c.p; sinka(a); return r; }\n" },
    { "a6", "SC0405",
        "int32_t f(struct A *_Owned a, struct H *_Owned h) { a->p = &h->mu; int32_t *k = a->p; sinkh(h); "
        "int32_t r = *k; sinka(a); return r; }\n" },
    { "a8", "SC0405",
        "struct A *_Owned f(struct A *_Owned a, struct H *_Owned h) { a->p = &h->mu; sinkh(h); return a; "
        "}\n" },
    { "a9", "SC0405",
        "static struct A *_Owned put(struct A *_Owned a, int32_t *q) { a->p = q; return a; } "
        "int32_t f(struct A *_Owned a, struct H *_Owned h) { struct A *_Owned b = put(a, &h->mu); "
        "sinkh(h); int32_t r = *b->p; sinka(b); return r; }\n" },
    { "b1", "SC0405",
        "static struct A *_Owned put(struct A *_Owned a, int32_t *q) { a->p = q; return a; } "
        "struct A *_Owned f(struct A *_Owned a) { int32_t x = 1; return put(a, &x); }\n" },
    { "e1", "SC0405",
        "int32_t f(struct A *_Owned a, struct H *_Owned h) { a->p = &h->mu; sinkh(h); int32_t r = *a->p; "
        "sinka(a); return r; }\n" },
};

static constexpr char reference_prelude17[] =
    "struct In { const int *a; const int *b; }; struct Mid { struct In *in; }; struct Top { "
    "struct Mid *mid; };\n";

static const ReferenceCase reference_group17[] = {
    { "f13", "SC0401",
        "struct Box { struct In in; const int *c; }; struct Bm { struct Box *bx; }; "
        "struct In cp(const struct Bm *m) { return m->bx->in; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "struct Box b={{&x,&z},&x}; struct Bm bm={&b}; struct In c = cp(&bm); z=9; return *c.b;\n"
        "}\n" },
    { "f14", "SC0401",
        "void sw(struct Mid *m) { const int *t = m->in->a; m->in->a = m->in->b; m->in->b = t; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "sw(&m); z=9; return *i.a;\n"
        "}\n" },
    { "f15", "SC0401",
        "[[sc::drop(done)]] struct Gd { struct Mid *m; }; void done(struct Gd *g) { "
        "sc_print_i64(*g->m->in->b); } void hide(struct Mid *m) { struct Gd g = {m}; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "z=9; hide(&m); return 0;\n"
        "}\n" },
    { "f17", "SC0401",
        "struct Arr { const int *v[2]; }; struct Am { struct Arr *r; }; int get(const struct Am *m) { "
        "return *m->r->v[1]; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "struct Arr r={{&x,&z}}; struct Am am={&r}; z=9; return get(&am);\n"
        "}\n" },
    { "f1", "SC0401",
        "int inner(const struct In *p) { return *p->b; } int get(const struct Mid *m) { "
        "return inner(m->in); }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "z=9; return get(&m);\n"
        "}\n" },
    { "f21", "SC0401",
        "typedef int (*Fn)(const struct Mid *); struct Vt { Fn f; const struct Mid *m; }; "
        "int get(const struct Mid *m) { return *m->in->b; } int run(const struct Vt *v) { "
        "return v->f(v->m); }\n"
        "int main(void) { int y=4; int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; "
        "struct Top t={&m};\n"
        "struct Vt v = {get, &m}; z=9; return run(&v);\n"
        "}\n" },
    { "f22", "SC0401",
        "struct Li { const int *v; const struct Li *_Nullable next; }; int third(const struct Li *l) { "
        "const struct Li *_Nullable k = l->next; if (k != nullptr) { "
        "const struct Li *_Nullable j = k->next; if (j != nullptr) { return *j->v; } } return 0; }\n"
        "int main(void) { int y=4; int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; "
        "struct Top t={&m};\n"
        "struct Li c={&z,nullptr}; struct Li b={&x,&c}; struct Li a={&x,&b}; z=9; return third(&a);\n"
        "}\n" },
    { "f2", "SC0401",
        "int get(const struct Mid *m) { struct In c = *m->in; return *c.b; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "z=9; return get(&m);\n"
        "}\n" },
    { "f3", "SC0401",
        "struct In cp(const struct Mid *m) { return *m->in; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "struct In c = cp(&m); z=9; return *c.b;\n"
        "}\n" },
    { "f4", "SC0401",
        "int inner(const struct In *p) { return *p->b; } int get(const struct Mid *m, "
        "int (*f)(const struct In *)) { return f(m->in); }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "z=9; return get(&m, inner);\n"
        "}\n" },
    { "f5", "SC0401",
        "const int *get(const struct Top *t) { return t->mid->in->b; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "const int *r = get(&t); z=9; return *r;\n"
        "}\n" },
    { "f6", "SC0401",
        "int get(const struct Top *t) { return *t->mid->in->b; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "z=9; return get(&t);\n"
        "}\n" },
    { "f7", "SC0401",
        "int g2(const struct Top *t, int n); int g1(const struct Top *t, int n) { return n > 0 ? g2(t, "
        "n - 1) : 0; } int g2(const struct Top *t, int n) { if (n == 1) { return *t->mid->in->b; } "
        "return g1(t, n); }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "z=9; return g1(&t, 3);\n"
        "}\n" },
    { "f8", "SC0401",
        "[[sc::drop(done)]] struct Gd { struct Mid *m; }; void done(struct Gd *g) { "
        "sc_print_i64(*g->m->in->b); }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "{ struct Gd g = {&m}; z=9; } return 0;\n"
        "}\n" },
    { "f9", "SC0401",
        "[[sc::drop(done)]] struct Gd { struct Top *t; }; void done(struct Gd *g) { "
        "sc_print_i64(*g->t->mid->in->b); }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "{ struct Gd g = {&t}; z=9; } return 0;\n"
        "}\n" },
    { "valid g1", nullptr,
        "int get(const struct Mid *m) { return *m->in->a; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "z=9; return get(&m);\n"
        "}\n" },
    { "valid g2", nullptr,
        "int get(const struct Top *t) { return *t->mid->in->a; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "z=9; return get(&t);\n"
        "}\n" },
    { "valid g3", nullptr,
        "[[sc::drop(done)]] struct Gd { struct Top *t; }; void done(struct Gd *g) { "
        "sc_print_i64(*g->t->mid->in->a); }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "{ struct Gd g = {&t}; z=9; } return 0;\n"
        "}\n" },
    { "valid g4", nullptr,
        "[[sc::drop(done)]] struct Gd { struct Mid *m; }; void done(struct Gd *g) { "
        "sc_print_i64(*g->m->in->b); }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "{ struct Gd g = {&m}; } z=9; return z;\n"
        "}\n" },
    { "valid g5", nullptr,
        "const int *get(const struct Top *t) { return t->mid->in->a; }\n"
        "int main(void) { int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; struct Top t={&m};\n"
        "const int *r = get(&t); z=9; return *r;\n"
        "}\n" },
    { "valid g6", nullptr,
        "typedef int (*Fn)(const struct Mid *); struct Vt { Fn f; const struct Mid *m; }; "
        "int get(const struct Mid *m) { return *m->in->b; } int run(const struct Vt *v) { "
        "return v->f(v->m); }\n"
        "int main(void) { int y=4; int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; "
        "struct Top t={&m};\n"
        "struct Vt v = {get, &m}; return run(&v);\n"
        "}\n" },
    { "valid g7", nullptr,
        "struct Li { const int *v; const struct Li *_Nullable next; }; int third(const struct Li *l) { "
        "const struct Li *_Nullable k = l->next; if (k != nullptr) { "
        "const struct Li *_Nullable j = k->next; if (j != nullptr) { return *j->v; } } return 0; }\n"
        "int main(void) { int y=4; int x=3; int z=5; struct In i={&x,&z}; struct Mid m={&i}; "
        "struct Top t={&m};\n"
        "struct Li c={&z,nullptr}; struct Li b={&x,&c}; struct Li a={&x,&b}; return third(&a);\n"
        "}\n" },
};

static constexpr char reference_prelude18[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct M { int32_t *_Owned _Nullable o; int32_t v; int32_t *_Nullable n; size_t i; int32_t k[4]; "
    "int32_t[_Slice] s; }; struct W { struct M *a; };\n"
    "static void sink(int32_t *_Owned _Nullable h) { } static struct M *id(struct M *p) { return p; } "
    "static struct M *get(struct W *w) { return w->a; } static struct M *cg(const struct W *w) { "
    "return w->a; }\n"
    "static void clr(struct M *m) { m->n = nullptr; m->i = 9; }\n";

static const ReferenceCase reference_group18[] = {
    { "p1", "SC0501",
        "int32_t f(struct W *w) { struct M *q = w->a; struct M *r = w->a; if (q->o != nullptr) { "
        "sink(_Take(r->o)); return *q->o; } return 0; }\n" },
    { "p2", "SC0501",
        "int32_t f(struct W *w) { struct M *q = w->a; struct M *r = w->a; if (q->n != nullptr) { "
        "r->n = nullptr; return *q->n; } return 0; }\n" },
    { "p3", "SC0501",
        "int32_t f(struct W *w) { struct M *q = cg(w); struct M *r = cg(w); if (q->n != nullptr) { "
        "r->n = nullptr; return *q->n; } return 0; }\n" },
    { "p4", "SC0501",
        "int32_t f(struct W *w) { struct M *q = cg(w); struct M *r = cg(w); if (q->n != nullptr) { "
        "clr(r); return *q->n; } return 0; }\n" },
    { "p5", "SC0501",
        "int32_t f(struct M *p) { struct M *q = p; if (q->n != nullptr) { p->n = nullptr; return *q->n; } "
        "return 0; }\n" },
    { "p6", "SC0401",
        "int32_t f(struct M *p) { struct M *q = id(p); if (p->n != nullptr) { id(p)->n = nullptr; "
        "return *p->n; } return q->v; }\n" },
    { "p7", "SC0501",
        "int32_t f(struct W *w) { struct M *q = w->a; if (q->n != nullptr) { w->a->n = nullptr; "
        "return *q->n; } return 0; }\n" },
    { "p8", "SC0401",
        "struct U { [[sc::tag]] int32_t t; int32_t x; }; int32_t f(struct W *w) { struct M *q = w->a; "
        "int32_t *_Nullable *nn = &q->n; if (q->n != nullptr) { *nn = nullptr; return *q->n; } return 0; "
        "}\n" },
    { "p9", "SC0405",
        "int32_t f(struct W *w, struct M x) { struct M *q = w->a; if (q->n != nullptr) { "
        "struct M *r = w->a; r->n = x.n; return *q->n; } return 0; }\n" },
};

static constexpr char reference_prelude19[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n";

static const ReferenceCase reference_group19[] = {
    { "valid a1", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { struct L *c = l; for (int32_t i = 0; i < 4; ++i) { c = nx(c); c->v = i; "
        "} return 0; }\n" },
    { "valid a2", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { struct L *c = l; for (int32_t i = 0; i < 4; ++i) { c = nx(c); } "
        "l->v = 1; return l->v; }\n" },
    { "valid a3", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { struct L *c = nx(l); c->v = 1; c = nx(c); c->v = 2; return l->v; }\n" },
    { "valid a4", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { for (int32_t i = 0; i < 4; ++i) { l = nx(l); l->v = i; } return l->v; }\n" },
    { "valid a5", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { struct L *c = l; for (int32_t i = 0; i < 4; ++i) { "
        "struct L *_Nullable n = c->next; if (n != nullptr) { c = n; } c->v = i; } l->v = 1; return l->v; "
        "}\n" },
    { "valid b1", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { l = nx(l); l->v = 1; return 0; }\n" },
    { "valid b2", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { l = nx(l); l = nx(l); return 0; }\n" },
    { "valid b3", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { for (int32_t i = 0; i < 4; ++i) { l = nx(l); } return 0; }\n" },
    { "valid b4", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { for (int32_t i = 0; i < 4; ++i) { l->v = i; } return 0; }\n" },
    { "valid b5", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { struct L *c = l; for (int32_t i = 0; i < 4; ++i) { l = c; c = nx(c); } "
        "return 0; }\n" },
    { "valid b6", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l, struct L *k) { for (int32_t i = 0; i < 4; ++i) { l = k; l->v = 2; } "
        "return 0; }\n" },
    { "valid c1", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { for (int32_t i = 0; i < 4; ++i) { l = nx(l); l->v = i; } return 0; }\n" },
    { "valid c2", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { struct L *c = l; for (int32_t i = 0; i < 4; ++i) { c = nx(c); c->v = i; "
        "} return c->v; }\n" },
    { "valid c3", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { for (int32_t i = 0; i < 4; ++i) { l = nx(l); l->v = i; } l->v = 1; "
        "return 0; }\n" },
    { "valid c4", nullptr,
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; }\n"
        "int32_t f(struct L *l) { for (int32_t i = 0; i < 4; ++i) { l = nx(l); int32_t k = l->v; } "
        "return 0; }\n" },
    { "valid m3", nullptr,
        "struct M { int32_t *_Owned _Nullable o; int32_t v; }; struct W { struct M *a; };\n"
        "static void sink(int32_t *_Owned _Nullable h) { } static struct M *id(struct M *p) { return p; } "
        "static struct M *get(struct W *w) { return w->a; }\n"
        "int32_t f(struct W *w, int32_t c) { struct M *q = get(w); struct M *r = id(q); "
        "for (int32_t i = 0; i < c; ++i) { r = id(get(w)); } r->v = 2; return q->v; }\n" },
    { "valid n1", nullptr,
        "struct M { int32_t *_Owned _Nullable o; int32_t v; }; struct W { struct M *a; };\n"
        "static void sink(int32_t *_Owned _Nullable h) { } static struct M *id(struct M *p) { return p; } "
        "static struct M *get(struct W *w) { return w->a; }\n"
        "int32_t f(struct M *p) { struct M *q = id(p); struct M *r = id(q); r->v = 2; q->v = 3; p->v = 4; "
        "return p->v; }\n" },
    { "valid n2", nullptr,
        "struct M { int32_t *_Owned _Nullable o; int32_t v; }; struct W { struct M *a; };\n"
        "static void sink(int32_t *_Owned _Nullable h) { } static struct M *id(struct M *p) { return p; } "
        "static struct M *get(struct W *w) { return w->a; }\n"
        "int32_t f(struct M *p, int32_t c) { struct M *q = id(p); struct M *r = c > 0 ? id(q) : id(q); "
        "r->v = 2; return q->v; }\n" },
    { "valid n3", nullptr,
        "struct M { int32_t *_Owned _Nullable o; int32_t v; }; struct W { struct M *a; };\n"
        "static void sink(int32_t *_Owned _Nullable h) { } static struct M *id(struct M *p) { return p; } "
        "static struct M *get(struct W *w) { return w->a; }\n"
        "int32_t f(struct M *p) { struct M *q = id(id(id(p))); struct M *r = id(id(q)); r->v = 2; "
        "q->v = 1; return p->v; }\n" },
    { "valid n4", nullptr,
        "struct M { int32_t *_Owned _Nullable o; int32_t v; }; struct W { struct M *a; };\n"
        "static void sink(int32_t *_Owned _Nullable h) { } static struct M *id(struct M *p) { return p; } "
        "static struct M *get(struct W *w) { return w->a; }\n"
        "struct L { int32_t v; struct L *_Nullable next; }; static struct L *nx(struct L *l) { "
        "struct L *_Nullable n = l->next; if (n != nullptr) { return n; } return l; } "
        "int32_t f(struct L *l) { struct L *c = l; for (int32_t i = 0; i < 4; ++i) { c = nx(c); c->v = i; "
        "} l->v = 1; return l->v; }\n" },
};

static constexpr char reference_prelude20[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct M { int32_t *_Owned _Nullable o; int32_t v; }; "
    "static void sink(int32_t *_Owned _Nullable h) { } static int32_t take(struct M *m, int32_t k) { "
    "sink(_Take(m->o)); return k; } static int32_t set(struct M **p, struct M *q) { *p = q; return 1; "
    "} static struct M *pk(struct M *m, int32_t k) { return m; }\n";

static const ReferenceCase reference_group20[] = {
    { "e2", "SC0401",
        "int32_t f(struct M *a, struct M *b) { struct M *c = a; if (a->o != nullptr) { "
        "int32_t *p = &*a->o; take(c, set(&c, b)); return *p; } return 0; }\n" },
    { "e3", "SC0401",
        "static struct M *two(struct M *m, struct M *k) { return m; } int32_t f(struct M *a, "
        "struct M *b) { struct M *c = a; struct M *r = two(c, c = b); if (a->o != nullptr) { "
        "int32_t *p = &*a->o; sink(_Take(r->o)); return *p; } return 0; }\n" },
    { "e4", "SC0401",
        "static void put(struct M *m, struct M *k) { m->v = 1; } int32_t f(struct M *a, struct M *b) { "
        "struct M *c = a; int32_t *p = &a->v; put(c, c = b); return *p; }\n" },
};

static constexpr char reference_prelude21[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct N { struct N *_Owned _Nullable n; int32_t v; int32_t w; }; "
    "static void sink(struct N *_Owned _Nullable x) { } static struct N *nx(struct N *m) { "
    "if (m->n != nullptr) { return &*m->n; } return m; }\n";

static const ReferenceCase reference_group21[] = {
    { "j0", "SC0401",
        "int32_t f(struct N *a, bool c) { struct N *p = nx(a); if (a->n != nullptr) { "
        "int32_t *x = &a->n->v; p->v = 1; return *x; } return 0; }\n" },
    { "j1", "SC0401",
        "int32_t f(struct N *a, bool c) { struct N *p = a; if (c) { p = nx(a); } if (a->n != nullptr) { "
        "int32_t *x = &a->n->v; p->v = 1; return *x; } return 0; }\n" },
    { "j2", "SC0401",
        "int32_t f(struct N *a, bool c) { struct N *p = a; if (c) { p = nx(a); } if (a->n != nullptr) { "
        "struct N *y = &*a->n; int32_t *x = &y->v; p->v = 1; return *x; } return 0; }\n" },
    { "j3", "SC0401",
        "int32_t f(struct N *a, bool c) { struct N *p = a; if (c) { p = nx(a); } if (a->n != nullptr) { "
        "struct N *y = &*a->n; p->v = 1; return y->v; } return 0; }\n" },
    { "j4", "SC0401",
        "int32_t f(struct N *a, bool c) { struct N *p = a; if (c) { p = nx(nx(a)); } "
        "if (a->n != nullptr) { struct N *y = &*a->n; if (y->n != nullptr) { int32_t *x = &y->n->v; "
        "p->v = 1; return *x; } } return 0; }\n" },
    { "j5", "SC0401",
        "int32_t f(struct N *a, int32_t n) { struct N *p = a; for (int32_t i = 0; i < n; i = i + 1) { "
        "p = nx(p); } if (a->n != nullptr) { int32_t *x = &a->n->v; p->v = 1; return *x; } return 0; }\n" },
    { "j6", "SC0401",
        "int32_t f(struct N *a, bool c) { struct N *p = a; if (c) { p = nx(a); } "
        "if (a->n != nullptr && a->n->n != nullptr) { struct N *y = &*a->n; if (y->n != nullptr) { "
        "struct N *x = &*y->n; sink(_Take(p->n)); return x->v; } } return 0; }\n" },
};

static constexpr char reference_prelude22[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct N { struct N *_Owned _Nullable n; int32_t v; int32_t w; }; "
    "static void sink(struct N *_Owned _Nullable x) { }\n";

static const ReferenceCase reference_group22[] = {
    { "j0x", "SC0401",
        "int32_t f(struct N *(*nx)(struct N *), struct N *a, bool c) { struct N *p = nx(a); "
        "if (a->n != nullptr) { int32_t *x = &a->n->v; p->v = 1; return *x; } return 0; }\n" },
    { "j1x", "SC0401",
        "int32_t f(struct N *(*nx)(struct N *), struct N *a, bool c) { struct N *p = a; if (c) { "
        "p = nx(a); } if (a->n != nullptr) { int32_t *x = &a->n->v; p->v = 1; return *x; } return 0; }\n" },
    { "j2x", "SC0401",
        "int32_t f(struct N *(*nx)(struct N *), struct N *a, bool c) { struct N *p = a; if (c) { "
        "p = nx(a); } if (a->n != nullptr) { struct N *y = &*a->n; int32_t *x = &y->v; p->v = 1; "
        "return *x; } return 0; }\n" },
    { "j3x", "SC0401",
        "int32_t f(struct N *(*nx)(struct N *), struct N *a, bool c) { struct N *p = a; if (c) { "
        "p = nx(a); } if (a->n != nullptr) { struct N *y = &*a->n; p->v = 1; return y->v; } return 0; }\n" },
    { "j4x", "SC0405",
        "int32_t f(struct N *(*nx)(struct N *), struct N *a, bool c) { struct N *p = a; if (c) { "
        "p = nx(nx(a)); } if (a->n != nullptr) { struct N *y = &*a->n; if (y->n != nullptr) { "
        "int32_t *x = &y->n->v; p->v = 1; return *x; } } return 0; }\n" },
    { "j5x", "SC0405",
        "int32_t f(struct N *(*nx)(struct N *), struct N *a, int32_t n) { struct N *p = a; "
        "for (int32_t i = 0; i < n; i = i + 1) { p = nx(p); } if (a->n != nullptr) { "
        "int32_t *x = &a->n->v; p->v = 1; return *x; } return 0; }\n" },
    { "j6x", "SC0401",
        "int32_t f(struct N *(*nx)(struct N *), struct N *a, bool c) { struct N *p = a; if (c) { "
        "p = nx(a); } if (a->n != nullptr && a->n->n != nullptr) { struct N *y = &*a->n; "
        "if (y->n != nullptr) { struct N *x = &*y->n; sink(_Take(p->n)); return x->v; } } return 0; }\n" },
    { "w0", "SC0401",
        "int32_t f(struct N *(*nx)(struct N *), struct N *a, bool c) { struct N *p = nx(a); "
        "int32_t *x = &a->w; p->v = 1; return *x; }\n" },
    { "w1", "SC0401",
        "int32_t f(struct N *(*nx)(struct N *), struct N *a, bool c) { struct N *p = a; if (c) { "
        "p = nx(a); } int32_t *x = &a->w; p->v = 1; return *x; }\n" },
};

static constexpr char reference_prelude23[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct N { struct N *_Owned _Nullable n; int32_t v; int32_t w; }; struct W { struct N *a; }; "
    "static void sink(struct N *_Owned _Nullable x) { } static struct N *pick(struct W *w, "
    "bool deep) { if (deep) { if (w->a->n != nullptr) { return &*w->a->n; } } return w->a; } "
    "static struct N *deeper(struct N *m) { if (m->n != nullptr) { return &*m->n; } return m; }\n";

static const ReferenceCase reference_group23[] = {
    { "a0", "SC0401",
        "int32_t f(struct W *w) { struct N *q = pick(w, false); struct N *r = pick(w, true); "
        "if (q->n != nullptr) { int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
    { "a1", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *q = pick(w, false); struct N *r = q; if (c) { "
        "r = pick(w, true); } if (q->n != nullptr) { int32_t *y = &q->n->v; r->v = 1; return *y; } "
        "return 0; }\n" },
    { "a2", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *q = pick(w, false); struct N *r = q; if (c) { "
        "r = pick(w, true); } if (q->n != nullptr) { struct N *y = &*q->n; if (y->n != nullptr) { "
        "struct N *z = &*y->n; sink(_Take(r->n)); return z->v; } } return 0; }\n" },
    { "a3", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *q = w->a; struct N *r = q; if (c) { r = pick(w, "
        "true); } if (q->n != nullptr) { int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
    { "a4", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *q = w->a; struct N *r = c ? pick(w, true) : q; "
        "if (q->n != nullptr) { const int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
    { "a5", "SC0401",
        "int32_t f(struct W *w, int32_t n) { struct N *q = pick(w, false); struct N *r = q; "
        "for (int32_t i = 0; i < n; i = i + 1) { if (q->n != nullptr) { const int32_t *y = &q->n->v; "
        "r->v = 1; if (*y == 1) { return 1; } } r = pick(w, true); } return 0; }\n" },
};

static constexpr char reference_prelude24[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct N { struct N *_Owned _Nullable n; int32_t v; int32_t w; }; struct W { struct N *a; }; "
    "static void sink(struct N *_Owned _Nullable x) { } static struct N *pick(struct W *w, "
    "bool deep) { if (deep) { if (w->a->n != nullptr) { return &*w->a->n; } } return w->a; } "
    "static struct N *deeper(struct N *m) { if (m->n != nullptr) { return &*m->n; } return m; }\n";

static const ReferenceCase reference_group24[] = {
    { "b1", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *q = pick(w, false); struct N *r = pick(w, true); "
        "if (c) { struct N *t = q; q = r; r = t; } if (q->n != nullptr) { int32_t *y = &q->n->v; "
        "r->v = 1; return *y; } return 0; }\n" },
    { "b2", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *q = w->a; struct N *r = w->a; if (c) { q = pick(w, "
        "false); r = pick(w, true); } else { r = pick(w, false); q = pick(w, true); } "
        "if (q->n != nullptr) { int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
    { "b3", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *a = pick(w, false); struct N *b = pick(w, true); "
        "struct N *q = c ? a : b; struct N *r = c ? b : a; if (q->n != nullptr) { int32_t *y = &q->n->v; "
        "r->v = 1; return *y; } return 0; }\n" },
    { "b4", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *a = pick(w, false); struct N *b = pick(w, true); "
        "struct N *q = c ? a : b; struct N *r = c ? b : a; if (q->n != nullptr) { struct N *y = &*q->n; "
        "if (y->n != nullptr) { struct N *z = &*y->n; sink(_Take(r->n)); return z->v; } } return 0; }\n" },
    { "b5", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *q = pick(w, false); if (q->n != nullptr) { "
        "int32_t *y = &q->n->v; struct N *r = q; if (c) { r = pick(w, true); } r->v = 1; return *y; } "
        "return 0; }\n" },
    { "b6", "SC0401",
        "int32_t f(struct W *w, int32_t n) { struct N *q = pick(w, false); struct N *r = q; "
        "for (int32_t i = 0; i < n; i = i + 1) { q = r; r = pick(w, i == 1); } if (q->n != nullptr) { "
        "int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
};

static constexpr char reference_prelude25[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct N { struct N *_Owned _Nullable n; int32_t v; int32_t w; }; struct W { struct N *a; "
    "struct N *b; }; struct L { struct L *_Nullable t; struct N *_Nullable h; int32_t v; }; "
    "static struct N *id(struct N *m) { return m; } static struct N *pick(struct W *w, bool deep) { "
    "if (deep) { if (w->a->n != nullptr) { return &*w->a->n; } } return w->a; } "
    "static struct N *ch(struct N *a, struct N *b, bool c) { return c ? a : b; }\n";

static const ReferenceCase reference_group25[] = {
    { "c1", "SC0401",
        "int32_t f(struct W *w, bool c) { if (w->a->n == nullptr) { return 0; } struct N *q = w->a; "
        "struct N *r = &*w->a->n; if (c) { struct N *t = q; q = r; r = t; } if (q->n != nullptr) { "
        "int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
    { "c2", "SC0401",
        "int32_t f(struct N *a, bool c) { if (a->n == nullptr) { return 0; } struct N *q = &*a; "
        "struct N *r = &*a->n; if (c) { struct N *t = q; q = r; r = t; } if (q->n != nullptr) { "
        "int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
    { "c3", "SC0401",
        "int32_t f(struct N *a, bool c) { if (a->n == nullptr) { return 0; } struct N *k = a; "
        "struct N *r = &*a->n; struct N *q = k; if (c) { struct N *t = q; q = r; r = t; } "
        "if (q->n != nullptr) { int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
    { "c4", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *q = pick(w, false); struct N *r = pick(w, true); "
        "struct W s = { .a = q, .b = r }; if (c) { s.a = r; s.b = q; } struct N *g = s.a; "
        "struct N *h = s.b; if (g->n != nullptr) { int32_t *y = &g->n->v; h->v = 1; return *y; } "
        "return 0; }\n" },
    { "c5", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *a = pick(w, false); struct N *b = pick(w, true); "
        "struct N *q = ch(a, b, c); struct N *r = ch(b, a, c); if (q->n != nullptr) { "
        "int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
    { "c6", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *a = pick(w, false); struct N *b = pick(w, true); "
        "struct N *q = id(c ? a : b); struct N *r = id(c ? b : a); if (q->n != nullptr) { "
        "int32_t *y = &q->n->v; r->v = 1; return *y; } return 0; }\n" },
    { "c7", "SC0401",
        "static void wr(struct N *r) { r->v = 1; } int32_t f(struct W *w, bool c) { struct N *a = pick(w, "
        "false); struct N *b = pick(w, true); struct N *q = c ? a : b; struct N *r = c ? b : a; "
        "if (q->n != nullptr) { int32_t *y = &q->n->v; wr(r); return *y; } return 0; }\n" },
    { "c8", "SC0401",
        "static void two(int32_t *y, struct N *r) { r->v = 1; *y = 2; } int32_t f(struct W *w, bool c) { "
        "struct N *a = pick(w, false); struct N *b = pick(w, true); struct N *q = c ? a : b; "
        "struct N *r = c ? b : a; if (q->n != nullptr) { two(&q->n->v, r); } return 0; }\n" },
    { "c9", "SC0401",
        "static void sink(struct N *_Owned _Nullable x) { } int32_t f(struct W *w, bool c) { "
        "struct N *a = pick(w, false); struct N *b = pick(w, true); struct N *q = c ? a : b; "
        "struct N *r = c ? b : a; if (q->n != nullptr) { struct N *y = &*q->n; sink(_Take(r->n)); "
        "return y->v; } return 0; }\n" },
    { "d1", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *a = pick(w, false); struct N *b = pick(w, true); "
        "struct N *q = c ? a : b; struct N *r = c ? b : a; if (q->n != nullptr) { int32_t *y = &q->n->v; "
        "r = nullptr == q->n ? q : r; int32_t k = r->v; *y = 5; return k; } return 0; }\n" },
};

static constexpr char reference_prelude26[] =
    "#include <stdint.h>\n"
    "#include <stddef.h>\n"
    "struct N { struct N *_Owned _Nullable n; int32_t v; int32_t w; }; struct W { struct N *a; }; "
    "static void sink(struct N *_Owned _Nullable x) { } static struct N *deeper(struct N *m) { "
    "if (m->n != nullptr) { return &*m->n; } return m; } static struct N *pick(struct W *w, "
    "bool deep) { if (deep) { if (w->a->n != nullptr) { return &*w->a->n; } } return w->a; }\n";

static const ReferenceCase reference_group26[] = {
    { "e1", "SC0401",
        "int32_t f(struct N *t, bool c) { struct N *k = deeper(t); struct N *m = c ? k : t; "
        "struct N *j = deeper(m); sink(_Take(j->n)); return k->v; }\n" },
    { "e2", "SC0401",
        "int32_t f(struct N *t, bool c) { struct N *k = deeper(t); struct N *j = c ? k : t; "
        "sink(_Take(j->n)); return k->v; }\n" },
    { "e3", "SC0405",
        "int32_t f(struct N *(*g)(struct N *), struct N *t, bool c) { struct N *k = g(t); "
        "struct N *m = c ? k : t; struct N *j = g(m); sink(_Take(j->n)); return k->v; }\n" },
    { "e4", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *k = pick(w, true); struct N *j = c ? k : pick(w, "
        "false); sink(_Take(j->n)); return k->v; }\n" },
    { "e5", "SC0401",
        "int32_t f(struct W *w) { struct N *k = pick(w, true); struct N *j = pick(w, false); "
        "sink(_Take(j->n)); return k->v; }\n" },
    { "e6", "SC0401",
        "static struct N *ch(struct N *a, struct N *b, bool c) { return c ? a : b; } "
        "int32_t f(struct W *w, bool c) { struct N *k = pick(w, true); struct N *j = ch(k, pick(w, "
        "false), c); sink(_Take(j->n)); return k->v; }\n" },
    { "e7", "SC0401",
        "static struct N *ch(struct N *const a, struct N *const b, bool c) { return c ? a : b; } "
        "int32_t f(struct W *w, bool c) { struct N *t = pick(w, false); struct N *k = pick(w, true); "
        "struct N *m = c ? k : t; struct N *j = deeper(m); sink(_Take(j->n)); return k->v; }\n" },
    { "e8", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *t = pick(w, false); struct N *k = pick(w, true); "
        "struct N *m = c ? k : t; sink(_Take(m->n)); return k->v; }\n" },
    { "e9", "SC0401",
        "int32_t f(struct W *w, bool c) { struct N *t = pick(w, false); struct N *k = pick(w, true); "
        "struct N *q = c ? k : t; struct N *r = c ? t : k; sink(_Take(q->n)); return r->v; }\n" },
};

static const ReferenceGroup reference_groups[] = {
    { "mutex behind a pointer or copied", reference_prelude1, reference_group1, sizeof reference_group1 / sizeof *reference_group1 },
    { "contract and guard", reference_prelude2, reference_group2, sizeof reference_group2 / sizeof *reference_group2 },
    { "guard that outlives its mutex", reference_prelude3, reference_group3, sizeof reference_group3 / sizeof *reference_group3 },
    { "valid guards and threads", reference_prelude4, reference_group4, sizeof reference_group4 / sizeof *reference_group4 },
    { "guard of a mutex in an owned object", reference_prelude5, reference_group5, sizeof reference_group5 / sizeof *reference_group5 },
    { "guards and threads", reference_prelude6, reference_group6, sizeof reference_group6 / sizeof *reference_group6 },
    { "references that a thread has", reference_prelude7, reference_group7, sizeof reference_group7 / sizeof *reference_group7 },
    { "records that a thread has", reference_prelude8, reference_group8, sizeof reference_group8 / sizeof *reference_group8 },
    { "calls through function pointers", reference_prelude9, reference_group9, sizeof reference_group9 / sizeof *reference_group9 },
    { "references in records", reference_prelude10, reference_group10, sizeof reference_group10 / sizeof *reference_group10 },
    { "one object by two ways", reference_prelude11, reference_group11, sizeof reference_group11 / sizeof *reference_group11 },
    { "one object from two calls", reference_prelude12, reference_group12, sizeof reference_group12 / sizeof *reference_group12 },
    { "one object by two deep ways", reference_prelude13, reference_group13, sizeof reference_group13 / sizeof *reference_group13 },
    { "writes through results", reference_prelude14, reference_group14, sizeof reference_group14 / sizeof *reference_group14 },
    { "lists and trees", reference_prelude15, reference_group15, sizeof reference_group15 / sizeof *reference_group15 },
    { "references in owned memory", reference_prelude16, reference_group16, sizeof reference_group16 / sizeof *reference_group16 },
    { "deep fields and destructors", reference_prelude17, reference_group17, sizeof reference_group17 / sizeof *reference_group17 },
    { "facts about one object by two ways", reference_prelude18, reference_group18, sizeof reference_group18 / sizeof *reference_group18 },
    { "cursors", reference_prelude19, reference_group19, sizeof reference_group19 / sizeof *reference_group19 },
    { "argument that a later argument changes", reference_prelude20, reference_group20, sizeof reference_group20 / sizeof *reference_group20 },
    { "deeper memory beside a merged cursor", reference_prelude21, reference_group21, sizeof reference_group21 / sizeof *reference_group21 },
    { "results of function pointers", reference_prelude22, reference_group22, sizeof reference_group22 / sizeof *reference_group22 },
    { "a merged cursor and a call result", reference_prelude23, reference_group23, sizeof reference_group23 / sizeof *reference_group23 },
    { "two call results that change places", reference_prelude24, reference_group24, sizeof reference_group24 / sizeof *reference_group24 },
    { "two references that change places", reference_prelude25, reference_group25, sizeof reference_group25 / sizeof *reference_group25 },
    { "possible sources of a call result", reference_prelude26, reference_group26, sizeof reference_group26 / sizeof *reference_group26 },
};
