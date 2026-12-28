/*
 * The iterators of sema/ast_query.h must reach every part of a function once.
 * Each place of PROGRAM that is evaluated holds a different number, from 1 to
 * LAST. Numbers from 100 up are in places that are not evaluated.
 */

#include "driver/frontend.h"
#include "sema/ast_query.h"
#include "sema/checks.h"
#include "test_process.h"

#include <string.h>

static constexpr char PROGRAM[] =
    "struct P { int a; };\n"
    "static int g(int x, int y) { return x + y; }\n"
    "static struct P h(int x) { return (struct P){ .a = x }; }\n"
    "int f(int n, int[_Slice] s, int *_Owned _Nullable o) {\n"
    "    int a[2] = { 1, 2 };\n"
    "    int b = -3;\n"
    "    b = 4 + 5;\n"
    "    b = n > 0 + 6 ? 7 : 8;\n"
    "    b = g(9, 10) + h(11).a;\n"
    "    b = s[12];\n"
    "    int[_Slice] t = s[13..14];\n"
    "    b = (int)15 + sc_bit_cast(int, 16) + (int)sizeof(100) + (int)sizeof(int[101]);\n"
    "    int *_Owned _Nullable p = _Take(o);\n"
    "    if (n < 17) b = 18; else b = 19;\n"
    "    while (n < 20) { b = 21; break; }\n"
    "    do { b = 22; } while (n < 23);\n"
    "    for (int i = 24; i < 25; i += 26) { b = 27; continue; }\n"
    "    for (;;) { b = 28; goto end; }\n"
    "    end: b = 29;\n"
    "    switch (n + 30) {\n"
    "    case 102: break;\n"
    "    case 103: b = 31; b = 32; break;\n"
    "    default: b = 33;\n"
    "    }\n"
    "    static_assert(104 > 0);\n"
    "    defer b = 34;\n"
    "    arena A { b = 35; }\n"
    "    return 36 + b + a[0] + (int)t.len + (p == nullptr);\n"
    "}\n"
    "int main(void) { return 0; }\n";
static constexpr size_t LAST = 36;

typedef struct Visit {
    unsigned numbers[LAST + 1]; /* 0 also counts the zeros of the program */
    unsigned kinds[SC_EXPR_GENERIC + 1];
    unsigned statements[SC_STMT_STATIC_ASSERT + 1];
} Visit;

static void visit_expr(Visit *v, const ScExpr *e) {
    if (e == nullptr) return;
    ++v->kinds[e->kind];
    if (e->kind == SC_EXPR_INT) {
        REQUIRE(e->int_lit.val <= LAST);
        ++v->numbers[e->int_lit.val];
    }
    for (size_t i = 0; i < sc_operand_count(e); ++i) visit_expr(v, sc_operand(e, i));
}

static void visit_stmt(Visit *v, const ScStmt *s) {
    if (s == nullptr) return;
    ++v->statements[s->kind];
    ScStmtParts parts = { .stmt = s };
    for (ScStmtPart part; sc_next_part(&parts, &part);) {
        REQUIRE(part.expr == nullptr || part.stmt == nullptr);
        visit_expr(v, part.expr);
        visit_stmt(v, part.stmt);
    }
}

/* The order plans of sema/checks.h. Each function returns one call or
 * subscript, and `expect` says what its plan must be. */
static constexpr char ORDER_PROGRAM[] =
    "struct P { int a; int m[2]; };\n"
    "struct H { int (*p)(int); };\n"
    "static int one(int x) { return x; }\n"
    "static size_t at(size_t *i) { return ++*i; }\n"
    "static int two(struct P p, int n) { return p.a + n; }\n"
    "static int pair(struct P p, struct P q) { return p.a + q.a; }\n"
    "static int part(int[_Slice] s, size_t n) { return s[0] + (int)n; }\n"
    "static int scalar(int a, size_t n) { return a + (int)n; }\n"
    "static int[_Slice] same(int[_Slice] s) { return s; }\n"
    "int call_direct(void) { return one(1); }\n"
    "int call_pointer(int (*f)(int)) { return f(1); }\n"
    "int call_field(struct H *h) { return h->p(1); }\n"
    "int hold_record(struct P p) { return two(p, one(1)); }\n"
    "int hold_slice(int[_Slice] s, size_t i) { return part(s, at(&i)); }\n"
    "int free_record(struct P p) { return two(p, 1); }\n"
    "int free_last(struct P p) { return pair((struct P){ .a = one(1) }, p); }\n"
    "int free_scalar(int a, size_t i) { return scalar(a, at(&i)); }\n"
    "int index_plain(int[_Slice] s, size_t i) { return s[i]; }\n"
    "int index_slice(int[_Slice] s, size_t i) { return s[at(&i)]; }\n"
    "int index_made(int[_Slice] s, size_t i) { return same(s)[i]; }\n"
    "int index_array(size_t i) { int a[2] = { 1, 2 }; return a[at(&i)]; }\n"
    "int index_inner(size_t i, size_t j) { int a[2][2] = {}; return a[j][at(&i)]; }\n"
    "int index_fixed(size_t i) { struct P p[2] = {}; return p[1].m[at(&i)]; }\n"
    "int main(void) { return 0; }\n";

static const struct {
    const char *function;
    bool through_pointer, holds_first, base_first;
} ORDER[] = {
    { "call_direct", false, false, false },  { "call_pointer", true, false, false },
    { "call_field", true, false, false },    { "hold_record", false, true, false },
    { "hold_slice", false, true, false },    { "free_record", false, false, false },
    { "free_last", false, false, false },    { "free_scalar", false, false, false },
    { "index_plain", false, false, false },  { "index_slice", false, false, true },
    { "index_made", false, false, true },    { "index_array", false, false, false },
    { "index_inner", false, false, true },   { "index_fixed", false, false, false },
};

static const ScDecl *find_function(ScFrontend *fe, const char *name) {
    for (size_t i = 0; i < fe->tu.decl_count; ++i) {
        const ScDecl *d = fe->tu.decls[i];
        if (d->kind == SC_DECL_FUNC && strcmp(sc_intern_str(&fe->intern, d->name), name) == 0) return d;
    }
    return nullptr;
}

static void check_program_text(ScFrontend *fe, const ScTargetInfo *target, const char *text) {
    const ScFrontendSource source = { .path = "<test>", .text = text, .length = strlen(text) };
    sc_frontend_init(fe, &(ScFrontendOptions){ .sources = &source, .source_count = 1, .target = target,
                                               .diagnostics = stderr });
    REQUIRE(sc_frontend_complete(fe));
}

static int check_order_plans(const ScTargetInfo *target) {
    ScFrontend fe = {};
    check_program_text(&fe, target, ORDER_PROGRAM);
    int failures = 0;
    for (size_t i = 0; i < sizeof ORDER / sizeof ORDER[0]; ++i) {
        const ScDecl *f = find_function(&fe, ORDER[i].function);
        REQUIRE(f != nullptr);
        const ScStmt *last = f->func.body->block.stmts[f->func.body->block.count - 1];
        REQUIRE(last->kind == SC_STMT_RETURN);
        const ScExpr *e = last->ret.expr;
        bool call = e->kind == SC_EXPR_CALL;
        REQUIRE(call || e->kind == SC_EXPR_INDEX);
        bool ok = call ? sc_call_plan(e).signature != nullptr &&
                         sc_call_plan(e).through_pointer == ORDER[i].through_pointer &&
                         sc_call_holds_arg(e, 0) == ORDER[i].holds_first
                       : sc_index_plan(e, false).base_first == ORDER[i].base_first;
        if (ok) continue;
        fprintf(stderr, "FAIL [ast_query] wrong order plan for %s\n", ORDER[i].function);
        ++failures;
    }
    sc_frontend_destroy(&fe);
    return failures;
}

int main(void) {
    const ScTargetInfo target = sc_target_default();
    ScFrontend fe = {};
    check_program_text(&fe, &target, PROGRAM);
    const ScDecl *f = find_function(&fe, "f");
    REQUIRE(f != nullptr);
    Visit v = {};
    visit_stmt(&v, f->func.body);
    int failures = check_order_plans(&target);
    for (size_t n = 1; n <= LAST; ++n) {
        if (v.numbers[n] == 1) continue;
        fprintf(stderr, "FAIL [ast_query] the place of %zu was visited %u times\n", n, v.numbers[n]);
        ++failures;
    }
    for (ScExprKind k = SC_EXPR_IDENT; k <= SC_EXPR_INIT_LIST; ++k) {
        if (v.kinds[k] != 0) continue;
        fprintf(stderr, "FAIL [ast_query] no expression of kind %u\n", (unsigned)k);
        ++failures;
    }
    for (ScStmtKind k = SC_STMT_BLOCK; k <= SC_STMT_STATIC_ASSERT; ++k) {
        if (v.statements[k] != 0 || k == SC_STMT_ARENA_RESET || k == SC_STMT_ARENA_FREE) continue;
        fprintf(stderr, "FAIL [ast_query] no statement of kind %u\n", (unsigned)k);
        ++failures;
    }
    sc_frontend_destroy(&fe);
    if (failures != 0) return 1;
    printf("PASS [ast_query] the iterators visit %zu places once each, and %zu order plans are right\n", LAST,
           sizeof ORDER / sizeof ORDER[0]);
    return 0;
}
