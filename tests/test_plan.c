#define _POSIX_C_SOURCE 200809L

/*
 * The regression registry: every filcc_workflows mode, and every step of the
 * `make test` and `make pre-tag` suites, in one place. The Makefile builds the
 * binaries and runs `filcc_workflows suite NAME ...`; this file decides what
 * runs, in what order, and checks that every mode is reached by some suite.
 */

#include "filcc_workflows.h"

#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---------------------------------------------------------------------------
 * Workflow modes: `filcc_workflows MODE COMPILER [EXTRA...]`.
 * ------------------------------------------------------------------------- */

typedef struct Workflow {
    const char *name;
    void (*run)(const char *mode, int argc, char **argv);
    uint8_t min_extra, max_extra; /* Arguments after COMPILER. */
    bool manual;                  /* Benchmarks and profiles: run by hand, in no suite. */
} Workflow;

static const char *first(int argc, char **argv) { return argc > 0 ? argv[0] : nullptr; }

static void run_oob(const char *, int, char **) { oob_oracle(); }
static void run_missing_tools(const char *, int, char **) { missing_tools(); }
static void run_missing_corpus(const char *, int, char **) { missing_corpus(); }
static void run_lifetime(const char *mode, int, char **) { lifetime_tests(mode); }
static void run_type_equality(const char *, int, char **) { type_equality(); }
static void run_expressions(const char *, int, char **) { expressions(); }
static void run_temporaries(const char *, int, char **) { temporaries(); }
static void run_debug(const char *mode, int argc, char **argv) { debug_workflow(mode, first(argc, argv)); }
static void run_img(const char *mode, int argc, char **argv) { img_workflow(mode, argc, argv); }
static void run_img_audit(const char *, int, char **) { img_audit(); }
static void run_img_metrics_audit(const char *, int, char **) { img_metrics_audit(); }
static void run_pack(const char *mode, int argc, char **argv) { pack_workflow(mode, first(argc, argv)); }
static void run_macho(const char *mode, int, char **) { macho_workflow(mode); }
static void run_macos_smoke_build(const char *, int, char **argv) { macho_smoke_build(argv[0], argv[1]); }
static void run_inspect(const char *mode, int, char **) { inspector_workflow(strcmp(mode, "inspect-debug") == 0); }
static void run_wav_audit(const char *, int, char **) { wav_audit(); }
static void run_simd(const char *mode, int, char **) { simd_workflow(mode); }
static void run_io(const char *mode, int argc, char **argv) { io_workflow(mode, argc, argv); }

static const Workflow WORKFLOWS[] = {
    { "oob-oracle", run_oob, 0, 0, false },
    { "missing-tools", run_missing_tools, 0, 0, false },
    { "missing-corpus", run_missing_corpus, 0, 0, false },
    { "native-coverage", run_io, 2, 64, false },
    { "cli-io", run_io, 0, 0, false },
    { "inspect", run_inspect, 0, 0, false },
    { "inspect-debug", run_inspect, 0, 0, false },
    { "m9c", run_simd, 0, 0, false },
    { "m10a", run_simd, 0, 0, false },
    { "m10b", run_simd, 0, 0, false },
    { "m10c", run_simd, 0, 0, false },
    { "m11a", run_debug, 1, 1, false },
    { "m11b", run_debug, 1, 1, false },
    { "m11c", run_debug, 0, 0, false },
    { "m12a", run_lifetime, 0, 0, false },
    { "m12b", run_lifetime, 0, 0, false },
    { "m12c", run_lifetime, 0, 0, false },
    { "lifetimes", run_lifetime, 0, 0, false },
    { "type-equality", run_type_equality, 0, 0, false },
    { "expressions", run_expressions, 0, 0, false },
    { "temporaries", run_temporaries, 0, 0, false },
    { "wav-parity", run_io, 1, 1, false },
    { "wav-friction", run_io, 0, 0, false },
    { "wav-debug", run_debug, 1, 1, false },
    { "wav-audit", run_wav_audit, 0, 0, false },
    { "wav-bench", run_io, 2, 2, true },
    { "stereo-debug", run_debug, 0, 0, false },
    { "img-parity", run_img, 0, 0, false },
    { "img-debug", run_debug, 0, 0, false },
    { "img-simd", run_img, 0, 0, false },
    { "img-audit", run_img_audit, 0, 0, false },
    { "planar-debug", run_debug, 0, 0, false },
    { "img-metrics", run_img, 0, 0, false },
    { "img-metrics-audit", run_img_metrics_audit, 0, 0, false },
    { "metrics-debug", run_debug, 0, 0, false },
    { "img-bench", run_img, 0, 2, true },
    { "img-profile", run_img, 2, 2, true },
    { "img-profile-neon", run_img, 2, 2, true },
    { "m17a", run_debug, 0, 0, false },
    { "dwarf-artificial", run_debug, 0, 0, false },
    { "dwarf-owned-arrays", run_debug, 0, 0, false },
    { "m17b", run_debug, 0, 0, false },
    { "m17c", run_debug, 0, 0, false },
    { "m17c-scope", run_debug, 0, 0, false },
    { "m17c-simd-stack", run_debug, 0, 0, false },
    { "pack-parity", run_pack, 0, 0, false },
    { "pack-debug", run_debug, 0, 0, false },
    { "pack-bounds", run_pack, 0, 0, false },
    { "pack-windows", run_pack, 0, 0, false },
    { "pack-stdout", run_pack, 0, 0, false },
    { "pack-safety", run_pack, 0, 0, false },
    { "pack-traps", run_debug, 0, 0, false },
    { "pack-bench", run_pack, 0, 1, true },
    { "macho-runtime", run_macho, 0, 0, false },
    { "macho-argv", run_macho, 0, 0, false },
    { "macho-shipping", run_macho, 0, 0, false },
    { "macho-owned-arrays", run_macho, 0, 0, false },
    { "macos-smoke-build", run_macos_smoke_build, 2, 2, true },
};
static constexpr size_t WORKFLOW_COUNT = sizeof WORKFLOWS / sizeof WORKFLOWS[0];

static const Workflow *find_workflow(const char *name) {
    for (size_t i = 0; i < WORKFLOW_COUNT; ++i)
        if (strcmp(WORKFLOWS[i].name, name) == 0) return &WORKFLOWS[i];
    return nullptr;
}

void run_workflow(const char *mode, int argc, char **argv) {
    const Workflow *workflow = find_workflow(mode);
    if (workflow == nullptr || argc < workflow->min_extra || argc > workflow->max_extra) {
        fprintf(stderr, "FAIL [filcc_workflows] unknown mode or wrong arguments: %s (%d extra)\n", mode, argc);
        exit(2);
    }
    workflow->run(mode, argc, argv);
}

/* ---------------------------------------------------------------------------
 * Suites. Each step is one command. In argv, "@wf" is this program, "@bin"
 * the compiler, "@t/NAME" a file in the test directory, "@cov" the native
 * coverage object directory and "@targets" the coverage targets; "@quiet"
 * discards the step's stdout. A step with a
 * banner starts a new section of the log.
 * ------------------------------------------------------------------------- */

enum : uint8_t { SUITE_TEST = 1u << 0, SUITE_PRE_TAG = 1u << 1, SUITE_FUZZ = 1u << 2, SUITE_SAFETY = 1u << 3 };

typedef struct PlanStep {
    uint8_t suites;
    const char *banner;
    const char *argv[12];
} PlanStep;

#define T SUITE_TEST
#define P SUITE_PRE_TAG
#define F SUITE_FUZZ
#define S SUITE_SAFETY
static const PlanStep PLAN[] = {
    { T | P, "Checking approved coverage limits against the specification",
      { "@t/spec_limits", "docs/SPEC.md", "src", "tools" } },
    { T | P | S, "Checking that unchecked code is rejected across compiler entry points",
      { "@t/no_unsafe", "@bin" } },
    { T | P | S, "Checking byte-slice extents at built-in calls", { "@t/io_extent_test" } },
    { T | P | S, "Checking preprocessor monotonic state, WF(PPState) and P07 directive invariants", { "@t/pp_wf_test" } },
    { T | P | S, "Checking parser cursor, recursion budget and P10 WF(Parser) invariants", { "@t/parse_wf_test" } },
    { T | P | S, "Checking concurrency soundness, restrict aliasing, locks and portable sync.h traps",
      { "@t/thread_wf_test", "@bin" } },
    { T | P | S, "Checking builtins contracts, ckd_* precision, EXTENT guards and FD slot concurrency",
      { "@t/builtins_wf_test", "@bin" } },
    { T | P | S, "Checking volatile VRP/LIR soundness and 3-way trap-preserving optimization oracle",
      { "@t/opt_wf_test", "@bin" } },
    { T | P | S, "Checking string interner bounds, publication and WF(ScInterner) invariants",
      { "@t/intern_wf_test" } },
    { T | P | S, "Checking runtime and native failure contracts", { "@t/runtime_contract_test", "@bin" } },
    { T | P | S, "Checking general native arena and exit-plan lowering invariants",
      { "@t/arena_exit_wf_test", "@bin" } },
    { T | P | S, "Checking multi-TU static isolation, duplicate diagnostics, per-TU include roots and lifted driver caps",
      { "@t/multi_tu_wf_test", "@bin" } },
    { T | P | S, "Checking offline declarative package manager, lockfile, content-addressed cache and tar safety gate",
      { "@t/pkg_wf_test", "@bin" } },
    { T | P | S, "Checking the self-hosted compiler modules: bootstrap fixed point, dual-backend parity and emit-c --lib safety",
      { "@t/selfhost_wf_test", "@bin" } },
    { T | P | S, "Checking static initializers, string pointers and nested subscripts on both backends",
      { "@t/static_init_wf_test", "@bin" } },
    { T | P | S, "Checking terminal review of memory safety suggestions",
      { "@t/review_test", "@bin" } },
    { T | P | S, "Checking sc_pack round trips and guarded memory access on both backends",
      { "@wf", "pack-safety", "@bin" } },
    { T | P | S, "Checking generated runtime cases against independent safety expectations",
      { "@t/runtime_fuzz", "@bin", "0", "30" } },
    { T | P | S, "Checking generated control-flow safety with optimized and retained native bounds checks",
      { "@t/runtime_fuzz", "@bin", "--control-flow", "0", "48" } },
    { P | S, "Checking every reference escape and lifetime verdict", { "@wf", "lifetimes", "@bin" } },
    { T | P | S, "Checking that no conversion drops a type or qualifier", { "@wf", "type-equality", "@bin" } },
    { T | P | S, "Checking that both backends agree on operators, qualifiers and evaluation order", { "@wf", "expressions", "@bin" } },
    { T | P | S, "Checking when temporaries are dropped and that borrows of them end", { "@wf", "temporaries", "@bin" } },
    { T | P | S, "Checking cross-file arena borrows against the lifetime model",
      { "@t/runtime_fuzz", "@bin", "--lifetime", "0", "32" } },
    { P, "Pre-tag: sc_pack failed stdout returns an I/O error", { "@wf", "pack-stdout", "@bin" } },
    { P, "Pre-tag: byte-window traps report the failing operand in GDB", { "@wf", "pack-traps", "@bin" } },
    { P, "Pre-tag: M18b guarded bounds and M18c byte-window trap order", { "@wf", "pack-bounds", "@bin" } },
    { P, nullptr, { "@wf", "pack-windows", "@bin" } },

    { T, "Checking that every LIR op is described", { "@t/lir_op_test" } },
    { T, "Checking the child-process runner with large output", { "@t/test_process_test" } },
    { T, "Checking that the test harness reports wrong results", { "@t/test_check_test", "@bin" } },
    { T, "Checking driver option rules and the Backend A command", { "@t/driver_test" } },
    { T, "Checking the shared C integer conversion rules", { "@t/ctype_test" } },
    { T, "Checking scope-exit cleanup plans", { "@t/exits_test" } },
    { T, "Checking shared LIR def and use counts", { "@t/lir_values_test" } },
    { T, "Checking x86-64 and AArch64 instruction selection", { "@t/select_test" } },
    { T, "Checking counted-loop facts from range analysis", { "@t/loop_facts_test" } },
    { T, "Checking generated drop glue", { "@t/drop_glue_test" } },
    { T, "Checking drops on overwrite", { "@t/drop_overwrite_test" } },
    { T, "Checking lookahead proofs", { "@t/lookahead_proof_test" } },
    { T, "Checking the built-in table against the runtime headers", { "@t/builtins_test", "include/safec23.h", "stdlib/sync.h" } },
    { T, "Checking that the syntax tree iterators reach every part", { "@t/ast_query_test" } },
    { T, "Checking that every diagnostic code has a table row, a doc entry and a test", { "@t/diag_codes_test", "@bin" } },
    { T, "Running CLI version & help checks", { "@bin", "--version" } },
    { T, nullptr, { "@bin", "--help", "@quiet" } },
    { T, "Running M0 common unit tests (compiled with filcc)", { "@t/m0_common_test" } },
    { T, "Running M1.5 TargetInfo & Layout unit tests (compiled with filcc)", { "@t/m1_5_target_layout_test" } },
    { T, "Running Fil-C C23 smoke test", { "@t/smoke_c23" } },
    { T, "Running Fil-C OOB panic oracle test (expecting SIGTRAP / filc panic)",
      { "@wf", "oob-oracle", "@t/oob_panic" } },
    { T, "Running M1/M2/M3 end-to-end pass, fail, and Fil-C differential tests (Fil-C C23 runner)",
      { "@t/run_m1_tests" } },
    { T, "Running M4 4-tier native cross-compilation verification matrix (Fil-C C23 runner)", { "@t/run_m4_tests" } },
    { T, "Running M5a full struct-by-value C-ABI differential matrix (Fil-C C23 runner)",
      { "@t/run_m5a_abi_tests" } },
    { T, "Running M5b C23 bitfield layout, codegen and safety matrix (Fil-C C23 runner)",
      { "@t/run_m5b_bitfield_tests" } },
    { T | P, "Running M5c drift & soundness audit gate (Fil-C C23 runner)", { "@t/run_m5c_audit_tests" } },
    { T | P, "Running M19 Mach-O runtime ABI and chained bind checks", { "@wf", "macho-runtime", "@bin" } },
    { T | P, "Running M19 Mach-O checked argv entry checks", { "@wf", "macho-argv", "@bin" } },
    { T | P, "Running M19 Mach-O shipping CLI checks", { "@wf", "macho-shipping", "@bin" } },
    { T | P, "Running Mach-O owned array checks", { "@wf", "macho-owned-arrays", "@bin" } },
    { T, "Running M5d real-world stress gate (Fil-C C23 runner)",
      { "@wf", "missing-tools", "@t/run_m5d_stress_tests" } },
    { T, nullptr, { "@t/run_m5d_stress_tests" } },
    { T, "Checking native module and foreign object boundaries",
      { "@wf", "native-coverage", "@bin", "@cov", "@targets" } },
    { T, "Running M7 CRT argument and file-I/O regressions", { "@wf", "cli-io", "@bin" } },
    { T, "Running M7d sc_inspect native image and cross-backend parity gate", { "@wf", "inspect", "@bin" } },
    { T, "Running M9a vector loop legality and lowering regressions", { "@t/run_m9a_tests" } },
    { T, nullptr, { "@bin", "build", "--backend=native", "-o", "@t/m9a_vector_loops", "tests/m9a/vector_loops.sc" } },
    { T, nullptr, { "@t/m9a_vector_loops" } },
    { T, "Running M9b SIMD encoding and register-pressure fallback regressions",
      { "@bin", "build", "--backend=native", "-o", "@t/m9b_simd_x64", "tests/m9b/simd_codegen.sc" } },
    { T, nullptr, { "@t/m9b_simd_x64" } },
    { T, nullptr, { "@bin", "build", "--backend=native", "--target=aarch64-linux-gnu", "--static-syscall", "-o",
                    "@t/m9b_simd_a64", "tests/m9b/simd_codegen.sc" } },
    { T, nullptr, { "qemu-aarch64", "@t/m9b_simd_a64" } },
    { T, "Running M9c SIMD edge cases and cross-backend trap regressions", { "@t/run_m9a_tests", "--m9c" } },
    { T, nullptr, { "@wf", "m9c", "@bin" } },
    { T, "Running M10a inliner legality and trap-order regressions", { "@t/run_m10a_tests" } },
    { T, nullptr, { "@wf", "m10a", "@bin" } },
    { T, "Running M10b multi-slice SIMD legality and cross-backend regressions", { "@t/run_m9a_tests", "--m10b" } },
    { T, nullptr, { "@wf", "m10b", "@bin" } },
    { T, "Running M10c AVX2 target, LIR width and call-boundary regressions", { "@t/run_m9a_tests", "--m10c" } },
    { T, nullptr, { "@wf", "m10c", "@bin" } },
    { T, "Running M11a native source location, CFI and backtrace regressions",
      { "@wf", "m11a", "@bin", "@t/run_m11a_locations" } },
    { T, "Running M11b DWARF, debugger and code byte-identity regressions",
      { "@wf", "m11b", "@bin", "@t/run_m11a_locations" } },
    { T, "Running M11c sc_inspect parity with debug info", { "@wf", "inspect-debug", "@bin" } },
    { T, "Running M11c multi-file DWARF, unwind and GDB verification", { "@wf", "m11c", "@bin" } },
    { T, "Running M12a lexical lifetime and escape regressions", { "@wf", "m12a", "@bin" } },
    { T, "Running M12b struct provenance and arena lifetime regressions", { "@wf", "m12b", "@bin" } },
    { T, "Running M12c interprocedural lifetime and cross-backend regressions", { "@wf", "m12c", "@bin" } },
    { T, "Running M13 floating-point SIMD codegen, IEEE-754 edge cases, and DWARF regressions",
      { "@t/run_m13_tests", "@bin", "@t/run_m9a_tests" } },
    { T, "Running M14b sc_wav cross-backend parity", { "@wf", "wav-parity", "@bin", "@t/m14a_wave_fixtures" } },
    { T, "Running M14b multi-input tags, slice extent, and field borrow regressions",
      { "@wf", "wav-friction", "@bin" } },
    { T, "Running M14b sc_wav DWARF, unwind byte identity, and GDB checks",
      { "@wf", "wav-debug", "@bin", "@t/m14a_wave_fixtures" } },
    { T, "Running M14c sc_wav production SIMD disassembly audit", { "@wf", "wav-audit", "@bin" } },
    { T, "Running M15a scalar loop hardening and trap parity",
      { "@t/run_m13_tests", "@bin", "@t/run_m9a_tests", "--m15a" } },
    { T, "Running M15b through M16a narrow PCM disassembly, differential and trap checks",
      { "@t/run_m13_tests", "@bin", "@t/run_m9a_tests", "--m15b" } },
    { T, nullptr, { "@t/run_m13_tests", "@bin", "@t/run_m9a_tests", "--m16a" } },
    { T, nullptr, { "@wf", "stereo-debug", "@bin" } },
    { T, "Running M16b sc_img format, pixel and debugger checks", { "@wf", "img-parity", "@bin" } },
    { T, nullptr, { "@wf", "img-debug", "@bin" } },
    { T, "Running M16c planar SIMD boundary and trap checks", { "@wf", "img-simd", "@bin" } },
    { T, nullptr, { "@wf", "img-audit", "@bin" } },
    { T, nullptr, { "@wf", "planar-debug", "@bin" } },
    { T, "Running M16c2 post-truncation pack and unsigned byte metrics checks", { "@wf", "img-metrics", "@bin" } },
    { T, nullptr, { "@wf", "img-metrics-audit", "@bin" } },
    { T, nullptr, { "@wf", "metrics-debug", "@bin" } },
    { T, "Running M17a DWARF types, stack homes, and Mach-O dSYM checks", { "@wf", "m17a", "@bin" } },
    { T, "Running DWARF 5 compiler-generated local metadata checks", { "@wf", "dwarf-artificial", "@bin" } },
    { T, "Running DWARF 5 fixed-array drop counter checks", { "@wf", "dwarf-owned-arrays", "@bin" } },
    { T, "Running M17b DWARF live register and split slice checks", { "@wf", "m17b", "@bin" } },
    { T, "Running M17c optimized multi-TU tool debugger checks", { "@wf", "m17c", "@bin" } },
    { T, "Running M17c standalone lexical and SIMD stack location regressions", { "@wf", "m17c-scope", "@bin" } },
    { T, nullptr, { "@wf", "m17c-simd-stack", "@bin" } },
    { T, "Running M18a sc_pack differential, bounds, and DWARF checks", { "@wf", "pack-parity", "@bin" } },
    { T, nullptr, { "@wf", "pack-debug", "@bin" } },
    { T, "Running M18b scalar narrowing, guarded bounds, and wraparound regressions", { "@wf", "pack-bounds", "@bin" } },
    { T, "Running M18c byte-window and trap-order regressions", { "@wf", "pack-windows", "@bin" } },

    { F, "Checking that the fuzz harness fails without its corpus", { "@wf", "missing-corpus", "@t/fuzz_m3" } },
    { F, "Running Fil-C compiler fuzz harness (per-target front end and native encoding; SC_FUZZ_ITERS defaults to 2000)",
      { "@t/fuzz_m3" } },
    { F, "Comparing generated programs with the runtime oracle on Fil-C and native",
      { "@t/runtime_fuzz", "@bin" } },
    { F, "Comparing generated control-flow cases on Fil-C, optimized native and native with retained checks",
      { "@t/runtime_fuzz", "@bin", "--control-flow" } },
    { F, "Comparing generated cross-file arena borrows with the lifetime model",
      { "@t/runtime_fuzz", "@bin", "--lifetime" } },
};
#undef T
#undef P
#undef F
#undef S
static constexpr size_t PLAN_COUNT = sizeof PLAN / sizeof PLAN[0];

typedef struct SuiteName {
    const char *name;
    uint8_t bit;
} SuiteName;

static const SuiteName SUITES[] = {
    { "test", SUITE_TEST }, { "pre-tag", SUITE_PRE_TAG }, { "fuzz", SUITE_FUZZ }, { "safety", SUITE_SAFETY },
};

/* Extra arguments a workflow step passes after the compiler, with "@targets"
 * counted as the at-least-one coverage target it expands to. */
static int step_extra(const PlanStep *step) {
    int count = 0;
    for (size_t i = 3; step->argv[i] != nullptr; ++i) ++count;
    return count;
}

/* Every registered mode is reached by a suite unless marked manual; every
 * workflow step names a registered mode with arguments it accepts. */
static bool plan_consistent(void) {
    bool ok = true;
    for (size_t i = 0; i < PLAN_COUNT; ++i) {
        const PlanStep *step = &PLAN[i];
        if (step->suites == 0) {
            fprintf(stderr, "FAIL [suite check] step %zu is in no suite\n", i);
            ok = false;
        }
        if (strcmp(step->argv[0], "@wf") != 0) continue;
        const Workflow *workflow = find_workflow(step->argv[1]);
        int extra = step_extra(step);
        if (workflow == nullptr || workflow->manual || extra < workflow->min_extra || extra > workflow->max_extra) {
            fprintf(stderr, "FAIL [suite check] step %zu runs unregistered, manual or misused mode %s\n", i,
                    step->argv[1]);
            ok = false;
        }
    }
    for (size_t w = 0; w < WORKFLOW_COUNT; ++w) {
        bool reached = WORKFLOWS[w].manual;
        for (size_t i = 0; !reached && i < PLAN_COUNT; ++i)
            reached = strcmp(PLAN[i].argv[0], "@wf") == 0 && strcmp(PLAN[i].argv[1], WORKFLOWS[w].name) == 0;
        if (!reached) {
            fprintf(stderr, "FAIL [suite check] mode %s is in no suite and not marked manual\n", WORKFLOWS[w].name);
            ok = false;
        }
        for (size_t v = 0; v < w; ++v) {
            if (strcmp(WORKFLOWS[v].name, WORKFLOWS[w].name) == 0) {
                fprintf(stderr, "FAIL [suite check] mode %s is registered twice\n", WORKFLOWS[w].name);
                ok = false;
            }
        }
    }
    return ok;
}

typedef struct SuiteContext {
    const char *self, *compiler, *test_dir, *coverage_dir;
    int target_count;
    char **targets;
} SuiteContext;

/* Returns true when the step's stdout is discarded. */
static bool expand_step(const SuiteContext *ctx, const PlanStep *step, Args *args, Path paths[12]) {
    bool quiet = false;
    args->count = 0;
    args->items[0] = nullptr;
    for (size_t i = 0; step->argv[i] != nullptr; ++i) {
        const char *arg = step->argv[i];
        if (strcmp(arg, "@quiet") == 0) quiet = true;
        else if (strcmp(arg, "@wf") == 0) add_arg(args, ctx->self);
        else if (strcmp(arg, "@bin") == 0) add_arg(args, ctx->compiler);
        else if (strcmp(arg, "@cov") == 0) add_arg(args, ctx->coverage_dir);
        else if (strcmp(arg, "@targets") == 0)
            for (int t = 0; t < ctx->target_count; ++t) add_arg(args, ctx->targets[t]);
        else if (strncmp(arg, "@t/", 3) == 0) {
            path_format(paths[i], "%s/%s", ctx->test_dir, arg + 3);
            add_arg(args, paths[i]);
        } else add_arg(args, arg);
    }
    return quiet;
}

static void list_suite(uint8_t bit) {
    for (size_t i = 0; i < PLAN_COUNT; ++i) {
        if ((PLAN[i].suites & bit) == 0) continue;
        if (PLAN[i].banner != nullptr) printf("==> %s\n", PLAN[i].banner);
        printf("   ");
        for (size_t a = 0; PLAN[i].argv[a] != nullptr; ++a) printf(" %s", PLAN[i].argv[a]);
        putchar('\n');
    }
}

/* filcc_workflows suite check
 * filcc_workflows suite list NAME
 * filcc_workflows suite NAME COMPILER TEST_DIR COVERAGE_DIR TARGET... */
int run_suite(const char *self, int argc, char **argv) {
    if (argc < 1) {
        fputs("usage: filcc_workflows suite check | list NAME | NAME COMPILER TEST_DIR COVERAGE_DIR TARGET...\n",
              stderr);
        return 2;
    }
    if (!plan_consistent()) return 1;
    if (strcmp(argv[0], "check") == 0 && argc == 1) {
        printf("PASS [suite check] %zu modes, %zu steps\n", WORKFLOW_COUNT, PLAN_COUNT);
        return 0;
    }
    bool list = strcmp(argv[0], "list") == 0;
    const char *name = list ? (argc == 2 ? argv[1] : "") : argv[0];
    uint8_t bit = 0;
    for (size_t s = 0; s < sizeof SUITES / sizeof SUITES[0]; ++s)
        if (strcmp(SUITES[s].name, name) == 0) bit = SUITES[s].bit;
    if (bit == 0) {
        fprintf(stderr, "FAIL [suite] unknown suite '%s'\n", name);
        return 2;
    }
    if (list) {
        list_suite(bit);
        return 0;
    }
    if (argc < 5) {
        fputs("FAIL [suite] needs COMPILER TEST_DIR COVERAGE_DIR and at least one coverage target\n", stderr);
        return 2;
    }
    unsigned unsupported=0, failures=0;
    const SuiteContext ctx = { .self = self, .compiler = argv[1], .test_dir = argv[2], .coverage_dir = argv[3],
                               .target_count = argc - 4, .targets = argv + 4 };
    for (size_t i = 0; i < PLAN_COUNT; ++i) {
        const PlanStep *step = &PLAN[i];
        if ((step->suites & bit) == 0) continue;
        Args args;
        Path paths[12];
        bool quiet = expand_step(&ctx, step, &args, paths);
        if (step->banner != nullptr) printf("==> %s\n", step->banner);
        for (size_t a = 0; a < args.count; ++a) printf(a == 0 ? "%s" : " %s", args.items[a]);
        putchar('\n');
        int sink = quiet ? open("/dev/null", O_WRONLY) : -1;
        REQUIRE(!quiet || sink >= 0);
        int status = run_command_inherit(args.items, sink);
        if (sink >= 0) REQUIRE(close(sink) == 0);
        if (status==2 && (!strcmp(step->argv[0],"@t/run_m5b_bitfield_tests") ||
             (!strcmp(step->argv[0],"@wf") && (!strncmp(step->argv[1],"macho-",6)||!strcmp(step->argv[1],"native-coverage"))))) { ++unsupported;continue; }
        if (status != 0) {
            fprintf(stderr, "FAIL [suite %s] step %zu exited with status %d\n", name, i, status);
            if (strcmp(step->argv[0], "@wf") != 0 || status < 0 || status == 126 || status == 127) {
                print_replay_command(args.items);
            }
            if(bit==SUITE_SAFETY||bit==SUITE_FUZZ)return 1;
            ++failures;
        }
    }
    if(unsupported||failures){fprintf(stderr,"INCOMPLETE %s failures %u unsupported %u\n",name,failures,unsupported);return failures?1:2;}
    printf("PASS [suite %s]\n", name);
    return 0;
}
