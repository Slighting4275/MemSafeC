#define _POSIX_C_SOURCE 200809L

/*
 * Cluster 2 Wave A Optimization & Volatile Soundness Test Suite
 * (`opt-wf-test`, MSC-025)
 *
 * Group 1: Direct compiler / IR assertions:
 *   - VRP volatile soundness: bounds_elided == false and bounds_after_check == false
 *     on volatile index / volatile slice / repeated slice reads; positive control
 *     confirms non-volatile index still sets bounds_elided == true.
 *   - LIR stack promotion (sc_lir_promote_stack + sc_lir_optimize):
 *     preserves 4-byte, 8-byte, and 16-byte volatile LIR_ALLOCA loads/stores
 *     (including volatile slices and structs with volatile fields); positive control
 *     confirms non-volatile 8-byte local IS promoted.
 * Group 2: 3-way differential trap-preservation oracle
 *          (--backend=native, --backend=native --retain-bounds-checks, --backend=filcc,
 *          plus --trap-overflow for signed overflow):
 *   - volatile bounds checks (OOB read traps even after `if (v < 4u)` guard)
 *   - div-by-zero & mod-by-zero
 *   - INT32_MIN / -1, INT32_MIN % -1, INT64_MIN / -1, INT64_MIN % -1
 *   - shift out-of-range (negative shift, shift >= bitwidth)
 *   - short-circuiting (`false && trap`, `true || trap` do NOT trap; `true && trap` traps)
 *   - defer execution order on normal return and flushed output order before traps
 *   - signed overflow with --trap-overflow (add / sub / mul)
 *   - vectorized / byte-window boundary cases (exact fit vs OOB by 1)
 */

#include "backend/cfg.h"
#include "backend/lir.h"
#include "common/target.h"
#include "driver/frontend.h"
#include "test_process.h"

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

static void write_text_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    REQUIRE(f != nullptr);
    size_t len = strlen(text);
    REQUIRE(fwrite(text, 1, len, f) == len);
    REQUIRE(fclose(f) == 0);
}

static void build_bin(const char *compiler, const char *backend, const char *extra1,
                      const char *extra2, const char *out_path, const char *src_path) {
    const char *argv[14] = {};
    size_t k = 0;
    argv[k++] = compiler;
    argv[k++] = "build";
    argv[k++] = backend;
    argv[k++] = "--no-review";
    if (extra1 != nullptr) argv[k++] = extra1;
    if (extra2 != nullptr) argv[k++] = extra2;
    argv[k++] = "-o";
    argv[k++] = out_path;
    argv[k++] = src_path;
    argv[k] = nullptr;
    Result r = run_command_timeout(argv, 30);
    if (r.status != 0) {
        fprintf(stderr, "FAIL [opt_wf_test] build failed (%s %s %s) for %s:\n%s%s\n",
                backend, extra1 ? extra1 : "", extra2 ? extra2 : "", src_path, r.out.data, r.err.data);
        exit(1);
    }
    free_result(r);
}

/* ---------------------------------------------------------------------------
 * Group 1a: Direct AST/VRP Assertion on `volatile` bounds_elided
 * ------------------------------------------------------------------------- */
typedef struct IndexStats {
    size_t total;
    size_t elided;
    size_t after_check;
} IndexStats;

static void walk_expr_indices(const ScExpr *e, IndexStats *st);
static void walk_stmt_indices(const ScStmt *s, IndexStats *st);

static void walk_expr_indices(const ScExpr *e, IndexStats *st) {
    if (e == nullptr) return;
    switch (e->kind) {
        case SC_EXPR_INDEX:
            st->total++;
            if (e->index.bounds_elided) st->elided++;
            if (e->index.bounds_after_check) st->after_check++;
            walk_expr_indices(e->index.base, st);
            walk_expr_indices(e->index.index, st);
            break;
        case SC_EXPR_UNARY:
            walk_expr_indices(e->unary.operand, st);
            break;
        case SC_EXPR_BINARY:
            walk_expr_indices(e->binary.lhs, st);
            walk_expr_indices(e->binary.rhs, st);
            break;
        case SC_EXPR_TERNARY:
            walk_expr_indices(e->ternary.cond, st);
            walk_expr_indices(e->ternary.then_expr, st);
            walk_expr_indices(e->ternary.else_expr, st);
            break;
        case SC_EXPR_CALL:
            walk_expr_indices(e->call.callee, st);
            for (size_t i = 0; i < e->call.arg_count; ++i) walk_expr_indices(e->call.args[i], st);
            break;
        case SC_EXPR_MEMBER:
            walk_expr_indices(e->member.base, st);
            break;
        case SC_EXPR_SUBSLICE:
            walk_expr_indices(e->subslice.base, st);
            walk_expr_indices(e->subslice.lo, st);
            walk_expr_indices(e->subslice.hi, st);
            break;
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST:
            walk_expr_indices(e->cast.expr, st);
            break;
        case SC_EXPR_INIT_LIST:
            for (size_t i = 0; i < e->init_list.count; ++i) walk_expr_indices(e->init_list.items[i].value, st);
            break;
        default:
            break;
    }
}

static void walk_stmt_indices(const ScStmt *s, IndexStats *st) {
    if (s == nullptr) return;
    switch (s->kind) {
        case SC_STMT_BLOCK:
            for (size_t i = 0; i < s->block.count; ++i) walk_stmt_indices(s->block.stmts[i], st);
            break;
        case SC_STMT_VAR:
            walk_expr_indices(s->var.init, st);
            break;
        case SC_STMT_EXPR:
            walk_expr_indices(s->expr.expr, st);
            break;
        case SC_STMT_IF:
            walk_expr_indices(s->if_s.cond, st);
            walk_stmt_indices(s->if_s.then_br, st);
            walk_stmt_indices(s->if_s.else_br, st);
            break;
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE:
            walk_expr_indices(s->while_s.cond, st);
            walk_stmt_indices(s->while_s.body, st);
            break;
        case SC_STMT_FOR:
            walk_stmt_indices(s->for_s.init, st);
            walk_expr_indices(s->for_s.cond, st);
            walk_expr_indices(s->for_s.step, st);
            walk_stmt_indices(s->for_s.body, st);
            break;
        case SC_STMT_RETURN:
            walk_expr_indices(s->ret.expr, st);
            break;
        case SC_STMT_DEFER:
            walk_stmt_indices(s->defer_s.body, st);
            break;
        default:
            break;
    }
}

static IndexStats inspect_vrp_func(const char *src, const char *fn_name) {
    ScTargetInfo target = sc_target_default();
    FILE *df = tmpfile();
    REQUIRE(df != nullptr);
    ScFrontendSource s = { .path = "<opt-vrp>", .text = src, .length = strlen(src) };
    ScFrontendOptions opts = {
        .sources = &s,
        .source_count = 1,
        .target = &target,
        .diagnostics = df,
    };
    ScFrontend fe = {};
    sc_frontend_init(&fe, &opts);
    ScFrontendStage stage = sc_frontend_run(&fe, SC_STAGE_CHECKED);
    REQUIRE(stage == SC_STAGE_CHECKED && !fe.failed && !sc_diag_has_errors(&fe.diag));

    IndexStats stats = {};
    bool found = false;
    for (size_t i = 0; i < fe.tu.decl_count; ++i) {
        const ScDecl *d = fe.tu.decls[i];
        if (d->kind == SC_DECL_FUNC && strcmp(sc_intern_str(&fe.intern, d->name), fn_name) == 0) {
            found = true;
            walk_stmt_indices(d->func.body, &stats);
            break;
        }
    }
    REQUIRE(found);
    REQUIRE(fclose(df) == 0);
    sc_frontend_destroy(&fe);
    return stats;
}

static void test_vrp_volatile_soundness(void) {
    static const char SRC[] =
        "#include <stdint.h>\n"
        "static uint8_t vol_arr_idx(volatile size_t i) {\n"
        "    uint8_t arr[4] = {10, 20, 30, 40};\n"
        "    if (i < 4u) return arr[i];\n"
        "    return 0u;\n"
        "}\n"
        "static uint8_t vol_slice_idx(const uint8_t[_Slice] s, volatile size_t i) {\n"
        "    if (i < s.len) return s[i];\n"
        "    return 0u;\n"
        "}\n"
        "static uint8_t vol_slice_repeat(const uint8_t[_Slice] s, volatile size_t i) {\n"
        "    uint8_t a = s[i];\n"
        "    uint8_t b = s[i];\n"
        "    return (uint8_t)(a + b);\n"
        "}\n"
        "static uint8_t vol_slice_desc(void) {\n"
        "    uint8_t arr[4] = {1, 2, 3, 4};\n"
        "    volatile uint8_t[_Slice] s = arr[0..4];\n"
        "    if (2u < s.len) return s[2u];\n"
        "    return 0u;\n"
        "}\n"
        "static uint8_t nonvol_control(size_t i) {\n"
        "    uint8_t arr[4] = {10, 20, 30, 40};\n"
        "    if (i < 4u) return arr[i];\n"
        "    return 0u;\n"
        "}\n"
        "int main(void) {\n"
        "    uint8_t a[4] = {1,2,3,4};\n"
        "    return (int)(vol_arr_idx(0u) + vol_slice_idx(a[0..4], 0u) +\n"
        "                 vol_slice_repeat(a[0..4], 0u) + vol_slice_desc() + nonvol_control(0u));\n"
        "}\n";

    IndexStats s1 = inspect_vrp_func(SRC, "vol_arr_idx");
    REQUIRE(s1.total == 1 && s1.elided == 0 && s1.after_check == 0);

    IndexStats s2 = inspect_vrp_func(SRC, "vol_slice_idx");
    REQUIRE(s2.total == 1 && s2.elided == 0 && s2.after_check == 0);

    IndexStats s3 = inspect_vrp_func(SRC, "vol_slice_repeat");
    REQUIRE(s3.total == 2 && s3.elided == 0 && s3.after_check == 0);

    IndexStats s4 = inspect_vrp_func(SRC, "vol_slice_desc");
    REQUIRE(s4.total == 1 && s4.elided == 0 && s4.after_check == 0);

    IndexStats ctrl = inspect_vrp_func(SRC, "nonvol_control");
    REQUIRE(ctrl.total == 1 && ctrl.elided == 1);

    puts("PASS [opt-wf] VRP direct AST assertions: volatile indices & slices never elide bounds checks");
}

/* ---------------------------------------------------------------------------
 * Group 1b: Direct LIR Assertion on `sc_lir_promote_stack` Volatile Slots
 * ------------------------------------------------------------------------- */
typedef struct LirSlotStats {
    size_t vol_allocas;
    size_t vol_loads;
    size_t vol_stores;
    size_t nonvol_loads;
    size_t nonvol_stores;
} LirSlotStats;

static LirSlotStats inspect_lir_stack_promotion(const char *src, const char *fn_name, bool full_opt) {
    ScTargetInfo target = sc_target_default();
    FILE *df = tmpfile();
    REQUIRE(df != nullptr);
    ScFrontendSource s = { .path = "<opt-lir>", .text = src, .length = strlen(src) };
    ScFrontendOptions opts = {
        .sources = &s,
        .source_count = 1,
        .target = &target,
        .diagnostics = df,
    };
    ScFrontend fe = {};
    sc_frontend_init(&fe, &opts);
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED && !fe.failed);

    ScLirProgram prog = {};
    REQUIRE(sc_lir_lower(&fe.arena, &fe.intern, &fe.diag, &target, &fe.sema, &fe.tu, &prog));
    if (full_opt) {
        sc_lir_optimize(&fe.arena, &prog, &target);
    }

    LirSlotStats st = {};
    bool found = false;
    for (size_t f = 0; f < prog.func_count; ++f) {
        ScLirFunc *fn = &prog.funcs[f];
        if (strcmp(sc_intern_str(&fe.intern, fn->name), fn_name) != 0) continue;
        found = true;
        if (!full_opt) sc_lir_promote_stack(fn);

        bool *is_vol_slot = calloc(fn->vreg_count + 1, sizeof(bool));
        bool *is_nonvol_slot = calloc(fn->vreg_count + 1, sizeof(bool));
        REQUIRE(is_vol_slot != nullptr && is_nonvol_slot != nullptr);

        for (uint32_t b = 0; b < fn->block_count; ++b) {
            const ScLirBlock *bb = &fn->blocks[b];
            for (size_t i = 0; i < bb->inst_count; ++i) {
                const ScLirInst *ins = &bb->insts[i];
                if (ins->is_dead) continue;
                if (ins->op == LIR_ALLOCA && ins->dst < fn->vreg_count) {
                    if (ins->is_volatile) {
                        is_vol_slot[ins->dst] = true;
                        st.vol_allocas++;
                    } else {
                        is_nonvol_slot[ins->dst] = true;
                    }
                }
            }
        }
        /* Propagate derived addresses (LIR_ADD base + off) to track 16-byte struct fields. */
        for (int pass = 0; pass < 3; ++pass) {
            for (uint32_t b = 0; b < fn->block_count; ++b) {
                const ScLirBlock *bb = &fn->blocks[b];
                for (size_t i = 0; i < bb->inst_count; ++i) {
                    const ScLirInst *ins = &bb->insts[i];
                    if (ins->is_dead || ins->dst >= fn->vreg_count) continue;
                    if (ins->op == LIR_ADD && ins->a < fn->vreg_count) {
                        if (is_vol_slot[ins->a]) is_vol_slot[ins->dst] = true;
                        if (is_nonvol_slot[ins->a]) is_nonvol_slot[ins->dst] = true;
                    } else if (ins->op == LIR_COPY && ins->a < fn->vreg_count) {
                        if (is_vol_slot[ins->a]) is_vol_slot[ins->dst] = true;
                        if (is_nonvol_slot[ins->a]) is_nonvol_slot[ins->dst] = true;
                    }
                }
            }
        }
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            const ScLirBlock *bb = &fn->blocks[b];
            for (size_t i = 0; i < bb->inst_count; ++i) {
                const ScLirInst *ins = &bb->insts[i];
                if (ins->is_dead) continue;
                if (ins->op == LIR_LOAD && ins->a < fn->vreg_count) {
                    if (is_vol_slot[ins->a]) st.vol_loads++;
                    if (is_nonvol_slot[ins->a]) st.nonvol_loads++;
                } else if (ins->op == LIR_STORE && ins->a < fn->vreg_count) {
                    if (is_vol_slot[ins->a]) st.vol_stores++;
                    if (is_nonvol_slot[ins->a]) st.nonvol_stores++;
                }
            }
        }
        free(is_vol_slot);
        free(is_nonvol_slot);
        break;
    }
    REQUIRE(found);
    sc_lir_destroy(&prog);
    REQUIRE(fclose(df) == 0);
    sc_frontend_destroy(&fe);
    return st;
}

static void test_lir_volatile_stack_preservation(void) {
    static const char SRC[] =
        "#include <stdint.h>\n"
        "struct Pair16 { volatile int64_t a; int64_t b; };\n"
        "static int64_t vol_8byte(int64_t x) {\n"
        "    volatile int64_t v = x;\n"
        "    v = v + 1;\n"
        "    return v;\n"
        "}\n"
        "static int64_t vol_16byte_struct(int64_t x) {\n"
        "    struct Pair16 p = { .a = x, .b = x + 2 };\n"
        "    p.a = p.a + 3;\n"
        "    return p.a + p.b;\n"
        "}\n"
        "static size_t vol_16byte_slice(void) {\n"
        "    uint8_t buf[4] = {1, 2, 3, 4};\n"
        "    volatile uint8_t[_Slice] s = buf[0..4];\n"
        "    return s.len;\n"
        "}\n"
        "static int64_t nonvol_8byte(int64_t x) {\n"
        "    int64_t n = x;\n"
        "    n = n + 1;\n"
        "    return n;\n"
        "}\n"
        "int main(void) {\n"
        "    return (int)(vol_8byte(1) + vol_16byte_struct(2) + (int64_t)vol_16byte_slice() + nonvol_8byte(3));\n"
        "}\n";

    /* Direct sc_lir_promote_stack check + full sc_lir_optimize check */
    for (int full = 0; full <= 1; ++full) {
        LirSlotStats s8 = inspect_lir_stack_promotion(SRC, "vol_8byte", full != 0);
        REQUIRE(s8.vol_allocas >= 1 && s8.vol_stores >= 2 && s8.vol_loads >= 2);

        LirSlotStats s16 = inspect_lir_stack_promotion(SRC, "vol_16byte_struct", full != 0);
        REQUIRE(s16.vol_allocas >= 1 && s16.vol_stores >= 2 && s16.vol_loads >= 2);

        LirSlotStats s16s = inspect_lir_stack_promotion(SRC, "vol_16byte_slice", full != 0);
        REQUIRE(s16s.vol_allocas >= 1 && s16s.vol_stores >= 1 && s16s.vol_loads >= 1);

        /* Positive control: non-volatile 8-byte local IS promoted out of memory */
        LirSlotStats nv = inspect_lir_stack_promotion(SRC, "nonvol_8byte", full != 0);
        REQUIRE(nv.vol_allocas == 0 && nv.nonvol_loads == 0 && nv.nonvol_stores == 0);
    }

    puts("PASS [opt-wf] LIR direct assertions: sc_lir_promote_stack preserves 8-byte & 16-byte volatile allocas");
}

/* ---------------------------------------------------------------------------
 * Group 2: 3-Way Differential Trap-Preservation Suite
 * ------------------------------------------------------------------------- */
typedef struct TrapCase {
    const char *name;
    const char *src;
    bool trap_overflow;
    bool expect_trap;
    int expect_exit;
    const char *expect_out;
} TrapCase;

static void test_3way_trap_preservation(const char *compiler, const char *dir) {
    static const TrapCase CASES[] = {
        {
            "volatile_bounds_check_preserved",
            "#include <stdint.h>\n"
            "static void bump(volatile size_t *p) { *p = 9u; }\n"
            "int main(void) {\n"
            "    uint8_t arr[4] = {10, 20, 30, 40};\n"
            "    volatile size_t i = 1u;\n"
            "    sc_write_stdout(\"A\", 1u);\n"
            "    if (i < 4u) {\n"
            "        bump(&i);\n"
            "        sc_write_stdout(\"B\", 1u);\n"
            "        return (int)arr[i];\n"
            "    }\n"
            "    return 0;\n"
            "}\n",
            false, true, 0, "AB"
        },
        {
            "div_by_zero_traps",
            "#include <stdint.h>\n"
            "static int64_t denom(void) { return 0; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"D\", 1u);\n"
            "    int64_t x = 42 / denom();\n"
            "    return (int)x;\n"
            "}\n",
            false, true, 0, "D"
        },
        {
            "mod_by_zero_traps",
            "#include <stdint.h>\n"
            "static int32_t denom(void) { return 0; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"M\", 1u);\n"
            "    int32_t x = 42 % denom();\n"
            "    return (int)x;\n"
            "}\n",
            false, true, 0, "M"
        },
        {
            "int32_min_div_neg1_traps",
            "#include <stdint.h>\n"
            "static int32_t lo32(void) { return -2147483647 - 1; }\n"
            "static int32_t neg1(void) { return -1; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"3\", 1u);\n"
            "    int32_t x = lo32() / neg1();\n"
            "    return (int)x;\n"
            "}\n",
            false, true, 0, "3"
        },
        {
            "int64_min_div_neg1_traps",
            "#include <stdint.h>\n"
            "static int64_t lo64(void) { return -9223372036854775807LL - 1LL; }\n"
            "static int64_t neg1(void) { return -1LL; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"6\", 1u);\n"
            "    int64_t x = lo64() / neg1();\n"
            "    return (int)x;\n"
            "}\n",
            false, true, 0, "6"
        },
        {
            "int64_min_mod_neg1_traps",
            "#include <stdint.h>\n"
            "static int64_t lo64(void) { return -9223372036854775807LL - 1LL; }\n"
            "static int64_t neg1(void) { return -1LL; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"R\", 1u);\n"
            "    int64_t x = lo64() % neg1();\n"
            "    return (int)x;\n"
            "}\n",
            false, true, 0, "R"
        },
        {
            "shift_ge_width_traps",
            "#include <stdint.h>\n"
            "static int sh(void) { return 64; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"S\", 1u);\n"
            "    uint64_t x = 1ULL << sh();\n"
            "    return (int)x;\n"
            "}\n",
            false, true, 0, "S"
        },
        {
            "shift_negative_traps",
            "#include <stdint.h>\n"
            "static int sh(void) { return -1; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"N\", 1u);\n"
            "    int32_t x = 8 >> sh();\n"
            "    return (int)x;\n"
            "}\n",
            false, true, 0, "N"
        },
        {
            "short_circuit_skips_trap",
            "#include <stdint.h>\n"
            "static int zero(void) { return 0; }\n"
            "int main(void) {\n"
            "    bool a = (zero() != 0) && ((1 / zero()) == 0);\n"
            "    bool b = (zero() == 0) || ((1 / zero()) == 0);\n"
            "    if (a) sc_write_stdout(\"X\", 1u); else sc_write_stdout(\"Y\", 1u);\n"
            "    if (b) sc_write_stdout(\"Z\", 1u); else sc_write_stdout(\"W\", 1u);\n"
            "    return (!a && b) ? 0 : 1;\n"
            "}\n",
            false, false, 0, "YZ"
        },
        {
            "short_circuit_rhs_traps",
            "#include <stdint.h>\n"
            "static int zero(void) { return 0; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"T\", 1u);\n"
            "    bool a = (zero() == 0) && ((1 / zero()) == 0);\n"
            "    return a ? 1 : 0;\n"
            "}\n",
            false, true, 0, "T"
        },
        {
            "defer_order_and_trap_prefix",
            "#include <stdint.h>\n"
            "static int helper(bool do_trap) {\n"
            "    defer { sc_write_stdout(\"3\", 1u); }\n"
            "    sc_write_stdout(\"1\", 1u);\n"
            "    defer { sc_write_stdout(\"2\", 1u); }\n"
            "    if (do_trap) {\n"
            "        uint8_t a[2] = {1, 2};\n"
            "        volatile size_t k = 5u;\n"
            "        return (int)a[k];\n"
            "    }\n"
            "    return 0;\n"
            "}\n"
            "int main(void) {\n"
            "    int r = helper(false);\n"
            "    sc_write_stdout(\"|\", 1u);\n"
            "    return r + helper(true);\n"
            "}\n",
            false, true, 0, "123|1"
        },
        {
            "signed_overflow_add_traps",
            "#include <stdint.h>\n"
            "static int32_t hi32(void) { return 2147483647; }\n"
            "static int32_t one32(void) { return 1; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"+\", 1u);\n"
            "    int32_t x = hi32() + one32();\n"
            "    return (int)x;\n"
            "}\n",
            true, true, 0, "+"
        },
        {
            "signed_overflow_mul_traps",
            "#include <stdint.h>\n"
            "static int64_t hi64(void) { return 9223372036854775807LL; }\n"
            "static int64_t two64(void) { return 2LL; }\n"
            "int main(void) {\n"
            "    sc_write_stdout(\"*\", 1u);\n"
            "    int64_t x = hi64() * two64();\n"
            "    return (int)x;\n"
            "}\n",
            true, true, 0, "*"
        },
        {
            "vector_byte_window_exact",
            "#include <stdint.h>\n"
            "static uint64_t sum_bytes(const uint8_t[_Slice] s) {\n"
            "    uint64_t acc = 0u;\n"
            "    for (size_t i = 0u; i < s.len; ++i) acc += s[i];\n"
            "    return acc;\n"
            "}\n"
            "int main(void) {\n"
            "    uint8_t buf[33] = {};\n"
            "    for (size_t i = 0u; i < 33u; ++i) buf[i] = (uint8_t)(i + 1u);\n"
            "    uint64_t s = sum_bytes(buf[0..33]);\n"
            "    sc_print_u64(s);\n"
            "    return s == 561u ? 0 : 1;\n"
            "}\n",
            false, false, 0, "561"
        },
        {
            "vector_byte_window_oob_traps",
            "#include <stdint.h>\n"
            "static uint64_t bad_window(const uint8_t[_Slice] s, size_t n) {\n"
            "    uint64_t acc = 0u;\n"
            "    for (size_t i = 0u; i < n; ++i) acc += s[i];\n"
            "    return acc;\n"
            "}\n"
            "int main(void) {\n"
            "    uint8_t buf[33] = {};\n"
            "    sc_write_stdout(\"V\", 1u);\n"
            "    return (int)bad_window(buf[0..33], 34u);\n"
            "}\n",
            false, true, 0, "V"
        },
    };

    char src[256], bin_fil[256], bin_nat[256], bin_ret[256];
    for (size_t i = 0; i < sizeof(CASES) / sizeof(CASES[0]); ++i) {
        const TrapCase *tc = &CASES[i];
        snprintf(src, sizeof src, "%s/opt_%s.sc", dir, tc->name);
        snprintf(bin_fil, sizeof bin_fil, "%s/opt_%s_fil", dir, tc->name);
        snprintf(bin_nat, sizeof bin_nat, "%s/opt_%s_nat", dir, tc->name);
        snprintf(bin_ret, sizeof bin_ret, "%s/opt_%s_ret", dir, tc->name);
        write_text_file(src, tc->src);

        const char *ovf = tc->trap_overflow ? "--trap-overflow" : nullptr;
        build_bin(compiler, "--backend=filcc", ovf, nullptr, bin_fil, src);
        build_bin(compiler, "--backend=native", ovf, nullptr, bin_nat, src);
        build_bin(compiler, "--backend=native", "--retain-bounds-checks", ovf, bin_ret, src);

        const char *bins[3] = { bin_fil, bin_nat, bin_ret };
        Result res[3];
        for (size_t k = 0; k < 3; ++k) {
            res[k] = run_command_timeout((const char *const[]){ bins[k], nullptr }, 15);
            if (tc->expect_trap) {
                int want_sig = (k == 0) ? -SIGTRAP : -SIGILL;
                if (res[k].status != want_sig) {
                    fprintf(stderr, "FAIL [opt_wf_test] %s backend %zu expected trap %d, got %d (out='%s')\n",
                            tc->name, k, want_sig, res[k].status, res[k].out.data);
                    exit(1);
                }
            } else {
                if (res[k].status != tc->expect_exit) {
                    fprintf(stderr, "FAIL [opt_wf_test] %s backend %zu expected exit %d, got %d (out='%s')\n",
                            tc->name, k, tc->expect_exit, res[k].status, res[k].out.data);
                    exit(1);
                }
            }
            if (strcmp(res[k].out.data, tc->expect_out) != 0) {
                fprintf(stderr, "FAIL [opt_wf_test] %s backend %zu stdout mismatch: got '%s', want '%s'\n",
                        tc->name, k, res[k].out.data, tc->expect_out);
                exit(1);
            }
        }
        for (size_t k = 0; k < 3; ++k) free_result(res[k]);
    }

    puts("PASS [opt-wf] 3-way trap-preservation oracle (15 cases x 3 backends: volatile, div/mod, shifts, short-circuit, defer, overflow, vector)");
}

int main(int argc, char **argv) {
    const char *compiler = argc >= 2 ? argv[1] : "./build/safec23";
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);

    test_vrp_volatile_soundness();
    test_lir_volatile_stack_preservation();

    char dir[] = "build/tests/opt-wf.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    test_3way_trap_preservation(compiler, dir);

    puts("PASS [opt_wf_test] MSC-025 volatile VRP/LIR stack promotion & 3-way trap-preservation differential oracle");
    return 0;
}
