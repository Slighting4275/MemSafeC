/* Exit plans (src/sema/exits.c): which cleanup runs when control leaves
 * scopes, and in what order. Every backend lowers these plans as given, so
 * this ordering is the contract they all share. */
#include "sema/exits.h"

#include <stdio.h>
#include <stdlib.h>

static int failures = 0;

/* Distinct statements to name defers and arenas by. */
static ScStmt stmts[8];

static ScExitAction defer_at(int id, uint32_t depth) {
    return (ScExitAction){ .kind = SC_EXIT_DEFER, .stmt = &stmts[id], .depth = depth };
}
static ScExitAction drop_at(int id, uint32_t depth) {
    return (ScExitAction){ .kind = SC_EXIT_DROP, .decl = &stmts[id], .name = (ScSymId)id, .depth = depth };
}
static ScExitAction arena_at(int id, uint32_t depth) {
    return (ScExitAction){ .kind = SC_EXIT_ARENA, .stmt = &stmts[id], .depth = depth };
}

/* `want` lists kind letters and ids: "f3" defer 3, "d2" drop 2, "a1" arena 1. */
static void expect_plan(const char *what, ScExitPlan plan, const char *want) {
    char got[64] = {};
    size_t n = 0;
    for (uint32_t i = 0; i < plan.count && n + 3 < sizeof got; ++i) {
        const ScExitAction *a = &plan.actions[i];
        char k = a->kind == SC_EXIT_DEFER ? 'f' : a->kind == SC_EXIT_DROP ? 'd' : 'a';
        const ScStmt *s = a->kind == SC_EXIT_DROP ? a->decl : a->stmt;
        if (n > 0) got[n++] = ' ';
        got[n++] = k;
        got[n++] = (char)('0' + (s - stmts));
    }
    bool ok = true;
    for (size_t i = 0; ok && (got[i] != '\0' || want[i] != '\0'); ++i) ok = got[i] == want[i];
    if (!ok) {
        fprintf(stderr, "FAIL [exits] %s: got \"%s\", want \"%s\"\n", what, got, want);
        ++failures;
    }
}

int main(void) {
    ScArena arena;
    sc_arena_init(&arena, 4096);
    ScExitStack st = {};

    /* depth 1: drop 0, defer 1; arena 2 whose body is depth 2;
     * depth 2: drop 3, defer 4, drop 5; depth 3: defer 6 */
    sc_exits_push(&st, drop_at(0, 1));
    sc_exits_push(&st, defer_at(1, 1));
    sc_exits_push(&st, arena_at(2, 2));
    sc_exits_push(&st, drop_at(3, 2));
    sc_exits_push(&st, defer_at(4, 2));
    sc_exits_push(&st, drop_at(5, 2));
    sc_exits_push(&st, defer_at(6, 3));

    expect_plan("block end (depth 3)", sc_exits_plan(&st, &arena, 2, false), "f6");
    expect_plan("jump to depth 1: defers, drops, then the arena, per scope",
                sc_exits_plan(&st, &arena, 1, true), "f6 f4 d5 d3 a2");
    expect_plan("block end never frees its arena", sc_exits_plan(&st, &arena, 1, false), "f6 f4 d5 d3");
    expect_plan("return leaves everything", sc_exits_plan(&st, &arena, 0, true), "f6 f4 d5 d3 a2 f1 d0");
    expect_plan("jump within the scope runs nothing", sc_exits_plan(&st, &arena, 3, true), "");

    ScExitStack snap = sc_exits_snapshot(&st, &arena);
    sc_exits_pop(&st, 2);
    expect_plan("pop forgets deeper scopes", sc_exits_plan(&st, &arena, 0, true), "f1 d0");
    expect_plan("a snapshot keeps the stack as it was (goto)", sc_exits_plan(&snap, &arena, 1, true),
                "f6 f4 d5 d3 a2");

    sc_exits_free(&st);
    sc_arena_destroy(&arena);
    if (failures > 0) return 1;
    puts("PASS [exits] scope-exit plans: order per scope (defers, drops, arena), jumps, snapshots");
    return 0;
}
