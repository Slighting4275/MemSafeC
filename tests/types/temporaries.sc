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

static void case_discard_01(void) {
    mk(1);
    pi(9);
}

static void case_discard_02(void) {
    (void)mk(1);
    pi(9);
}

static void case_discard_03(void) {
    (void)mk(1).a;
    pi(9);
}

static void case_discard_04(void) {
    int x = mk(1).a;
    pi(x);
    pi(9);
}

static void case_discard_05(void) {
    pi(mk(1).a);
    pi(9);
}

static void case_discard_06(void) {
    int x = mk(1).a + mk(2).a;
    pi(x);
}

static void case_discard_07(void) {
    if (mk(1).a == 1) pi(2);
}

static void case_discard_08(void) {
    if (mk(1).a == 7) { pi(1);
    } else pi(2);
}

static void case_discard_09(void) {
    int i = 0;
    while (mk(i).a < 2) ++i;
    pi(9);
}

static void case_discard_10(void) {
    for (int i = 0;
    mk(i).a < 2;
    ++i) { } pi(9);
}

static void case_discard_11(void) {
    for (int i = 0;
    i < 2;
    i += mk(5).a - 4) { pi(i);
    } pi(9);
}

static void case_discard_12(void) {
    int i;
    for (i = mk(5).a - 5;
    i < 2;
    ++i) { pi(i);
    } pi(9);
}

static void case_discard_13(void) {
    switch (mk(1).a) { case 1: pi(2);
    break;
    default: pi(3);
    }
}

static int g_discard_14(void) { return mk(1).a; }
static void case_discard_14(void) {
    pi(g_discard_14());
}

static void case_discard_16(void) {
    int k = 1;
    if (k && mk(1).a) pi(9);
}

static void case_discard_17(void) {
    int k = 0;
    if (!(k && mk(1).a)) pi(9);
}

static void case_discard_18(void) {
    for (int k = 1;
    k >= 0;
    --k) { int x = k ? mk(1).a : mk(2).a;
    (void)x;
    }
}

static void case_discard_19(void) {
    for (int k = 1;
    k >= 0;
    --k) (void)(k ? mk(1) : mk(2));
}

static void case_discard_20(void) {
    for (int k = 1;
    k >= 0;
    --k) { int x = (k ? mk(1) : mk(2)).a;
    (void)x;
    }
}

static void case_discard_21(void) {
    (void)(struct W){ 4 };
    pi(9);
}

static void case_discard_22(void) {
    int x = (struct W){ 4 }.a;
    pi(x);
}

static void case_discard_23(void) {
    mg(1);
    pi(9);
}

static void case_discard_24(void) {
    int x = mg(1).n;
    pi(x);
}

static void case_discard_25(void) {
    int x = mg(1).y.a;
    pi(x);
}

static void case_discard_36(void) {
    eatw(mk(1));
    pi(9);
}

static void case_discard_37(void) {
    struct W w = mk(1);
    w = mk(2);
}

static void case_discard_39(void) {
    int x = 0;
    x = mk(1).a;
    x += 8;
    pi(x);
}

static void case_discard_40(void) {
    int a[3] = { 7, 9, 8 };
    int x = a[(size_t)mk(1).a];
    pi(x);
}

static void case_discard_41(void) {
    size_t n = sizeof(mk(1));
    if (n == 4) pi(9);
}

static int two_discard_43(int a, int b) { return a + b; }
static void case_discard_43(void) {
    int x = two_discard_43(mk(1).a, mk(2).a);
    pi(x + 6);
}

static struct W sel_discard_44(int k) { return k ? mk(1) : mk(2); }
static void case_discard_44(void) {
    for (int k = 1;
    k >= 0;
    --k) (void)sel_discard_44(k).a;
}

static void case_discard_45(void) {
    int i = 0;
    do { ++i;
    } while (mk(1).a == 1 && i < 2);
    pi(9);
}

static void case_discard_46(void) {
    int i = 0;
    again: mk(1);
    if (i++ > 5) goto again;
    pi(9);
}

static void case_discard_47(void) {
    struct W w = { 5 };
    { int x = mk(1).a;
    pi(x);
    }
}

static void case_discard_48(void) {
    struct W w = { mk(1).a + 5 };
    pi(w.a);
}

static void case_discard_49(void) {
    struct W w = mg(1).x;
    pi(w.a);
}

static const int seven_static_03 = 7;
static const int *_Static g_static_03(void) { const int *q = &seven_static_03; return q; }
static void case_static_03(void) {
    pi(*g_static_03());
}

static const int seven_static_04 = 7;
static const int *_Static g_static_04(int k) { const int *q = &seven_static_04; const int *_Static s = &seven_static_04; if (k) q = s; return q; }
static void case_static_04(void) {
    pi(*g_static_04(0));
}

static const int seven_static_08 = 7;
static void keep_static_08(const int *_Static p) { pi(*p); }
static void case_static_08(void) {
    const int *q = &seven_static_08;
    keep_static_08(q);
}

struct H_static_12 { const int *_Static p; };
static const int seven_static_12 = 7;
static void case_static_12(void) {
    struct H_static_12 h = { &seven_static_12 };
    const int *q = &seven_static_12;
    h.p = q;
    pi(*h.p);
}

static const int seven_static_15 = 7;
static const int *_Static g_static_15(int k) { const int *q = &seven_static_15; const int *r = q; return k ? r : &seven_static_15; }
static void case_static_15(void) {
    pi(*g_static_15(1));
}

static const int seven_static_17 = 7;
static const int *_Static id_static_17(const int *_Static p) { return p; }
static void case_static_17(void) {
    const int *q = &seven_static_17;
    pi(*id_static_17(q));
}

static const int arr_static_18[3] = { 5, 7, 9 };
static const int *_Static g_static_18(size_t i) { const int *q = &arr_static_18[i]; return q; }
static void case_static_18(void) {
    pi(*g_static_18(1));
}

[[sc::drop(rd_reads_02)]] struct RW_reads_02 { const int *q; int n; };
static void rd_reads_02(struct RW_reads_02 *r) { pi(*r->q); }
static struct RW_reads_02 mr_reads_02(const int *q) { return (struct RW_reads_02){ q, 1 }; }
static void case_reads_02(void) {
    int x = 4;
    int n = mr_reads_02(&x).n;
    x = 5;
    pi(n);
}

[[sc::drop(rd_reads_03)]] struct RW_reads_03 { const int *q; int n; };
static void rd_reads_03(struct RW_reads_03 *r) { pi(*r->q); }
static struct RW_reads_03 mr_reads_03(const int *q) { return (struct RW_reads_03){ q, 1 }; }
static void case_reads_03(void) {
    int x = 4;
    const int *k = mr_reads_03(&x).q;
    pi(*k);
}

struct A2_reads_08 { int v[2]; struct W w; };
static struct A2_reads_08 ma_reads_08(void) { return (struct A2_reads_08){ { 7, 8 }, mk(1) }; }
static void case_reads_08(void) {
    pi(ma_reads_08().v[1]);
}

struct W2_order_01 { struct W w; };
static struct W2_order_01 m2_order_01(int a) { return (struct W2_order_01){ mk(a) }; }
static void case_order_01(void) {
    int n = m2_order_01(1).w.a + m2_order_01(2).w.a;
    pi(n + 6);
}

static int n3_order_02(int a, int b, int c) { return a + b + c; }
static void case_order_02(void) {
    (void)n3_order_02(mk(1).a, mk(2).a, mk(3).a);
}

static void e2_order_03(int a, struct W w) { sc_print("eat "); (void)w; (void)a; }
static void case_order_03(void) {
    e2_order_03(mk(1).a, mk(2));
}

static struct W wr_order_04(int a) { return mk(a); }
static void case_order_04(void) {
    (void)wr_order_04(mk(1).a + 1);
}

static int u_order_05(int a) { struct W w = mk(a); return w.a; }
static void case_order_05(void) {
    u_order_05(1);
    u_order_05(2);
}

static void case_order_06(void) {
    { int n = mk(1).a;
    pi(n);
    pi(n);
    }
}

static void case_order_07(void) {
    struct W a[2] = { mk(1), mk(2) };
    a[0] = mk(3);
}

static int f_order_08(int n) { defer pi(7); return n; }
static void case_order_08(void) {
    pi(7);
    pi(f_order_08(mk(1).a) + 6);
}

static void case_order_09(void) {
    int i = 0;
    while (++i < 3) { if (mk(i).a == 2) break;
    } pi(1);
}

static int h_order_10(int k) { if (k) return mk(1).a + mk(2).a; return 0; }
static void case_order_10(void) {
    pi(h_order_10(1) + 2);
}

static void case_order_12(void) {
    { mk(1);
    mk(2);
    } pi(9);
}

static void case_order_13(void) {
    int x = (mk(4).a > 3 && mk(4).a < 0) ? 0 : 1;
    pi(x);
}

static void case_order_14(void) {
    struct W w = mk(1);
    struct W *p = &w;
    (void)(mk(2).a + p->a);
}

static void case_order_15(void) {
    int *p;
    int x = 5;
    p = &x;
    pi(*p);
    *p = mk(1).a + 4;
    pi(x);
}

static void case_order_16(void) {
    int a[2] = { 0, 0 };
    a[(size_t)mk(1).a] = 2;
    pi(a[1]);
}

static void case_order_17(void) {
    int x = 5;
    x += mk(1).a;
    pi(x);
}

static const struct W *id_computed_07(const struct W *w) { return w; }
static void case_computed_07(void) {
    struct W w = mk(1);
    const int *q = &id_computed_07(&w)->a;
    if (*q != 1) pi(7);
}

static int[_Slice] all_computed_10(int[_Slice] s) { return s; }
static void case_computed_10(void) {
    int a[3] = { 1, 2, 3 };
    int *q = &all_computed_10(a[0..3])[1];
    *q = 7;
    pi(a[1]);
}

static const int seven_static_24 = 7;
static const int *f_static_24(void) { return &seven_static_24; }
static const int *_Static g_static_24(void) { return f_static_24(); }
static void case_static_24(void) {
    pi(*g_static_24());
}

static const int seven_static_27 = 7; 
static void case_static_27(void) {
    const int *_Static q = &seven_static_27;
    const int *r = q;
    q = r;
    pi(*q);
}

static int rd_noescape_02(const int *_Noescape p) { const int *q = p; return *q; }
static void case_noescape_02(void) {
    int x = 3;
    pi(rd_noescape_02(&x));
}

static struct W *id_computed_13(struct W *w) { return w; }
static void case_computed_13(void) {
    struct W w = mk(1);
    int *q = &id_computed_13(&w)->a;
    *q = 2;
    pi(w.a);
}

struct A2_computed_14 { int v[2]; };
static struct A2_computed_14 *id_computed_14(struct A2_computed_14 *w) { return w; }
static void case_computed_14(void) {
    struct A2_computed_14 w = { { 1, 2 } };
    pi(*&id_computed_14(&w)->v[0]);
    id_computed_14(&w)->v[0] = 5;
    pi(w.v[0]);
    const int[_Slice] s = id_computed_14(&w)->v[0..2];
    pi(s[0] + s[1]);
}

static void two_computed_16(const int *a, const int *b) { pi(*b); pi(*a); }
struct Q_computed_16 { int a; };
static const struct Q_computed_16 *id_computed_16(const struct Q_computed_16 *w) { return w; }
static void case_computed_16(void) {
    struct Q_computed_16 w = { 1 };
    two_computed_16(&id_computed_16(&w)->a, &id_computed_16(&w)->a);
    w.a = 0;
}

static int *id_computed_18(int *w) { return w; }
static void set_computed_18(int *p, int v) { *p = v; }
static void case_computed_18(void) {
    int x = 1;
    set_computed_18(&*id_computed_18(&x), 3);
    pi(x);
}

static void case_nested_01(void) {
    struct W w = { 5 };
    int k = 0;
    pi((k ? w : mk(2)).a);
    pi(9);
}

static void case_nested_02(void) {
    struct W w = { 5 };
    int k = 1;
    pi((k ? w : mk(2)).a);
    pi(9);
}

static void case_nested_03(void) {
    pi(see(&(struct W){ 4 }));
    pi(9);
}

static void case_nested_04(void) {
    defer mk(1);
    pi(7);
}

static void case_nested_05(void) {
    if (mk(1).a < mk(2).a) pi(9);
}

static void case_nested_06(void) {
    int i = 0;
    while (mk(i + 1).a < 3) { pi(i);
    ++i;
    }
}

static void case_nested_07(void) {
    switch (mk(1).a) { case 1: pi(7);
    break;
    default: pi(8);
    break;
    }
}

static int g_nested_08(void) { return mk(1).a; }
static void case_nested_08(void) {
    pi(g_nested_08());
}

static int g_nested_09(void) { return mk(1).a + mk(2).a; }
static void case_nested_09(void) {
    pi(g_nested_09());
}

static void case_nested_10(void) {
    int x = mk(1).a + mk(2).a + mk(3).a;
    pi(x);
}

static void case_nested_11(void) {
    int k = 0;
    pi(k);
    (void)(k == 0 && mk(1).a == 1);
    (void)(k == 1 && mk(2).a == 1);
    pi(9);
}

static void case_nested_13(void) {
    for (int i = 1;
    i < 3;
    ++i) mk(i);
    pi(9);
}

static void case_nested_14(void) {
    int a[2] = { mk(3).a, 0 };
    a[(size_t)(mk(4).a - 4)] = 1;
    (void)a[0];
    pi(9);
}

[[sc::drop(rd_nested_18)]] struct RW_nested_18 { const int *q; };
static void rd_nested_18(struct RW_nested_18 *r) { pi(*r->q); sc_print("~ "); }
static struct RW_nested_18 mr_nested_18(const int *q) { return (struct RW_nested_18){ q }; }
static void case_nested_18(void) {
    int x = 3;
    const int *z = mr_nested_18(&x).q;
    pi(*z);
}

[[sc::drop(rd_nested_20)]] struct RW_nested_20 { int *q; };
static void rd_nested_20(struct RW_nested_20 *r) { *r->q += 1; }
static struct RW_nested_20 mr_nested_20(int *q) { return (struct RW_nested_20){ q }; }
static void case_nested_20(void) {
    int x = 3;
    mr_nested_20(&x);
    pi(x);
}

static void case_nested_21(void) {
    struct W w = mk(1);
    w.a = w.a;
    pi(9);
}

static void case_nested_22(void) {
    struct W w = mk(1);
    w = mk(2);
    pi(9);
}

static void case_nested_23(void) {
    struct W w = mk(1);
    w = (mk(3).a == 3) ? mk(2) : mk(4);
    pi(9);
}

static void case_nested_24(void) {
    (void)(int64_t)mk(1).a;
    pi(9);
}

static void case_nested_25(void) {
    (void)sizeof(mk(5).a);
    (void)mk(1);
    pi(9);
}

static void case_nested_26(void) {
    eatw(mk(5));
    pi(9);
}

static void eat2_nested_27(struct W w, int n) { sc_print("eat "); (void)w; (void)n; }
static void case_nested_27(void) {
    eat2_nested_27(mk(5), mk(6).a);
    pi(9);
}

static void case_nested_28(void) {
    { mk(1);
    mk(2);
    } pi(9);
}

static void case_nested_29(void) {
    mg(1);
    pi(9);
}

static void case_nested_30(void) {
    struct W w = { 5 };
    int k = 0;
    pi((k ? w : (struct W){ 3 }).a);
    pi(9);
}

static void case_nested_31(void) {
    struct W w = { 5 };
    int k = 0;
    (void)(k ? w : mk(2));
    (void)w.a;
    pi(9);
}

static void case_nested_32(void) {
    struct W w = { 5 };
    int k = 0;
    pi((k == 1 ? w : k ? w : mk(2)).a);
    pi(9);
}

static void case_nested_33(void) {
    { defer mk(2);
    mk(1).a;
    } pi(9);
}

enum K_tagged_01 : uint8_t { KN_tagged_01 = 0, KW_tagged_01 = 1 };
[[sc::tagged_by(tag)]] struct U_tagged_01 { enum K_tagged_01 tag; union { [[sc::when(KN_tagged_01)]] int n;
[[sc::when(KW_tagged_01)]] struct W w; }; };
static struct U_tagged_01 mu_tagged_01(int a) { return (struct U_tagged_01){ .tag = KW_tagged_01, .w = mk(a) }; }
static void case_tagged_01(void) {
    (void)mu_tagged_01(1);
    pi(9);
}

enum K_tagged_02 : uint8_t { KN_tagged_02 = 0, KW_tagged_02 = 1 };
[[sc::tagged_by(tag)]] struct U_tagged_02 { enum K_tagged_02 tag; union { [[sc::when(KN_tagged_02)]] int n;
[[sc::when(KW_tagged_02)]] struct W w; }; };
static struct U_tagged_02 mu_tagged_02(int a) { return (struct U_tagged_02){ .tag = KN_tagged_02, .n = a }; }
static void case_tagged_02(void) {
    (void)mu_tagged_02(1);
    pi(9);
}

enum K_tagged_03 : uint8_t { KN_tagged_03 = 0, KW_tagged_03 = 1 };
[[sc::tagged_by(tag)]] struct U_tagged_03 { enum K_tagged_03 tag; union { [[sc::when(KN_tagged_03)]] int n;
[[sc::when(KW_tagged_03)]] struct W w; }; };
static struct U_tagged_03 mu_tagged_03(int a) { return (struct U_tagged_03){ .tag = KW_tagged_03, .w = mk(a) }; }
static void case_tagged_03(void) {
    if (mu_tagged_03(1).tag == KW_tagged_03) pi(1);
    pi(9);
}

struct GA_nested_34 { struct W w[2]; };
static struct GA_nested_34 ga_nested_34(void) { return (struct GA_nested_34){ { mk(1), mk(2) } }; }
static void case_nested_34(void) {
    pi(ga_nested_34().w[1].a);
    pi(9);
}

typedef struct W (*Mk_nested_35)(int a);
static void case_nested_35(void) {
    Mk_nested_35 f = mk;
    f(1);
    pi(9);
}

static void case_nested_36(void) {
    int i = 0;
    do { } while (mk(i++).a < 2);
    pi(9);
}

static void case_nested_37(void) {
    (void)(struct G){ mk(1), 2, mk(3) };
    pi(9);
}

static void case_nested_38(void) {
    pi((struct G){ mk(1), 2, mk(3) }.n);
    pi(9);
}

static void case_nested_39(void) {
    for (mk(1);
    false;
    ) { } pi(0);
    pi(9);
}

static struct W pass_nested_41(struct W w, int n) { (void)n; return w; }
static void case_nested_41(void) {
    pi(pass_nested_41(mk(1), mk(2).a).a);
    pi(9);
}

static struct W mw_nested_43(void) { return mk(1); }
static void both_nested_43(int a, int b) { pi(a + b); }
static void case_nested_43(void) {
    both_nested_43(mw_nested_43().a, 4);
    pi(9);
}

static void case_nested_44(void) {
    (void)(mk(1).a + mk(2).a == mk(3).a + mk(4).a);
    pi(9);
}

static int g_nested_45(void) { struct W w = mk(1); return mk(2).a + 5; }
static void case_nested_45(void) {
    int x = g_nested_45();
    pi(x);
}

int main(void) {
    sc_print("discard_01 "); case_discard_01(); sc_print("\n");
    sc_print("discard_02 "); case_discard_02(); sc_print("\n");
    sc_print("discard_03 "); case_discard_03(); sc_print("\n");
    sc_print("discard_04 "); case_discard_04(); sc_print("\n");
    sc_print("discard_05 "); case_discard_05(); sc_print("\n");
    sc_print("discard_06 "); case_discard_06(); sc_print("\n");
    sc_print("discard_07 "); case_discard_07(); sc_print("\n");
    sc_print("discard_08 "); case_discard_08(); sc_print("\n");
    sc_print("discard_09 "); case_discard_09(); sc_print("\n");
    sc_print("discard_10 "); case_discard_10(); sc_print("\n");
    sc_print("discard_11 "); case_discard_11(); sc_print("\n");
    sc_print("discard_12 "); case_discard_12(); sc_print("\n");
    sc_print("discard_13 "); case_discard_13(); sc_print("\n");
    sc_print("discard_14 "); case_discard_14(); sc_print("\n");
    sc_print("discard_16 "); case_discard_16(); sc_print("\n");
    sc_print("discard_17 "); case_discard_17(); sc_print("\n");
    sc_print("discard_18 "); case_discard_18(); sc_print("\n");
    sc_print("discard_19 "); case_discard_19(); sc_print("\n");
    sc_print("discard_20 "); case_discard_20(); sc_print("\n");
    sc_print("discard_21 "); case_discard_21(); sc_print("\n");
    sc_print("discard_22 "); case_discard_22(); sc_print("\n");
    sc_print("discard_23 "); case_discard_23(); sc_print("\n");
    sc_print("discard_24 "); case_discard_24(); sc_print("\n");
    sc_print("discard_25 "); case_discard_25(); sc_print("\n");
    sc_print("discard_36 "); case_discard_36(); sc_print("\n");
    sc_print("discard_37 "); case_discard_37(); sc_print("\n");
    sc_print("discard_39 "); case_discard_39(); sc_print("\n");
    sc_print("discard_40 "); case_discard_40(); sc_print("\n");
    sc_print("discard_41 "); case_discard_41(); sc_print("\n");
    sc_print("discard_43 "); case_discard_43(); sc_print("\n");
    sc_print("discard_44 "); case_discard_44(); sc_print("\n");
    sc_print("discard_45 "); case_discard_45(); sc_print("\n");
    sc_print("discard_46 "); case_discard_46(); sc_print("\n");
    sc_print("discard_47 "); case_discard_47(); sc_print("\n");
    sc_print("discard_48 "); case_discard_48(); sc_print("\n");
    sc_print("discard_49 "); case_discard_49(); sc_print("\n");
    sc_print("static_03 "); case_static_03(); sc_print("\n");
    sc_print("static_04 "); case_static_04(); sc_print("\n");
    sc_print("static_08 "); case_static_08(); sc_print("\n");
    sc_print("static_12 "); case_static_12(); sc_print("\n");
    sc_print("static_15 "); case_static_15(); sc_print("\n");
    sc_print("static_17 "); case_static_17(); sc_print("\n");
    sc_print("static_18 "); case_static_18(); sc_print("\n");
    sc_print("reads_02 "); case_reads_02(); sc_print("\n");
    sc_print("reads_03 "); case_reads_03(); sc_print("\n");
    sc_print("reads_08 "); case_reads_08(); sc_print("\n");
    sc_print("order_01 "); case_order_01(); sc_print("\n");
    sc_print("order_02 "); case_order_02(); sc_print("\n");
    sc_print("order_03 "); case_order_03(); sc_print("\n");
    sc_print("order_04 "); case_order_04(); sc_print("\n");
    sc_print("order_05 "); case_order_05(); sc_print("\n");
    sc_print("order_06 "); case_order_06(); sc_print("\n");
    sc_print("order_07 "); case_order_07(); sc_print("\n");
    sc_print("order_08 "); case_order_08(); sc_print("\n");
    sc_print("order_09 "); case_order_09(); sc_print("\n");
    sc_print("order_10 "); case_order_10(); sc_print("\n");
    sc_print("order_12 "); case_order_12(); sc_print("\n");
    sc_print("order_13 "); case_order_13(); sc_print("\n");
    sc_print("order_14 "); case_order_14(); sc_print("\n");
    sc_print("order_15 "); case_order_15(); sc_print("\n");
    sc_print("order_16 "); case_order_16(); sc_print("\n");
    sc_print("order_17 "); case_order_17(); sc_print("\n");
    sc_print("computed_07 "); case_computed_07(); sc_print("\n");
    sc_print("computed_10 "); case_computed_10(); sc_print("\n");
    sc_print("static_24 "); case_static_24(); sc_print("\n");
    sc_print("static_27 "); case_static_27(); sc_print("\n");
    sc_print("noescape_02 "); case_noescape_02(); sc_print("\n");
    sc_print("computed_13 "); case_computed_13(); sc_print("\n");
    sc_print("computed_14 "); case_computed_14(); sc_print("\n");
    sc_print("computed_16 "); case_computed_16(); sc_print("\n");
    sc_print("computed_18 "); case_computed_18(); sc_print("\n");
    sc_print("nested_01 "); case_nested_01(); sc_print("\n");
    sc_print("nested_02 "); case_nested_02(); sc_print("\n");
    sc_print("nested_03 "); case_nested_03(); sc_print("\n");
    sc_print("nested_04 "); case_nested_04(); sc_print("\n");
    sc_print("nested_05 "); case_nested_05(); sc_print("\n");
    sc_print("nested_06 "); case_nested_06(); sc_print("\n");
    sc_print("nested_07 "); case_nested_07(); sc_print("\n");
    sc_print("nested_08 "); case_nested_08(); sc_print("\n");
    sc_print("nested_09 "); case_nested_09(); sc_print("\n");
    sc_print("nested_10 "); case_nested_10(); sc_print("\n");
    sc_print("nested_11 "); case_nested_11(); sc_print("\n");
    sc_print("nested_13 "); case_nested_13(); sc_print("\n");
    sc_print("nested_14 "); case_nested_14(); sc_print("\n");
    sc_print("nested_18 "); case_nested_18(); sc_print("\n");
    sc_print("nested_20 "); case_nested_20(); sc_print("\n");
    sc_print("nested_21 "); case_nested_21(); sc_print("\n");
    sc_print("nested_22 "); case_nested_22(); sc_print("\n");
    sc_print("nested_23 "); case_nested_23(); sc_print("\n");
    sc_print("nested_24 "); case_nested_24(); sc_print("\n");
    sc_print("nested_25 "); case_nested_25(); sc_print("\n");
    sc_print("nested_26 "); case_nested_26(); sc_print("\n");
    sc_print("nested_27 "); case_nested_27(); sc_print("\n");
    sc_print("nested_28 "); case_nested_28(); sc_print("\n");
    sc_print("nested_29 "); case_nested_29(); sc_print("\n");
    sc_print("nested_30 "); case_nested_30(); sc_print("\n");
    sc_print("nested_31 "); case_nested_31(); sc_print("\n");
    sc_print("nested_32 "); case_nested_32(); sc_print("\n");
    sc_print("nested_33 "); case_nested_33(); sc_print("\n");
    sc_print("tagged_01 "); case_tagged_01(); sc_print("\n");
    sc_print("tagged_02 "); case_tagged_02(); sc_print("\n");
    sc_print("tagged_03 "); case_tagged_03(); sc_print("\n");
    sc_print("nested_34 "); case_nested_34(); sc_print("\n");
    sc_print("nested_35 "); case_nested_35(); sc_print("\n");
    sc_print("nested_36 "); case_nested_36(); sc_print("\n");
    sc_print("nested_37 "); case_nested_37(); sc_print("\n");
    sc_print("nested_38 "); case_nested_38(); sc_print("\n");
    sc_print("nested_39 "); case_nested_39(); sc_print("\n");
    sc_print("nested_41 "); case_nested_41(); sc_print("\n");
    sc_print("nested_43 "); case_nested_43(); sc_print("\n");
    sc_print("nested_44 "); case_nested_44(); sc_print("\n");
    sc_print("nested_45 "); case_nested_45(); sc_print("\n");
    return 0;
}
