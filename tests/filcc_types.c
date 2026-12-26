#define _POSIX_C_SOURCE 200809L

/*
 * Which types convert to which. Each row of `pairs` names two types that
 * differ in one place. Both must convert to themselves, and to each other only
 * as the row says, as an argument, an initializer and an assignment. `leaks`
 * holds whole programs that once compiled and then read the wrong width, wrote
 * a constant or used a null, freed or dead pointer.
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
};

static size_t conversions;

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

/* `check` reports one error on each line after p->clean and no other: SC0227
 * for a typedef, SC0214 for a conversion. */
static void check_program(const char *source, const Program *p) {
    write_file(source, p->text);
    unsigned errors = p->lines - p->clean;
    Result r = run_command((const char *const[]){ "timeout", "20", compiler, "check", source, nullptr });
    bool ok = r.status == (errors == 0 ? 0 : 1) && count_errors(r.err.data) == errors;
    const char *line = p->text;
    for (unsigned n = 1; ok && n <= p->lines; ++n, line = strchr(line, '\n') + 1) {
        if (n <= p->clean) continue;
        Path location;
        path_format(location, "\n  --> %s:%u:", source, n);
        const char *at = strstr(r.err.data, location);
        while (at != nullptr && at > r.err.data && at[-1] != '\n') --at;
        const char *code = strncmp(line, "typedef ", 8) == 0 ? "error[SC0227]:" : "error[SC0214]:";
        ok = at != nullptr && strncmp(at, code, strlen(code)) == 0;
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

static void add_allowed(Program *p, const TypePair *pair, size_t row, bool values) {
    const Declarator a = pair->a, b = pair->b;
    add_takers(p, a, b, row);
    add_conversion(p, a, a, 'a', row, values);
    add_conversion(p, b, b, 'b', row, values);
    if (pair->allowed != NEITHER) add_conversion(p, a, b, 'b', row, values);
    if (pair->allowed == EITHER) add_conversion(p, b, a, 'a', row, values);
    if (pair->allowed == EITHER || !values) return;
    /* _Generic tells the two types apart too. */
    add_line(p, "typedef %sA%zu%s; typedef %sB%zu%s;", a.before, row, a.after, b.before, row, b.after);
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
    p->clean = p->lines;
    add_line(p, "typedef %sT%s;", b.before, b.after);
    if (pair->allowed == NEITHER) add_conversion(p, a, b, 'b', 0, values);
    add_conversion(p, b, a, 'a', 0, values);
    check_program(source, p);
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
                       "functions 4 4 8 21 3 66\n", nullptr);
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
    printf("PASS [type-equality] %zu type pairs, %zu conversions, %zu unsound programs rejected, "
           "valid conversions run on filcc and native\n",
           pair_count + array_count + decay_count, conversions, leak_count);
}
