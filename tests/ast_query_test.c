/*
 * The iterators of sema/ast_query.h must reach every part of a function once.
 * Each place of PROGRAM that is evaluated holds a different number, from 1 to
 * LAST. Numbers from 100 up are in places that are not evaluated.
 */

#include "driver/frontend.h"
#include "sema/ast_query.h"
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

int main(void) {
    const ScTargetInfo target = sc_target_default();
    const ScFrontendSource source = { .path = "<test>", .text = PROGRAM, .length = sizeof PROGRAM - 1 };
    ScFrontend fe = {};
    sc_frontend_init(&fe, &(ScFrontendOptions){ .sources = &source, .source_count = 1, .target = &target,
                                                .diagnostics = stderr });
    REQUIRE(sc_frontend_complete(&fe));
    const ScDecl *f = nullptr;
    for (size_t i = 0; i < fe.tu.decl_count; ++i) {
        const ScDecl *d = fe.tu.decls[i];
        if (d->kind == SC_DECL_FUNC && strcmp(sc_intern_str(&fe.intern, d->name), "f") == 0) f = d;
    }
    REQUIRE(f != nullptr);
    Visit v = {};
    visit_stmt(&v, f->func.body);
    int failures = 0;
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
    printf("PASS [ast_query] the iterators visit %zu places once each\n", LAST);
    return 0;
}
