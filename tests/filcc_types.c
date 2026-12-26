#define _POSIX_C_SOURCE 200809L

/*
 * Which types convert to which. Each row of `pairs` names two types that
 * differ in one place. Both must convert to themselves, and to each other only
 * as the row says, as an argument, an initializer and an assignment. `leaks`
 * holds whole programs that once compiled and then read the wrong width, wrote
 * a constant or used a null, freed or dead pointer.
 * The same pairs decide which redeclarations, `?:` arms and `==` operands match,
 * and `verdicts` holds single lines about casts and the other mismatches.
 */

#include "filcc_workflows.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef enum Allowed : uint8_t { NEITHER, WIDEN, EITHER } Allowed; /* WIDEN: only a to b. */

typedef struct Declarator {
    const char *before, *after; /* Around the declared name. */
} Declarator;

typedef struct TypePair {
    Allowed allowed;
    Declarator a, b;
} TypePair;

static const TypePair pairs[] = {
    /* The outermost const or volatile may be added. */
    { WIDEN, { "int *", "" }, { "const int *", "" } },
    { WIDEN, { "int *", "" }, { "volatile int *", "" } },
    { WIDEN, { "int ", "[_Slice]" }, { "const int ", "[_Slice]" } },
    { WIDEN, { "int ", "[_Slice]" }, { "volatile int ", "[_Slice]" } },
    { WIDEN, { "int **", "" }, { "int *const *", "" } },
    { WIDEN, { "int *", "[_Slice]" }, { "int *const ", "[_Slice]" } },
    { WIDEN, { "_BitInt(24) *", "" }, { "const _BitInt(24) *", "" } },
    { WIDEN, { "_BitInt(24) ", "[_Slice]" }, { "const _BitInt(24) ", "[_Slice]" } },

    /* Kinds, records, enums, and _BitInt width and signedness. */
    { NEITHER, { "int *", "" }, { "long *", "" } },
    { NEITHER, { "int8_t ", "[_Slice]" }, { "int64_t ", "[_Slice]" } },
    { NEITHER, { "struct Item *", "" }, { "struct Other *", "" } },
    { NEITHER, { "enum Shade *", "" }, { "enum Tone *", "" } },
    { NEITHER, { "_BitInt(8) *", "" }, { "_BitInt(64) *", "" } },
    { NEITHER, { "_BitInt(8) *", "" }, { "unsigned _BitInt(8) *", "" } },
    { NEITHER, { "const _BitInt(8) *", "" }, { "const unsigned _BitInt(8) *", "" } },
    { NEITHER, { "_BitInt(8) *", "" }, { "int8_t *", "" } },
    { NEITHER, { "_BitInt(8) ", "[_Slice]" }, { "_BitInt(64) ", "[_Slice]" } },
    { NEITHER, { "_BitInt(8) ", "[_Slice]" }, { "unsigned _BitInt(8) ", "[_Slice]" } },
    { NEITHER, { "const _BitInt(8) ", "[_Slice]" }, { "const _BitInt(64) ", "[_Slice]" } },

    /* A pointer to a pointer: nothing below the first level may change. */
    { NEITHER, { "int **", "" }, { "const int **", "" } },
    { NEITHER, { "int **", "" }, { "const int *const *", "" } },
    { NEITHER, { "int **", "" }, { "volatile int **", "" } },
    { NEITHER, { "int **", "" }, { "int *_Nullable *", "" } },
    { NEITHER, { "int **", "" }, { "int *_Static *", "" } },
    { NEITHER, { "int **", "" }, { "int *_Noescape *", "" } },
    { NEITHER, { "int **", "" }, { "int *_Owned *", "" } },
    { NEITHER, { "_BitInt(8) **", "" }, { "_BitInt(64) **", "" } },
    { NEITHER, { "_BitInt(8) **", "" }, { "unsigned _BitInt(8) **", "" } },
    { NEITHER, { "int ***", "" }, { "const int ***", "" } },
    { NEITHER, { "int ***", "" }, { "int **const *_Nullable *", "" } },
    { NEITHER, { "Bytes *", "" }, { "ConstBytes *", "" } },

    /* A slice of pointers or slices. */
    { NEITHER, { "int *", "[_Slice]" }, { "const int *", "[_Slice]" } },
    { NEITHER, { "int *", "[_Slice]" }, { "int *_Nullable ", "[_Slice]" } },
    { NEITHER, { "int *", "[_Slice]" }, { "int *_Static ", "[_Slice]" } },
    { NEITHER, { "int *", "[_Slice]" }, { "int *_Owned ", "[_Slice]" } },
    { NEITHER, { "_BitInt(8) *", "[_Slice]" }, { "_BitInt(64) *", "[_Slice]" } },
    { NEITHER, { "Bytes ", "[_Slice]" }, { "ConstBytes ", "[_Slice]" } },
    { WIDEN, { "Row ", "[_Slice]" }, { "ConstRow ", "[_Slice]" } },

    /* Function pointers match exactly. A parameter that is a copy keeps its own const. */
    { EITHER, { "int (*", ")(int)" }, { "int (*", ")(const int)" } },
    { EITHER, { "int (*", ")(int *)" }, { "int (*", ")(int *const)" } },
    { NEITHER, { "int (*", ")(int)" }, { "int (*", ")(int, int)" } },
    { NEITHER, { "int (*", ")(int *)" }, { "int (*", ")(int *_Nullable)" } },
    { NEITHER, { "int (*", ")(int *)" }, { "int (*", ")(int *_Owned)" } },
    { NEITHER, { "int (*", ")(int *)" }, { "int (*", ")(const int *)" } },
    { NEITHER, { "int (*", ")(int *)" }, { "int (*", ")(volatile int *)" } },
    { NEITHER, { "int (*", ")(int *)" }, { "int (*", ")(int *_Noescape)" } },
    { NEITHER, { "int (*", ")(int *)" }, { "int (*", ")(int *_Static)" } },
    { NEITHER, { "int (*", ")(int **)" }, { "int (*", ")(int *_Nullable *)" } },
    { NEITHER, { "int (*", ")(int[_Slice])" }, { "int (*", ")(const int[_Slice])" } },
    { NEITHER, { "int (*", ")(int[_Slice])" }, { "int (*", ")(int[_Slice] _Owned)" } },
    { NEITHER, { "int (*", ")(int *v[_Slice])" }, { "int (*", ")(int *_Nullable v[_Slice])" } },
    { NEITHER, { "int (*", ")(int v[3])" }, { "int (*", ")(const int v[3])" } },
    { NEITHER, { "int (*", ")(int v[2][3])" }, { "int (*", ")(const int v[2][3])" } },
    { NEITHER, { "int (*", ")(int v[3])" }, { "int (*", ")(int v[4])" } },
    { NEITHER, { "int (*", ")(_BitInt(8))" }, { "int (*", ")(_BitInt(64))" } },
    { NEITHER, { "int (*", ")(_BitInt(8))" }, { "int (*", ")(unsigned _BitInt(8))" } },
    { NEITHER, { "int (*", ")(_BitInt(8) *)" }, { "int (*", ")(_BitInt(64) *)" } },
    { NEITHER, { "_BitInt(8) (*", ")(int)" }, { "_BitInt(64) (*", ")(int)" } },
    { NEITHER, { "int *(*", ")(int *)" }, { "int *_Nullable (*", ")(int *)" } },
    { NEITHER, { "int *(*", ")(int *)" }, { "const int *(*", ")(int *)" } },
    { NEITHER, { "int *(*", ")(int *)" }, { "int *_Static (*", ")(int *)" } },
    { NEITHER, { "int *(*", ")(int *)" }, { "int *_Owned (*", ")(int *)" } },
    { NEITHER, { "Bytes (*", ")(Bytes)" }, { "ConstBytes (*", ")(Bytes)" } },
    { NEITHER, { "int (*", ")(int (*)(int *))" }, { "int (*", ")(int (*)(int *_Nullable))" } },
};

/* Parameters only: C has no array values. A pointer row takes the array as
 * a pointer to its first element. */
static const TypePair arrays[] = {
    { WIDEN, { "int ", "[3]" }, { "const int ", "[3]" } },
    { WIDEN, { "int ", "[3]" }, { "volatile int ", "[3]" } },
    { WIDEN, { "int ", "[2][3]" }, { "const int ", "[2][3]" } },
    { WIDEN, { "int ", "[2][2][3]" }, { "const int ", "[2][2][3]" } },
    { WIDEN, { "Row ", "" }, { "ConstRow ", "" } },
    { WIDEN, { "Row ", "[2]" }, { "const int ", "[2][3]" } },
    { WIDEN, { "int ", "[2][3]" }, { "ConstRow ", "[2]" } },
    { EITHER, { "const Row ", "[2]" }, { "const int ", "[2][3]" } },
    { WIDEN, { "int *", "[2]" }, { "int *const ", "[2]" } },
    { WIDEN, { "_BitInt(24) ", "[4]" }, { "const _BitInt(24) ", "[4]" } },
    { NEITHER, { "int ", "[3]" }, { "int ", "[4]" } },
    { NEITHER, { "int ", "[2][3]" }, { "int ", "[3][2]" } },
    { NEITHER, { "int *", "[2]" }, { "const int *", "[2]" } },
    { NEITHER, { "int *", "[2]" }, { "const int *const ", "[2]" } },
    { NEITHER, { "int *", "[2][2]" }, { "const int *", "[2][2]" } },
    { NEITHER, { "int *", "[2]" }, { "int *_Nullable ", "[2]" } },
    { NEITHER, { "int *", "[2]" }, { "int *_Static ", "[2]" } },
    { NEITHER, { "_BitInt(8) ", "[4]" }, { "_BitInt(64) ", "[4]" } },
    { NEITHER, { "_BitInt(8) ", "[4]" }, { "unsigned _BitInt(8) ", "[4]" } },
    { NEITHER, { "_BitInt(8) ", "[2][4]" }, { "_BitInt(64) ", "[2][4]" } },
    { NEITHER, { "Bytes ", "[2]" }, { "ConstBytes ", "[2]" } },
};

static const struct {
    bool accepted;
    Declarator array, pointer;
} decays[] = {
    { true, { "int ", "[3]" }, { "int *", "" } },
    { true, { "int ", "[3]" }, { "const int *", "" } },
    { true, { "int *", "[2]" }, { "int **", "" } },
    { true, { "_BitInt(24) ", "[4]" }, { "const _BitInt(24) *", "" } },
    { false, { "const int ", "[3]" }, { "int *", "" } },
    { false, { "volatile int ", "[3]" }, { "int *", "" } },
    { false, { "const int ", "[2][3]" }, { "Row *", "" } },
    { false, { "int *", "[2]" }, { "const int **", "" } },
    { false, { "int *", "[2]" }, { "int *_Nullable *", "" } },
    { false, { "int *_Nullable ", "[2]" }, { "int **", "" } },
    { false, { "_BitInt(8) ", "[4]" }, { "_BitInt(64) *", "" } },
    { false, { "_BitInt(8) ", "[4]" }, { "unsigned _BitInt(8) *", "" } },
};

typedef struct Leak {
    const char *name, *setup, *error; /* The one error is in the last part. */
} Leak;

static const Leak leaks[] = {
    { "bitint_slice_read",
      "int64_t rd(const _BitInt(64)[_Slice] s) { return (int64_t)s[3]; }",
      "int main(void) { _BitInt(8) a[4] = {1, 2, 3, 4}; return rd(a[0..4]) == 4 ? 0 : 1; }" },
    { "bitint_slice_write",
      "void wr(_BitInt(64)[_Slice] s, size_t i) { s[i] = 0x4141414141414141; }",
      "int main(void) { _BitInt(8) a[4] = {1, 2, 3, 4}; for (size_t i = 0; i < 4; ++i) wr(a[0..4], i); return 0; }" },
    { "bitint_pointer",
      "int64_t rd(const _BitInt(64) *p) { return (int64_t)*p; }",
      "int main(void) { _BitInt(8) x = 1; return rd(&x) == 1 ? 0 : 1; }" },
    { "bitint_sign",
      "int64_t rd(const unsigned _BitInt(8) *p) { return (int64_t)*p; }",
      "int main(void) { _BitInt(8) x = -1; return rd(&x) == -1 ? 0 : 1; }" },
    { "bitint_array_param",
      "void put(_BitInt(64) p[4], size_t i) { p[i] = 0x4141414141414141; }",
      "int main(void) { _BitInt(8) a[4] = {1, 2, 3, 4}; for (size_t i = 0; i < 4; ++i) put(a, i); return 0; }" },
    { "function_param_nullable",
      "typedef int (*F)(int *_Nullable p); int deref(int *p) { return *p; }",
      "int main(void) { F f = deref; return f(nullptr); }" },
    { "function_return_nullable",
      "typedef int *(*F)(int *p); int *_Nullable none(int *p) { if (*p > 0) return nullptr; return p; }",
      "int main(void) { int x = 1; F f = none; return *f(&x); }" },
    { "function_param_const",
      "typedef void (*F)(const int *p); static const int K = 3; void put(int *p) { *p = 5; }",
      "int main(void) { F f = put; f(&K); return K; }" },
    { "function_param_const_local",
      "typedef void (*F)(const int *p); void put(int *p) { *p = 5; }",
      "int main(void) { const int k = 3; F f = put; f(&k); return k; }" },
    { "function_param_const_slice",
      "typedef void (*F)(const uint8_t[_Slice] s); void put(uint8_t[_Slice] s) { s[0] = 'X'; }",
      "int main(void) { static const uint8_t t[4] = {1, 2, 3, 4}; F f = put; f(t[0..4]); return t[0]; }" },
    { "function_param_owned",
      "typedef void (*F)(int *p); void eat(int *_Owned p) { *p = 0; }",
      "int main(void) { int x = 9; F f = eat; f(&x); f(&x); return 0; }" },
    { "function_param_bitint",
      "typedef int64_t (*F)(_BitInt(8) v); int64_t wide(_BitInt(64) v) { return (int64_t)v; }",
      "int main(void) { F f = wide; return f(-1) == -1 ? 0 : 1; }" },
    { "function_return_static",
      "typedef const int *_Static (*F)(const int *p); const int *same(const int *p) { return p; }",
      "const int *leak(void) { int x = 5; F f = same; const int *_Static q = f(&x); return q; }" },
    { "function_param_noescape",
      "typedef const int *(*F)(const int *_Noescape p); const int *same(const int *p) { return p; }",
      "const int *leak(void) { int x = 5; F f = same; const int *q = f(&x); return q; }" },
    { "pointer_pointer_const",
      "static const int K = 3;",
      "int main(void) { int x = 1; int *p = &x; const int **pp = &p; *pp = &K; *p = 9; return K; }" },
    { "pointer_pointer_const_argument",
      "static const int K = 3; void aim(const int **pp) { *pp = &K; }",
      "int main(void) { int x = 1; int *p = &x; aim(&p); *p = 9; return K; }" },
    { "pointer_pointer_const_local",
      "void aim(const int **pp, const int *k) { *pp = k; } void set(int *p) { *p = 9; }",
      "int main(void) { const int k = 3; int x = 1; int *p = &x; aim(&p, &k); set(p); return k; }" },
    { "pointer_pointer_nullable",
      "void clear(int *_Nullable *pp) { *pp = nullptr; }",
      "int main(void) { int x = 1; int *p = &x; clear(&p); return *p; }" },
    { "pointer_pointer_owned",
      "void put(int **pp, int *q) { *pp = q; }",
      "void f(int *_Owned o) { int x = 5; put(&o, &x); }" },
    { "pointer_pointer_static",
      "void aim(const char **pp, const char *q) { *pp = q; }",
      "int main(void) { auto s = \"a\"; const char c = 'b'; aim(&s, &c); return *s; }" },
    { "slice_pointer_nullable",
      "void clear(int *_Nullable s[_Slice]) { s[0] = nullptr; }",
      "int main(void) { int x = 1; int y = 2; int *a[2] = { &x, &y }; clear(a[0..2]); return *a[0]; }" },
    { "pointer_slice_const",
      "static const uint8_t t[4] = {1, 2, 3, 4}; void poke(Bytes *m) { (*m)[0] = 'X'; }",
      "int main(void) { ConstBytes r = t[0..4]; poke(&r); return t[0]; }" },
    { "pointer_row_const",
      "static const int K[3] = {1, 2, 3}; void put(Row *r) { (*r)[0] = 9; }",
      "int main(void) { put(&K); return K[0]; }" },
    { "array_param_const",
      "void put(int p[2]) { p[0] = 9; }",
      "int main(void) { const int k[2] = {3, 4}; put(k); return k[0]; }" },
    { "array_param_const_rows",
      "void put(int m[2][3]) { m[1][2] = 9; }",
      "int main(void) { const int a[2][3] = {{1, 2, 3}, {4, 5, 0}}; put(a); return a[1][2]; }" },
    { "array_param_nullable",
      "void clear(int *_Nullable p[2]) { p[0] = nullptr; }",
      "int main(void) { int x = 1; int y = 2; int *a[2] = { &x, &y }; clear(a); return *a[0]; }" },
    { "volatile_pointer",
      "int rd(int *p) { return *p; }",
      "int main(void) { volatile int x = 1; return rd(&x); }" },
    { "volatile_slice",
      "int rd(const int[_Slice] s) { return s[0]; }",
      "int main(void) { volatile int a[2] = {0, 1}; return rd(a[0..2]); }" },
    { "cast_forged_pointer",
      "struct Address { int64_t n; }; struct Holder { int *p; };",
      "int main(void) { struct Address a = { .n = 4096 }; struct Holder h = (struct Holder)a; return *h.p; }" },
    { "conditional_array_length",
      "int last(const int v[4]) { return v[3]; }",
      "int main(void) { int a[4] = {1, 2, 3, 4}; int b[2] = {5, 6}; bool k = false; return last(k ? a : b); }" },
    { "redeclared_nullable",
      "int redeclare_a(const int *p) { return *p; }",
      "int redeclare_a(const int *_Nullable p); int main(void) { return redeclare_a(nullptr); }" },
    { "redeclared_static",
      "const int *redeclare_a(const int *p) { return p; }",
      "const int *_Static redeclare_a(const int *p); const int *_Static leak(void) { int x = 5; return redeclare_a(&x); }" },
    { "redeclared_pointee",
      "int64_t redeclare_a(const int64_t *p) { return *p; }",
      "int64_t redeclare_a(const int8_t *p); int main(void) { int8_t x = 1; return redeclare_a(&x) == 1 ? 0 : 1; }" },
    { "redeclared_missing_parameter",
      "int64_t redeclare_a(int64_t n, const int64_t *p) { return n + *p; }",
      "int64_t redeclare_a(int64_t n); int main(void) { return redeclare_a(1) == 1 ? 0 : 1; }" },
};

typedef struct Verdict {
    const char *code; /* The one error on the line, or nullptr if it is legal. */
    const char *result, *params, *body;
} Verdict;

/* Declarations the verdicts share. */
static const char *const shared[] = {
    "struct Holder { int *p; }; struct Item make(void) { return (struct Item){ .n = 1 }; }",
    "enum Kind { WHOLE, PART };"
    " [[sc::tagged_by(tag)]] struct Tagged { enum Kind tag;"
    " union { [[sc::when(WHOLE)]] int64_t n; [[sc::when(PART)]] double d; }; };",
    "int twice(int n) { return n * 2; } int thrice(int n) { return n * 3; } int64_t halve(int64_t n) { return n / 2; }",
    "void nothing(void) {} int take_two(const int v[2]) { return v[1]; } int take_four(const int v[4]) { return v[3]; }",
};

static const Verdict verdicts[] = {
    /* A cast converts between arithmetic types or discards a value. */
    { nullptr, "int", "float f, enum Tone t, _BitInt(9) b", "return (int)f + (int)t + (int)b + (int)true;" },
    { nullptr, "enum Tone", "int n", "return (enum Tone)n;" },
    { nullptr, "_BitInt(7)", "double d", "return (_BitInt(7))(const int)d;" },
    { nullptr, "bool", "int n", "return (bool)n;" },
    { nullptr, "void", "struct Item v, int s[_Slice], int a[2], int *p",
      "(void)v; (void)s; (void)a; (void)p; (void)twice; (void)nullptr; (void)nothing();" },
    { "SC0214", "struct Other", "struct Item v", "return (struct Other)v;" },
    { "SC0214", "struct Item", "struct Item v", "return (struct Item)v;" },
    { "SC0214", "struct Holder", "int64_t n", "return (struct Holder)n;" },
    { "SC0214", "int64_t", "struct Item v", "return (int64_t)v;" },
    { "SC0214", "struct Tagged", "int64_t n", "return (struct Tagged)n;" },
    { "SC0214", "int64_t", "struct Tagged v", "return (int64_t)v;" },
    { "SC0214", "int64_t", "void", "return (int64_t)make();" },
    { "SC0214", "size_t", "struct Item v", "return sizeof((struct Other)v);" },
    { "SC0214", "void", "int64_t n", "(void)(int64_t[_Slice])n;" },
    { "SC0214", "void", "uint8_t s[_Slice]", "(void)(int64_t[_Slice])s;" },
    { "SC0214", "void", "const uint8_t s[_Slice]", "(void)(uint8_t[_Slice])s;" },
    { "SC0214", "int64_t", "uint8_t s[_Slice]", "return (int64_t)s;" },
    { "SC0214", "struct Item", "uint8_t s[_Slice]", "return (struct Item)s;" },
    { "SC0214", "void", "struct Item v", "(void)(int[_Slice])v;" },
    { "SC0214", "void", "int a[2]", "(void)(int[2])a;" },
    { "SC0214", "int", "void", "return (int)nothing();" },
    { "SC0203", "void", "const int *p", "(void)(int *)p;" },
    { "SC0203", "void", "int64_t n", "(void)(int *)n;" },
    { "SC0203", "int64_t", "int *p", "return (int64_t)p;" },
    { "SC0203", "struct Holder", "int *p", "return (struct Holder)p;" },
    { "SC0203", "int64_t", "int a[2]", "return (int64_t)a;" },
    { "SC0203", "int64_t", "void", "return (int64_t)twice;" },
    { "SC0203", "int64_t", "void", "return (int64_t)nullptr;" },

    /* `?:` is as restricted as its arms together. */
    { nullptr, "const int *_Static", "bool k, const int *_Static a, const int *_Static b", "return k ? a : b;" },
    { nullptr, "const int *_Static _Nullable", "bool k, const int *_Static a", "return k ? a : nullptr;" },
    { nullptr, "const int *_Static _Nullable", "bool k, const int *_Static a", "return k ? nullptr : a;" },
    { nullptr, "const char *_Static", "bool k", "return k ? \"yes\" : \"no\";" },
    { nullptr, "int", "bool k, const int *_Static s", "int x = 5; const int *r = k ? s : &x; return *r;" },
    { nullptr, "int", "bool k, const int *_Static s", "int x = 5; const int *r = k ? &x : s; return *r;" },
    { "SC0404", "const int *_Static", "bool k, const int *_Static s, const int *p", "return k ? s : p;" },
    { "SC0404", "const int *_Static", "bool k, const int *_Static s, const int *p", "return k ? p : s;" },
    { "SC0404", "const int *'a", "bool k, const int *'a x, const int *'b y", "return k ? y : x;" },
    { nullptr, "void", "bool k, int *p", "static_assert(_Generic(k ? p : nullptr, int *_Nullable: 1, default: 0));" },
    { nullptr, "void", "bool k, int *p, int *_Nullable q", "static_assert(_Generic(k ? p : q, int *_Nullable: 1, default: 0));" },
    { nullptr, "void", "bool k, int *p, const int *q", "static_assert(_Generic(k ? p : q, const int *: 1, default: 0));" },
    { nullptr, "void", "bool k, volatile int *p, const int *q",
      "static_assert(_Generic(k ? p : q, const volatile int *: 1, default: 0));" },
    { nullptr, "void", "bool k, const int *p, void *q", "static_assert(_Generic(k ? p : q, const void *: 1, default: 0));" },
    { nullptr, "void", "bool k", "static_assert(_Generic(k ? twice : thrice, int (*)(int): 1, default: 0));" },
    { nullptr, "void", "bool k, enum Tone t", "static_assert(_Generic(k ? t : 2.5, double: 1, default: 0));" },
    { nullptr, "double", "bool k, enum Tone t", "return k ? t : 2.5;" },
    { nullptr, "void", "bool k, _BitInt(8) a, _BitInt(64) b", "static_assert(_Generic(k ? a : b, _BitInt(64): 1, default: 0));" },
    { nullptr, "void", "bool k, _BitInt(8) a, unsigned _BitInt(8) b",
      "static_assert(_Generic(k ? a : b, unsigned _BitInt(8): 1, default: 0));" },
    { nullptr, "void", "bool k", "k ? nothing() : nothing(); (void)(k ? nullptr : nullptr);" },
    { nullptr, "int", "bool k, int a[4], const int b[2]", "return take_two(k ? a : b) + (k ? b : a)[1];" },
    { "SC0214", "int", "bool k, int a[4], const int b[2]", "return take_four(k ? a : b);" },
    { "SC0214", "int", "bool k, int a[4], const int b[2]", "return take_four(k ? b : a);" },
    { "SC0229", "void", "bool k, int a[2], const int b[2]", "(k ? a : b)[1] = 9;" },
    { "SC0214", "void", "bool k, int a[2], int8_t b[2]", "(void)(k ? a : b);" },
    { "SC0214", "void", "bool k, int a[2]", "(void)(k ? a : nullptr);" },
    { "SC0214", "void", "bool k, int *p, const int *q", "int *r = k ? p : q; (void)r;" },
    { "SC0214", "void", "bool k, int *p, int *_Owned _Nullable q", "(void)(k ? p : &*p == q);" },
    { "SC0214", "void", "bool k, int *p", "(void)(k ? p : 4096);" },
    { "SC0214", "void", "bool k, int *p", "(void)(k ? 0 : p);" },
    { "SC0214", "void", "bool k, int *p, int s[_Slice]", "(void)(k ? p : s);" },
    { "SC0214", "void", "bool k, int s[_Slice]", "(void)(k ? s : nullptr);" },
    { "SC0214", "void", "bool k", "(void)(k ? twice : halve);" },
    { "SC0214", "int", "bool k", "return k ? nullptr : 5;" },
    { "SC0214", "int", "bool k", "return k ? 5 : nullptr;" },
    { "SC0214", "void", "bool k, struct Item v", "(void)(k ? v : 5);" },
    { "SC0214", "void", "bool k, struct Item v, struct Other w", "(void)(k ? v : w);" },
    { "SC0214", "void", "bool k", "k ? nothing() : 2;" },
    { "SC0602", "int", "bool k, int a[4]", "return a[k ? (size_t)1 : 2.5];" },

    /* `==` and `!=` compare numbers with numbers and pointers with pointers. */
    { nullptr, "bool", "enum Shade s, enum Tone t, _BitInt(9) b, double d",
      "return s == t && t != 1 && b == 1u && d == 1 && true == b && s == 'a';" },
    { nullptr, "bool", "int *_Nullable p", "return p == nullptr || nullptr != p || nullptr == nullptr;" },
    { nullptr, "bool", "int *p, const int *q, volatile int *r, int *_Nullable s", "return p == q && q != r && s == p;" },
    { nullptr, "bool", "int *p, const void *v", "return p == v || v != p;" },
    { nullptr, "bool", "int (*f)(int)", "return f == twice && twice != f && f != thrice;" },
    { nullptr, "bool", "int a[2], const int *p", "return a == p && p != a;" },
    { "SC0214", "bool", "int *p", "return p == 5;" },
    { "SC0214", "bool", "int *_Nullable p", "return p == 0;" },
    { "SC0214", "bool", "int *p", "return false != p;" },
    { "SC0214", "bool", "int n", "return n == nullptr;" },
    { "SC0214", "bool", "int *p, int8_t *q", "return p == q;" },
    { "SC0214", "bool", "int *p, int64_t n", "return n != p;" },
    { "SC0214", "bool", "int (*f)(int)", "return f == halve;" },
    { "SC0214", "bool", "const void *v", "return v == twice;" },
    { "SC0214", "bool", "struct Item v", "return v == v;" },
    { "SC0214", "bool", "struct Item v, struct Other w", "return v != w;" },
    { "SC0214", "bool", "struct Item v", "return v == 1;" },
    { "SC0214", "bool", "int s[_Slice]", "return s == s;" },
    { "SC0214", "bool", "int s[_Slice]", "return s == nullptr;" },
    { "SC0214", "bool", "int s[_Slice], int *p", "return p != s;" },
    { "SC0214", "bool", "int a[2], int s[_Slice]", "return a == s;" },
};

static size_t conversions, operands, redeclarations;

/* A program under construction. Every line after `clean` must be an error. */
typedef struct Program {
    char text[1 << 18];
    size_t size;
    unsigned lines, clean;
} Program;

__attribute__((format(printf, 2, 3))) static void add_line(Program *p, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int n = vsnprintf(p->text + p->size, sizeof p->text - p->size, format, args);
    va_end(args);
    REQUIRE(n > 0 && (size_t)n < sizeof p->text - p->size - 1);
    p->size += (size_t)n;
    p->text[p->size++] = '\n';
    p->text[p->size] = '\0';
    ++p->lines;
}

static void start_program(Program *p) {
    p->size = 0;
    p->lines = 0;
    add_line(p, "#include <stddef.h>");
    add_line(p, "#include <stdint.h>");
    add_line(p, "typedef int Row[3]; typedef const int ConstRow[3];");
    add_line(p, "typedef uint8_t[_Slice] Bytes; typedef const uint8_t[_Slice] ConstBytes;");
    add_line(p, "struct Item { int n; }; struct Other { int n; };");
    add_line(p, "enum Shade : uint8_t { DARK }; enum Tone : uint8_t { LOW };");
    p->clean = p->lines;
}

static size_t count_errors(const char *text) {
    size_t count = strncmp(text, "error[", 6) == 0;
    while ((text = strstr(text, "\nerror[")) != nullptr) {
        ++count;
        ++text;
    }
    return count;
}

/* Whether `check` reported `code` at this line. */
static bool error_at(const char *errors, const char *source, unsigned line, const char *code) {
    Path location, title;
    path_format(location, "\n  --> %s:%u:", source, line);
    path_format(title, "error[%s]:", code);
    const char *at = strstr(errors, location);
    while (at != nullptr && at > errors && at[-1] != '\n') --at;
    return at != nullptr && strncmp(at, title, strlen(title)) == 0;
}

/* `check` reports one error on each line after p->clean and no other: SC0227
 * for a typedef or a redeclared function, SC0214 for anything else. */
static void check_program(const char *source, const Program *p) {
    write_file(source, p->text);
    unsigned errors = p->lines - p->clean;
    Result r = run_command((const char *const[]){ "timeout", "20", compiler, "check", source, nullptr });
    bool ok = r.status == (errors == 0 ? 0 : 1) && count_errors(r.err.data) == errors;
    const char *line = p->text;
    for (unsigned n = 1; ok && n <= p->lines; ++n, line = strchr(line, '\n') + 1) {
        if (n <= p->clean) continue;
        const char *function = strstr(line, " redeclare_");
        bool declares = strncmp(line, "typedef ", 8) == 0 || (function != nullptr && function < strchr(line, '\n'));
        ok = error_at(r.err.data, source, n, declares ? "SC0227" : "SC0214");
    }
    if (!ok) {
        fprintf(stderr, "FAIL [type-equality] %s: expected an error on each line after %u and no other, exit %d\n%s",
                source, p->clean, r.status, r.err.data);
        exit(1);
    }
    free_result(r);
    REQUIRE(unlink(source) == 0);
}

/* One conversion on each line, in every form the type allows. `side` and
 * `row` name the function whose parameter has the type `to`. */
static void add_conversion(Program *p, Declarator from, Declarator to, char side, size_t row, bool values) {
    unsigned id = p->lines;
    add_line(p, "void argument_%u(%ss%s) { take_%c%zu(s); }", id, from.before, from.after, side, row);
    ++conversions;
    if (!values) return;
    add_line(p, "void initializer_%u(%ss%s) { %sd%s = s; }", id, from.before, from.after, to.before, to.after);
    add_line(p, "void assignment_%u(%ss%s, %sd%s) { d = s; }", id, from.before, from.after, to.before, to.after);
    conversions += 2;
}

static void add_takers(Program *p, Declarator a, Declarator b, size_t row) {
    add_line(p, "void take_a%zu(%sd%s) {}", row, a.before, a.after);
    add_line(p, "void take_b%zu(%sd%s) {}", row, b.before, b.after);
}

/* Both types as the arms of `?:`, and as operands of `==` unless they are slices. */
static void add_operands(Program *p, Declarator a, Declarator b) {
    unsigned id = p->lines;
    add_line(p, "void choose_%u(bool k, %ss%s, %sd%s) { (void)(k ? s : d); }", id, a.before, a.after, b.before, b.after);
    ++operands;
    if (strncmp(a.after, "[_Slice]", 8) == 0) return;
    add_line(p, "bool compare_%u(%ss%s, %sd%s) { return s == d; }", id, a.before, a.after, b.before, b.after);
    ++operands;
}

/* One function declared twice, with a parameter of each type. */
static void add_redeclared(Program *p, Declarator a, Declarator b) {
    unsigned id = p->lines;
    add_line(p, "void redeclare_%u(%ss%s); void redeclare_%u(%sd%s) {}", id, a.before, a.after, id, b.before, b.after);
    ++redeclarations;
}

static void add_allowed(Program *p, const TypePair *pair, size_t row, bool values) {
    const Declarator a = pair->a, b = pair->b;
    add_takers(p, a, b, row);
    add_conversion(p, a, a, 'a', row, values);
    add_conversion(p, b, b, 'b', row, values);
    if (pair->allowed != NEITHER) add_conversion(p, a, b, 'b', row, values);
    if (pair->allowed == EITHER) add_conversion(p, b, a, 'a', row, values);
    add_redeclared(p, a, a);
    add_redeclared(p, b, b);
    if (pair->allowed == EITHER) add_redeclared(p, a, b);
    if (values) {
        add_operands(p, a, a);
        add_operands(p, b, b);
        if (pair->allowed != NEITHER) add_operands(p, a, b);
    }
    if (pair->allowed == EITHER || !values) return;
    /* _Generic tells the two types apart too. */
    add_line(p, "typedef %sA%zu%s; typedef %sB%zu%s;", a.before, row, a.after, b.before, row, b.after);
    add_line(p, "A%zu redeclare_a%zu(void); A%zu redeclare_a%zu(void);", row, row, row, row);
    add_line(p, "B%zu redeclare_b%zu(void); B%zu redeclare_b%zu(void);", row, row, row, row);
    redeclarations += 2;
    add_line(p, "void select_%zu(A%zu s, B%zu d) {", row, row, row);
    add_line(p, "static_assert(_Generic(s, A%zu: 1, B%zu: 0) && _Generic(d, A%zu: 0, B%zu: 1));", row, row, row, row);
    add_line(p, "static_assert(_Generic(s, B%zu: 0, default: 1) && _Generic(d, A%zu: 0, default: 1)); }", row, row);
}

static void check_rejected(Program *p, const char *source, const TypePair *pair, bool values) {
    if (pair->allowed == EITHER) return;
    const Declarator a = pair->a, b = pair->b;
    start_program(p);
    add_takers(p, a, b, 0);
    add_line(p, "typedef %sT%s; typedef %sT%s;", a.before, a.after, a.before, a.after);
    add_line(p, "typedef %sA%s; typedef %sB%s;", a.before, a.after, b.before, b.after);
    p->clean = p->lines;
    add_line(p, "typedef %sT%s;", b.before, b.after);
    if (pair->allowed == NEITHER) add_conversion(p, a, b, 'b', 0, values);
    add_conversion(p, b, a, 'a', 0, values);
    add_redeclared(p, a, b);
    add_redeclared(p, b, a);
    if (values) {
        add_line(p, "A redeclare_result(void); B redeclare_result(void);");
        ++redeclarations;
        if (pair->allowed == NEITHER) add_operands(p, a, b);
        if (pair->allowed == NEITHER) add_operands(p, b, a);
    }
    check_program(source, p);
}

/* The legal verdicts pass together. The others each report their own error,
 * also together, since one mistake must not hide the next. */
static void check_verdicts(Program *p, const char *source) {
    static constexpr size_t count = sizeof verdicts / sizeof verdicts[0];
    for (int legal = 0; legal < 2; ++legal) {
        const char *codes[count + 1] = {};
        start_program(p);
        for (size_t i = 0; i < sizeof shared / sizeof shared[0]; ++i) add_line(p, "%s", shared[i]);
        p->clean = p->lines;
        for (size_t i = 0; i < count; ++i) {
            const Verdict v = verdicts[i];
            if ((v.code == nullptr) != legal) continue;
            add_line(p, "%s verdict_%zu(%s) { %s }", v.result, i, v.params, v.body);
            codes[p->lines - p->clean] = v.code;
        }
        if (legal) {
            p->clean = p->lines;
            check_program(source, p);
            continue;
        }
        write_file(source, p->text);
        Result r = run_command((const char *const[]){ "timeout", "20", compiler, "check", source, nullptr });
        bool ok = r.status == 1 && count_errors(r.err.data) == p->lines - p->clean;
        for (unsigned n = p->clean + 1; ok && n <= p->lines; ++n) ok = error_at(r.err.data, source, n, codes[n - p->clean]);
        if (!ok) {
            fprintf(stderr, "FAIL [type-equality] %s: a verdict is missing or has another code, exit %d\n%s",
                    source, r.status, r.err.data);
            exit(1);
        }
        free_result(r);
        REQUIRE(unlink(source) == 0);
    }
}

/* The conversions that stay legal compile and run on both backends. */
static void run_conversions(const char *work) {
    static const char *const backends[] = { "filcc", "native" };
    for (size_t i = 0; i < sizeof backends / sizeof backends[0]; ++i) {
        Path image, option;
        path_format(image, "%s/%s.exe", work, backends[i]);
        path_format(option, "--backend=%s", backends[i]);
        command_ok((const char *const[]){ compiler, "build", "--no-review", option, "-o", image,
                                          "tests/types/conversions.sc", nullptr });
        require_result(backends[i], run_test(i == 0 ? BACKEND_FILC : BACKEND_SSE2, image, nullptr), 0,
                       "arrays 6 21 78 3\nbitint 10 -3 200 24\npointers 7 7 5\nslices 12 9\n"
                       "functions 4 4 8 21 3 66\nindirect 3 12 12 12 12 12 12\n"
                       "choices 7 8 7 5 9 2 5 -3 5000000000 6 2 2\nequal 1 1 1 1 1 0 1 1\n", nullptr);
        REQUIRE(unlink(image) == 0);
    }
}

void type_equality(void) {
    static Program allowed, rejected;
    static constexpr size_t pair_count = sizeof pairs / sizeof pairs[0], array_count = sizeof arrays / sizeof arrays[0];
    static constexpr size_t decay_count = sizeof decays / sizeof decays[0], leak_count = sizeof leaks / sizeof leaks[0];
    Path work, source;
    work_dir(work, "build/tests", "type-equality");
    path_format(source, "%s/case.sc", work);
    start_program(&allowed);
    for (size_t i = 0; i < pair_count + array_count; ++i) {
        bool values = i < pair_count;
        const TypePair *pair = values ? &pairs[i] : &arrays[i - pair_count];
        add_allowed(&allowed, pair, i, values);
        check_rejected(&rejected, source, pair, values);
    }
    for (size_t i = 0; i < decay_count; ++i) {
        Program *p = decays[i].accepted ? &allowed : &rejected;
        if (p == &rejected) start_program(p);
        add_takers(p, decays[i].array, decays[i].pointer, pair_count + array_count + i);
        p->clean = p->lines;
        add_conversion(p, decays[i].array, decays[i].pointer, 'b', pair_count + array_count + i, false);
        if (p == &rejected) check_program(source, p);
    }
    allowed.clean = allowed.lines;
    check_program(source, &allowed);
    check_verdicts(&rejected, source);
    for (size_t i = 0; i < leak_count; ++i) {
        path_format(source, "%s/%s.sc", work, leaks[i].name);
        start_program(&rejected);
        add_line(&rejected, "%s", leaks[i].setup);
        rejected.clean = rejected.lines;
        add_line(&rejected, "%s", leaks[i].error);
        check_program(source, &rejected);
    }
    run_conversions(work);
    REQUIRE(rmdir(work) == 0);
    printf("PASS [type-equality] %zu type pairs, %zu conversions, %zu redeclarations, %zu operand pairs, "
           "%zu single-line verdicts, %zu unsound programs rejected, "
           "valid conversions run on filcc and native\n",
           pair_count + array_count + decay_count, conversions, redeclarations, operands,
           sizeof verdicts / sizeof verdicts[0], leak_count);
}
