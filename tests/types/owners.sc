#include "safec23.h"
#include <stddef.h>
#include <stdlib.h>
#include <stdint.h>
struct S { int64_t v; }; struct P { int *p; }; struct F { int64_t v; };
typedef int Row[3]; typedef int Row2[2]; typedef Row Grid[2]; typedef const int CRow[3];
typedef int (*Fn)(int v); typedef int (*Sum)(const int[_Slice] s);
static int add(int v) { return v + 1; }
static int total(const int[_Slice] s) { int n = 0; for (size_t i = 0; i < s.len; ++i) n += s[i]; return n; }
static void pi(int64_t v) { sc_print_i64(v); sc_print(" "); }
/* W prints its number when it is dropped */
[[sc::drop(kill)]] struct W { int a; }; static void kill(struct W *w) { sc_print("~"); pi(w->a); }
static struct W mk(int a) { pi(a); return (struct W){ a }; }
struct G { struct W x; int n; struct W y; }; static struct G mg(int a) { return (struct G){ mk(a), a, mk(a + 1) }; }
static int see(const struct W *w) { return w->a; }
static void eatw(struct W w) { sc_print("eat "); (void)w; }
static struct W *_Owned hw(struct W *_Owned p) { return p; }
static struct W *_Owned _Nullable nw(struct W *_Owned _Nullable p) { return p; }
[[sc::drop(kr)]] struct R { const int *q; }; static void kr(struct R *r) { sc_print("r"); pi(*r->q); } static struct W[_Slice] _Owned hs(struct W[_Slice] _Owned s) { return s; } static struct R *_Owned hr(struct R *_Owned r) { return r; }

static ScMutex mu_lock_01 = {};
[[sc::guarded_by(mu_lock_01)]] static int st_lock_01 = 10;
static int rs_lock_01(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_01); int v = st_lock_01; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_01(ScLockGuard g) { return g; }
struct LH_lock_01 { ScLockGuard g; int n; };
int case_lock_01(void) {
    sc_lock_acquire(&mu_lock_01);
    pi(rs_lock_01());
    (void)sc_lock_acquire(&mu_lock_01);
    pi(rs_lock_01());
    return 0;
}

static ScMutex mu_lock_05 = {};
[[sc::guarded_by(mu_lock_05)]] static int st_lock_05 = 10;
static int rs_lock_05(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_05); int v = st_lock_05; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_05(ScLockGuard g) { return g; }
struct LH_lock_05 { ScLockGuard g; int n; };
int case_lock_05(void) {
    int k = 1;
    (void)(k ? sc_lock_acquire(&mu_lock_05) : sc_lock_acquire(&mu_lock_05));
    pi(rs_lock_05());
    return 0;
}

static ScMutex mu_lock_07 = {};
[[sc::guarded_by(mu_lock_07)]] static int st_lock_07 = 10;
static int rs_lock_07(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_07); int v = st_lock_07; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_07(ScLockGuard g) { return g; }
struct LH_lock_07 { ScLockGuard g; int n; };
int case_lock_07(void) {
    ScLockGuard g = sc_lock_acquire(&mu_lock_07);
    (void)idg_lock_07(g);
    pi(rs_lock_07());
    return 0;
}

static ScMutex mu_lock_08 = {};
[[sc::guarded_by(mu_lock_08)]] static int st_lock_08 = 10;
static int rs_lock_08(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_08); int v = st_lock_08; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_08(ScLockGuard g) { return g; }
struct LH_lock_08 { ScLockGuard g; int n; };
int case_lock_08(void) {
    (void)(struct LH_lock_08){ sc_lock_acquire(&mu_lock_08), 1 }.n;
    pi(rs_lock_08());
    return 0;
}

static ScMutex mu_lock_11 = {};
[[sc::guarded_by(mu_lock_11)]] static int st_lock_11 = 10;
static int rs_lock_11(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_11); int v = st_lock_11; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_11(ScLockGuard g) { return g; }
struct LH_lock_11 { ScLockGuard g; int n; };
int case_lock_11(void) {
    { ScLockGuard g = sc_lock_acquire(&mu_lock_11);
    st_lock_11 = 3;
    pi(st_lock_11);
    } pi(rs_lock_11());
    return 0;
}

static ScMutex mu_lock_14 = {};
[[sc::guarded_by(mu_lock_14)]] static int st_lock_14 = 10;
static int rs_lock_14(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_14); int v = st_lock_14; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_14(ScLockGuard g) { return g; }
struct LH_lock_14 { ScLockGuard g; int n; };
int case_lock_14(void) {
    for (int i = 0;
    i < 1;
    ++i) { (void)idg_lock_14(sc_lock_acquire(&mu_lock_14));
    pi(rs_lock_14());
    }
    return 0;
}

static ScMutex mu_lock_17 = {};
[[sc::guarded_by(mu_lock_17)]] static int st_lock_17 = 10;
static int rs_lock_17(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_17); int v = st_lock_17; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_17(ScLockGuard g) { return g; }
struct LH_lock_17 { ScLockGuard g; int n; };
int case_lock_17(void) {
    int k = 1;
    ScLockGuard h = k ? sc_lock_acquire(&mu_lock_17) : sc_lock_acquire(&mu_lock_17);
    st_lock_17 = 1;
    pi(st_lock_17);
    return 0;
}

static ScMutex mv_lock_19 = {};
static ScMutex mu_lock_19 = {};
[[sc::guarded_by(mu_lock_19)]] static int st_lock_19 = 10;
static int rs_lock_19(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_19); int v = st_lock_19; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_19(ScLockGuard g) { return g; }
struct LH_lock_19 { ScLockGuard g; int n; };
int case_lock_19(void) {
    ScLockGuard g = sc_lock_acquire(&mu_lock_19);
    st_lock_19 = 3;
    pi(st_lock_19);
    st_lock_19 = 10;
    g = sc_lock_acquire(&mv_lock_19);
    pi(rs_lock_19());
    return 0;
}

static ScMutex mv_lock_21 = {};
static ScMutex mu_lock_21 = {};
[[sc::guarded_by(mu_lock_21)]] static int st_lock_21 = 10;
static int rs_lock_21(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_21); int v = st_lock_21; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_21(ScLockGuard g) { return g; }
struct LH_lock_21 { ScLockGuard g; int n; };
int case_lock_21(void) {
    ScLockGuard g = sc_lock_acquire(&mv_lock_21);
    int k = 1;
    g = k ? sc_lock_acquire(&mu_lock_21) : sc_lock_acquire(&mu_lock_21);
    st_lock_21 = 3;
    pi(st_lock_21);
    pi(st_lock_21);
    return 0;
}

static ScMutex mu_lock_23 = {};
[[sc::guarded_by(mu_lock_23)]] static int st_lock_23 = 10;
static int rs_lock_23(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_23); int v = st_lock_23; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_23(ScLockGuard g) { return g; }
struct LH_lock_23 { ScLockGuard g; int n; };
int case_lock_23(void) {
    ScLockGuard g = sc_lock_acquire(&mu_lock_23);
    (void)g;
    st_lock_23 = 3;
    pi(st_lock_23);
    return 0;
}

static ScMutex mu_lock_26 = {};
[[sc::guarded_by(mu_lock_26)]] static int st_lock_26 = 10;
static int rs_lock_26(void) { ScLockGuard g = sc_lock_acquire(&mu_lock_26); int v = st_lock_26; sc_lock_unlock(g); return v; }
static ScLockGuard idg_lock_26(ScLockGuard g) { return g; }
struct LH_lock_26 { ScLockGuard g; int n; };
int case_lock_26(void) {
    for (int i = 0;
    i < 2;
    sc_lock_acquire(&mu_lock_26)) { ++i;
    } ScLockGuard g = sc_lock_acquire(&mu_lock_26);
    st_lock_26 = 1;
    pi(st_lock_26);
    return 0;
}

int case_owner_01(struct W *_Owned p, struct W *_Owned q) {
    hw(p);
    pi(9);
    return 0;
}

int case_owner_02(struct W *_Owned p, struct W *_Owned q) {
    (void)hw(p);
    pi(9);
    return 0;
}

int case_owner_03(struct W *_Owned p, struct W *_Owned q) {
    int x = hw(p)->a;
    pi(x);
    return 0;
}

int case_owner_04(struct W *_Owned p, struct W *_Owned q) {
    int x = (*hw(p)).a;
    pi(x);
    return 0;
}

int case_owner_05(struct W *_Owned p, struct W *_Owned q) {
    int x = see(&*hw(p));
    pi(x);
    return 0;
}

int case_owner_06(struct W *_Owned p, struct W *_Owned q) {
    nw(nullptr);
    pi(9);
    return 0;
}

int case_owner_07(struct W *_Owned p, struct W *_Owned q) {
    struct W *_Owned _Nullable r = p;
    _Take(r);
    pi(9);
    return 0;
}

int case_owner_08(struct W *_Owned p, struct W *_Owned q) {
    if (nw(p) != nullptr) pi(9);
    return 0;
}

int case_owner_09(struct W *_Owned p, struct W *_Owned q) {
    if (nw(p)) pi(9);
    return 0;
}

int case_owner_10(struct W *_Owned p, struct W *_Owned q) {
    int x = p->a + see(&*hw(q));
    pi(x);
    return 0;
}

int case_owner_11(struct W *_Owned p, struct W *_Owned q) {
    int x = see(&*hw(p)) + see(&*hw(q));
    pi(x);
    return 0;
}

static const int *in_owner_17(const struct W *w) { return &w->a; }
int case_owner_17(struct W *_Owned p, struct W *_Owned q) {
    pi(*in_owner_17(&*hw(p)));
    return 0;
}

int case_owner_20(struct W *_Owned p, struct W *_Owned q) {
    int k = 0;
    if (k && hw(p)->a) pi(1);
    pi(9);
    return 0;
}

static int g_owner_21(struct W *_Owned p) { return hw(p)->a; }
int case_owner_21(struct W *_Owned p, struct W *_Owned q) {
    pi(g_owner_21(p));
    return 0;
}

static void sink_owner_22(struct W *_Owned p) { (void)p; }
int case_owner_22(struct W *_Owned p, struct W *_Owned q) {
    sink_owner_22(hw(p));
    pi(9);
    return 0;
}

static int set_owner_24(struct W *w) { w->a = 5; return 5; }
int case_owner_24(struct W *_Owned p, struct W *_Owned q) {
    pi(set_owner_24(&*hw(p)));
    return 0;
}

static const int *in_owner_25(const struct W *w) { return &w->a; }
int case_owner_25(struct W *_Owned p, struct W *_Owned q) {
    int x = *in_owner_25(&*hw(p));
    pi(x);
    pi(9);
    return 0;
}

struct N_owner_26 { int *_Owned _Nullable v; };
static struct N_owner_26 mn_owner_26(void) { return (struct N_owner_26){ nullptr }; }
int case_owner_26(struct W *_Owned p, struct W *_Owned q) {
    (void)mn_owner_26();
    pi(9);
    return 0;
}

struct N_owner_27 { struct W *_Owned _Nullable v; int n; };
static struct N_owner_27 mn_owner_27(struct W *_Owned p) { return (struct N_owner_27){ p, 9 }; }
int case_owner_27(struct W *_Owned p, struct W *_Owned q) {
    int x = mn_owner_27(p).n;
    pi(x);
    return 0;
}

struct N_owner_28 { struct W *_Owned v; int n; };
static struct N_owner_28 mn_owner_28(struct W *_Owned p) { return (struct N_owner_28){ p, 9 }; }
int case_owner_28(struct W *_Owned p, struct W *_Owned q) {
    int x = mn_owner_28(p).v->a;
    pi(x);
    return 0;
}

struct N_owner_30 { struct W *_Owned v; int n; };
static struct N_owner_30 mn_owner_30(struct W *_Owned p) { return (struct N_owner_30){ p, 9 }; }
int case_owner_30(struct W *_Owned p, struct W *_Owned q) {
    struct W *_Owned r = mn_owner_30(p).v;
    { struct W *_Owned s = r;
    (void)s;
    } pi(9);
    return 0;
}

int case_owner_31(struct W *_Owned p, struct W *_Owned q) {
    p = q;
    hw(p);
    pi(9);
    return 0;
}

int case_owner_33(struct W *_Owned p, struct W *_Owned q) {
    int k = 1;
    (void)(k ? hw(q) : hw(p));
    return 0;
}

int case_owner_34(struct W *_Owned p, struct W *_Owned q) {
    int k = 1;
    int x = (k ? hw(q) : hw(p))->a;
    pi(x);
    return 0;
}

static int g_owner_35(struct W *_Owned p) { defer pi(1); return hw(p)->a; }
int case_owner_35(struct W *_Owned p, struct W *_Owned q) {
    (void)g_owner_35(p);
    return 0;
}

struct N_field_03 { struct W *_Owned v; int n; };
static const int *f_field_03(const struct N_field_03 *n) { return &n->v->a; }
int case_field_03(struct W *_Owned p, struct W *_Owned q) {
    struct N_field_03 n = { p, 1 };
    pi(*f_field_03(&n));
    { struct W *_Owned z = q;
    (void)z;
    }
    return 0;
}

struct N_field_07 { struct W *_Owned v; int n; };
static struct N_field_07 mn_field_07(struct W *_Owned p) { return (struct N_field_07){ p, 9 }; }
int case_field_07(struct W *_Owned p, struct W *_Owned q) {
    pi(*&mn_field_07(p).v->a);
    return 0;
}

struct N_field_10 { struct W *_Owned v; struct W *_Owned w; };
static struct N_field_10 mn_field_10(struct W *_Owned p, struct W *_Owned q) { return (struct N_field_10){ q, p }; }
int case_field_10(struct W *_Owned p, struct W *_Owned q) {
    (void)mn_field_10(p, q);
    pi(5);
    return 0;
}

struct N_field_11 { struct W *_Owned v; struct W *_Owned w; };
static struct N_field_11 mn_field_11(struct W *_Owned p, struct W *_Owned q) { return (struct N_field_11){ q, p }; }
int case_field_11(struct W *_Owned p, struct W *_Owned q) {
    struct W *_Owned r = mn_field_11(p, q).v;
    pi(r->a);
    pi(5);
    return 0;
}

struct I_field_12 { struct W *_Owned v; };
struct N_field_12 { struct I_field_12 i; struct W *_Owned w; };
static struct N_field_12 mn_field_12(struct W *_Owned p, struct W *_Owned q) { return (struct N_field_12){ { q }, p }; }
int case_field_12(struct W *_Owned p, struct W *_Owned q) {
    struct W *_Owned r = mn_field_12(p, q).i.v;
    pi(r->a);
    pi(5);
    return 0;
}

struct N_field_13 { struct W *_Owned v; int n; };
static struct N_field_13 mn_field_13(struct W *_Owned p) { return (struct N_field_13){ p, 9 }; }
static struct W *_Owned tk_field_13(struct W *_Owned p, int n) { pi(n); return p; }
int case_field_13(struct W *_Owned p, struct W *_Owned q) {
    struct W *_Owned r = tk_field_13(p, mn_field_13(q).v->a);
    pi(r->a);
    pi(5);
    return 0;
}

struct N_field_15 { struct W *_Owned v; };
static struct N_field_15 mn_field_15(struct W *_Owned p) { return (struct N_field_15){ p }; }
int case_field_15(struct W *_Owned p, struct W *_Owned q) {
    int k = 1;
    struct W *_Owned r = (k ? mn_field_15(p) : mn_field_15(q)).v;
    pi(9);
    (void)r;
    return 0;
}

static int rd_field_16(const struct W *w) { return w->a; }
int case_field_16(struct W *_Owned p, struct W *_Owned q) {
    int k = 0;
    pi(rd_field_16(&*(k ? hw(q) : hw(p))));
    pi(9);
    return 0;
}

struct N_field_19 { struct W *_Owned v[2]; int n; };
static const int *f_field_19(const struct N_field_19 *n, size_t i) { return &n->v[i]->a; }
int case_field_19(struct W *_Owned p, struct W *_Owned q) {
    struct N_field_19 n = { { p, q }, 1 };
    pi(*f_field_19(&n, (size_t)0));
    pi(*f_field_19(&n, (size_t)1));
    return 0;
}

struct N_field_20 { struct W *_Owned v; int n; };
static void s_field_20(struct N_field_20 *n, int x) { n->v->a = x; }
static struct W *_Noescape g_field_20(struct N_field_20 *n) { return &*n->v; }
int case_field_20(struct W *_Owned p, struct W *_Owned q) {
    { struct N_field_20 n = { p, 1 };
    s_field_20(&n, 7);
    pi(n.v->a);
    } (void)q;
    return 0;
}

struct O_field_23 { struct N_field_23 *_Owned _Nullable i; };
struct N_field_23 { struct W *_Owned v; int n; };
static const int *f_field_23(const struct N_field_23 *n) { const struct W *w = &*n->v; return &w->a; }
int case_field_23(struct W *_Owned p, struct W *_Owned q) {
    struct N_field_23 n = { p, 1 };
    const int *k = f_field_23(&n);
    pi(*k);
    (void)q;
    return 0;
}

int case_view_01(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    pi(9);
    return 0;
}

int case_view_02(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    hs(s);
    pi(9);
    return 0;
}

int case_view_03(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    pi(hs(s)[1].a);
    pi(9);
    return 0;
}

int case_view_04(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    pi((int64_t)hs(s).len);
    pi(9);
    return 0;
}

int case_view_07(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    hr(r);
    pi(9);
    return 0;
}

int case_view_08(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    pi(*hr(r)->q);
    pi(9);
    return 0;
}

int case_view_09(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    const int *k = hr(r)->q;
    pi(*k);
    return 0;
}

struct H_view_19 { struct W[_Slice] _Owned s; };
static struct H_view_19 mh_view_19(struct W[_Slice] _Owned s) { return (struct H_view_19){ s }; }
int case_view_19(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    pi(mh_view_19(s).s[1].a);
    pi(9);
    return 0;
}

struct H_view_22 { struct W[_Slice] _Owned s; };
static const struct W *g_view_22(const struct H_view_22 *h) { return &h->s[0]; }
int case_view_22(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    struct H_view_22 h = { s };
    pi(g_view_22(&h)->a);
    return 0;
}

struct H_view_23 { struct W[_Slice] _Owned s; };
static const struct W[_Slice] g_view_23(const struct H_view_23 *h) { return h->s[0..2]; }
int case_view_23(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    struct H_view_23 h = { s };
    pi((int64_t)g_view_23(&h).len);
    return 0;
}

struct V_through_4 { int a; int b; };
struct K_through_4 { struct V_through_4 *k; };
int case_through_4(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    struct V_through_4 v = { 1, 2 };
    struct K_through_4 h = { &v };
    const int *z = &h.k->a;
    h.k->b = 3;
    pi(*z);
    return 0;
}

struct V_through_5 { int a; int b; };
struct K_through_5 { struct V_through_5 *k; };
int case_through_5(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    struct V_through_5 v = { 1, 2 };
    struct K_through_5 h = { &v };
    const int *z = &h.k->a;
    struct V_through_5 *m = h.k;
    m->b = 3;
    pi(*z);
    return 0;
}

struct K_through_d { struct W *k; };
static const int *f_through_d(const struct K_through_d *h) { return &h->k->a; }
int case_through_d(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    int zz = 0;
    const int *z = &zz;
    { struct K_through_d h = { &*p };
    z = f_through_d(&h);
    } pi(*z);
    return 0;
}

struct K_through_e { struct W *k; };
int case_through_e(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    int zz = 0;
    const int *z = &zz;
    { struct K_through_e h = { &*p };
    z = &h.k->a;
    } pi(*z);
    return 0;
}

struct A_array_8 { int v[2]; int n; };
static struct A_array_8 *ia_array_8(struct A_array_8 *a) { return a; }
static void fill_array_8(int v[2], int n) { v[0] = n; }
int case_array_8(struct W *_Owned p, struct W *_Owned q, struct W[_Slice] _Owned s, struct R *_Owned r) {
    struct A_array_8 a = { { 1, 2 }, 2 };
    fill_array_8(ia_array_8(&a)->v, 2);
    pi(a.v[0]);
    fill_array_8(a.v, 9);
    pi(a.v[0]);
    return 0;
}

struct N_taken_01 { struct W *_Owned _Nullable v; };
int case_taken_01(struct W *_Owned p, struct W *_Owned q) {
    struct N_taken_01 n = { p };
    _Take(n.v);
    pi(9);
    (void)q;
    return 0;
}

struct N_taken_02 { struct W *_Owned _Nullable v; };
int case_taken_02(struct W *_Owned p, struct W *_Owned q) {
    struct N_taken_02 n = { p };
    (void)_Take(n.v);
    pi(9);
    (void)q;
    return 0;
}

typedef struct W *_Owned (*Hw_taken_03)(struct W *_Owned p);
int case_taken_03(struct W *_Owned p, struct W *_Owned q) {
    Hw_taken_03 f = hw;
    pi(f(p)->a);
    pi(9);
    return 0;
}

static int g_taken_04(struct W *_Owned p) { defer pi(9); return hw(p)->a; }
int case_taken_04(struct W *_Owned p, struct W *_Owned q) {
    pi(g_taken_04(p));
    return 0;
}

static int inc_taken_06(struct W *w) { w->a = 3; return w->a; }
int case_taken_06(struct W *_Owned p, struct W *_Owned q) {
    pi(inc_taken_06(&*hw(p)));
    pi(9);
    return 0;
}
