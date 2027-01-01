/* See selfhost_exits.h. */

#include "selfhost_exits.h"
#include "exits_sc.h"
#include "sema/exits.h"
#include "sema/type.h"
#include "test_process.h"

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Forward declarations for Stage 0's src/sema/exits.c twin. */
ScSymId stage0_drop_flag_name(ScInterner *intern, ScSymId name);
ScDropPlan stage0_exit_drop_plan(const ScExitAction *action);
void stage0_exits_push(ScExitStack *st, ScExitAction action);
void stage0_exits_pop(ScExitStack *st, uint32_t depth);
ScExitStack stage0_exits_snapshot(const ScExitStack *st, ScArena *arena);
ScExitPlan stage0_exits_plan(const ScExitStack *st, ScArena *arena, uint32_t target_depth, bool with_arenas);
void stage0_exits_free(ScExitStack *st);

#define sc_drop_flag_name stage0_drop_flag_name
#define sc_exit_drop_plan stage0_exit_drop_plan
#define sc_exits_push stage0_exits_push
#define sc_exits_pop stage0_exits_pop
#define sc_exits_snapshot stage0_exits_snapshot
#define sc_exits_plan stage0_exits_plan
#define sc_exits_free stage0_exits_free
#include "sema/exits.c"
#undef sc_drop_flag_name
#undef sc_exit_drop_plan
#undef sc_exits_push
#undef sc_exits_pop
#undef sc_exits_snapshot
#undef sc_exits_plan
#undef sc_exits_free

typedef struct ExitsApi {
    ScSymId (*drop_flag_name)(ScInterner *intern, ScSymId name);
    ScDropPlan (*exit_drop_plan)(const ScExitAction *action);
    void (*push)(ScExitStack *st, ScExitAction action);
    void (*pop)(ScExitStack *st, uint32_t depth);
    ScExitStack (*snapshot)(const ScExitStack *st, ScArena *arena);
    ScExitPlan (*plan)(const ScExitStack *st, ScArena *arena, uint32_t target_depth, bool with_arenas);
    void (*free_stack)(ScExitStack *st);
} ExitsApi;

static bool same_action(const ScExitAction *a, const ScExitAction *b) {
    return a->kind == b->kind && a->returned == b->returned && a->owns == b->owns &&
           a->overwrite == b->overwrite && a->name == b->name && a->decl == b->decl &&
           a->stmt == b->stmt && a->depth == b->depth;
}

static bool same_plan(ScExitPlan a, ScExitPlan b) {
    if (a.count != b.count) return false;
    for (uint32_t i = 0U; i < a.count; ++i) {
        if (!same_action(&a.actions[i], &b.actions[i])) return false;
    }
    return true;
}

static bool same_drop_plan(ScDropPlan a, ScDropPlan b) {
    return a.guard == b.guard && a.flag == b.flag && a.full_body == b.full_body &&
           a.short_drop == b.short_drop && a.destructor == b.destructor &&
           a.native_body == b.native_body && a.native_call == b.native_call &&
           a.native_nonnull == b.native_nonnull;
}

static ScStmt g_stmts[256] = {};

static ScExitAction make_action(ScExitKind kind, size_t id, uint32_t depth) {
    ScExitAction a = {};
    a.kind = kind;
    a.depth = depth;
    if (kind == SC_EXIT_DROP) {
        a.decl = &g_stmts[id % 256U];
        a.name = (ScSymId)(id + 1U);
    } else {
        a.stmt = &g_stmts[id % 256U];
    }
    return a;
}

static void emit_len_query(FILE *q, FILE *a, size_t base_len, size_t *qcount) {
    struct ExLenPlan lp = ex_drop_flag_len(base_len);
    fprintf(q, "L %zu\n", base_len);
    fprintf(a, "%u %zu\n", lp.ok ? 1U : 0U, lp.len);
    ++*qcount;
}

static void emit_fmt_query(FILE *q, FILE *a, const char *s, size_t *qcount) {
    size_t len = strlen(s);
    uint8_t dst[512] = {};
    size_t written = ex_format_drop_flag(
        (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)s, .len = len },
        (sc_slice_uint8_t){ .ptr = dst, .len = len + 9U });
    fprintf(q, "F %zu", len);
    for (size_t i = 0U; i < len; ++i) fprintf(q, " %u", (unsigned)(uint8_t)s[i]);
    fputc('\n', q);
    fprintf(a, "%zu", written);
    for (size_t i = 0U; i < written; ++i) fprintf(a, " %u", (unsigned)dst[i]);
    fputc('\n', a);
    ++*qcount;
}

static void emit_drop_query(FILE *q, FILE *a, struct ExDropIn in, size_t *qcount) {
    struct ExDropOut r = ex_drop_plan(in);
    fprintf(q, "D %u %u %u %u %u %u %u %u %u %u %u\n",
            in.returned ? 1U : 0U, (unsigned)in.owns, in.overwrite ? 1U : 0U,
            in.has_full_body ? 1U : 0U, in.has_native_call ? 1U : 0U,
            (unsigned)in.ty_kind, in.ty_owned ? 1U : 0U, in.has_drop_fn ? 1U : 0U,
            (unsigned)in.inner_kind, in.inner_has_drop_ptr_fn ? 1U : 0U,
            in.inner_has_drop_fn ? 1U : 0U);
    fprintf(a, "%u %u %u %u %u %u %u\n",
            (unsigned)r.guard, r.use_overwrite_guard ? 1U : 0U,
            r.want_native_nonnull ? 1U : 0U, (unsigned)r.short_drop,
            r.use_inner_drop_ptr ? 1U : 0U, r.use_inner_drop ? 1U : 0U,
            r.use_record_drop ? 1U : 0U);
    ++*qcount;
}

static void emit_grow_query(FILE *q, FILE *a, size_t count, size_t cap, size_t elem_size, size_t *qcount) {
    struct ExGrowPlan g = ex_plan_grow(count, cap, elem_size);
    fprintf(q, "G %zu %zu %zu\n", count, cap, elem_size);
    fprintf(a, "%u %zu %zu\n", g.ok ? 1U : 0U, g.new_cap, g.bytes);
    ++*qcount;
}

static void emit_pop_query(FILE *q, FILE *a, const struct ExEntry *entries, size_t len, uint32_t depth, size_t *qcount) {
    size_t kept = ex_pop_count((sc_slice_c_struct_ExEntry){ .ptr = entries, .len = len }, depth);
    fprintf(q, "P %" PRIu32 " %zu", depth, len);
    for (size_t i = 0U; i < len; ++i) fprintf(q, " %u %" PRIu32, (unsigned)entries[i].kind, entries[i].depth);
    fputc('\n', q);
    fprintf(a, "%zu\n", kept);
    ++*qcount;
}

static void emit_order_query(FILE *q, FILE *a, const struct ExEntry *entries, size_t len,
                             uint32_t target_depth, bool with_arenas, size_t *qcount) {
    uint32_t out_idx[256] = {};
    size_t first = ex_plan_first((sc_slice_c_struct_ExEntry){ .ptr = entries, .len = len }, target_depth);
    uint32_t cnt = ex_plan_order((sc_slice_c_struct_ExEntry){ .ptr = entries, .len = len }, first, with_arenas,
                                 (sc_slice_uint32_t){ .ptr = out_idx, .len = len });
    fprintf(q, "O %" PRIu32 " %u %zu", target_depth, with_arenas ? 1U : 0U, len);
    for (size_t i = 0U; i < len; ++i) fprintf(q, " %u %" PRIu32, (unsigned)entries[i].kind, entries[i].depth);
    fputc('\n', q);
    fprintf(a, "%zu %" PRIu32, first, cnt);
    for (uint32_t i = 0U; i < cnt; ++i) fprintf(a, " %" PRIu32, out_idx[i]);
    fputc('\n', a);
    ++*qcount;
}

static void compare_stack_plans(const ExitsApi *s0, const ExitsApi *ship, const ScExitAction *items, size_t len,
                                const uint32_t *targets, size_t target_count, size_t *comparisons,
                                FILE *queries, FILE *answers, size_t *qcount) {
    ScArena a0 = {}, a1 = {};
    sc_arena_init(&a0, 8192);
    sc_arena_init(&a1, 8192);
    ScExitStack st0 = {}, st1 = {};
    struct ExEntry raw[256] = {};
    for (size_t i = 0U; i < len; ++i) {
        s0->push(&st0, items[i]);
        ship->push(&st1, items[i]);
        if (i < 256U) raw[i] = (struct ExEntry){ .kind = (enum ExKind)items[i].kind, .depth = items[i].depth };
    }
    REQUIRE(st0.count == len && st1.count == len);
    for (size_t ti = 0U; ti < target_count; ++ti) {
        for (unsigned wa = 0U; wa < 2U; ++wa) {
            ScExitPlan p0 = s0->plan(&st0, &a0, targets[ti], wa != 0U);
            ScExitPlan p1 = ship->plan(&st1, &a1, targets[ti], wa != 0U);
            REQUIRE(same_plan(p0, p1));
            ++*comparisons;
            if (len <= 256U && queries != nullptr && answers != nullptr) {
                emit_order_query(queries, answers, raw, len, targets[ti], wa != 0U, qcount);
            }
        }
    }
    s0->free_stack(&st0);
    ship->free_stack(&st1);
    REQUIRE(st0.entries == nullptr && st0.count == 0U && st0.cap == 0U);
    REQUIRE(st1.entries == nullptr && st1.count == 0U && st1.cap == 0U);
    sc_arena_destroy(&a0);
    sc_arena_destroy(&a1);
}

/* ---- Planted-fault detectors ---- */

static size_t run_planted_faults(const ExitsApi *ship) {
    size_t faults = 0U;
    ScArena arena = {};
    sc_arena_init(&arena, 8192);

    /* 1. Scope-order swap (DROP before DEFER) detected. */
    {
        ScExitStack st = {};
        ship->push(&st, make_action(SC_EXIT_DROP, 1U, 1U));
        ship->push(&st, make_action(SC_EXIT_DEFER, 2U, 1U));
        ScExitPlan p = ship->plan(&st, &arena, 0U, true);
        REQUIRE(p.count == 2U && p.actions[0].kind == SC_EXIT_DEFER && p.actions[1].kind == SC_EXIT_DROP);
        ScExitAction swapped[2] = { p.actions[1], p.actions[0] };
        ScExitPlan bad = { .actions = swapped, .count = 2U };
        REQUIRE(!same_plan(p, bad));
        ship->free_stack(&st);
        ++faults;
    }

    /* 2. with_arenas ignored (emitting ARENA when with_arenas == false) detected. */
    {
        ScExitStack st = {};
        ship->push(&st, make_action(SC_EXIT_ARENA, 1U, 2U));
        ship->push(&st, make_action(SC_EXIT_DROP, 2U, 2U));
        ScExitPlan p_no = ship->plan(&st, &arena, 1U, false);
        ScExitPlan p_yes = ship->plan(&st, &arena, 1U, true);
        REQUIRE(p_no.count == 1U && p_yes.count == 2U && !same_plan(p_no, p_yes));
        ship->free_stack(&st);
        ++faults;
    }

    /* 3. Intra-scope LIFO order reversed detected. */
    {
        ScExitStack st = {};
        ship->push(&st, make_action(SC_EXIT_DROP, 10U, 1U));
        ship->push(&st, make_action(SC_EXIT_DROP, 11U, 1U));
        ScExitPlan p = ship->plan(&st, &arena, 0U, true);
        REQUIRE(p.count == 2U && p.actions[0].name == 12U && p.actions[1].name == 11U);
        ScExitAction rev[2] = { p.actions[1], p.actions[0] };
        ScExitPlan bad = { .actions = rev, .count = 2U };
        REQUIRE(!same_plan(p, bad));
        ship->free_stack(&st);
        ++faults;
    }

    /* 4. Pop-boundary off-by-one (> instead of >=) detected. */
    {
        ScExitStack st = {};
        ship->push(&st, make_action(SC_EXIT_DROP, 1U, 1U));
        ship->push(&st, make_action(SC_EXIT_DROP, 2U, 2U));
        ship->pop(&st, 2U);
        REQUIRE(st.count == 1U);
        ScExitStack wrong = {};
        ship->push(&wrong, make_action(SC_EXIT_DROP, 1U, 1U));
        ship->push(&wrong, make_action(SC_EXIT_DROP, 2U, 2U));
        ship->pop(&wrong, 3U);
        REQUIRE(wrong.count == 2U && wrong.count != st.count);
        ship->free_stack(&st);
        ship->free_stack(&wrong);
        ++faults;
    }

    /* 5. Snapshot independence after live pop/push detected. */
    {
        ScExitStack st = {};
        ship->push(&st, make_action(SC_EXIT_DROP, 1U, 1U));
        ship->push(&st, make_action(SC_EXIT_DEFER, 2U, 2U));
        ScExitStack snap = ship->snapshot(&st, &arena);
        ship->pop(&st, 2U);
        ship->push(&st, make_action(SC_EXIT_DROP, 3U, 2U));
        ScExitPlan p_live = ship->plan(&st, &arena, 0U, true);
        ScExitPlan p_snap = ship->plan(&snap, &arena, 0U, true);
        REQUIRE(!same_plan(p_live, p_snap));
        ship->free_stack(&st);
        ++faults;
    }

    /* 6. SC_DROP_SAVED_FLAG / SC_DROP_SCOPE_FLAG swap on overwrite detected. */
    {
        ScType ty = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
        ScExitAction a = { .kind = SC_EXIT_DROP, .owns = SC_OWNS_MAYBE, .overwrite = true,
                           .overwrite_guard = 7U, .name = 3U, .type = &ty };
        ScDropPlan good = ship->exit_drop_plan(&a);
        ScDropPlan bad = good;
        bad.guard = SC_DROP_SCOPE_FLAG;
        REQUIRE(good.guard == SC_DROP_SAVED_FLAG && good.flag == 7U && !same_drop_plan(good, bad));
        ++faults;
    }

    /* 7. full_body short-circuit bypass detected. */
    {
        ScType inner = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
        ScType ty = { .kind = SC_TY_PTR, .ptr = { .inner = &inner, .is_owned = true } };
        ScStmt full_body = {};
        ScExitAction a = { .kind = SC_EXIT_DROP, .owns = SC_OWNS_YES, .type = &ty, .drop = &full_body };
        ScDropPlan good = ship->exit_drop_plan(&a);
        ScDropPlan bad = good;
        bad.short_drop = SC_SHORT_DROP_POINTER_SIZED;
        REQUIRE(good.short_drop == SC_SHORT_DROP_NONE && !same_drop_plan(good, bad));
        ++faults;
    }

    /* 8. native_nonnull missing or set for non-pointer detected. */
    {
        ScExpr arg0 = {}, call_expr = {};
        ScExpr *args[1] = { &arg0 };
        call_expr.kind = SC_EXPR_CALL;
        call_expr.call.args = args;
        call_expr.call.arg_count = 1U;
        ScType inner = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
        ScType ptr_ty = { .kind = SC_TY_PTR, .ptr = { .inner = &inner, .is_owned = true } };
        ScType sl_ty = { .kind = SC_TY_SLICE, .slice = { .elem = &inner, .is_owned = true } };
        ScExitAction ap = { .kind = SC_EXIT_DROP, .owns = SC_OWNS_YES, .type = &ptr_ty, .glue = &call_expr };
        ScExitAction as = { .kind = SC_EXIT_DROP, .owns = SC_OWNS_YES, .type = &sl_ty, .glue = &call_expr };
        ScDropPlan gp = ship->exit_drop_plan(&ap);
        ScDropPlan gs = ship->exit_drop_plan(&as);
        REQUIRE(gp.native_nonnull == &arg0 && gs.native_nonnull == nullptr);
        ScDropPlan bad = gp;
        bad.native_nonnull = nullptr;
        REQUIRE(!same_drop_plan(gp, bad));
        ++faults;
    }

    /* 9. ScShortDrop handle vs pointer-value confusion detected. */
    {
        ScStructInfo rec = { .drop_ptr_fn = 41U, .drop_fn = 42U };
        ScType inner = { .kind = SC_TY_STRUCT, .record = &rec };
        ScType ty = { .kind = SC_TY_PTR, .ptr = { .inner = &inner, .is_owned = true } };
        ScExitAction a = { .kind = SC_EXIT_DROP, .owns = SC_OWNS_YES, .type = &ty };
        ScDropPlan good = ship->exit_drop_plan(&a);
        ScDropPlan bad = good;
        bad.short_drop = SC_SHORT_DROP_POINTER_VALUE;
        bad.destructor = 42U;
        REQUIRE(good.short_drop == SC_SHORT_DROP_HANDLE && good.destructor == 41U && !same_drop_plan(good, bad));
        ++faults;
    }

    /* 10. _sc_live_ prefix byte mutation detected. */
    {
        ScArena ia = {};
        sc_arena_init(&ia, 4096);
        ScInterner intern = {};
        sc_intern_init(&intern, &ia, 32U);
        ScSymId base = sc_intern(&intern, "tok");
        ScSymId flag = ship->drop_flag_name(&intern, base);
        const char *got = sc_intern_str(&intern, flag);
        REQUIRE(strcmp(got, "_sc_live_tok") == 0 && strcmp(got, "_sc_livx_tok") != 0);
        sc_intern_destroy(&intern);
        sc_arena_destroy(&ia);
        ++faults;
    }

    /* 11. ex_drop_flag_len overflow guard bypass detected. */
    {
        struct ExLenPlan bad = ex_drop_flag_len(SIZE_MAX - 8U);
        struct ExLenPlan ok = ex_drop_flag_len(SIZE_MAX - 9U);
        REQUIRE(!bad.ok && bad.len == 0U && ok.ok && ok.len == SIZE_MAX);
        ++faults;
    }

    /* 12. ex_plan_grow overflow guard bypass detected. */
    {
        struct ExGrowPlan z = ex_plan_grow(0U, 0U, 0U);
        struct ExGrowPlan h = ex_plan_grow(SIZE_MAX / 2U + 1U, SIZE_MAX / 2U + 1U, 1U);
        struct ExGrowPlan m = ex_plan_grow(SIZE_MAX / 16U, SIZE_MAX / 16U, 16U);
        REQUIRE(!z.ok && !h.ok && !m.ok);
        ++faults;
    }

    sc_arena_destroy(&arena);
    return faults;
}

void selfhost_exits_cases(FILE *queries, FILE *answers, ExitsCounts *out) {
    const ExitsApi s0 = {
        .drop_flag_name = stage0_drop_flag_name,
        .exit_drop_plan = stage0_exit_drop_plan,
        .push = stage0_exits_push,
        .pop = stage0_exits_pop,
        .snapshot = stage0_exits_snapshot,
        .plan = stage0_exits_plan,
        .free_stack = stage0_exits_free,
    };
    const ExitsApi ship = {
        .drop_flag_name = sc_drop_flag_name,
        .exit_drop_plan = sc_exit_drop_plan,
        .push = sc_exits_push,
        .pop = sc_exits_pop,
        .snapshot = sc_exits_snapshot,
        .plan = sc_exits_plan,
        .free_stack = sc_exits_free,
    };

    size_t comparisons = 0U;
    size_t qcount = 0U;

    /* Family 1: Stack lifecycle, growth, ordering, gapped depths, >64-entry heap fallback. */
    {
        const uint32_t t_basic[] = { 0U, 1U, 2U, 3U, 5U, 10U };
        /* Empty stack */
        compare_stack_plans(&s0, &ship, nullptr, 0U, t_basic, 3U, &comparisons, queries, answers, &qcount);
        /* Single element of each kind */
        for (unsigned k = 0U; k < 3U; ++k) {
            ScExitAction one[1] = { make_action((ScExitKind)k, k, 2U) };
            compare_stack_plans(&s0, &ship, one, 1U, t_basic, 4U, &comparisons, queries, answers, &qcount);
        }
        /* Mixed nested + gapped depths (1, 1, 4, 4, 4, 7, 7, 10) */
        ScExitAction gapped[10] = {
            make_action(SC_EXIT_DROP, 0U, 1U),
            make_action(SC_EXIT_DEFER, 1U, 1U),
            make_action(SC_EXIT_ARENA, 2U, 4U),
            make_action(SC_EXIT_DROP, 3U, 4U),
            make_action(SC_EXIT_DEFER, 4U, 4U),
            make_action(SC_EXIT_DROP, 5U, 4U),
            make_action(SC_EXIT_ARENA, 6U, 7U),
            make_action(SC_EXIT_DEFER, 7U, 7U),
            make_action(SC_EXIT_DROP, 8U, 10U),
            make_action(SC_EXIT_ARENA, 9U, 10U),
        };
        const uint32_t t_gap[] = { 0U, 1U, 2U, 4U, 6U, 7U, 9U, 10U, 11U };
        compare_stack_plans(&s0, &ship, gapped, 10U, t_gap, sizeof t_gap / sizeof *t_gap,
                            &comparisons, queries, answers, &qcount);
        /* >64-entry plan (90 entries across depths 1..6) exercising malloc fallback + free */
        ScExitAction big[90] = {};
        for (size_t i = 0U; i < 90U; ++i) {
            uint32_t d = (uint32_t)(1U + i / 15U);
            ScExitKind k = (ScExitKind)(i % 3U);
            big[i] = make_action(k, i, d);
        }
        const uint32_t t_big[] = { 0U, 1U, 2U, 5U, 6U, 7U };
        compare_stack_plans(&s0, &ship, big, 90U, t_big, sizeof t_big / sizeof *t_big,
                            &comparisons, queries, answers, &qcount);
    }

    /* Family 2: sc_exits_pop across empty, partial, full, and >64-entry multi-window boundaries. */
    {
        const size_t sizes[] = { 0U, 1U, 16U, 63U, 64U, 65U, 128U, 129U, 150U };
        for (size_t si = 0U; si < sizeof sizes / sizeof *sizes; ++si) {
            size_t n = sizes[si];
            for (uint32_t cut = 0U; cut <= 5U; ++cut) {
                ScExitStack st0 = {}, st1 = {};
                struct ExEntry raw[150] = {};
                for (size_t i = 0U; i < n; ++i) {
                    uint32_t d = (uint32_t)(1U + (i * 4U) / (n > 0U ? n : 1U));
                    ScExitAction a = make_action((ScExitKind)(i % 3U), i, d);
                    s0.push(&st0, a);
                    ship.push(&st1, a);
                    raw[i] = (struct ExEntry){ .kind = (enum ExKind)a.kind, .depth = a.depth };
                }
                s0.pop(&st0, cut);
                ship.pop(&st1, cut);
                REQUIRE(st0.count == st1.count);
                for (size_t i = 0U; i < st0.count; ++i) {
                    REQUIRE(same_action(&st0.entries[i], &st1.entries[i]));
                }
                ++comparisons;
                if (si < 5U || si == 8U) {
                    emit_pop_query(queries, answers, raw, n, cut, &qcount);
                }
                s0.free_stack(&st0);
                ship.free_stack(&st1);
            }
        }
    }

    /* Family 3: sc_exits_snapshot (empty & non-empty independence) and sc_exits_free (empty/grown/double-free). */
    {
        ScArena a0 = {}, a1 = {};
        sc_arena_init(&a0, 8192);
        sc_arena_init(&a1, 8192);
        ScExitStack st0 = {}, st1 = {};
        /* Empty snapshot + empty free + double free */
        ScExitStack es0 = s0.snapshot(&st0, &a0);
        ScExitStack es1 = ship.snapshot(&st1, &a1);
        REQUIRE(es0.count == 0U && es0.cap == 0U && es0.entries == nullptr);
        REQUIRE(es1.count == 0U && es1.cap == 0U && es1.entries == nullptr);
        ++comparisons;
        s0.free_stack(&st0);
        ship.free_stack(&st1);
        s0.free_stack(&st0);
        ship.free_stack(&st1);
        REQUIRE(st0.entries == nullptr && st1.entries == nullptr);
        ++comparisons;

        /* Non-empty snapshot across >16 entries (grown), then mutate live stack and free it */
        for (size_t i = 0U; i < 40U; ++i) {
            ScExitAction a = make_action((ScExitKind)(i % 3U), i, (uint32_t)(1U + i / 8U));
            s0.push(&st0, a);
            ship.push(&st1, a);
        }
        ScExitStack snap0 = s0.snapshot(&st0, &a0);
        ScExitStack snap1 = ship.snapshot(&st1, &a1);
        REQUIRE(snap0.count == 40U && snap1.count == 40U && snap0.cap == 40U && snap1.cap == 40U);
        s0.pop(&st0, 3U);
        ship.pop(&st1, 3U);
        s0.push(&st0, make_action(SC_EXIT_DEFER, 200U, 9U));
        ship.push(&st1, make_action(SC_EXIT_DEFER, 200U, 9U));
        s0.free_stack(&st0);
        ship.free_stack(&st1);
        s0.free_stack(&st0);
        ship.free_stack(&st1);
        for (uint32_t td = 0U; td <= 6U; ++td) {
            ScExitPlan p0 = s0.plan(&snap0, &a0, td, true);
            ScExitPlan p1 = ship.plan(&snap1, &a1, td, true);
            REQUIRE(same_plan(p0, p1));
            ++comparisons;
        }
        sc_arena_destroy(&a0);
        sc_arena_destroy(&a1);
    }

    /* Family 4: Exhaustive sc_exit_drop_plan matrix (all ScExitOwns x returned x overwrite x full_body x native_call x 9 types + nullptr). */
    {
        ScStructInfo rec_handle = { .drop_ptr_fn = 101U, .drop_fn = 102U };
        ScStructInfo rec_val = { .drop_ptr_fn = SC_SYM_NONE, .drop_fn = 103U };
        ScStructInfo rec_plain = { .drop_ptr_fn = SC_SYM_NONE, .drop_fn = SC_SYM_NONE };
        ScType ty_void = { .kind = SC_TY_PRIM, .prim = SC_PRIM_VOID };
        ScType ty_i32 = { .kind = SC_TY_PRIM, .prim = SC_PRIM_I32 };
        ScType ty_s_handle = { .kind = SC_TY_STRUCT, .record = &rec_handle };
        ScType ty_s_val = { .kind = SC_TY_STRUCT, .record = &rec_val };
        ScType ty_s_plain = { .kind = SC_TY_STRUCT, .record = &rec_plain };
        ScType shapes[10] = {
            { .kind = SC_TY_PTR, .ptr = { .inner = &ty_s_handle, .is_owned = true } },
            { .kind = SC_TY_PTR, .ptr = { .inner = &ty_s_val, .is_owned = true } },
            { .kind = SC_TY_PTR, .ptr = { .inner = &ty_void, .is_owned = true } },
            { .kind = SC_TY_PTR, .ptr = { .inner = &ty_i32, .is_owned = true } },
            { .kind = SC_TY_PTR, .ptr = { .inner = &ty_s_handle, .is_owned = false } },
            { .kind = SC_TY_SLICE, .slice = { .elem = &ty_i32, .is_owned = true } },
            { .kind = SC_TY_SLICE, .slice = { .elem = &ty_i32, .is_owned = false } },
            ty_s_val,
            ty_s_plain,
            ty_i32,
        };
        ScStmt full_body = {}, nat_body = {};
        ScExpr arg0 = {}, glue_call = {};
        ScExpr *call_args[1] = { &arg0 };
        glue_call.kind = SC_EXPR_CALL;
        glue_call.call.args = call_args;
        glue_call.call.arg_count = 1U;

        for (unsigned owns = 0U; owns < 4U; ++owns)
        for (unsigned ret = 0U; ret < 2U; ++ret)
        for (unsigned ov = 0U; ov < 2U; ++ov)
        for (unsigned full = 0U; full < 2U; ++full)
        for (unsigned nat = 0U; nat < 2U; ++nat)
        for (size_t si = 0U; si < sizeof shapes / sizeof *shapes; ++si) {
            ScExitAction act = {
                .kind = SC_EXIT_DROP,
                .returned = ret != 0U,
                .owns = (ScExitOwns)owns,
                .overwrite = ov != 0U,
                .overwrite_guard = 77U,
                .name = 55U,
                .type = &shapes[si],
                .glue = nat != 0U ? &glue_call : nullptr,
                .drop = full != 0U ? &full_body : nullptr,
                .drop_destructors = &nat_body,
            };
            ScDropPlan p0 = s0.exit_drop_plan(&act);
            ScDropPlan p1 = ship.exit_drop_plan(&act);
            REQUIRE(same_drop_plan(p0, p1));
            ++comparisons;
            /* Emit representative subset + all short-drop shapes to harness. */
            if (si < 9U && (nat == 0U || si == 0U || si == 5U) && (full == 0U || si == 0U)) {
                const ScType *t = &shapes[si];
                const ScType *inn = t->kind == SC_TY_PTR ? t->ptr.inner : nullptr;
                struct ExDropIn din = {
                    .returned = act.returned,
                    .owns = (enum ExOwns)act.owns,
                    .overwrite = act.overwrite,
                    .has_full_body = act.drop != nullptr,
                    .has_native_call = act.glue != nullptr,
                    .ty_kind = t->kind == SC_TY_PTR ? EX_TY_PTR : t->kind == SC_TY_SLICE ? EX_TY_SLICE : t->kind == SC_TY_STRUCT ? EX_TY_STRUCT : EX_TY_OTHER,
                    .ty_owned = (t->kind == SC_TY_PTR && t->ptr.is_owned) || (t->kind == SC_TY_SLICE && t->slice.is_owned),
                    .has_drop_fn = t->kind == SC_TY_STRUCT && t->record->drop_fn != SC_SYM_NONE,
                    .inner_kind = inn == nullptr ? EX_TY_OTHER : inn->kind == SC_TY_STRUCT ? EX_TY_STRUCT : (inn->kind == SC_TY_PRIM && inn->prim == SC_PRIM_VOID) ? EX_TY_PRIM_VOID : EX_TY_OTHER,
                    .inner_has_drop_ptr_fn = inn != nullptr && inn->kind == SC_TY_STRUCT && inn->record->drop_ptr_fn != SC_SYM_NONE,
                    .inner_has_drop_fn = inn != nullptr && inn->kind == SC_TY_STRUCT && inn->record->drop_fn != SC_SYM_NONE,
                };
                emit_drop_query(queries, answers, din, &qcount);
            }
        }
        /* Null type edge case when returned or SC_OWNS_NO (must skip without dereferencing type). */
        for (unsigned c = 0U; c < 3U; ++c) {
            ScExitAction act = {
                .kind = SC_EXIT_DROP,
                .returned = c != 1U,
                .owns = c == 0U ? SC_OWNS_YES : SC_OWNS_NO,
                .type = nullptr,
            };
            ScDropPlan p0 = s0.exit_drop_plan(&act);
            ScDropPlan p1 = ship.exit_drop_plan(&act);
            REQUIRE(same_drop_plan(p0, p1) && p1.guard == SC_DROP_SKIP);
            ++comparisons;
        }
    }

    /* Family 5: sc_drop_flag_name (empty, 1-byte, >256-byte, digits/underscores, dedup) + ex_drop_flag_len overflow. */
    {
        ScArena ia0 = {}, ia1 = {};
        sc_arena_init(&ia0, 4096);
        sc_arena_init(&ia1, 4096);
        ScInterner i0 = {}, i1 = {};
        sc_intern_init(&i0, &ia0, 32U);
        sc_intern_init(&i1, &ia1, 32U);
        char long_name[300] = {};
        for (size_t k = 0U; k < 280U; ++k) long_name[k] = (char)('a' + (k % 26U));
        const char *names[] = { "", "x", "v_0123_abc", "_inner_9", "handle_ptr", long_name };
        for (size_t ni = 0U; ni < sizeof names / sizeof *names; ++ni) {
            ScSymId b0 = sc_intern(&i0, names[ni]);
            ScSymId b1 = sc_intern(&i1, names[ni]);
            ScSymId f0 = s0.drop_flag_name(&i0, b0);
            ScSymId f1 = ship.drop_flag_name(&i1, b1);
            ScSymId f1_again = ship.drop_flag_name(&i1, b1);
            REQUIRE(f1 == f1_again);
            REQUIRE(sc_intern_len(&i0, f0) == sc_intern_len(&i1, f1));
            REQUIRE(strcmp(sc_intern_str(&i0, f0), sc_intern_str(&i1, f1)) == 0);
            REQUIRE(strncmp(sc_intern_str(&i1, f1), "_sc_live_", 9U) == 0);
            REQUIRE(strcmp(sc_intern_str(&i1, f1) + 9U, names[ni]) == 0);
            ++comparisons;
            emit_fmt_query(queries, answers, names[ni], &qcount);
        }
        sc_intern_destroy(&i0);
        sc_intern_destroy(&i1);
        sc_arena_destroy(&ia0);
        sc_arena_destroy(&ia1);

        const size_t lens[] = { 0U, 1U, 16U, 280U, SIZE_MAX - 10U, SIZE_MAX - 9U, SIZE_MAX - 8U, SIZE_MAX };
        for (size_t li = 0U; li < sizeof lens / sizeof *lens; ++li) {
            struct ExLenPlan lp = ex_drop_flag_len(lens[li]);
            bool expect_ok = lens[li] <= SIZE_MAX - 9U;
            REQUIRE(lp.ok == expect_ok);
            REQUIRE(lp.len == (expect_ok ? lens[li] + 9U : 0U));
            ++comparisons;
            emit_len_query(queries, answers, lens[li], &qcount);
        }
    }

    /* Family 6: ex_plan_grow no-op, doubling, elem_size == 0, and overflow refusals. */
    {
        const struct { size_t count, cap, elem; bool ok; size_t nc, bytes; } cases[] = {
            { 0U, 16U, 8U, true, 16U, 0U },
            { 15U, 16U, 8U, true, 16U, 0U },
            { 0U, 0U, 8U, true, 16U, 128U },
            { 16U, 16U, 8U, true, 32U, 256U },
            { 32U, 32U, 120U, true, 64U, 7680U },
            { 0U, 0U, 0U, false, 0U, 0U },
            { 16U, 16U, 0U, false, 0U, 0U },
            { SIZE_MAX / 2U + 1U, SIZE_MAX / 2U + 1U, 1U, false, 0U, 0U },
            { SIZE_MAX / 2U, SIZE_MAX / 2U, 1U, true, (SIZE_MAX / 2U) * 2U, (SIZE_MAX / 2U) * 2U },
            { SIZE_MAX / 2U, SIZE_MAX / 2U, 2U, false, 0U, 0U },
            { SIZE_MAX / 16U, SIZE_MAX / 16U, 8U, true, (SIZE_MAX / 16U) * 2U, (SIZE_MAX / 16U) * 16U },
            { SIZE_MAX / 16U + 1U, SIZE_MAX / 16U + 1U, 8U, false, 0U, 0U },
            { 0U, 0U, SIZE_MAX / 16U + 1U, false, 0U, 0U },
        };
        for (size_t ci = 0U; ci < sizeof cases / sizeof *cases; ++ci) {
            struct ExGrowPlan g = ex_plan_grow(cases[ci].count, cases[ci].cap, cases[ci].elem);
            REQUIRE(g.ok == cases[ci].ok && g.new_cap == cases[ci].nc && g.bytes == cases[ci].bytes);
            ++comparisons;
            emit_grow_query(queries, answers, cases[ci].count, cases[ci].cap, cases[ci].elem, &qcount);
        }
    }

    size_t faults = run_planted_faults(&ship);
    REQUIRE(faults >= 10U);
    *out = (ExitsCounts){
        .families = 6U,
        .comparisons = comparisons,
        .faults = faults,
        .queries = qcount,
    };
}
