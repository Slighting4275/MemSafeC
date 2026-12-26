/* Conversions that lose nothing: each must compile and run on both backends. */
#include "safec23.h"
#include <stddef.h>
#include <stdint.h>

static void show(int64_t v) { sc_print(" "); sc_print_i64(v); }

/* A mutable array read through a const parameter, at one to three dimensions. */
static int sum(const int v[3]) { return v[0] + v[1] + v[2]; }
static int sum_rows(const int m[2][3]) { return sum(m[0]) + sum(m[1]); }
static int sum_cube(const int c[2][2][3]) { return sum_rows(c[0]) + sum_rows(c[1]); }
static int second(int *const p[2]) { return *p[1]; }

static int64_t total(const _BitInt(24)[_Slice] s) {
    int64_t n = 0;
    for (size_t i = 0; i < s.len; ++i) n += (int64_t)s[i];
    return n;
}
static void negate(_BitInt(24) *p) { *p = -*p; }
static int64_t wide(const unsigned _BitInt(40)[_Slice] s) { return (int64_t)s[1]; }
static int64_t third(const _BitInt(24) v[3]) { return (int64_t)v[2]; }

static int read_one(const int *p) { return *p; }
static int read_through(int *const *pp) { return **pp; }
static int read_or(const int *_Nullable *pp) {
    const int *_Nullable p = *pp;
    if (p == nullptr) return 5;
    return *p;
}

static int add(const int[_Slice] s) {
    int n = 0;
    for (size_t i = 0; i < s.len; ++i) n += s[i];
    return n;
}
static int add_all(int *const s[_Slice]) { return *s[0] + *s[1]; }

typedef int (*Read)(const int *_Noescape p);
typedef int (*Maybe)(const int *_Nullable p);
typedef const char *_Static (*Label)(int which);
typedef int *_Nullable (*Find)(int *p, int want);
typedef void (*Consume)(int *_Owned _Nullable p);
typedef int (*Rows)(const int m[2][3]);
typedef int64_t (*Total)(const _BitInt(24)[_Slice] s);
typedef int (*Twice)(int n);

static int peek(const int *_Noescape p) { return *p; }
static int maybe(const int *_Nullable p) { if (p == nullptr) return -1; return *p; }
static int *_Nullable find(int *p, int want) { if (*p == want) return p; return nullptr; }
static void consume(int *_Owned _Nullable p) { if (p != nullptr) sc_print("unexpected"); }
static int twice(const int n) { return n * 2; }
static const char *_Static label(int which) { return which > 0 ? "B" : "A"; }

int main(void) {
    int a[3] = {1, 2, 3};
    int m[2][3] = {{1, 2, 3}, {4, 5, 6}};
    int c[2][2][3] = {{{1, 2, 3}, {4, 5, 6}}, {{7, 8, 9}, {10, 11, 12}}};
    int x = 7;
    int *both[2] = { &a[0], &a[2] };
    sc_print("arrays");
    show(sum(a)); show(sum_rows(m)); show(sum_cube(c)); show(second(both));

    _BitInt(24) b[4] = {1, 2, 3, 4};
    _BitInt(24) one = 3;
    unsigned _BitInt(40) u[2] = {100, 200};
    negate(&one);
    sc_print("\nbitint");
    show(total(b[0..4])); show((int64_t)one); show(wide(u[0..2]));
    b[2] = 24;
    show(third(((_BitInt(24)[3]){1, 2, 24})));

    int *p = &x;
    const int *_Nullable none = nullptr;
    sc_print("\npointers");
    show(read_one(p)); show(read_through(&p)); show(read_or(&none));

    int s[3] = {3, 4, 5};
    int lo = 3;
    int hi = 6;
    int *ends[2] = { &lo, &hi };
    sc_print("\nslices");
    show(add(s[0..3])); show(add_all(ends[0..2]));

    Read read = peek;
    Maybe any = maybe;
    Find search = find;
    Consume take = consume;
    Rows rows = sum_rows;
    Total sums = total;
    const _BitInt(24)[_Slice] view = b[0..2];
    Twice dbl = twice;
    Label name = label;
    int four = 4;
    int *_Nullable hit = search(&four, 4);
    take(nullptr);
    sc_print("\nfunctions");
    show(any(hit)); show(read(&four)); show(dbl(4));
    show(rows(m)); show(sums(view)); show(*name(1));
    sc_print("\n");
    return 0;
}
