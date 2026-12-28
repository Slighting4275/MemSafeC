/* Expressions that both backends must compile and evaluate alike: operators,
 * const arrays, function pointers, `?:` on arrays, qualified results, `auto`,
 * `volatile`, and the order of evaluation, which is left to right except that
 * an assignment evaluates its value first unless its target has side effects.
 * tests/types/expressions.txt holds the expected output, one line per case. */
#include "safec23.h"
#include <stddef.h>
#include <stdint.h>

struct S { int64_t v; };
struct P { int *p; };
typedef int Row[3];
typedef int Row2[2];
typedef Row Grid[2];
typedef const int CRow[3];
typedef int (*Fn)(int v);
typedef int (*Sum)(const int[_Slice] s);

static int add(int v) { return v + 1; }
static int total(const int[_Slice] s) {
    int n = 0;
    for (size_t i = 0; i < s.len; ++i) n += s[i];
    return n;
}
static void pi(int64_t v) {
    sc_print(" ");
    sc_print_i64(v);
}

/* operators */

static void case_op_okarith(void) {
    double d = 2.5;
    int i = 4;
    pi((int64_t)(d + i) + 1);
    pi(d > 1 && i);
    pi(!i);
    pi(-d < 0);
    i /= 2;
    pi(i);
}

static void case_op_okcond(void) {
    int x = 1;
    int *_Nullable p = &x;
    if (p) pi(1);
    if (!p) pi(9);
    if (p && x) pi(2);
    double d = 0.5;
    if (d) pi(3);
}

static void case_op_nullif(void) {
    if (nullptr) pi(1);
    else pi(2);
}

static void case_op_strif(void) {
    if ("a") pi(1);
}

enum E_op_okenum : uint8_t { A_op_okenum, C_op_okenum };
static void case_op_okenum(void) {
    enum E_op_okenum e = C_op_okenum;
    pi(e + 2);
    if (e) pi(1);
}

static void case_op_okbit(void) {
    unsigned _BitInt(12) b = 4;
    b += 1;
    pi((int64_t)b);
}

static void case_op_nullc(void) {
    int *_Nullable p = nullptr;
    if (!p) pi(2);
    if (p) pi(3);
}

static void case_op_litc(void) {
    const char *s = "x";
    if (s) pi(2);
}

static void case_op_ptrand(void) {
    int x = 1;
    int *p = &x;
    bool b = p && x;
    pi(b + 1);
}

enum E_op_enumop : uint8_t { A_op_enumop, C_op_enumop };
static void case_op_enumop(void) {
    enum E_op_enumop e = C_op_enumop;
    pi(e + 2);
}

static void case_op_boolop(void) {
    bool a = true;
    bool b = false;
    pi(a | b);
}

/* const and arrays */

static void case_const_okread(void) {
    const Row r = {1,2,3};
    const int *p = &r[0];
    pi(*p);
    pi(total(r[0..]));
    Row w = {1,2,3};
    w[0] = 2;
    pi(w[0]);
}

typedef int[_Slice] Sl_const_okslw;
static void case_const_okslw(void) {
    int a[2] = {1,2};
    const Sl_const_okslw s = a[0..];
    s[0] = 9;
    pi(a[0]);
}

struct R_const_okmember { int a[2]; };
static void case_const_okmember(void) {
    struct R_const_okmember r = {{1, 2}};
    r.a[0] = 9;
    const struct R_const_okmember c = r;
    pi(c.a[0]);
    pi(c.a[1]);
}

static int first_const_okptrrow(const Row *r) { return (*r)[0]; }
static void case_const_okptrrow(void) {
    Row a = {4,5,6};
    pi(first_const_okptrrow(&a));
}

static int first_const_okptrrowc(const Row *r) { return (*r)[0]; }
static void case_const_okptrrowc(void) {
    const Row a = {4,5,6};
    const int b[3] = {7,8,9};
    (void)b;
    pi(first_const_okptrrowc(&a));
}

static int first_const_okptrmix(const Row *r) { return (*r)[0]; }
static void case_const_okptrmix(void) {
    const int b[3] = {7,8,9};
    pi(first_const_okptrmix(&b));
}

static void case_const_unqual(void) {
    const Row r = {1,2,3};
    typeof_unqual(r) w = {1,2,3};
    w[0] = 9;
    (void)r[0];
    pi(w[0]);
}

static void case_const_vol(void) {
    volatile Row r = {1,2,3};
    r[0] = 9;
    pi(r[0]);
}

/* Slots that hold slices or pointers to const: the record is assigned whole, and
 * so is each slot. */
struct R_const_slots { const int[_Slice] one; const int[_Slice] row[2]; const int[_Slice] grid[2][2]; const int *p[2]; };
struct W_const_slots { struct R_const_slots r[2]; };
static struct R_const_slots f_const_slots(const int[_Slice] v, const int *p) {
    return (struct R_const_slots){ v, { v, v[1..] }, { { v, v }, { v[1..], v } }, { p, p } };
}
static void case_const_slots(void) {
    int x[3] = {1,2,3};
    int y[2] = {4,5};
    struct R_const_slots a = f_const_slots(x[..], &x[0]);
    struct R_const_slots b = f_const_slots(y[..], &y[0]);
    a = b;
    pi(a.one[1]);
    pi(a.row[1][0]);
    pi(a.grid[1][0][0]);
    pi(*a.p[1]);
    a.row[1] = x[2..];
    a.grid[1][0] = x[..];
    a.p[1] = &x[1];
    pi(a.row[1][0]);
    pi((int64_t)a.grid[1][0].len);
    pi(*a.p[1]);
    pi(b.row[1][0]);
    struct W_const_slots w = { { a, b } };
    struct W_const_slots v = { { b, b } };
    v = w;
    pi(v.r[0].row[1][0]);
    w.r[1] = a;
    pi(w.r[1].grid[1][0][2]);
}

static size_t length_const_slotparam(const int[_Slice] s[_Slice]) { return s[0].len + s[1].len; }
static const int g_const_slotparam[3] = {7,8,9};
static void set_const_slotparam(const int[_Slice] s[2]) { s[1] = g_const_slotparam[1..]; }
static const int[_Slice] t_const_slotparam[2] = {};
static void case_const_slotparam(void) {
    const int[_Slice] s[2] = {};
    set_const_slotparam(s);
    pi(s[1][0]);
    pi((int64_t)length_const_slotparam(s[..]));
    pi((int64_t)length_const_slotparam(t_const_slotparam[..]));
}

struct C_const_cfieldinit { const int x; };
static void case_const_cfieldinit(void) {
    struct C_const_cfieldinit a = {1};
    struct C_const_cfieldinit b = a;
    pi(b.x);
}

static void case_const_unq(void) {
    const Row r = {1,2,3};
    typeof_unqual(r) q = {1,2,3};
    q[0] = 9;
    pi(q[0]);
    (void)r[0];
}

/* calls through function pointers */

static void case_call_star(void) {
    int a[3] = {1,2,3};
    Sum f = total;
    pi((*f)(a[0..]));
}

static void case_call_plain(void) {
    Fn f = add;
    pi((*f)(4));
}

static void case_call_stars(void) {
    Fn f = add;
    pi((**f)(4));
}

static void case_call_name(void) {
    pi((*add)(4));
}

static void case_call_amp(void) {
    pi((&add)(4));
}

struct Op_call_field { Fn f; };
static void case_call_field(void) {
    struct Op_call_field o = {.f = add};
    pi((*o.f)(4));
}

static int via_call_param(int (*f)(int v), int n) { return (*f)(n); }
static void case_call_param(void) {
    pi(via_call_param(add, 4));
}

static int sub_call_tern(int v) { return v - 1; }
static void case_call_tern(void) {
    bool k = true;
    pi((k ? add : sub_call_tern)(4));
}

static void case_call_value(void) {
    Fn f = add;
    Fn g = *f;
    pi(g(4));
}

static void case_call_addrstar(void) {
    Fn f = add;
    Fn g = &*f;
    pi(g(4));
}

static void case_call_valname(void) {
    Fn g = *add;
    pi(g(4));
}

static int inc2_call_tab(int v) { return v + 2; }
static void case_call_tab(void) {
    Fn t[2] = {add, inc2_call_tab};
    pi(t[0](4));
    pi((*t[1])(4));
}

static int via_call_narrow(int (*_Nullable f)(int v)) { if (f != nullptr) return (*f)(4); return 0; }
static void case_call_narrow(void) {
    pi(via_call_narrow(add));
}

static int via_call_tabs(const Fn[_Slice] t, size_t i) { return (*t[i])(4); }
static void case_call_tabs(void) {
    Fn t[1] = {add};
    pi(via_call_tabs(t[0..], 0));
}

static void case_call_ppx(void) {
    Fn f = add;
    Fn *q = &f;
    pi((*q)(4));
    pi((**q)(5));
}

/* results and slices with types of their own */

static Fn pick_fn_ret(void) { return add; }
static void case_fn_ret(void) {
    pi(pick_fn_ret()(1));
}

static Fn pick_fn_proto(int k);
static Fn pick_fn_proto(int k) { return add; }
static void case_fn_proto(void) {
    pi(pick_fn_proto(1)(1));
}

static Sum pick_fn_slice(void) { return total; }
static void case_fn_slice(void) {
    int a[2] = {1,2};
    pi(pick_fn_slice()(a[0..]));
}

static Fn pick_fn_local(void) { return add; }
static void case_fn_local(void) {
    Fn f = pick_fn_local();
    pi(f(1));
}

static Fn pick_fn_ptr(void) { return add; }
typedef Fn (*Picker_fn_ptr)(void);
static void case_fn_ptr(void) {
    Picker_fn_ptr q = pick_fn_ptr;
    pi(q()(1));
}

static Fn same_fn_ident(Fn f) { return f; }
static void case_fn_ident(void) {
    pi(same_fn_ident(add)(1));
}

struct Op_fn_ptrfield { Fn *q; };
static void case_fn_ptrfield(void) {
    Fn f = add;
    struct Op_fn_ptrfield o = {&f};
    pi((*o.q)(4));
}

static const Row grow_fn_retrow = {1,2,3};
static const Row *_Static rowp_fn_retrow(void) { return &grow_fn_retrow; }
static void case_fn_retrow(void) {
    pi((*rowp_fn_retrow())[1]);
}

typedef Fn (*Pick_fn_retret)(void);
static Fn pick_fn_retret(void) { return add; }
static Pick_fn_retret pp_fn_retret(void) { return pick_fn_retret; }
static void case_fn_retret(void) {
    pi(pp_fn_retret()()(1));
}

static int inc2_fn_slicefn(int v) { return v + 2; }
static void case_fn_slicefn(void) {
    Fn t[2] = {add, inc2_fn_slicefn};
    Fn[_Slice] s = t[0..];
    pi(s[0](4));
}

static int sum_fn_castarr(Grid g) { return g[0][1]; }
static void case_fn_castarr(void) {
    Grid g = {{1,2,3},{4,5,6}};
    pi(sum_fn_castarr(g));
}

static int two_fn_slices2(int a, int b) { return a + b; }
typedef int (*Bin_fn_slices2)(int a, int b);
static void case_fn_slices2(void) {
    Fn t[1] = {add};
    Bin_fn_slices2 u[1] = {two_fn_slices2};
    Grid g = {{1,2,3},{4,5,6}};
    Fn[_Slice] s = t[0..];
    Bin_fn_slices2[_Slice] w = u[0..];
    Row[_Slice] r = g[0..];
    pi(s[0](4));
    pi(w[0](1, 3));
    (void)r;
}

typedef struct S SRow_fn_slrec[2];
static int64_t last_fn_slrec(const SRow_fn_slrec[_Slice] t) { return t[t.len - 1][1].v; }
static void case_fn_slrec(void) {
    struct S g[2][2] = {{{1},{2}},{{3},{7}}};
    pi(last_fn_slrec(g[0..]));
    pi((int64_t)g[0..].len);
}

static void case_fn_slarr2(void) {
    int a[2][3] = {{1,2,3},{4,5,6}};
    int b[2][2] = {{1,2},{3,4}};
    Row[_Slice] s = a[0..];
    int c = s[1][2];
    pi(c);
    Row2[_Slice] t = b[0..];
    pi(t[1][0]);
}

struct Op_fn_fnsl { Sum f; };
static void case_fn_fnsl(void) {
    int a[3] = {1,2,3};
    struct Op_fn_fnsl o = {total};
    pi(o.f(a[0..]));
}

typedef Fn (*Pick_fn_fnfn)(Fn f, bool k);
static Fn same_fn_fnfn(Fn f, bool k) { return k ? f : add; }
static void case_fn_fnfn(void) {
    Pick_fn_fnfn p[1] = {same_fn_fnfn};
    Pick_fn_fnfn[_Slice] s = p[0..];
    pi(s[0](add, true)(2));
}

typedef Fn Tab_fn_fncast[2];
static void case_fn_fncast(void) {
    Tab_fn_fncast t = {add, add};
    const Fn u[2] = {add, add};
    pi(t[1](2));
    (void)u[0];
}

static void case_fn_arena(void) {
    arena A { Row *p = arena_alloc(A, Row);
    (*p)[1] = 4;
    pi((*p)[1]);
    }
}

/* ?: on arrays */

static void case_select_index(void) {
    int a[2] = {3,4};
    int b[2] = {6,7};
    bool k = true;
    pi((k ? a : b)[0]);
    pi((!k ? a : b)[1]);
}

static void case_select_write(void) {
    int a[2] = {3,4};
    int b[2] = {6,7};
    bool k = true;
    (k ? a : b)[0] = 9;
    pi(a[0]);
    pi(b[1]);
}

static void case_select_rec(void) {
    struct S a[2] = {{3},{4}};
    struct S b[2] = {{6},{7}};
    bool k = true;
    pi((k ? a : b)[1].v);
}

static void case_select_slice(void) {
    int a[2] = {3,4};
    int b[2] = {6,7};
    bool k = true;
    pi(total((k ? a : b)[0..2]));
}

static int at_select_deref(const Row *x, const Row *y, bool k) { return (k ? *x : *y)[0]; }
static void case_select_deref(void) {
    Row a = {4,5,6};
    Row b = {7,8,9};
    pi(at_select_deref(&a, &b, true));
}

static int all_select_derefarg(const int a[3]) { return a[0] + a[1] + a[2]; }
static int at_select_derefarg(const Row *x) { return all_select_derefarg(*x); }
static void case_select_derefarg(void) {
    Row a = {1,2,3};
    pi(at_select_derefarg(&a));
}

static int at_select_param(int x[2], int y[2], bool k) { return (k ? x : y)[0]; }
static void case_select_param(void) {
    int a[2] = {4,5};
    int b[2] = {7,8};
    pi(at_select_param(a, b, true));
}

struct R_select_member { int a[2]; };
static void case_select_member(void) {
    struct R_select_member x = {{4,5}};
    struct R_select_member y = {{6,7}};
    bool k = true;
    pi((k ? x.a : y.a)[0]);
}

static void case_select_nest(void) {
    int a[2] = {4,5};
    int b[2] = {7,8};
    int c[2] = {1,2};
    bool k = false;
    bool j = true;
    pi((k ? a : j ? b : c)[0]);
}

static void case_select_two(void) {
    int a[2][2] = {{1,2},{4,5}};
    int b[2][2] = {{7,8},{9,9}};
    bool k = true;
    pi((k ? a : b)[1][1]);
}

static bool c1_select_order(void) { pi(1); return true; }
static size_t i2_select_order(void) { pi(2); return 0; }
static void case_select_order(void) {
    int a[2] = {4,5};
    int b[2] = {7,8};
    int v = (c1_select_order() ? a : b)[i2_select_order()];
    pi(v);
}

static void case_select_addr(void) {
    int a[2] = {4,5};
    int b[2] = {7,8};
    bool k = true;
    int *p = &(k ? a : b)[0];
    *p = 9;
    pi(a[0]);
}

static void case_select_inc(void) {
    int a[2] = {4,5};
    int b[2] = {7,8};
    bool k = true;
    ++(k ? a : b)[0];
    pi(a[0]);
}

static void case_select_sizeof(void) {
    int a[2] = {4,5};
    int b[2] = {7,8};
    bool k = true;
    pi((int64_t)sizeof(k ? a : b));
}

static void case_select_okshared(void) {
    int a[2] = {3,4};
    int b[2] = {6,7};
    bool k = true;
    const int *q = &a[0];
    pi((k ? a : b)[0]);
    pi(*q);
}

static int g_select_okcallsh(const int x[2], const int *p) { return x[1] + *p; }
static void case_select_okcallsh(void) {
    int a[2] = {3,4};
    int b[2] = {6,7};
    bool k = true;
    pi(g_select_okcallsh(k ? a : b, &a[0]));
}

static void case_select_ptrs(void) {
    int x = 3;
    int y = 4;
    int *a[1] = {&x};
    int *b[1] = {&y};
    bool k = true;
    pi(*(k ? a : b)[0]);
}

static void case_select_three(void) {
    int a[3] = {3,2,1};
    int b[3] = {6,7,8};
    bool k = true;
    for (size_t i = 0;
    i < 3;
    ++i) pi((k ? a : b)[i]);
}

static void case_select_sizeof3(void) {
    int a[3] = {4,5};
    int b[3] = {7,8};
    bool k = true;
    pi((int64_t)sizeof(k ? a : b));
}

static void case_select_lit(void) {
    int a[2] = {4,5};
    bool k = false;
    pi((k ? a : (int[2]){7,8})[0]);
}

static int at_select_gridderef(const Grid *g, size_t i) { return (*g)[i][2]; }
static void case_select_gridderef(void) {
    Grid g = {{1,2,3},{4,5,6}};
    pi(at_select_gridderef(&g, 1));
}

static void case_select_typeof(void) {
    int a[2] = {4,5};
    int b[2] = {7,8};
    bool k = true;
    typeof(k ? a : b) c = &a[0];
    pi(*c);
    pi(0 * b[0]);
}

static int f_select_sizeofp(int a[3]) { return (int)sizeof(a); }
static void case_select_sizeofp(void) {
    int a[3] = {1,2,3};
    pi(f_select_sizeofp(a));
    pi((int64_t)sizeof(&a[0]));
}

static void case_select_rhs(void) {
    int a[2] = {3,4};
    int b[2] = {6,7};
    bool k = true;
    (k ? a : b)[0] = a[1] + 1;
    pi(a[0]);
}

static void case_select_rhs2(void) {
    int a[2] = {3,4};
    int b[2] = {6,7};
    bool k = true;
    (k ? a : b)[0] += a[1];
    pi(a[0]);
}

static void case_select_loop(void) {
    int a[2] = {3,4};
    int b[2] = {6,7};
    for (size_t i = 0;
    i < 4;
    ++i) { (i == 1 ? a : i == 2 ? b : a)[0] = (int)i;
    a[1] += a[0] + 1;
    } pi(a[1]);
}

static void case_select_refload(void) {
    int x = 1;
    const int *a[1] = {&x};
    const int *b[1] = {&x};
    bool k = true;
    const int *p = (k ? a : b)[0];
    pi(*p);
}

/* qualified results and auto */

static const int f_result_int(void) { return 4; }
static void case_result_int(void) {
    pi(f_result_int());
}

static const int f_result_proto(void);
static const int f_result_proto(void) { return 4; }
static void case_result_proto(void) {
    pi(f_result_proto());
}

static const int f_result_mixed(void);
static int f_result_mixed(void) { return 4; }
static void case_result_mixed(void) {
    pi(f_result_mixed());
}

static const struct S f_result_rec(void) { return (struct S){4}; }
static void case_result_rec(void) {
    pi(f_result_rec().v);
}

static volatile int f_result_vol(void) { return 4; }
static void case_result_vol(void) {
    pi(f_result_vol());
}

static const int *_Static const f_result_ptr(void) { static const int k_result_ptr = 4; return &k_result_ptr; }
static void case_result_ptr(void) {
    pi(*f_result_ptr());
}

static const int f_result_fptr(void) { return 4; }
typedef const int (*G_result_fptr)(void);
static void case_result_fptr(void) {
    G_result_fptr g = f_result_fptr;
    pi(g());
}

enum E_result_enum : uint8_t { A_result_enum, C_result_enum };
static const enum E_result_enum f_result_enum(void) { return C_result_enum; }
static void case_result_enum(void) {
    pi(f_result_enum());
}

static const int f_result_auto(void) { return 4; }
static void case_result_auto(void) {
    auto x = f_result_auto();
    x = 5;
    pi(x);
}

static void case_result_autoc(void) {
    const int c = 4;
    auto x = c;
    x = 5;
    pi(x);
}

static void case_result_cast(void) {
    double d = 4.5;
    pi((const int)d);
}

static void case_result_autorec(void) {
    const struct S c = {4};
    auto x = c;
    x.v = 5;
    pi(x.v);
}

static const unsigned _BitInt(9) f(void) { return 4; }
static void case_result_bitint(void) {
    pi((int64_t)f());
}

static const void f_result_void(void) { pi(1); }
static void case_result_void(void) {
    f_result_void();
}

static int *const f_result_retp(int *p) { return p; }
static void case_result_retp(void) {
    int x = 4;
    pi(*f_result_retp(&x));
}

static const Fn pick_result_fpret(void) { return add; }
static void case_result_fpret(void) {
    pi(pick_result_fpret()(1));
}

/* static storage */

static const int seven_static_tern = 7;
static const int *_Static pick_static_tern(bool k, const int *_Static s) { return k ? s : &seven_static_tern; }
static void case_static_tern(void) {
    pi(*pick_static_tern(false, &seven_static_tern));
}

static const int seven_static_plain = 7;
static const int *_Static pick_static_plain(void) { return &seven_static_plain; }
static void case_static_plain(void) {
    pi(*pick_static_plain());
}

static const int t_static_elem[3] = {1,2,3};
static const int *_Static pick_static_elem(void) { return &t_static_elem[1]; }
static void case_static_elem(void) {
    pi(*pick_static_elem());
}

static const struct S g_static_field = {7};
static const int64_t *_Static pick_static_field(void) { return &g_static_field.v; }
static void case_static_field(void) {
    pi(*pick_static_field());
}

static const int *_Static pick_static_tlocal(void) { static const int k_static_tlocal = 7; return &k_static_tlocal; }
static void case_static_tlocal(void) {
    pi(*pick_static_tlocal());
}

static const int t_static_sel[2] = {1,2};
static const int u_static_sel[2] = {3,4};
static const int *_Static pick_static_sel(bool k) { return &(k ? t_static_sel : u_static_sel)[1]; }
static void case_static_sel(void) {
    pi(*pick_static_sel(true));
}

static const int seven_static_star = 7;
static const int *_Static pick_static_star(void) { return &*&seven_static_star; }
static void case_static_star(void) {
    pi(*pick_static_star());
}

/* evaluation order */

static size_t o1_order_order(void) { pi(1); return 0; }
static size_t o2_order_order(void) { pi(2); return 0; }
static void case_order_order(void) {
    int m[2][2] = {{4,5},{6,7}};
    int v = m[o1_order_order()][o2_order_order()];
    pi(v);
}

static int[_Slice] o1_order_orders(int[_Slice] s) { pi(1); return s; }
static size_t o2_order_orders(void) { pi(2); return 0; }
static void case_order_orders(void) {
    int m[2] = {4,5};
    int v = o1_order_orders(m[0..])[o2_order_orders()];
    pi(v);
}

static size_t o1_order_orderw(void) { pi(1); return 0; }
static size_t o2_order_orderw(void) { pi(2); return 0; }
static int o3_order_orderw(void) { pi(3); return 9; }
static void case_order_orderw(void) {
    int m[2][2] = {{4,5},{6,7}};
    m[o1_order_orderw()][o2_order_orderw()] = o3_order_orderw();
    pi(m[0][0]);
}

static void case_order_vrp(void) {
    int m[2][2] = {{4,5},{6,7}};
    size_t i = 0;
    int v = m[i][(i = 100) - 100];
    pi(v);
}

static void case_order_vrp2(void) {
    int m[2][2] = {{4,5},{6,7}};
    size_t i = 1;
    int v = m[i][(i = 0) + 1];
    pi(v);
}

static size_t bump_order_vrp3(size_t *i) { *i = 100; return 0; }
static void case_order_vrp3(void) {
    int m[2][2] = {{4,5},{6,7}};
    size_t i = 0;
    int v = m[i][bump_order_vrp3(&i)];
    pi(v);
}

static void case_order_vrps(void) {
    int z[2] = {4,5};
    int[_Slice] s = z[0..];
    size_t i = 0;
    int v = z[s.len - 2 + (i = 0)];
    pi(v);
}

static int o1_order_bin(void) { pi(1); return 1; }
static int o2_order_bin(void) { pi(2); return 2; }
static void case_order_bin(void) {
    int v = o1_order_bin() + o2_order_bin();
    pi(v);
}

struct R_order_member { int a[2]; };
static size_t o1_order_member(void) { pi(1); return 0; }
static size_t o2_order_member(void) { pi(2); return 0; }
static void case_order_member(void) {
    struct R_order_member r[2] = {{{4,5}},{{6,7}}};
    int v = r[o1_order_member()].a[o2_order_member()];
    pi(v);
}

struct R_order_callrec { int a[2]; };
static struct R_order_callrec o1_order_callrec(void) { pi(1); return (struct R_order_callrec){{4,5}}; }
static size_t o2_order_callrec(void) { pi(2); return 0; }
static void case_order_callrec(void) {
    int v = o1_order_callrec().a[o2_order_callrec()];
    pi(v);
}

static void case_order_wr1(void) {
    int a[2] = {4,5};
    size_t i = 0;
    a[i] = (int)(i = 1) + 8;
    pi(a[0]);
    pi(a[1]);
}

static void case_order_sl1(void) {
    int z[2] = {4,5};
    int q[1] = {0};
    int[_Slice] s = z[0..];
    pi(s[(s = q[0..]).len]);
}

static void case_order_sub1(void) {
    int z[4] = {4,5,6,7};
    size_t i = 1;
    int[_Slice] s = z[i..(i = 2)];
    pi((int64_t)s.len);
}

static void case_order_ref1(void) {
    int z[2] = {4,5};
    int w[2] = {6,7};
    int[_Slice] s = z[0..];
    int[_Slice] t = w[0..];
    pi(s[(s = t).len - 2]);
}

static void case_order_asg(void) {
    struct S p = {1};
    struct S q = {2};
    pi((p = q).v);
}

struct Bf_order_bitf { unsigned a : 3; }; 
static void case_order_bitf(void) {
    struct Bf_order_bitf z[2] = {{0},{0}};
    size_t i = 0;
    z[i].a = (unsigned)(i = 1) + 2;
    pi(z[0].a);
    pi(z[1].a);
}

static void case_order_idxasg(void) {
    int a[2] = {0,1};
    size_t i = 0;
    a[i++] = 8 + (int)i;
    pi(a[0]);
    pi(a[1]);
}

static void case_order_fcomp(void) {
    double a[2] = {2,5};
    size_t i = 0;
    a[i] += (double)(i = 1);
    pi((int64_t)a[0]);
    pi((int64_t)a[1]);
}

static void case_order_bin2(void) {
    int i = 1;
    int v = i + (i = 5);
    pi(v);
}

static void case_order_cmp2(void) {
    int i = 1;
    bool v = i < (i = 5);
    pi(v ? 1 : 0);
}

static void case_order_bit2(void) {
    unsigned i = 1;
    unsigned v = i | (i = 4);
    pi((int64_t)v);
}

static void case_order_fbin(void) {
    double i = 1;
    double v = i + (i = 5);
    pi((int64_t)v);
}

static int f_order_arg2(int a, int b) { return a * 10 + b; }
static void case_order_arg2(void) {
    int i = 1;
    pi(f_order_arg2(i, i = 5));
}

static int o_order_arg3(int n) { pi(n); return n; }
static int f_order_arg3(int a, int b) { return a + b; }
static void case_order_arg3(void) {
    pi(f_order_arg3(o_order_arg3(1), o_order_arg3(2)));
}

static void case_order_init2(void) {
    int i = 1;
    int a[2] = {i, i = 5};
    pi(a[0]);
    pi(a[1]);
}

struct T_order_inits { int a; int b; };
static void case_order_inits(void) {
    int i = 1;
    struct T_order_inits t = {i, i = 5};
    pi(t.a);
    pi(t.b);
}

static void case_order_incs(void) {
    int i = 0;
    int v = i++ + i++;
    pi(v);
}

struct R_order_callrec2 { int m[2][2]; };
static struct R_order_callrec2 o1_order_callrec2(void) { return (struct R_order_callrec2){{{4,5},{6,7}}}; }
static void case_order_callrec2(void) {
    size_t i = 1;
    size_t j = 1;
    for (size_t k = 0;
    k < 1;
    ++k) { i -= k;
    j -= k;
    } pi(o1_order_callrec2().m[i][j]);
}

struct R_order_ternrec { int a[2]; };
static void case_order_ternrec(void) {
    struct R_order_ternrec x = {{4,5}};
    struct R_order_ternrec y = {{6,7}};
    bool k = false;
    size_t i = 0;
    pi((k ? x : y).a[(i = 1)]);
}

struct R_order_asgrec { int a[2]; };
static void case_order_asgrec(void) {
    struct R_order_asgrec x = {{4,5}};
    struct R_order_asgrec y = {{6,7}};
    struct R_order_asgrec z = x;
    size_t i = 0;
    pi((x = y).a[(i = 1)]);
    pi(z.a[1]);
}

struct R_order_asgcopy { int a[2]; };
static size_t set_order_asgcopy(struct R_order_asgcopy *r) { r->a[1] = 0; return 1; }
static void case_order_asgcopy(void) {
    struct R_order_asgcopy x = {{4,5}};
    struct R_order_asgcopy y = {{6,7}};
    pi((x = y).a[set_order_asgcopy(&x)]);
}

[[sc::packed]] struct Pk_order_packed { char c; int a; };
static void case_order_packed(void) {
    struct Pk_order_packed z[2] = {{1,0},{2,0}};
    size_t i = 0;
    z[i].a = (int)(i = 1) + 2;
    pi(z[0].a);
    pi(z[1].a);
}

static void case_order_arrow(void) {
    struct S x = {5};
    struct S y = {6};
    struct S *p = &x;
    p->v = (p = &y)->v + 3;
    pi(x.v);
    pi(y.v);
}

static void case_order_deref(void) {
    int x = 5;
    int y = 6;
    int *p = &x;
    *p = *(p = &y) + 3;
    pi(x);
    pi(y);
}

static void case_order_compasg(void) {
    int x = 1;
    x += (x = 3) + 1;
    pi(x);
}

static struct S mk_order_structasg(size_t *i) { *i = 1; return (struct S){9}; }
static void case_order_structasg(void) {
    struct S a[2] = {{0},{1}};
    size_t i = 0;
    a[i] = mk_order_structasg(&i);
    pi(a[1].v);
    pi(a[0].v);
}

static void case_order_chain(void) {
    int a[2] = {1,2};
    size_t i = 0;
    a[i++] = a[i] = 4;
    pi(a[0]);
    pi(a[1]);
}

static void case_order_sliceasg(void) {
    int z[2] = {1,2};
    const int[_Slice] a[2] = {z[0..], z[0..]};
    size_t i = 0;
    a[i] = z[(i = 1)..];
    pi(a[0][0]);
    pi(a[1][0]);
}

static int f_order_argst(struct S s, int b) { return (int)s.v * 10 + b; }
static void case_order_argst(void) {
    struct S s = {1};
    pi(f_order_argst(s, (int)(s = (struct S){5}).v));
}

static int bump_order_argst2(struct S *s) { s->v = 5; return 5; }
static int f_order_argst2(struct S s, int b) { return (int)s.v * 10 + b; }
static void case_order_argst2(void) {
    struct S s = {1};
    pi(f_order_argst2(s, bump_order_argst2(&s)));
}

static int f_order_argsl(const int[_Slice] s, int b) { return (int)s.len * 10 + b; }
static void case_order_argsl(void) {
    int z[2] = {1,2};
    const int[_Slice] s = z[0..];
    pi(f_order_argsl(s, (int)(s = z[1..]).len));
}

struct T_order_initst { struct S a; int64_t b; };
static void case_order_initst(void) {
    struct S s = {1};
    struct T_order_initst t = {s, (s = (struct S){5}).v};
    pi(t.a.v);
    pi(t.b);
}

struct R_order_rarg { int a[2]; };
static struct R_order_rarg o1_order_rarg(void) { return (struct R_order_rarg){{4,5}}; }
static int sum_order_rarg(const int a[2]) { return a[0] + a[1]; }
static void case_order_rarg(void) {
    pi(sum_order_rarg(o1_order_rarg().a));
}

struct R_order_rarg2 { int m[2][2]; };
static struct R_order_rarg2 o1_order_rarg2(void) { return (struct R_order_rarg2){{{4,5},{5,6}}}; }
static int sum_order_rarg2(const int a[2]) { return a[0] + a[1]; }
static void case_order_rarg2(void) {
    size_t i = 1;
    pi(sum_order_rarg2(o1_order_rarg2().m[(i = i)]));
}

static void case_order_lit(void) {
    size_t i = 0;
    pi((int[2]){7,8}[(i = 1)]);
}

static void case_order_lit2(void) {
    size_t i = 0;
    for (size_t k = 0;
    k < 1;
    ++k) ++i;
    pi((int[2]){7,8}[i]);
}

static void case_order_litaddr(void) {
    int *p = &(int[2]){7,8}[1];
    *p = 9;
    pi(*p);
}

static void case_order_tern(void) {
    int i = 1;
    int v = i == 1 ? (i = 5) : i;
    pi(v);
    pi(i);
}

static void case_order_land(void) {
    int i = 1;
    bool v = i == 1 && (i = 5) == 5 && i == 5;
    pi(v ? 1 : 0);
}

static void case_order_shift(void) {
    int i = 1;
    int v = i << (i = 2);
    pi(v);
}

static void case_order_div(void) {
    int i = 6;
    int v = i / (i = 2);
    pi(v);
}

static void case_order_ptrcmp(void) {
    int x = 1;
    int y = 2;
    const int *p = &x;
    bool v = p == (p = &y);
    pi(v ? 1 : 0);
}

static void case_order_mulneg(void) {
    int i = 2;
    int v = -i * (i = 5);
    pi(v);
}

static int f_order_args4(int a, int b, int c) { return a * 100 + b * 10 + c; }
static void case_order_args4(void) {
    int i = 1;
    pi(f_order_args4(i++, i++, i++));
}

static void case_order_litrow(void) {
    size_t i = 0;
    for (size_t k = 0;
    k < 1;
    ++k) ++i;
    pi((int[2][2]){{4,5},{6,7}}[i][0]);
}

static void case_order_litmem(void) {
    pi((struct S){4}.v);
}

static void case_order_litsize(void) {
    pi((int64_t)sizeof (int[2]){1,2});
    pi((int64_t)sizeof(int[2]));
    pi((int64_t)sizeof (int[2]){1,2}[0]);
}

static void case_order_litsub(void) {
    int[_Slice] s = (int[2]){7,8}[0..];
    pi(s[1]);
}

static void case_order_selfinc(void) {
    int i = 1;
    i = i++ + 1;
    pi(i);
}

static void case_order_selfasg(void) {
    int i = 1;
    i = (i = 3) + 1;
    pi(i);
}

static int sub_order_calleefp(int v) { return v - 1; }
static int two_order_calleefp(Fn f, int v) { return f(v); }
static void case_order_calleefp(void) {
    Fn f = add;
    int v = f((f = sub_order_calleefp) != nullptr ? 1 : 0);
    pi(v);
    f = add;
    pi(0 * two_order_calleefp(f, 1));
}

struct T_order_argmem { struct S a; };
static int bump_order_argmem(struct T_order_argmem *s) { s->a.v = 5; return 5; }
static int f_order_argmem(struct S s, int b) { return (int)s.v * 10 + b; }
static void case_order_argmem(void) {
    struct T_order_argmem s = {{1}};
    pi(f_order_argmem(s.a, bump_order_argmem(&s)));
}

static void case_order_logic(void) {
    int i = 0;
    bool b = (i = 1) == 1 || (i = 2) == 2;
    pi(i);
    pi(b ? 0 : 1);
}

static void case_order_comp1(void) {
    int a[2] = {4,5};
    size_t i = 0;
    a[i] += (int)(i = 1) + 8;
    pi(a[0]);
    pi(a[1]);
}

struct Bf_order_compbf { unsigned a : 3; }; 
static void case_order_compbf(void) {
    struct Bf_order_compbf z[2] = {{1},{1}};
    size_t i = 0;
    z[i].a += (unsigned)(i = 1) + 2;
    pi(z[0].a);
    pi(z[1].a);
}

static void case_order_wrinc(void) {
    int a[2] = {0,1};
    size_t i = 0;
    a[i++] += 8 + (int)i;
    pi(a[0]);
    pi(a[1]);
}

enum K_order_tag2 : uint8_t { KI_order_tag2 = 0, KP_order_tag2 = 1 };
[[sc::tagged_by(tag)]] struct Val_order_tag2 { enum K_order_tag2 tag; union { [[sc::when(KI_order_tag2)]] int64_t i;
[[sc::when(KP_order_tag2)]] const int *_Nullable p; }; };
static int64_t nine_order_tag2(void) { return 9; }
static void set_order_tag2(struct Val_order_tag2 *v) { if (v->tag == KI_order_tag2) { v->i = nine_order_tag2(); } if (v->tag == KI_order_tag2) { v->i += nine_order_tag2() - 9; } }
static void case_order_tag2(void) {
    struct Val_order_tag2 v = { .tag = KI_order_tag2, .i = 7 };
    set_order_tag2(&v);
    if (v.tag == KI_order_tag2) pi(v.i);
}

struct N_order_stale2 { int64_t v; int64_t a[4]; };
static size_t nx_order_stale2(void) { return 1; }
static int64_t touch_order_stale2(struct N_order_stale2 *n) { n->v = 3; return 4; }
static int64_t eat_order_stale2(struct N_order_stale2 *_Owned _Nullable n) { return n == nullptr ? 1 : 2; }
static void go_order_stale2(struct N_order_stale2 *_Owned _Nullable w) { if (w != nullptr) { w->a[nx_order_stale2()] = touch_order_stale2(&*w); w->a[0] += touch_order_stale2(&*w); w->v = touch_order_stale2(&*w); } }
static void case_order_stale2(void) {
    go_order_stale2(nullptr);
    pi(7);
}

/* auto and array parameters */

static void case_other_autof(void) {
    auto y = 1 + 2.5;
    pi((int64_t)(y * 2));
}

static void case_other_autofv(void) {
    int i = 1;
    double d = 2.5;
    auto y = i + d;
    pi((int64_t)(y * 2));
}

static void case_other_autol(void) {
    int i = 2;
    int64_t l = 2147483648;
    auto y = i * l;
    pi(y);
}

static void case_other_autot(void) {
    bool k = false;
    int i = 1;
    double d = 1.5;
    auto y = k ? i : d;
    pi((int64_t)(y * 2));
}

static void case_other_autou(void) {
    uint8_t a = 250;
    uint8_t b = 10;
    auto y = a + b;
    pi(y - 256);
}

static void case_other_autosh(void) {
    uint8_t a = 128;
    auto y = a << 2;
    pi(y);
}

static void case_other_autoneg(void) {
    uint8_t a = 5;
    auto y = -a;
    pi(y);
}

static void case_other_autocmp(void) {
    auto y = 1 < 2;
    pi((int64_t)sizeof(y));
}

static double id_other_passf(double d) { return d; }
static void case_other_passf(void) {
    int i = 1;
    double d = 0.5;
    pi((int64_t)(id_other_passf(i + d) * 2));
}

static void case_other_vol(void) {
    volatile int v = 3;
    pi(v);
}

static const auto gy_other_autog = 1 + 2.5;
static void case_other_autog(void) {
    pi((int64_t)(gy_other_autog * 2));
}

static void case_other_autosl(void) {
    static const auto gy = 1 + 2.5;
    pi((int64_t)(gy * 2));
}

enum E_other_autoen : uint8_t { A_other_autoen, C_other_autoen };
static void case_other_autoen(void) {
    auto e = C_other_autoen;
    pi(e);
}

static void case_other_autofn(void) {
    auto f = add;
    pi(f(4));
}

static void case_other_autoarr(void) {
    int a[2] = {3,4};
    auto p = &a;
    pi((*p)[0]);
}

static int two_other_arrsh(const int x[2], const int y[2]) { return x[0] + y[1]; }
static void case_other_arrsh(void) {
    int a[2] = {3,4};
    pi(two_other_arrsh(a, a));
}

static int f_other_arrheldok(const int x[2]) { return x[0]; }
static void case_other_arrheldok(void) {
    int a[2] = {3,4};
    const int *q = &a[0];
    f_other_arrheldok(a);
    pi(*q);
}

static void f_other_arrheldok2(int x[2]) { x[0] = 1; }
static void case_other_arrheldok2(void) {
    int a[2] = {3,4};
    f_other_arrheldok2(a);
    f_other_arrheldok2(a);
    pi(a[0]);
}

static void f_other_arrself(int x[2]) { x[0] = 1; }
static void g_other_arrself(int x[2]) { f_other_arrself(x); x[0] = 2; f_other_arrself(x); x[0] = 2; }
static void case_other_arrself(void) {
    int a[2] = {3,4};
    g_other_arrself(a);
    pi(a[0]);
}

static void f_other_arrgrid(int x[3]) { x[1] = 9; }
static void case_other_arrgrid(void) {
    Grid g = {{1,2,3},{4,5,6}};
    f_other_arrgrid(g[1]);
    pi(g[1][1]);
}

struct R_other_arrfield { int a[2]; int b[2]; };
static void f_other_arrfield(int x[2], int y[2]) { x[1] = 9; y[0] = 1; }
static void case_other_arrfield(void) {
    struct R_other_arrfield r = {{1,2},{3,4}};
    f_other_arrfield(r.a, r.b);
    pi(r.a[1]);
    pi(r.b[0]);
}

/* volatile */

static int poll_volatile_scalar(volatile int *p) { return *p + *p; }
struct D_volatile_scalar { volatile int r; };
static void case_volatile_scalar(void) {
    volatile int v = 3;
    struct D_volatile_scalar d = {1};
    v = 3;
    pi(poll_volatile_scalar(&v) + d.r);
}

static void case_volatile_array(void) {
    volatile int a[3] = {1,2,3};
    int s = 0;
    for (size_t i = 0;
    i < 3;
    i++) s += a[i];
    a[1] *= 4;
    a[0]++;
    pi(s + a[1] - a[0]);
}

typedef int A3_volatile_array_typedef[3];
static int sum_volatile_array_typedef(volatile int[_Slice] s) { int r = 0; for (size_t i = 0; i < s.len; i++) r += s[i]; return r; }
static void case_volatile_array_typedef(void) {
    volatile A3_volatile_array_typedef a = {1,2,3};
    pi(sum_volatile_array_typedef(a[0..]));
}

static int sum_volatile_slice_from_plain(volatile int[_Slice] s) { int r = 0; for (size_t i = 0; i < s.len; i++) r += s[i]; return r; }
static void case_volatile_slice_from_plain(void) {
    int a[3] = {1,2,3};
    int[_Slice] s = a[0..];
    pi(sum_volatile_slice_from_plain(s));
}

static int sum_volatile_slice_to_const(const volatile int[_Slice] s) { int r = 0; for (size_t i = 0; i < s.len; i++) r += s[i]; return r; }
static void case_volatile_slice_to_const(void) {
    int a[3] = {1,2,3};
    int[_Slice] s = a[0..];
    pi(sum_volatile_slice_to_const(s));
}

static int sum_volatile_slice_from_const(const volatile int[_Slice] s) { int r = 0; for (size_t i = 0; i < s.len; i++) r += s[i]; return r; }
static void case_volatile_slice_from_const(void) {
    const int a[3] = {1,2,3};
    const int[_Slice] s = a[0..];
    pi(sum_volatile_slice_from_const(s));
}

static int sum_volatile_slice_same(const volatile int[_Slice] s) { int r = 0; for (size_t i = 0; i < s.len; i++) r += s[i]; return r; }
static void case_volatile_slice_same(void) {
    volatile int a[3] = {1,2,3};
    volatile int[_Slice] s = a[0..];
    pi(sum_volatile_slice_same(s));
}

struct W_volatile_record { int x; int y; };
static int f_volatile_record(volatile struct W_volatile_record *p) { p->x += 1; return p->x + p->y; }
static void case_volatile_record(void) {
    volatile struct W_volatile_record p = {1, 3};
    struct W_volatile_record q = p;
    q.x = 9;
    pi(f_volatile_record(&p));
}

static void case_volatile_pointer(void) {
    int x = 4;
    int *volatile p = &x;
    pi(*p);
}

static int g_volatile_function_pointer(volatile int *p) { return *p; }
static void case_volatile_function_pointer(void) {
    int x = 4;
    int (*volatile f)(volatile int *) = g_volatile_function_pointer;
    pi(f(&x));
}

static volatile int g_volatile_result_and_size(void) { return 4; }
static void case_volatile_result_and_size(void) {
    pi(g_volatile_result_and_size());
    pi((int64_t)sizeof(volatile double));
}

static void case_volatile_copy(void) {
    volatile int x = 1;
    int y = 0;
    y = x;
    x = y;
    auto z = x;
    pi(z);
}

static void case_volatile_narrow(void) {
    volatile bool b = true;
    volatile unsigned char c = 2;
    pi((int)c + (b ? 1 : 0));
}

static int f_volatile_rows(volatile int m[2][3]) { return m[1][2]; }
static void case_volatile_rows(void) {
    volatile int m[2][3] = {{1,2,3},{4,5,21}};
    pi(f_volatile_rows(m));
}

typedef volatile int VI_volatile_fields;
struct N_volatile_fields { VI_volatile_fields a[2]; volatile int[_Slice] s; };
static void case_volatile_fields(void) {
    volatile int b[2] = {1,2};
    struct N_volatile_fields n = { .a = {1,2}, .s = b[0..] };
    pi(n.a[0] + n.s[1]);
}

static volatile int *pick_volatile_returned_pointer(volatile int *a) { return a; }
static void case_volatile_returned_pointer(void) {
    volatile int x = 8;
    *pick_volatile_returned_pointer(&x) += 1;
    pi(x);
}

static void case_volatile_select(void) {
    volatile int a[2] = {1,2};
    volatile int b[2] = {3,4};
    int k = 1;
    pi((k ? a : b)[1]);
}

static void case_volatile_conditions(void) {
    volatile int x = 1;
    volatile int *p = &x;
    int r = 0;
    if (*p == 1 && p != nullptr) r = 3;
    while (x < 3) x++;
    pi(r);
}

static void case_volatile_generic(void) {
    volatile int x = 1;
    pi(_Generic(&x, volatile int *: 1, int *: 2, default: 3));
}

typedef int A2_volatile_row_slice[2];
static void case_volatile_row_slice(void) {
    volatile int r[2][2] = {{1,2},{3,4}};
    volatile A2_volatile_row_slice[_Slice] s = r[0..];
    pi(s[1][0] + s[1][1]);
}

struct W_volatile_bitfield { volatile unsigned b : 3; };
static void case_volatile_bitfield(void) {
    struct W_volatile_bitfield p = {1};
    p.b += 4;
    pi((int)p.b);
}

static const volatile int g_volatile_global = 3;
static void case_volatile_global(void) {
    pi(g_volatile_global);
}

static void case_volatile_switch(void) {
    volatile int x = 3;
    int y = 0;
    switch (x) { case 3: y = 3;
    break;
    default: break;
    } pi(y);
}

static int f_volatile_argument(int n, volatile int *p) { *p = n; return n; }
static void case_volatile_argument(void) {
    volatile int x = 0;
    int r = f_volatile_argument(3, &x) + x;
    pi(r);
}

/* const and volatile values that need cleanup */

[[sc::drop(kill_drop_const_record)]] struct W_drop_const_record { int a; };
static void kill_drop_const_record(struct W_drop_const_record *w) { pi(w->a); }
static void case_drop_const_record(void) {
    const struct W_drop_const_record w = {4};
    pi(w.a);
}

[[sc::drop(kill_drop_volatile_record)]] struct W_drop_volatile_record { int a; };
static void kill_drop_volatile_record(struct W_drop_volatile_record *w) { pi(w->a); }
static void case_drop_volatile_record(void) {
    volatile struct W_drop_volatile_record w = {4};
    pi(w.a);
}

static void eat_drop_const_owner(int *_Owned _Nullable const p) { if (p != nullptr) pi(9); }
static void case_drop_const_owner(void) {
    eat_drop_const_owner(nullptr);
    pi(7);
}

static void eat_drop_const_slice(int[_Slice] _Owned const p) { pi((int64_t)p.len); }
static void case_drop_const_slice(void) {
    pi(7);
}

struct N_drop_const_glue { int *_Owned _Nullable p; };
static void eat_drop_const_glue(const struct N_drop_const_glue n) { if (n.p != nullptr) pi(9); }
static void case_drop_const_glue(void) {
    const struct N_drop_const_glue n = {nullptr};
    (void)n.p;
    eat_drop_const_glue((struct N_drop_const_glue){nullptr});
    pi(7);
}

[[sc::drop(kill_drop_overwrite)]] struct W_drop_overwrite { int a; };
static void kill_drop_overwrite(struct W_drop_overwrite *w) { pi(w->a); }
static void case_drop_overwrite(void) {
    volatile struct W_drop_overwrite w = {4};
    w = (struct W_drop_overwrite){5};
    pi(w.a);
}

[[sc::drop(kill_drop_const_field)]] struct W_drop_const_field { int a; };
static void kill_drop_const_field(struct W_drop_const_field *w) { pi(w->a); }
struct X_drop_const_field { const struct W_drop_const_field w; };
static void case_drop_const_field(void) {
    struct X_drop_const_field x = {{4}};
    (void)x.w.a;
}

[[sc::drop(kill_drop_const_parameter)]] struct W_drop_const_parameter { int a; };
static void kill_drop_const_parameter(struct W_drop_const_parameter *w) { pi(w->a); }
static void eat_drop_const_parameter(const struct W_drop_const_parameter w) { (void)w; }
static void case_drop_const_parameter(void) {
    const struct W_drop_const_parameter w = {4};
    eat_drop_const_parameter(w);
}

[[sc::drop(kill_drop_flagged)]] struct W_drop_flagged { int a; };
static void kill_drop_flagged(struct W_drop_flagged *w) { pi(w->a); }
static void eat_drop_flagged(const struct W_drop_flagged w) { (void)w; }
static void case_drop_flagged(void) {
    const struct W_drop_flagged w = {4};
    bool k = true;
    if (k) eat_drop_flagged(w);
}

[[sc::drop(kill_drop_volatile_field)]] struct W_drop_volatile_field { int a; };
static void kill_drop_volatile_field(struct W_drop_volatile_field *w) { pi(w->a); }
struct X_drop_volatile_field { volatile struct W_drop_volatile_field w; };
static void case_drop_volatile_field(void) {
    struct X_drop_volatile_field x = {{4}};
    (void)x.w.a;
}

[[sc::drop(kill_drop_array)]] struct W_drop_array { int a; };
static void kill_drop_array(struct W_drop_array *w) { pi(w->a); }
static void case_drop_array(void) {
    volatile struct W_drop_array w[2] = {{4},{5}};
    (void)w[0].a;
}

typedef int *_Owned _Nullable Own_drop_const_owner_field;
struct Y_drop_const_owner_field { const Own_drop_const_owner_field p; };
static void eat_drop_const_owner_field(struct Y_drop_const_owner_field y) { if (y.p != nullptr) pi(9); }
static void case_drop_const_owner_field(void) {
    eat_drop_const_owner_field((struct Y_drop_const_owner_field){nullptr});
    pi(7);
}

struct Q_drop_owned_record { int v; };
[[sc::drop(kq_drop_owned_record)]] struct W_drop_owned_record { int a; };
static void kq_drop_owned_record(struct W_drop_owned_record *w) { pi(w->a); }
static void eat_drop_owned_record(struct W_drop_owned_record *_Owned _Nullable const p) { if (p != nullptr) pi(9); }
static void case_drop_owned_record(void) {
    eat_drop_owned_record(nullptr);
    pi(7);
}

static void eat_drop_moved_const(int *_Owned _Nullable const p, bool k) { if (k) { int *_Owned _Nullable const q = p; if (q != nullptr) pi(8); } }
static void case_drop_moved_const(void) {
    eat_drop_moved_const(nullptr, true);
    pi(7);
}

static void eat_drop_qualified_pointee(const int *_Owned _Nullable p, volatile int *_Owned _Nullable q) { if (p != nullptr && q != nullptr) pi(9); }
static void case_drop_qualified_pointee(void) {
    eat_drop_qualified_pointee(nullptr, nullptr);
    pi(7);
}

[[sc::drop(kill_drop_const_pointee_destructor)]] struct W_drop_const_pointee_destructor { int a; };
static void kill_drop_const_pointee_destructor(struct W_drop_const_pointee_destructor *w) { pi(w->a); }
static void eat_drop_const_pointee_destructor(const struct W_drop_const_pointee_destructor *_Owned _Nullable p) { if (p != nullptr) pi(9); }
static void case_drop_const_pointee_destructor(void) {
    eat_drop_const_pointee_destructor(nullptr);
    pi(7);
}

struct N_drop_const_pointee_glue { int *_Owned _Nullable p; };
static void eat_drop_const_pointee_glue(const struct N_drop_const_pointee_glue *_Owned _Nullable n, const int *_Owned _Nullable k) { const int *_Owned _Nullable z = nullptr; z = k; if (n != nullptr && z != nullptr) pi(9); }
static void case_drop_const_pointee_glue(void) {
    eat_drop_const_pointee_glue(nullptr, nullptr);
    pi(7);
}

struct H_drop_const_slice_field { const int[_Slice] _Owned s; };
static void case_drop_const_slice_field(void) {
    pi(7);
}

static void eat_drop_const_slices(const int[_Slice] _Owned p, const uint8_t[_Slice] _Owned q) { (void)p; (void)q; }
static void case_drop_const_slices(void) {
    pi(7);
}

/* The new value of a cell is complete before the cell is written. */
[[sc::cell]] struct C_cell_set { int a; int b; };
static void case_cell_set_swap(void) {
    struct C_cell_set c = { .a = 1, .b = 2 };
    struct C_cell_set *p = &c;
    sc_cell_set(p, (struct C_cell_set){ .a = sc_cell_get(p).b, .b = sc_cell_get(p).a });
    pi(sc_cell_get(p).a); pi(sc_cell_get(p).b);
}
static void case_cell_set_omitted(void) {
    struct C_cell_set c = { .a = 1, .b = 2 };
    struct C_cell_set *p = &c;
    sc_cell_set(p, (struct C_cell_set){ .b = sc_cell_get(p).a + sc_cell_get(p).b });
    pi(sc_cell_get(p).a); pi(sc_cell_get(p).b);
}
static void case_cell_replace_swap(void) {
    struct C_cell_set c = { .a = 1, .b = 2 };
    struct C_cell_set *p = &c;
    struct C_cell_set old = sc_cell_replace(p, (struct C_cell_set){ .a = sc_cell_get(p).b, .b = sc_cell_get(p).a });
    pi(old.a); pi(old.b); pi(sc_cell_get(p).a); pi(sc_cell_get(p).b);
}

int main(void) {
    sc_print("op_okarith"); case_op_okarith(); sc_print("\n");
    sc_print("op_okcond"); case_op_okcond(); sc_print("\n");
    sc_print("op_nullif"); case_op_nullif(); sc_print("\n");
    sc_print("op_strif"); case_op_strif(); sc_print("\n");
    sc_print("op_okenum"); case_op_okenum(); sc_print("\n");
    sc_print("op_okbit"); case_op_okbit(); sc_print("\n");
    sc_print("op_nullc"); case_op_nullc(); sc_print("\n");
    sc_print("op_litc"); case_op_litc(); sc_print("\n");
    sc_print("op_ptrand"); case_op_ptrand(); sc_print("\n");
    sc_print("op_enumop"); case_op_enumop(); sc_print("\n");
    sc_print("op_boolop"); case_op_boolop(); sc_print("\n");
    sc_print("const_okread"); case_const_okread(); sc_print("\n");
    sc_print("const_okslw"); case_const_okslw(); sc_print("\n");
    sc_print("const_okmember"); case_const_okmember(); sc_print("\n");
    sc_print("const_okptrrow"); case_const_okptrrow(); sc_print("\n");
    sc_print("const_okptrrowc"); case_const_okptrrowc(); sc_print("\n");
    sc_print("const_okptrmix"); case_const_okptrmix(); sc_print("\n");
    sc_print("const_unqual"); case_const_unqual(); sc_print("\n");
    sc_print("const_vol"); case_const_vol(); sc_print("\n");
    sc_print("const_slots"); case_const_slots(); sc_print("\n");
    sc_print("const_slotparam"); case_const_slotparam(); sc_print("\n");
    sc_print("const_cfieldinit"); case_const_cfieldinit(); sc_print("\n");
    sc_print("const_unq"); case_const_unq(); sc_print("\n");
    sc_print("call_star"); case_call_star(); sc_print("\n");
    sc_print("call_plain"); case_call_plain(); sc_print("\n");
    sc_print("call_stars"); case_call_stars(); sc_print("\n");
    sc_print("call_name"); case_call_name(); sc_print("\n");
    sc_print("call_amp"); case_call_amp(); sc_print("\n");
    sc_print("call_field"); case_call_field(); sc_print("\n");
    sc_print("call_param"); case_call_param(); sc_print("\n");
    sc_print("call_tern"); case_call_tern(); sc_print("\n");
    sc_print("call_value"); case_call_value(); sc_print("\n");
    sc_print("call_addrstar"); case_call_addrstar(); sc_print("\n");
    sc_print("call_valname"); case_call_valname(); sc_print("\n");
    sc_print("call_tab"); case_call_tab(); sc_print("\n");
    sc_print("call_narrow"); case_call_narrow(); sc_print("\n");
    sc_print("call_tabs"); case_call_tabs(); sc_print("\n");
    sc_print("call_ppx"); case_call_ppx(); sc_print("\n");
    sc_print("fn_ret"); case_fn_ret(); sc_print("\n");
    sc_print("fn_proto"); case_fn_proto(); sc_print("\n");
    sc_print("fn_slice"); case_fn_slice(); sc_print("\n");
    sc_print("fn_local"); case_fn_local(); sc_print("\n");
    sc_print("fn_ptr"); case_fn_ptr(); sc_print("\n");
    sc_print("fn_ident"); case_fn_ident(); sc_print("\n");
    sc_print("fn_ptrfield"); case_fn_ptrfield(); sc_print("\n");
    sc_print("fn_retrow"); case_fn_retrow(); sc_print("\n");
    sc_print("fn_retret"); case_fn_retret(); sc_print("\n");
    sc_print("fn_slicefn"); case_fn_slicefn(); sc_print("\n");
    sc_print("fn_castarr"); case_fn_castarr(); sc_print("\n");
    sc_print("fn_slices2"); case_fn_slices2(); sc_print("\n");
    sc_print("fn_slrec"); case_fn_slrec(); sc_print("\n");
    sc_print("fn_slarr2"); case_fn_slarr2(); sc_print("\n");
    sc_print("fn_fnsl"); case_fn_fnsl(); sc_print("\n");
    sc_print("fn_fnfn"); case_fn_fnfn(); sc_print("\n");
    sc_print("fn_fncast"); case_fn_fncast(); sc_print("\n");
    sc_print("fn_arena"); case_fn_arena(); sc_print("\n");
    sc_print("select_index"); case_select_index(); sc_print("\n");
    sc_print("select_write"); case_select_write(); sc_print("\n");
    sc_print("select_rec"); case_select_rec(); sc_print("\n");
    sc_print("select_slice"); case_select_slice(); sc_print("\n");
    sc_print("select_deref"); case_select_deref(); sc_print("\n");
    sc_print("select_derefarg"); case_select_derefarg(); sc_print("\n");
    sc_print("select_param"); case_select_param(); sc_print("\n");
    sc_print("select_member"); case_select_member(); sc_print("\n");
    sc_print("select_nest"); case_select_nest(); sc_print("\n");
    sc_print("select_two"); case_select_two(); sc_print("\n");
    sc_print("select_order"); case_select_order(); sc_print("\n");
    sc_print("select_addr"); case_select_addr(); sc_print("\n");
    sc_print("select_inc"); case_select_inc(); sc_print("\n");
    sc_print("select_sizeof"); case_select_sizeof(); sc_print("\n");
    sc_print("select_okshared"); case_select_okshared(); sc_print("\n");
    sc_print("select_okcallsh"); case_select_okcallsh(); sc_print("\n");
    sc_print("select_ptrs"); case_select_ptrs(); sc_print("\n");
    sc_print("select_three"); case_select_three(); sc_print("\n");
    sc_print("select_sizeof3"); case_select_sizeof3(); sc_print("\n");
    sc_print("select_lit"); case_select_lit(); sc_print("\n");
    sc_print("select_gridderef"); case_select_gridderef(); sc_print("\n");
    sc_print("select_typeof"); case_select_typeof(); sc_print("\n");
    sc_print("select_sizeofp"); case_select_sizeofp(); sc_print("\n");
    sc_print("select_rhs"); case_select_rhs(); sc_print("\n");
    sc_print("select_rhs2"); case_select_rhs2(); sc_print("\n");
    sc_print("select_loop"); case_select_loop(); sc_print("\n");
    sc_print("select_refload"); case_select_refload(); sc_print("\n");
    sc_print("result_int"); case_result_int(); sc_print("\n");
    sc_print("result_proto"); case_result_proto(); sc_print("\n");
    sc_print("result_mixed"); case_result_mixed(); sc_print("\n");
    sc_print("result_rec"); case_result_rec(); sc_print("\n");
    sc_print("result_vol"); case_result_vol(); sc_print("\n");
    sc_print("result_ptr"); case_result_ptr(); sc_print("\n");
    sc_print("result_fptr"); case_result_fptr(); sc_print("\n");
    sc_print("result_enum"); case_result_enum(); sc_print("\n");
    sc_print("result_auto"); case_result_auto(); sc_print("\n");
    sc_print("result_autoc"); case_result_autoc(); sc_print("\n");
    sc_print("result_cast"); case_result_cast(); sc_print("\n");
    sc_print("result_autorec"); case_result_autorec(); sc_print("\n");
    sc_print("result_bitint"); case_result_bitint(); sc_print("\n");
    sc_print("result_void"); case_result_void(); sc_print("\n");
    sc_print("result_retp"); case_result_retp(); sc_print("\n");
    sc_print("result_fpret"); case_result_fpret(); sc_print("\n");
    sc_print("static_tern"); case_static_tern(); sc_print("\n");
    sc_print("static_plain"); case_static_plain(); sc_print("\n");
    sc_print("static_elem"); case_static_elem(); sc_print("\n");
    sc_print("static_field"); case_static_field(); sc_print("\n");
    sc_print("static_tlocal"); case_static_tlocal(); sc_print("\n");
    sc_print("static_sel"); case_static_sel(); sc_print("\n");
    sc_print("static_star"); case_static_star(); sc_print("\n");
    sc_print("order_order"); case_order_order(); sc_print("\n");
    sc_print("order_orders"); case_order_orders(); sc_print("\n");
    sc_print("order_orderw"); case_order_orderw(); sc_print("\n");
    sc_print("order_vrp"); case_order_vrp(); sc_print("\n");
    sc_print("order_vrp2"); case_order_vrp2(); sc_print("\n");
    sc_print("order_vrp3"); case_order_vrp3(); sc_print("\n");
    sc_print("order_vrps"); case_order_vrps(); sc_print("\n");
    sc_print("order_bin"); case_order_bin(); sc_print("\n");
    sc_print("order_member"); case_order_member(); sc_print("\n");
    sc_print("order_callrec"); case_order_callrec(); sc_print("\n");
    sc_print("order_wr1"); case_order_wr1(); sc_print("\n");
    sc_print("order_sl1"); case_order_sl1(); sc_print("\n");
    sc_print("order_sub1"); case_order_sub1(); sc_print("\n");
    sc_print("order_ref1"); case_order_ref1(); sc_print("\n");
    sc_print("order_asg"); case_order_asg(); sc_print("\n");
    sc_print("order_bitf"); case_order_bitf(); sc_print("\n");
    sc_print("order_idxasg"); case_order_idxasg(); sc_print("\n");
    sc_print("order_fcomp"); case_order_fcomp(); sc_print("\n");
    sc_print("order_bin2"); case_order_bin2(); sc_print("\n");
    sc_print("order_cmp2"); case_order_cmp2(); sc_print("\n");
    sc_print("order_bit2"); case_order_bit2(); sc_print("\n");
    sc_print("order_fbin"); case_order_fbin(); sc_print("\n");
    sc_print("order_arg2"); case_order_arg2(); sc_print("\n");
    sc_print("order_arg3"); case_order_arg3(); sc_print("\n");
    sc_print("order_init2"); case_order_init2(); sc_print("\n");
    sc_print("order_inits"); case_order_inits(); sc_print("\n");
    sc_print("order_incs"); case_order_incs(); sc_print("\n");
    sc_print("order_callrec2"); case_order_callrec2(); sc_print("\n");
    sc_print("order_ternrec"); case_order_ternrec(); sc_print("\n");
    sc_print("order_asgrec"); case_order_asgrec(); sc_print("\n");
    sc_print("order_asgcopy"); case_order_asgcopy(); sc_print("\n");
    sc_print("order_packed"); case_order_packed(); sc_print("\n");
    sc_print("order_arrow"); case_order_arrow(); sc_print("\n");
    sc_print("order_deref"); case_order_deref(); sc_print("\n");
    sc_print("order_compasg"); case_order_compasg(); sc_print("\n");
    sc_print("order_structasg"); case_order_structasg(); sc_print("\n");
    sc_print("order_chain"); case_order_chain(); sc_print("\n");
    sc_print("order_sliceasg"); case_order_sliceasg(); sc_print("\n");
    sc_print("order_argst"); case_order_argst(); sc_print("\n");
    sc_print("order_argst2"); case_order_argst2(); sc_print("\n");
    sc_print("order_argsl"); case_order_argsl(); sc_print("\n");
    sc_print("order_initst"); case_order_initst(); sc_print("\n");
    sc_print("order_rarg"); case_order_rarg(); sc_print("\n");
    sc_print("order_rarg2"); case_order_rarg2(); sc_print("\n");
    sc_print("order_lit"); case_order_lit(); sc_print("\n");
    sc_print("order_lit2"); case_order_lit2(); sc_print("\n");
    sc_print("order_litaddr"); case_order_litaddr(); sc_print("\n");
    sc_print("order_tern"); case_order_tern(); sc_print("\n");
    sc_print("order_land"); case_order_land(); sc_print("\n");
    sc_print("order_shift"); case_order_shift(); sc_print("\n");
    sc_print("order_div"); case_order_div(); sc_print("\n");
    sc_print("order_ptrcmp"); case_order_ptrcmp(); sc_print("\n");
    sc_print("order_mulneg"); case_order_mulneg(); sc_print("\n");
    sc_print("order_args4"); case_order_args4(); sc_print("\n");
    sc_print("order_litrow"); case_order_litrow(); sc_print("\n");
    sc_print("order_litmem"); case_order_litmem(); sc_print("\n");
    sc_print("order_litsize"); case_order_litsize(); sc_print("\n");
    sc_print("order_litsub"); case_order_litsub(); sc_print("\n");
    sc_print("order_selfinc"); case_order_selfinc(); sc_print("\n");
    sc_print("order_selfasg"); case_order_selfasg(); sc_print("\n");
    sc_print("order_calleefp"); case_order_calleefp(); sc_print("\n");
    sc_print("order_argmem"); case_order_argmem(); sc_print("\n");
    sc_print("order_logic"); case_order_logic(); sc_print("\n");
    sc_print("order_comp1"); case_order_comp1(); sc_print("\n");
    sc_print("order_compbf"); case_order_compbf(); sc_print("\n");
    sc_print("order_wrinc"); case_order_wrinc(); sc_print("\n");
    sc_print("order_tag2"); case_order_tag2(); sc_print("\n");
    sc_print("order_stale2"); case_order_stale2(); sc_print("\n");
    sc_print("other_autof"); case_other_autof(); sc_print("\n");
    sc_print("other_autofv"); case_other_autofv(); sc_print("\n");
    sc_print("other_autol"); case_other_autol(); sc_print("\n");
    sc_print("other_autot"); case_other_autot(); sc_print("\n");
    sc_print("other_autou"); case_other_autou(); sc_print("\n");
    sc_print("other_autosh"); case_other_autosh(); sc_print("\n");
    sc_print("other_autoneg"); case_other_autoneg(); sc_print("\n");
    sc_print("other_autocmp"); case_other_autocmp(); sc_print("\n");
    sc_print("other_passf"); case_other_passf(); sc_print("\n");
    sc_print("other_vol"); case_other_vol(); sc_print("\n");
    sc_print("other_autog"); case_other_autog(); sc_print("\n");
    sc_print("other_autosl"); case_other_autosl(); sc_print("\n");
    sc_print("other_autoen"); case_other_autoen(); sc_print("\n");
    sc_print("other_autofn"); case_other_autofn(); sc_print("\n");
    sc_print("other_autoarr"); case_other_autoarr(); sc_print("\n");
    sc_print("other_arrsh"); case_other_arrsh(); sc_print("\n");
    sc_print("other_arrheldok"); case_other_arrheldok(); sc_print("\n");
    sc_print("other_arrheldok2"); case_other_arrheldok2(); sc_print("\n");
    sc_print("other_arrself"); case_other_arrself(); sc_print("\n");
    sc_print("other_arrgrid"); case_other_arrgrid(); sc_print("\n");
    sc_print("other_arrfield"); case_other_arrfield(); sc_print("\n");
    sc_print("volatile_scalar"); case_volatile_scalar(); sc_print("\n");
    sc_print("volatile_array"); case_volatile_array(); sc_print("\n");
    sc_print("volatile_array_typedef"); case_volatile_array_typedef(); sc_print("\n");
    sc_print("volatile_slice_from_plain"); case_volatile_slice_from_plain(); sc_print("\n");
    sc_print("volatile_slice_to_const"); case_volatile_slice_to_const(); sc_print("\n");
    sc_print("volatile_slice_from_const"); case_volatile_slice_from_const(); sc_print("\n");
    sc_print("volatile_slice_same"); case_volatile_slice_same(); sc_print("\n");
    sc_print("volatile_record"); case_volatile_record(); sc_print("\n");
    sc_print("volatile_pointer"); case_volatile_pointer(); sc_print("\n");
    sc_print("volatile_function_pointer"); case_volatile_function_pointer(); sc_print("\n");
    sc_print("volatile_result_and_size"); case_volatile_result_and_size(); sc_print("\n");
    sc_print("volatile_copy"); case_volatile_copy(); sc_print("\n");
    sc_print("volatile_narrow"); case_volatile_narrow(); sc_print("\n");
    sc_print("volatile_rows"); case_volatile_rows(); sc_print("\n");
    sc_print("volatile_fields"); case_volatile_fields(); sc_print("\n");
    sc_print("volatile_returned_pointer"); case_volatile_returned_pointer(); sc_print("\n");
    sc_print("volatile_select"); case_volatile_select(); sc_print("\n");
    sc_print("volatile_conditions"); case_volatile_conditions(); sc_print("\n");
    sc_print("volatile_generic"); case_volatile_generic(); sc_print("\n");
    sc_print("volatile_row_slice"); case_volatile_row_slice(); sc_print("\n");
    sc_print("volatile_bitfield"); case_volatile_bitfield(); sc_print("\n");
    sc_print("volatile_global"); case_volatile_global(); sc_print("\n");
    sc_print("volatile_switch"); case_volatile_switch(); sc_print("\n");
    sc_print("volatile_argument"); case_volatile_argument(); sc_print("\n");
    sc_print("drop_const_record"); case_drop_const_record(); sc_print("\n");
    sc_print("drop_volatile_record"); case_drop_volatile_record(); sc_print("\n");
    sc_print("drop_const_owner"); case_drop_const_owner(); sc_print("\n");
    sc_print("drop_const_slice"); case_drop_const_slice(); sc_print("\n");
    sc_print("drop_const_glue"); case_drop_const_glue(); sc_print("\n");
    sc_print("drop_overwrite"); case_drop_overwrite(); sc_print("\n");
    sc_print("drop_const_field"); case_drop_const_field(); sc_print("\n");
    sc_print("drop_const_parameter"); case_drop_const_parameter(); sc_print("\n");
    sc_print("drop_flagged"); case_drop_flagged(); sc_print("\n");
    sc_print("drop_volatile_field"); case_drop_volatile_field(); sc_print("\n");
    sc_print("drop_array"); case_drop_array(); sc_print("\n");
    sc_print("drop_const_owner_field"); case_drop_const_owner_field(); sc_print("\n");
    sc_print("drop_owned_record"); case_drop_owned_record(); sc_print("\n");
    sc_print("drop_moved_const"); case_drop_moved_const(); sc_print("\n");
    sc_print("drop_qualified_pointee"); case_drop_qualified_pointee(); sc_print("\n");
    sc_print("drop_const_pointee_destructor"); case_drop_const_pointee_destructor(); sc_print("\n");
    sc_print("drop_const_pointee_glue"); case_drop_const_pointee_glue(); sc_print("\n");
    sc_print("drop_const_slice_field"); case_drop_const_slice_field(); sc_print("\n");
    sc_print("drop_const_slices"); case_drop_const_slices(); sc_print("\n");
    sc_print("cell_set_swap"); case_cell_set_swap(); sc_print("\n");
    sc_print("cell_set_omitted"); case_cell_set_omitted(); sc_print("\n");
    sc_print("cell_replace_swap"); case_cell_replace_swap(); sc_print("\n");
    return 0;
}
