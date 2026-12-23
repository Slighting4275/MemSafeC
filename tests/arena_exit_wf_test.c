#define _POSIX_C_SOURCE 200809L

/*
 * General native arena & exit-plan lowering invariant test (MSC-024 Rank #2).
 *
 * Verifies:
 *   1. Frontend WF_exit matrix: defer control-flow closure (return, outer
 *      break/continue, cross-boundary goto -> SC0221), goto crossing defer
 *      registrations in surviving scopes (-> SC0221), and positive controls
 *      (local loops/gotos inside defer, goto exiting inner block with defer,
 *      regionck SC0406/SC0407 after arena free).
 *   2. Pass-by-pass in-process LIR WF_barrier & def-before-use verifier across
 *      first_fold, promote_stack, inline, hoist, rotate, and regalloc on both
 *      x86_64-linux-gnu and aarch64-linux-gnu (optimized + retain-bounds-checks),
 *      covering nested arenas, exit plans, drop flags, inlined arena loops, and
 *      dead-tail statements after return/break/continue.
 *   3. Cross-backend live execution parity (Backend A Fil-C, native x86-64
 *      optimized, native x86-64 --retain-bounds-checks, and live qemu-aarch64
 *      when available) plus tight-RLIMIT_AS zero-leak and forced-OOM probes.
 */

#include "backend/cfg.h"
#include "backend/lir.h"
#include "backend/native.h"
#include "common/target.h"
#include "driver/frontend.h"
#include "test_process.h"

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_failures = 0;

static void check_true(bool ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL [arena-exit-wf] %s\n", what);
        ++g_failures;
    }
}

/* ---------------------------------------------------------------------------
 * Group 1: Frontend WF_exit rejection & acceptance matrix
 * ------------------------------------------------------------------------- */

static bool run_frontend_text(const char *name, const char *src, char *diag_buf, size_t diag_cap) {
    FILE *diag_fp = tmpfile();
    REQUIRE(diag_fp != nullptr);
    ScTargetInfo target = sc_target_default();
    ScFrontendSource source = { .path = name, .text = src, .length = strlen(src) };
    const char *inc_dirs[] = { "include", "stdlib" };
    ScFrontendOptions opts = {
        .sources = &source,
        .source_count = 1,
        .include_dirs = inc_dirs,
        .include_dir_count = 2,
        .target = &target,
        .diagnostics = diag_fp,
    };
    ScFrontend fe;
    sc_frontend_init(&fe, &opts);
    ScFrontendStage stage = sc_frontend_run(&fe, SC_STAGE_CHECKED);
    bool ok = !fe.failed && stage == SC_STAGE_CHECKED;
    sc_frontend_destroy(&fe);

    rewind(diag_fp);
    size_t n = fread(diag_buf, 1, diag_cap - 1, diag_fp);
    diag_buf[n] = '\0';
    fclose(diag_fp);
    return ok;
}

static void test_frontend_wf_exit(void) {
    static const struct {
        const char *name;
        const char *code; /* nullptr => must succeed */
        const char *src;
    } cases[] = {
        {
            "reject defer return inside arena",
            "SC0221",
            "int main(void) {\n"
            "    arena A {\n"
            "        defer { return 1; }\n"
            "        return 0;\n"
            "    }\n"
            "    return 0;\n"
            "}\n",
        },
        {
            "reject defer break escaping enclosing loop inside nested arenas",
            "SC0221",
            "int main(void) {\n"
            "    arena Outer {\n"
            "        for (int i = 0; i < 2; ++i) {\n"
            "            arena Inner {\n"
            "                defer { break; }\n"
            "                return 99;\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "    return 0;\n"
            "}\n",
        },
        {
            "reject defer continue escaping enclosing loop",
            "SC0221",
            "int main(void) {\n"
            "    for (int i = 0; i < 2; ++i) {\n"
            "        arena A {\n"
            "            defer { continue; }\n"
            "            if (i == 0) return 1;\n"
            "        }\n"
            "    }\n"
            "    return 0;\n"
            "}\n",
        },
        {
            "reject defer goto escaping defer body",
            "SC0221",
            "int main(void) {\n"
            "    arena A {\n"
            "        defer { goto out; }\n"
            "        return 1;\n"
            "    }\n"
            "    out: return 0;\n"
            "}\n",
        },
        {
            "reject goto entering defer body",
            "SC0221",
            "int main(void) {\n"
            "    int x = 0;\n"
            "    arena A {\n"
            "        goto inside;\n"
            "        defer { inside: x += 1; }\n"
            "    }\n"
            "    return x;\n"
            "}\n",
        },
        {
            "reject forward goto skipping defer in surviving arena scope",
            "SC0221",
            "int main(void) {\n"
            "    int ran = 0;\n"
            "    arena A {\n"
            "        goto skip;\n"
            "        defer { ran = 55; }\n"
            "        skip: ran += 1;\n"
            "    }\n"
            "    return ran;\n"
            "}\n",
        },
        {
            "reject backward goto re-crossing defer in surviving arena scope",
            "SC0221",
            "int main(void) {\n"
            "    int n = 0;\n"
            "    arena A {\n"
            "        again: n += 1;\n"
            "        defer { n += 10; }\n"
            "        if (n < 2) goto again;\n"
            "    }\n"
            "    return n;\n"
            "}\n",
        },
        {
            "reject defer reading arena after arena free (SC0406)",
            "SC0406",
            "int main(void) {\n"
            "    int out = 0;\n"
            "    arena A {\n"
            "        int *p = arena_alloc(A, int);\n"
            "        *p = 42;\n"
            "        defer { out = *p; }\n"
            "        arena free A;\n"
            "    }\n"
            "    return out;\n"
            "}\n",
        },
        {
            "reject arena_alloc after arena free inside defer (SC0407)",
            "SC0407",
            "int main(void) {\n"
            "    int out = 0;\n"
            "    arena A {\n"
            "        defer { int *q = arena_alloc(A, int); *q = 7; out = *q; }\n"
            "        arena free A;\n"
            "    }\n"
            "    return out;\n"
            "}\n",
        },
        {
            "reject local label/goto inside defer (multi-edge duplication collision)",
            "SC0221",
            "int main(void) {\n"
            "    int x = 0;\n"
            "    arena A {\n"
            "        defer { goto done; done: x += 1; }\n"
            "        if (x == 0) return 0;\n"
            "    }\n"
            "    return x;\n"
            "}\n",
        },
        {
            "accept local loop break/continue inside defer",
            nullptr,
            "int main(void) {\n"
            "    int acc = 0;\n"
            "    arena A {\n"
            "        defer {\n"
            "            for (int i = 0; i < 6; ++i) {\n"
            "                if (i == 2) continue;\n"
            "                if (i == 5) break;\n"
            "                acc += i;\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "    return acc;\n"
            "}\n",
        },
        {
            "accept goto exiting inner block containing defer back to outer label",
            nullptr,
            "int main(void) {\n"
            "    int n = 0;\n"
            "    arena A {\n"
            "        again: n += 1;\n"
            "        if (n < 4) {\n"
            "            defer { n += 1; }\n"
            "            goto again;\n"
            "        }\n"
            "    }\n"
            "    return n;\n"
            "}\n",
        },
    };

    char diag[4096];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        bool ok = run_frontend_text(cases[i].name, cases[i].src, diag, sizeof diag);
        if (cases[i].code == nullptr) {
            if (!ok) {
                fprintf(stderr, "FAIL [WF_exit] expected accept for '%s', got:\n%s\n", cases[i].name, diag);
                ++g_failures;
            }
        } else {
            if (ok || strstr(diag, cases[i].code) == nullptr) {
                fprintf(stderr, "FAIL [WF_exit] expected %s for '%s' (ok=%d), got:\n%s\n",
                        cases[i].code, cases[i].name, ok ? 1 : 0, diag);
                ++g_failures;
            }
        }
    }
    printf("PASS [arena-exit-wf] Group 1: %zu frontend WF_exit cases verified\n", sizeof cases / sizeof cases[0]);
}

/* ---------------------------------------------------------------------------
 * Group 2: In-process pass-by-pass LIR WF_barrier & regalloc verifier
 * ------------------------------------------------------------------------- */

typedef struct WfObserver {
    const char *fixture;
    const ScTargetInfo *target;
    bool require_nonzero_arena_ops;
    bool allow_unreachable_check;
    size_t pass_snapshots;
    size_t pre_alloc_funcs;
    size_t post_alloc_funcs;
    bool saw_inlining_growth;
    size_t initial_main_blocks;
} WfObserver;

static void verify_fn_wf_barrier(const WfObserver *obs, const ScLirFunc *fn, const char *phase,
                                 bool check_regalloc) {
    if (fn->block_count == 0) return;

    ScArena scratch;
    sc_arena_init(&scratch, 0);
    ScLirCfg cfg = sc_lir_build_cfg(&scratch, fn);
    ScLirValue *values = sc_lir_values(&scratch, fn);

    bool has_arena_syscall = false;

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        bool reachable = cfg.order[b] != SC_VREG_NONE;
        if (!reachable && !obs->allow_unreachable_check) continue;
        const ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;

            /* Every barrier op must carry SC_OP_EFFECT and must NOT be speculable. */
            if (ins->op == LIR_SYSCALL_MMAP || ins->op == LIR_SYSCALL_MUNMAP ||
                ins->op == LIR_TRAP || ins->op == LIR_LOAD || ins->op == LIR_STORE ||
                ins->op == LIR_ALLOCA || ins->op == LIR_CALL || ins->op == LIR_CALL_INDIRECT) {
                if (!sc_lir_op_is(ins->op, SC_OP_EFFECT) || sc_lir_op_is(ins->op, SC_OP_SPECULATE)) {
                    fprintf(stderr, "FAIL [WF_barrier] %s (%s) op=%u missing effect or marked speculate\n",
                            obs->fixture, phase, (unsigned)ins->op);
                    ++g_failures;
                }
            }
            if (ins->op == LIR_SYSCALL_MMAP || ins->op == LIR_SYSCALL_MUNMAP) {
                has_arena_syscall = true;
            }

            /* Every used vreg must be defined somewhere in the function. */
            size_t ucount = sc_lir_use_count(ins);
            for (size_t k = 0; k < ucount; ++k) {
                uint32_t v = sc_lir_use(ins, k);
                if (v == SC_VREG_NONE) continue;
                if (v >= fn->vreg_count || values[v].defs == 0) {
                    fprintf(stderr, "FAIL [WF_barrier] %s (%s) bb=%u ins=%zu uses undefined vreg v%u\n",
                            obs->fixture, phase, b, i, v);
                    ++g_failures;
                }
            }
        }
        if (bb->term.kind == LIR_TERM_JNZ && bb->term.cond != SC_VREG_NONE) {
            uint32_t v = bb->term.cond;
            if (v >= fn->vreg_count || values[v].defs == 0) {
                fprintf(stderr, "FAIL [WF_barrier] %s (%s) bb=%u JNZ uses undefined vreg v%u\n",
                        obs->fixture, phase, b, v);
                ++g_failures;
            }
        }
        if (bb->term.kind == LIR_TERM_RET) {
            uint32_t rv[2] = { bb->term.ret_val, bb->term.ret_val2 };
            for (size_t k = 0; k < 2; ++k) {
                if (rv[k] != SC_VREG_NONE && (rv[k] >= fn->vreg_count || values[rv[k]].defs == 0)) {
                    fprintf(stderr, "FAIL [WF_barrier] %s (%s) bb=%u RET uses undefined vreg v%u\n",
                            obs->fixture, phase, b, rv[k]);
                    ++g_failures;
                }
            }
        }
    }

    /* Post-regalloc clobber invariant on x86-64: any function executing
     * arena syscalls must not assign caller-saved GPRs (reg >= 5). */
    if (check_regalloc && has_arena_syscall && obs->target->arch == SC_ARCH_X86_64) {
        for (uint32_t v = 0; v < fn->vreg_count; ++v) {
            int reg = fn->ra.vreg_to_reg[v];
            if (reg >= 5) {
                fprintf(stderr, "FAIL [WF_barrier] %s (%s) x64 arena function assigned caller-saved reg %d to v%u\n",
                        obs->fixture, phase, reg, v);
                ++g_failures;
            }
        }
    }

    sc_arena_destroy(&scratch);
}

static void on_first_fold(const ScLirFunc *fn, size_t func_index, bool after, void *ctx) {
    WfObserver *obs = ctx;
    if (!after && func_index == 0) obs->initial_main_blocks = fn->block_count;
    verify_fn_wf_barrier(obs, fn, after ? "post-first-fold" : "pre-first-fold", false);
    obs->pass_snapshots++;
}

static void on_opt_pass(const ScLirFunc *fn, size_t func_index, ScLirPassKind pass, void *ctx) {
    WfObserver *obs = ctx;
    (void)func_index;
    const char *name = "opt-pass";
    switch (pass) {
        case SC_LIR_FIRST_FOLD:      name = "first-fold"; break;
        case SC_LIR_PROMOTE_STACK:   name = "promote-stack"; break;
        case SC_LIR_FOLD_PROMOTED:   name = "fold-promoted"; break;
        case SC_LIR_INLINE_PASS:
            name = "inline";
            if (fn->block_count > obs->initial_main_blocks) obs->saw_inlining_growth = true;
            break;
        case SC_LIR_FOLD_INLINED:    name = "fold-inlined"; break;
        case SC_LIR_PROMOTE_INLINED: name = "promote-inlined"; break;
        case SC_LIR_FOLD_REPROMOTED: name = "fold-repromoted"; break;
        case SC_LIR_HOIST:           name = "hoist"; break;
        case SC_LIR_FOLD_HOISTED:    name = "fold-hoisted"; break;
        case SC_LIR_ROTATE:          name = "rotate"; break;
    }
    verify_fn_wf_barrier(obs, fn, name, false);
    obs->pass_snapshots++;
}

static void on_allocation(const ScLirProgram *prog, bool after, void *ctx) {
    WfObserver *obs = ctx;
    size_t mmap_total = 0, munmap_total = 0, trap_total = 0;
    for (size_t f = 0; f < prog->func_count; ++f) {
        const ScLirFunc *fn = &prog->funcs[f];
        verify_fn_wf_barrier(obs, fn, after ? "post-regalloc" : "pre-regalloc", after);
        if (after) obs->post_alloc_funcs++;
        else obs->pre_alloc_funcs++;

        ScArena scratch;
        sc_arena_init(&scratch, 0);
        ScLirCfg cfg = sc_lir_build_cfg(&scratch, fn);
        for (uint32_t i = 0; i < cfg.reachable; ++i) {
            const ScLirBlock *bb = &fn->blocks[cfg.rpo[i]];
            for (size_t j = 0; j < bb->inst_count; ++j) {
                const ScLirInst *ins = &bb->insts[j];
                if (ins->is_dead) continue;
                if (ins->op == LIR_SYSCALL_MMAP) ++mmap_total;
                else if (ins->op == LIR_SYSCALL_MUNMAP) ++munmap_total;
                else if (ins->op == LIR_TRAP) ++trap_total;
            }
        }
        sc_arena_destroy(&scratch);
    }
    if (obs->require_nonzero_arena_ops) {
        check_true(mmap_total > 0 && munmap_total > 0 && trap_total > 0, obs->fixture);
    }
}

static void compile_and_observe(const char *fixture, const char *src, const char *triple,
                                bool retain_bounds, bool check_unreachable_all, const char *out_path) {
    ScTargetInfo target;
    REQUIRE(sc_target_parse(triple, &target));

    FILE *diag_fp = tmpfile();
    REQUIRE(diag_fp != nullptr);
    ScFrontendSource source = { .path = fixture, .text = src, .length = strlen(src) };
    const char *inc_dirs[] = { "include", "stdlib" };
    ScFrontendOptions fe_opts = {
        .sources = &source,
        .source_count = 1,
        .include_dirs = inc_dirs,
        .include_dir_count = 2,
        .target = &target,
        .diagnostics = diag_fp,
    };
    ScFrontend fe;
    sc_frontend_init(&fe, &fe_opts);
    ScFrontendStage stage = sc_frontend_run(&fe, SC_STAGE_CHECKED);
    if (fe.failed || stage != SC_STAGE_CHECKED) {
        rewind(diag_fp);
        char buf[2048];
        size_t n = fread(buf, 1, sizeof buf - 1, diag_fp);
        buf[n] = '\0';
        fprintf(stderr, "FAIL [compile] frontend failed for %s (%s):\n%s\n", fixture, triple, buf);
        ++g_failures;
        sc_frontend_destroy(&fe);
        fclose(diag_fp);
        return;
    }

    WfObserver obs = {
        .fixture = fixture,
        .target = &target,
        .require_nonzero_arena_ops = true,
        .allow_unreachable_check = check_unreachable_all,
    };
    ScNativeOptions nopts = {
        .retain_bounds_checks = retain_bounds,
        .observe_first_fold = on_first_fold,
        .observe_optimization_pass = on_opt_pass,
        .observe_allocation = on_allocation,
        .observation_context = &obs,
    };
    ScNativeImage image;
    char err[256] = {};
    ScNativeStatus st = sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema, &fe.tu,
                                          &nopts, &image, err, sizeof err);
    if (st != SC_NATIVE_OK) {
        fprintf(stderr, "FAIL [compile] native failed for %s (%s, retain=%d): %s\n",
                fixture, triple, retain_bounds ? 1 : 0, err);
        ++g_failures;
    } else {
        check_true(obs.pre_alloc_funcs > 0 && obs.post_alloc_funcs == obs.pre_alloc_funcs,
                   "allocation observer visited every function");
        if (!retain_bounds) {
            check_true(obs.pass_snapshots > 0, "optimization pass observer fired");
        }
        if (out_path != nullptr) {
            bool wrote = sc_native_write_executable(&image, &target, &fe.intern, &fe.sources, false, out_path);
            check_true(wrote, "wrote native executable");
        }
    }

    sc_native_image_destroy(&image);
    sc_frontend_destroy(&fe);
    fclose(diag_fp);
}

/* ---------------------------------------------------------------------------
 * Stress fixtures (shared across Group 2 pass observer & Group 3 live exec)
 * ------------------------------------------------------------------------- */

/* Fixture 1: 3-level nested arenas, reset, free, defers allocating in outer
 * arenas, owned-struct drop flags (live/moved/conditional), scalar & aggregate
 * return, break, continue, goto across 1-3 arenas, switch, local loops in defer. */
static const char FIXTURE_NESTED_EXITS[] =
    "#include <stdint.h>\n"
    "#include <safec23.h>\n"
    "\n"
    "static void drop_tag(int v) {\n"
    "    sc_print(\"D\");\n"
    "    sc_print_i64(v);\n"
    "    sc_print(\",\");\n"
    "}\n"
    "\n"
    "[[sc::drop(drop_tag_rec)]]\n"
    "struct Tag {\n"
    "    int id;\n"
    "};\n"
    "\n"
    "static void drop_tag_rec(struct Tag *t) {\n"
    "    drop_tag(t->id);\n"
    "}\n"
    "\n"
    "struct BigRet {\n"
    "    int64_t a;\n"
    "    int64_t b;\n"
    "    int64_t c;\n"
    "};\n"
    "\n"
    "struct BigChunk {\n"
    "    uint8_t bytes[70000];\n"
    "};\n"
    "\n"
    "static struct BigRet nested_agg_return(int take_cond) {\n"
    "    arena A {\n"
    "        int *outer_v = arena_alloc(A, int);\n"
    "        *outer_v = 10;\n"
    "        defer {\n"
    "            int *after_inner = arena_alloc(A, int);\n"
    "            *after_inner = *outer_v + 5;\n"
    "            sc_print(\"FA\");\n"
    "            sc_print_i64(*after_inner);\n"
    "            sc_print(\",\");\n"
    "        }\n"
    "        struct Tag t1 = { .id = 1 };\n"
    "        arena B {\n"
    "            struct BigChunk *bc = arena_alloc(B, struct BigChunk);\n"
    "            bc->bytes[69999u] = 22;\n"
    "            struct Tag t2 = { .id = 2 };\n"
    "            if (take_cond != 0) {\n"
    "                struct Tag moved = t2;\n"
    "                sc_print(\"M\");\n"
    "                sc_print_i64(moved.id);\n"
    "                sc_print(\",\");\n"
    "            }\n"
    "            arena C {\n"
    "                int *inner = arena_alloc(C, int);\n"
    "                *inner = 33;\n"
    "                defer {\n"
    "                    int sum = 0;\n"
    "                    for (int k = 0; k < 5; ++k) {\n"
    "                        if (k == 1) continue;\n"
    "                        if (k == 4) break;\n"
    "                        sum += k;\n"
    "                    }\n"
    "                    sc_print(\"FC\"); sc_print_i64(sum); sc_print(\",\");\n"
    "                }\n"
    "                return (struct BigRet){ .a = *outer_v, .b = bc->bytes[69999u], .c = *inner + t1.id };\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    return (struct BigRet){};\n"
    "}\n"
    "\n"
    "static int nested_jumps_and_reset(void) {\n"
    "    int total = 0;\n"
    "    arena Outer {\n"
    "        int *seed = arena_alloc(Outer, int);\n"
    "        *seed = 7;\n"
    "        for (int i = 0; i < 4; ++i) {\n"
    "            arena LoopA {\n"
    "                struct BigChunk *c1 = arena_alloc(LoopA, struct BigChunk);\n"
    "                c1->bytes[0u] = (uint8_t)(i + 1);\n"
    "                if (i == 1) {\n"
    "                    arena reset LoopA;\n"
    "                    int *zeroed = arena_alloc(LoopA, int);\n"
    "                    if (*zeroed != 0) return -1;\n"
    "                    *zeroed = 100;\n"
    "                    total += *zeroed;\n"
    "                    continue;\n"
    "                }\n"
    "                switch (i) {\n"
    "                    case 2: {\n"
    "                        arena SwitchA {\n"
    "                            int *sv = arena_alloc(SwitchA, int);\n"
    "                            *sv = 200;\n"
    "                            defer { total += *sv; }\n"
    "                            break;\n"
    "                        }\n"
    "                    }\n"
    "                    case 3: {\n"
    "                        arena Deep1 {\n"
    "                            arena Deep2 {\n"
    "                                int *dv = arena_alloc(Deep2, int);\n"
    "                                *dv = 300;\n"
    "                                defer { total += *dv; }\n"
    "                                goto leave_loop;\n"
    "                            }\n"
    "                        }\n"
    "                    }\n"
    "                    default:\n"
    "                        total += (int)c1->bytes[0u];\n"
    "                        break;\n"
    "                }\n"
    "                arena free LoopA;\n"
    "            }\n"
    "        }\n"
    "        leave_loop: total += *seed;\n"
    "        arena free Outer;\n"
    "    }\n"
    "    return total;\n"
    "}\n"
    "\n"
    "int main(void) {\n"
    "    struct BigRet r0 = nested_agg_return(0);\n"
    "    struct BigRet r1 = nested_agg_return(1);\n"
    "    int j = nested_jumps_and_reset();\n"
    "    sc_print(\"R=\");\n"
    "    sc_print_i64(r0.a + r0.b + r0.c + r1.a + r1.b + r1.c);\n"
    "    sc_print(\",J=\");\n"
    "    sc_print_i64(j);\n"
    "    sc_print(\"\\n\");\n"
    "    return (r0.a == 10 && r0.b == 22 && r0.c == 34 && r1.c == 34 && j == 608) ? 0 : 1;\n"
    "}\n";

/* Fixture 2: small arena helper inlined into a 2048-iteration loop.
 * Total allocations > 128 MiB; must run cleanly under a 64 MiB RLIMIT_AS. */
static const char FIXTURE_INLINED_ARENA_LOOP[] =
    "#include <stdint.h>\n"
    "struct Page { uint8_t data[65536]; };\n"
    "static int small_arena_step(int k) {\n"
    "    arena Step {\n"
    "        struct Page *p = arena_alloc(Step, struct Page);\n"
    "        p->data[0u] = (uint8_t)(k & 63);\n"
    "        return (int)p->data[0u];\n"
    "    }\n"
    "    return 0;\n"
    "}\n"
    "int main(void) {\n"
    "    int64_t sum = 0;\n"
    "    for (int i = 0; i < 2048; ++i) {\n"
    "        sum += small_arena_step(i);\n"
    "    }\n"
    "    return sum == 64512 ? 0 : 1;\n"
    "}\n";

/* Fixture 3: unreachable arena/if/var code after return, break, and continue.
 * Checks dead-tail block isolation under both optimized and --retain-bounds-checks. */
static const char FIXTURE_DEAD_TAIL[] =
    "#include <stdint.h>\n"
    "static int dead_after_return(int x) {\n"
    "    arena A {\n"
    "        int *p = arena_alloc(A, int);\n"
    "        *p = x + 10;\n"
    "        return *p;\n"
    "        int dead_v = 7;\n"
    "        if (dead_v > 0) {\n"
    "            arena B {\n"
    "                int *q = arena_alloc(B, int);\n"
    "                *q = dead_v;\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    return 0;\n"
    "}\n"
    "int main(void) {\n"
    "    int acc = 0;\n"
    "    for (int i = 0; i < 3; ++i) {\n"
    "        arena L {\n"
    "            int *p = arena_alloc(L, int);\n"
    "            *p = i + 1;\n"
    "            if (i == 0) {\n"
    "                acc += *p;\n"
    "                continue;\n"
    "                arena DeadC { int *q = arena_alloc(DeadC, int); *q = 9; }\n"
    "            }\n"
    "            if (i == 2) {\n"
    "                acc += *p;\n"
    "                break;\n"
    "                arena DeadB { int *q = arena_alloc(DeadB, int); *q = 9; }\n"
    "            }\n"
    "            acc += *p;\n"
    "        }\n"
    "    }\n"
    "    return (dead_after_return(32) == 42 && acc == 6) ? 0 : 1;\n"
    "}\n";

/* Fixture 4: forced OOM growth failure inside nested arena under tight RLIMIT_AS.
 * Outer arena holds live data; inner arena requests 1 MiB chunks in a loop until
 * mmap/malloc fails and traps before returning invalid storage or printing "BAD". */
static const char FIXTURE_FORCED_OOM[] =
    "#include <stdint.h>\n"
    "#include <safec23.h>\n"
    "struct Meg { uint8_t bytes[1048576]; };\n"
    "int main(void) {\n"
    "    arena Outer {\n"
    "        int *guard = arena_alloc(Outer, int);\n"
    "        *guard = 12345;\n"
    "        arena Inner {\n"
    "            for (int i = 0; i < 64; ++i) {\n"
    "                struct Meg *m = arena_alloc(Inner, struct Meg);\n"
    "                m->bytes[0u] = (uint8_t)i;\n"
    "            }\n"
    "        }\n"
    "        sc_print(\"BAD\\n\");\n"
    "    }\n"
    "    return 0;\n"
    "}\n";

static void test_pass_by_pass_wf_barrier(const char *work) {
    char bin[512];
    const char *triples[2] = { "x86_64-linux-gnu", "aarch64-linux-gnu" };

    for (size_t t = 0; t < 2; ++t) {
        const char *tag = t == 0 ? "x64" : "a64";
        snprintf(bin, sizeof bin, "%s/nested_opt_%s", work, tag);
        compile_and_observe("nested_exits", FIXTURE_NESTED_EXITS, triples[t], false, false, bin);
        snprintf(bin, sizeof bin, "%s/nested_ret_%s", work, tag);
        compile_and_observe("nested_exits_retain", FIXTURE_NESTED_EXITS, triples[t], true, false,
                            t == 0 ? bin : nullptr);

        snprintf(bin, sizeof bin, "%s/inlined_opt_%s", work, tag);
        compile_and_observe("inlined_arena_loop", FIXTURE_INLINED_ARENA_LOOP, triples[t], false, false, bin);

        snprintf(bin, sizeof bin, "%s/dead_tail_opt_%s", work, tag);
        compile_and_observe("dead_tail_opt", FIXTURE_DEAD_TAIL, triples[t], false, false, bin);
        snprintf(bin, sizeof bin, "%s/dead_tail_ret_%s", work, tag);
        compile_and_observe("dead_tail_retain", FIXTURE_DEAD_TAIL, triples[t], true, true,
                            t == 0 ? bin : nullptr);
    }

    snprintf(bin, sizeof bin, "%s/forced_oom_x64", work);
    compile_and_observe("forced_oom_nested", FIXTURE_FORCED_OOM, "x86_64-linux-gnu", false, false, bin);

    puts("PASS [arena-exit-wf] Group 2: pass-by-pass LIR WF_barrier & regalloc invariants verified (x86_64 + aarch64, opt + retain)");
}

/* ---------------------------------------------------------------------------
 * Group 3: Cross-backend live execution parity & forced RLIMIT_AS OOM
 * ------------------------------------------------------------------------- */

static bool tool_present(const char *path) {
    return access(path, X_OK) == 0;
}

static void build_backend_a(const char *compiler, const char *src_path, const char *out_path) {
    Result r = run_command_options(
        (const char *const[]){ compiler, "build", "--backend=filcc", "--no-review", "-o", out_path, src_path, nullptr },
        (RunOptions){ .seconds = 30 });
    if (r.status != 0) {
        fprintf(stderr, "FAIL [backend-a build] %s (status=%d):\n%s\n", src_path, r.status, r.err.data);
        ++g_failures;
    }
    free_result(r);
}

static void test_live_parity_and_oom(const char *compiler, const char *work) {
    char src[512], bin_c[512], bin_x64[512], bin_ret[512], bin_a64[512];
    bool has_qemu = tool_present("/usr/bin/qemu-aarch64");

    /* 3a: Fixture 1 (nested_exits) exact exit + stdout parity across 4 backends */
    snprintf(src, sizeof src, "%s/nested_exits.sc", work);
    snprintf(bin_c, sizeof bin_c, "%s/nested_c", work);
    snprintf(bin_x64, sizeof bin_x64, "%s/nested_opt_x64", work);
    snprintf(bin_ret, sizeof bin_ret, "%s/nested_ret_x64", work);
    snprintf(bin_a64, sizeof bin_a64, "%s/nested_opt_a64", work);
    write_file(src, FIXTURE_NESTED_EXITS);
    build_backend_a(compiler, src, bin_c);

    Result rc_c = run_command_options((const char *const[]){ bin_c, nullptr }, (RunOptions){ .seconds = 15 });
    Result rc_x = run_command_options((const char *const[]){ bin_x64, nullptr }, (RunOptions){ .seconds = 15 });
    Result rc_r = run_command_options((const char *const[]){ bin_ret, nullptr }, (RunOptions){ .seconds = 15 });

    /* Expected exact trace:
     * call 0 (take_cond=0): C defer (FC5,), B drop t2 (D2,), A defer (FA15,), A drop t1 (D1,)
     * call 1 (take_cond=1): M2, moved dropped at block end (D2,), C defer (FC5,),
     *   t2 skipped via drop flag, A defer (FA15,), A drop t1 (D1,)
     * plus R=132,J=608\n. */
    const char *want_out = "FC5,D2,FA15,D1,M2,D2,FC5,FA15,D1,R=132,J=608\n";
    check_true(rc_c.status == 0 && strcmp(rc_c.out.data, want_out) == 0, "nested_exits Backend A exact trace");
    check_true(rc_x.status == 0 && strcmp(rc_x.out.data, want_out) == 0, "nested_exits native x86-64 opt exact trace");
    check_true(rc_r.status == 0 && strcmp(rc_r.out.data, want_out) == 0, "nested_exits native x86-64 retain exact trace");
    if (has_qemu) {
        Result rc_a = run_target(TEST_RUN_QEMU_A64, (const char *const[]){ bin_a64, nullptr },
                                 (RunOptions){ .seconds = 15 });
        check_true(rc_a.status == 0 && strcmp(rc_a.out.data, want_out) == 0, "nested_exits qemu-aarch64 exact trace");
        free_result(rc_a);
    }
    free_result(rc_c);
    free_result(rc_x);
    free_result(rc_r);

    /* 3b: Fixture 2 (inlined_arena_loop): > 128 MiB allocated across 2048 calls,
     * must succeed under a 64 MiB RLIMIT_AS proving zero leaks across inlining/hoist/rotate. */
    snprintf(bin_x64, sizeof bin_x64, "%s/inlined_opt_x64", work);
    snprintf(bin_a64, sizeof bin_a64, "%s/inlined_opt_a64", work);
    Result loop_x = run_command_options((const char *const[]){ bin_x64, nullptr },
                                        (RunOptions){ .seconds = 15, .address_limit = 64UL * 1024UL * 1024UL });
    check_true(loop_x.status == 0, "inlined_arena_loop native x86-64 zero-leak under 64 MiB RLIMIT_AS");
    free_result(loop_x);
    if (has_qemu) {
        Result loop_a = run_target(TEST_RUN_QEMU_A64, (const char *const[]){ bin_a64, nullptr },
                                   (RunOptions){ .seconds = 15 });
        check_true(loop_a.status == 0, "inlined_arena_loop qemu-aarch64 passes");
        free_result(loop_a);
    }

    /* 3c: Fixture 3 (dead_tail): opt, retain, and qemu-aarch64 all return 0 */
    snprintf(bin_x64, sizeof bin_x64, "%s/dead_tail_opt_x64", work);
    snprintf(bin_ret, sizeof bin_ret, "%s/dead_tail_ret_x64", work);
    snprintf(bin_a64, sizeof bin_a64, "%s/dead_tail_opt_a64", work);
    Result dt_x = run_command_options((const char *const[]){ bin_x64, nullptr }, (RunOptions){ .seconds = 15 });
    Result dt_r = run_command_options((const char *const[]){ bin_ret, nullptr }, (RunOptions){ .seconds = 15 });
    check_true(dt_x.status == 0, "dead_tail native x86-64 opt returns 0");
    check_true(dt_r.status == 0, "dead_tail native x86-64 retain returns 0");
    free_result(dt_x);
    free_result(dt_r);
    if (has_qemu) {
        Result dt_a = run_target(TEST_RUN_QEMU_A64, (const char *const[]){ bin_a64, nullptr },
                                 (RunOptions){ .seconds = 15 });
        check_true(dt_a.status == 0, "dead_tail qemu-aarch64 returns 0");
        free_result(dt_a);
    }

    /* 3d: Fixture 4 (forced OOM inside nested arena under 16 MiB RLIMIT_AS):
     * native x86-64 must trap with SIGILL (-4) before printing "BAD". */
    snprintf(bin_x64, sizeof bin_x64, "%s/forced_oom_x64", work);
    Result oom_x = run_command_options((const char *const[]){ bin_x64, nullptr },
                                       (RunOptions){ .seconds = 15, .address_limit = 16UL * 1024UL * 1024UL });
    check_true(oom_x.status == -SIGILL && strstr(oom_x.out.data, "BAD") == nullptr,
               "forced_oom_nested native x86-64 traps SIGILL without printing BAD");
    free_result(oom_x);

    /* Backend A under tight RLIMIT_AS (Fil-C runtime itself needs virtual space for
     * metadata, so use 32 MiB — smaller than 64 MiB requested — and verify abort/trap). */
    snprintf(src, sizeof src, "%s/forced_oom.sc", work);
    snprintf(bin_c, sizeof bin_c, "%s/forced_oom_c", work);
    write_file(src, FIXTURE_FORCED_OOM);
    build_backend_a(compiler, src, bin_c);
    Result oom_c = run_command_options((const char *const[]){ bin_c, nullptr },
                                       (RunOptions){ .seconds = 15, .address_limit = 48UL * 1024UL * 1024UL });
    bool c_trapped = oom_c.status < 0 || oom_c.status != 0;
    check_true(c_trapped && strstr(oom_c.out.data, "BAD") == nullptr,
               "forced_oom_nested Backend A aborts/traps without printing BAD");
    free_result(oom_c);

    printf("PASS [arena-exit-wf] Group 3: cross-backend live parity%s + 64 MiB zero-leak + forced OOM traps verified\n",
           has_qemu ? " (Backend A + x86-64 opt/retain + qemu-aarch64)" : " (Backend A + x86-64 opt/retain)");
}

static void remove_tree_files(const char *work) {
    static const char *const names[] = {
        "nested_exits.sc", "nested_c", "nested_opt_x64", "nested_ret_x64", "nested_opt_a64",
        "inlined_opt_x64", "inlined_opt_a64",
        "dead_tail_opt_x64", "dead_tail_ret_x64", "dead_tail_opt_a64",
        "forced_oom.sc", "forced_oom_c", "forced_oom_x64",
    };
    char p[512];
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        snprintf(p, sizeof p, "%s/%s", work, names[i]);
        (void)unlink(p);
    }
    (void)rmdir(work);
}

int main(int argc, char **argv) {
    const char *compiler = argc > 1 ? argv[1] : "./build/safec23";
    (void)mkdir("build/tests", 0755);
    char work[256] = "build/tests/arena_exit_wf.XXXXXX";
    REQUIRE(mkdtemp(work) != nullptr);

    test_frontend_wf_exit();
    test_pass_by_pass_wf_barrier(work);
    test_live_parity_and_oom(compiler, work);

    remove_tree_files(work);
    if (g_failures > 0) {
        fprintf(stderr, "FAIL [arena-exit-wf] %d failure(s)\n", g_failures);
        return 1;
    }
    puts("PASS [arena-exit-wf] all Rank #2 general native arena & exit-plan invariant checks passed");
    return 0;
}
