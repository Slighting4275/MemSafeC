#include "backend/lir.h"
#include "check/check.h"
#include "front/lex.h"
#include "front/parse.h"
#include "front/pp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Expected {
    const char *name;
    uint8_t load_bytes, lane_bytes;
    bool unsigned_load;
    bool store;
    bool traps_on_overflow;
    bool scalar_trap;
    uint8_t load_count;
    uint8_t guard_reads;
    bool widening_dot;
    uint8_t narrow_load_bytes;
    bool check_fp_ranges;
} Expected;

typedef struct Fixture {
    const char *path;
    const Expected *cases;
    size_t count;
} Fixture;

static const Expected m9a_cases[] = {
    { .name = "widening", .load_bytes = 4, .lane_bytes = 8, .traps_on_overflow = true },
    { .name = "unsigned_widening", .load_bytes = 4, .lane_bytes = 8, .unsigned_load = true },
    { .name = "signed_sum", .load_bytes = 4, .lane_bytes = 4, .traps_on_overflow = true },
    { .name = "ulong_sum", .load_bytes = 8, .lane_bytes = 8, .unsigned_load = true },
    { .name = "inplace", .load_bytes = 4, .lane_bytes = 4, .unsigned_load = true, .store = true },
    { .name = "possible_overlap", .load_bytes = 4, .lane_bytes = 4, .unsigned_load = true, .store = true,
      .guard_reads = 1 },
    { .name = "escaped_accumulator" },
    { .name = "unproven", .scalar_trap = true },
    { .name = "strided" },
    { .name = "divide", .scalar_trap = true },
    { .name = "narrow_product", .traps_on_overflow = true },
    { .name = "call_in_body" },
    { .name = "volatile_input" },
};

static const Expected edge_cases[] = {
    { .name = "sum_widen_i32", .load_bytes = 4, .lane_bytes = 8, .traps_on_overflow = true },
    { .name = "sum_widen_u32", .load_bytes = 4, .lane_bytes = 8, .unsigned_load = true },
    { .name = "sum_i32", .load_bytes = 4, .lane_bytes = 4, .traps_on_overflow = true },
    { .name = "sum_u32", .load_bytes = 4, .lane_bytes = 4, .unsigned_load = true },
    { .name = "sum_i64", .load_bytes = 8, .lane_bytes = 8, .traps_on_overflow = true },
    { .name = "sum_u64", .load_bytes = 8, .lane_bytes = 8, .unsigned_load = true },
    { .name = "update_i32", .load_bytes = 4, .lane_bytes = 4, .store = true, .traps_on_overflow = true },
    { .name = "update_u32", .load_bytes = 4, .lane_bytes = 4, .unsigned_load = true, .store = true },
    { .name = "update_i64", .load_bytes = 8, .lane_bytes = 8, .store = true, .traps_on_overflow = true },
    { .name = "update_u64", .load_bytes = 8, .lane_bytes = 8, .unsigned_load = true, .store = true },
    { .name = "dependent_overlap" },
};

static const Expected trap_cases[] = {
    { .name = "overflow_i32", .load_bytes = 4, .lane_bytes = 4, .traps_on_overflow = true },
    { .name = "overflow_i64", .load_bytes = 8, .lane_bytes = 8, .traps_on_overflow = true },
    { .name = "overflow_widen", .load_bytes = 4, .lane_bytes = 8, .traps_on_overflow = true },
    { .name = "overflow_update", .load_bytes = 4, .lane_bytes = 4, .store = true, .traps_on_overflow = true },
    { .name = "unsigned_control", .load_bytes = 8, .lane_bytes = 8, .unsigned_load = true },
    { .name = "unproven_bounds", .scalar_trap = true },
};

static const Expected multislice_cases[] = {
    { .name = "add_u32", .load_bytes = 4, .lane_bytes = 4, .unsigned_load = true, .store = true,
      .load_count = 2, .guard_reads = 2 },
    { .name = "mul_i32", .load_bytes = 4, .lane_bytes = 4, .store = true, .traps_on_overflow = true,
      .load_count = 2, .guard_reads = 2 },
    { .name = "bits_u32", .load_bytes = 4, .lane_bytes = 4, .unsigned_load = true, .store = true,
      .load_count = 4, .guard_reads = 2 },
    { .name = "sub_i64", .load_bytes = 8, .lane_bytes = 8, .store = true, .traps_on_overflow = true,
      .load_count = 2, .guard_reads = 2 },
    { .name = "mul_u64", .load_bytes = 8, .lane_bytes = 8, .unsigned_load = true, .store = true,
      .load_count = 2, .guard_reads = 2 },
    { .name = "add_mixed_i64", .load_bytes = 8, .lane_bytes = 8, .store = true, .traps_on_overflow = true,
      .load_count = 2, .guard_reads = 2, .narrow_load_bytes = 4 },
    { .name = "dot_i32", .load_bytes = 4, .lane_bytes = 4, .traps_on_overflow = true, .load_count = 2 },
    { .name = "dot_widen_i32", .load_bytes = 4, .lane_bytes = 8, .traps_on_overflow = true,
      .load_count = 2, .widening_dot = true },
    { .name = "dot_widen_u32", .load_bytes = 4, .lane_bytes = 8, .unsigned_load = true,
      .load_count = 2, .widening_dot = true },
    { .name = "dot_unproven", .scalar_trap = true },
};

static const Expected fp_range_cases[] = {
    { .name = "add_f32", .load_bytes = 4, .lane_bytes = 4, .store = true,
      .load_count = 2, .guard_reads = 2, .check_fp_ranges = true },
    { .name = "add_f64", .load_bytes = 8, .lane_bytes = 8, .store = true,
      .load_count = 2, .guard_reads = 2, .check_fp_ranges = true },
};

typedef struct RangeCase {
    const char *name;
    uint64_t len;
    uint64_t bases[3]; /* The reverse slice collection order is b, a, dst. */
    bool enters_vectors;
} RangeCase;

static bool evaluate_range_guard(const ScLirBlock *guard, uint32_t len_vreg,
                                 const RangeCase *test, uint64_t *values, bool *defined) {
    size_t base = 0;
    values[len_vreg] = test->len;
    defined[len_vreg] = true;
    /* Interpret only integer guard arithmetic. LOAD supplies a test integer
     * for each slice base. No test integer is converted to a pointer. */
    for (size_t i = 0; i < guard->inst_count; ++i) {
        const ScLirInst *ins = &guard->insts[i];
        uint64_t value;
        if (ins->op == LIR_CONST) {
            value = (uint64_t)ins->imm;
        } else if (ins->op == LIR_LOAD && ins->size_bytes == 8 && base < 3) {
            value = test->bases[base++];
        } else {
            if (ins->a == SC_VREG_NONE || ins->b == SC_VREG_NONE ||
                !defined[ins->a] || !defined[ins->b]) return false;
            uint64_t a = values[ins->a], b = values[ins->b];
            switch (ins->op) {
                case LIR_SHL: if (b >= 64) return false; value = a << b; break;
                case LIR_ADD: value = a + b; break;
                case LIR_UCMP_LE: value = a <= b; break;
                case LIR_UCMP_GE: value = a >= b; break;
                case LIR_AND: value = a & b; break;
                case LIR_OR: value = a | b; break;
                default: return false;
            }
        }
        if (ins->dst == SC_VREG_NONE) return false;
        values[ins->dst] = value;
        defined[ins->dst] = true;
    }
    return base == 3 && defined[guard->term.cond] &&
           (values[guard->term.cond] != 0) == test->enters_vectors;
}

static bool check_fp_ranges(const ScLirFunc *fn, const ScLirBlock *guard, uint32_t len_vreg, uint8_t width) {
    uint64_t near_end = UINT64_MAX - 4u * width + 1u;
    const RangeCase cases[] = {
        { "disjoint", 17, {0x1000, 0x2000, 0x3000}, true },
        { "touches before", 17, {0x1000, 0x3000 + 17u * width, 0x3000}, true },
        { "touches after", 17, {0x1000, 0x3000 - 17u * width, 0x3000}, true },
        { "read aliases read", 17, {0x1000, 0x1000, 0x3000}, true },
        { "destination aliases first read", 17, {0x1000, 0x3000, 0x3000}, false },
        { "destination aliases second read", 17, {0x3000, 0x1000, 0x3000}, false },
        { "tail-only overlap", 17, {0x1000, 0x3000 - 16u * width, 0x3000}, false },
        { "byte count wraps", UINT64_MAX / width + 9u, {0x1000, 0x2000, 0x3000}, false },
        { "first read endpoint wraps", 17, {0x1000, near_end, 0x3000}, false },
        { "second read endpoint wraps", 17, {near_end, 0x1000, 0x3000}, false },
        { "destination endpoint wraps", 17, {0x1000, 0x2000, near_end}, false },
    };
    uint64_t *values = calloc(fn->vreg_count, sizeof(*values));
    bool *defined = calloc(fn->vreg_count, sizeof(*defined));
    if (values == nullptr || defined == nullptr) abort();
    bool ok = true;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        memset(defined, 0, fn->vreg_count * sizeof(*defined));
        if (!evaluate_range_guard(guard, len_vreg, &cases[i], values, defined)) {
            fprintf(stderr, "FAIL FP range guard (%u-byte lane): %s\n", width, cases[i].name);
            ok = false;
            break;
        }
    }
    free(values);
    free(defined);
    return ok;
}

static bool expects_vectors(const Expected *expected, bool trap_overflow) {
    return expected->load_bytes != 0 && !(trap_overflow && expected->traps_on_overflow);
}

static size_t count_ops(const ScLirBlock *block, ScLirOp op) {
    size_t count = 0;
    for (size_t i = 0; i < block->inst_count; ++i) count += block->insts[i].op == op;
    return count;
}

static bool inspect_cfg(const ScLirFunc *fn, const ScLirBlock *body, const Expected *expected,
                        uint8_t vector_bytes) {
    if (body->term.kind != LIR_TERM_JNZ || body->term.target != body->id ||
        count_ops(body, LIR_UCMP_LT) != 1 || count_ops(body, LIR_TRAP) != 0) return false;
    const ScLirBlock *join = &fn->blocks[body->term.false_target];
    if (join->term.kind != LIR_TERM_JMP || count_ops(join, LIR_VSUM) != !expected->store) return false;
    const ScLirBlock *tail = &fn->blocks[join->term.target];
    if (tail->term.kind != LIR_TERM_JNZ || count_ops(tail, LIR_UCMP_LT) != 1) return false;
    const ScLirBlock *tail_body = &fn->blocks[tail->term.target];
    if (count_ops(tail_body, LIR_LOAD) == 0 || count_ops(tail_body, LIR_VLOAD) != 0 ||
        count_ops(tail_body, LIR_STORE) == 0) return false;

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *guard = &fn->blocks[b];
        if (guard->term.kind != LIR_TERM_JNZ || guard->term.false_target != tail->id) continue;
        const ScLirBlock *setup = &fn->blocks[guard->term.target];
        const ScLirBlock *ranges = setup;
        if (expected->guard_reads != 0) {
            if (guard->simd_tail_plus_one != tail->id + 1 || setup->term.kind != LIR_TERM_JNZ ||
                setup->term.false_target != tail->id || count_ops(setup, LIR_VLOAD) != 0 ||
                count_ops(setup, LIR_UCMP_GE) != 1u + expected->guard_reads ||
                count_ops(setup, LIR_UCMP_LE) != 1u + 2u * expected->guard_reads) continue;
            setup = &fn->blocks[setup->term.target];
        }
        if (setup->term.kind != LIR_TERM_JMP || setup->term.target != body->id) continue;
        for (size_t i = 0; i < guard->inst_count; ++i) {
            const ScLirInst *ins = &guard->insts[i];
            if (ins->dst != guard->term.cond || ins->op != LIR_AND) continue;
            for (size_t k = 0; k < i; ++k) {
                const ScLirInst *mask = &guard->insts[k];
                if (mask->dst == ins->b && mask->op == LIR_CONST &&
                    mask->imm == -(vector_bytes / expected->load_bytes)) {
                    return !expected->check_fp_ranges || check_fp_ranges(fn, ranges, ins->a, expected->lane_bytes);
                }
            }
        }
    }
    return false;
}

static bool inspect_case(const ScLirFunc *fn, const Expected *expected, bool trap_overflow,
                         const ScTargetInfo *target) {
    bool should_vectorize = expects_vectors(expected, trap_overflow);
    if (sc_lir_has(fn, SC_LIR_VECTORS) != should_vectorize) return false;

    size_t loads = 0, narrow_loads = 0, stores = 0, traps = 0, overflow = 0, dots = 0, cleanups = 0;
    uint8_t vector_bytes = sc_lir_vector_bytes(target);
    const ScLirBlock *body = nullptr;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            traps += ins->op == LIR_TRAP;
            overflow += ins->trap_ovf;
            cleanups += ins->op == LIR_VZEROUPPER;
            if (ins->vector_lanes == 0) continue;
            uint8_t lane_bytes = expected->widening_dot && ins->op == LIR_VLOAD ?
                expected->load_bytes : expected->lane_bytes;
            if (!should_vectorize || ins->vector_lanes != vector_bytes / expected->load_bytes ||
                ins->lane_bytes != lane_bytes) return false;
            if (ins->op == LIR_VLOAD) {
                if ((ins->size_bytes != expected->load_bytes && ins->size_bytes != expected->narrow_load_bytes) ||
                    ins->is_unsigned != expected->unsigned_load) return false;
                loads++;
                narrow_loads += ins->size_bytes == expected->narrow_load_bytes;
                body = block;
            }
            stores += ins->op == LIR_VSTORE;
            if (ins->op == LIR_VDOT_ACCUM) {
                if (ins->dst != ins->a || ins->arg_count != 1 || ins->is_unsigned != expected->unsigned_load) return false;
                dots++;
            }
        }
    }

    if (trap_overflow && expected->traps_on_overflow) return overflow != 0;
    if (!should_vectorize) return (traps != 0) == expected->scalar_trap;
    size_t load_count = expected->load_count != 0 ? expected->load_count : 1;
    return loads == load_count && narrow_loads == (expected->narrow_load_bytes != 0) &&
           stores == expected->store && dots == expected->widening_dot && cleanups == target->x86_avx2 &&
           traps == 0 && inspect_cfg(fn, body, expected, vector_bytes);
}

static const ScLirFunc *find_function(ScInterner *intern, const ScLirProgram *program, const char *name) {
    for (size_t f = 0; f < program->func_count; ++f) {
        const ScLirFunc *fn = &program->funcs[f];
        if (strcmp(sc_intern_str(intern, fn->name), name) == 0) return fn;
    }
    return nullptr;
}

static bool has_live_vectors(const ScLirFunc *fn) {
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (!ins->is_dead && ins->vector_lanes != 0) return true;
        }
    }
    return false;
}

static bool inspect_program(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                            const ScSemaContext *sema, const ScTranslationUnit *tu,
                            const Fixture *fixture, bool trap_overflow, bool check_allocation) {
    ScLirProgram program = { .trap_overflow = trap_overflow };
    bool ok = sc_lir_lower(arena, intern, diag, sema->target, sema, tu, &program);
    for (size_t i = 0; ok && i < fixture->count; ++i) {
        const Expected *expected = &fixture->cases[i];
        const ScLirFunc *fn = find_function(intern, &program, expected->name);
        if (fn == nullptr || !inspect_case(fn, expected, trap_overflow, sema->target)) {
            fprintf(stderr, "FAIL %s: unexpected LIR for %s on %s (trap-overflow=%d)\n",
                    fixture->path, expected->name, sema->target->triple, trap_overflow);
            ok = false;
        }
    }
    if (ok && check_allocation) {
        sc_lir_optimize(arena, &program, sema->target);
        sc_lir_regalloc(arena, sema->target, &program);
        for (size_t i = 0; i < fixture->count; ++i) {
            const Expected *expected = &fixture->cases[i];
            const ScLirFunc *fn = find_function(intern, &program, expected->name);
            if (has_live_vectors(fn) != expects_vectors(expected, trap_overflow)) {
                fprintf(stderr, "FAIL %s: unexpected SIMD allocation for %s on %s (trap-overflow=%d)\n",
                        fixture->path, expected->name, sema->target->triple, trap_overflow);
                ok = false;
            }
        }
    }
    sc_lir_destroy(&program);
    return ok;
}

static bool inspect_fixture(const Fixture *fixture, const ScTargetInfo *target, bool check_allocation) {
    ScArena arena = {};
    sc_arena_init(&arena, 16384);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 64);
    ScSourceManager sources = {};
    sc_srcmgr_init(&sources);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &sources, stderr);
    ScTokenVec tokens = {};
    sc_tokvec_init(&tokens);
    ScTranslationUnit tu = {};
    ScSemaContext sema = {};
    ScFileId file = sc_srcmgr_load_file(&sources, fixture->path);
    bool ok = file != SC_FILE_NONE && sc_preprocess_file(&arena, &sources, &intern, &diag, file, nullptr, &tokens) &&
              sc_parse(&arena, &intern, &diag, &tokens, &tu) &&
              sc_typecheck(&arena, &intern, &diag, target, &tu, &sema) && sc_run_vrp(&sema, &tu) &&
              inspect_program(&arena, &intern, &diag, &sema, &tu, fixture, false, check_allocation) &&
              inspect_program(&arena, &intern, &diag, &sema, &tu, fixture, true, check_allocation);

    sc_tokvec_destroy(&tokens);
    free(sema.structs);
    free(sema.enums);
    sc_srcmgr_destroy(&sources);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    return ok;
}

int main(int argc, char **argv) {
    if (argc == 1) {
        ScTargetInfo target = sc_target_default();
        const Fixture fixture = { "tests/m9a/vector_loops.sc", m9a_cases, sizeof m9a_cases / sizeof *m9a_cases };
        if (!inspect_fixture(&fixture, &target, false)) return 1;
        printf("PASS [M9a] %zu functions checked with and without --trap-overflow\n", fixture.count);
        return 0;
    }
    if (argc != 2) return 2;
    if (strcmp(argv[1], "--m13c") == 0) {
        const Fixture fixture = { "tests/m13a/kernels.sc", fp_range_cases, sizeof fp_range_cases / sizeof *fp_range_cases };
        for (size_t i = 0; i < 3; ++i) {
            ScTargetInfo target = {};
            if (!sc_target_parse(i == 2 ? "aarch64-linux-gnu" : "x86_64-linux-gnu", &target)) return 1;
            target.x86_avx2 = i == 1;
            if (!inspect_fixture(&fixture, &target, true)) return 1;
        }
        puts("PASS [M13c] 66 FP range-guard cases across SSE2, AVX2 and NEON, including count and endpoint wrap");
        return 0;
    }
    if (strcmp(argv[1], "--m10c") == 0) {
        const Fixture fixtures[] = {
            { "tests/m9c/vector_edges.sc", edge_cases, sizeof edge_cases / sizeof *edge_cases },
            { "tests/m9c/vector_traps.sc", trap_cases, sizeof trap_cases / sizeof *trap_cases },
            { "tests/m10b/kernels.sc", multislice_cases, sizeof multislice_cases / sizeof *multislice_cases },
        };
        static const char *const triples[] = { "x86_64-linux-gnu", "x86_64-windows-msvc" };
        for (size_t i = 0; i < sizeof triples / sizeof *triples; ++i) {
            ScTargetInfo target = {};
            if (!sc_target_parse(triples[i], &target)) return 1;
            target.x86_avx2 = true;
            size_t count = 0;
            for (size_t j = 0; j < sizeof fixtures / sizeof *fixtures; ++j) {
                if (!inspect_fixture(&fixtures[j], &target, true)) return 1;
                count += fixtures[j].count;
            }
            printf("PASS [M10c] %s: %zu AVX2 eligibility and allocation checks in both overflow modes\n",
                   triples[i], count);
        }
        return 0;
    }
    if (strcmp(argv[1], "--m10b") == 0) {
        const Fixture fixture = { "tests/m10b/kernels.sc", multislice_cases,
                                  sizeof multislice_cases / sizeof *multislice_cases };
        static const char *const triples[] = {
            "x86_64-linux-gnu", "aarch64-linux-gnu", "x86_64-windows-msvc", "aarch64-macos",
        };
        for (size_t i = 0; i < sizeof triples / sizeof *triples; ++i) {
            ScTargetInfo target = {};
            if (!sc_target_parse(triples[i], &target) || !inspect_fixture(&fixture, &target, true)) return 1;
            printf("PASS [M10b] %s: %zu SIMD legality, overlap guard and allocation checks in both overflow modes\n",
                   triples[i], fixture.count);
        }
        return 0;
    }
    if (strcmp(argv[1], "--m9c") != 0) return 2;
    const Fixture edges = { "tests/m9c/vector_edges.sc", edge_cases, sizeof edge_cases / sizeof *edge_cases };
    const Fixture traps = { "tests/m9c/vector_traps.sc", trap_cases, sizeof trap_cases / sizeof *trap_cases };
    static const char *const triples[] = { "x86_64-linux-gnu", "aarch64-linux-gnu", "x86_64-windows-msvc" };
    for (size_t i = 0; i < sizeof triples / sizeof *triples; ++i) {
        ScTargetInfo target = {};
        if (!sc_target_parse(triples[i], &target) || !inspect_fixture(&edges, &target, true) ||
            !inspect_fixture(&traps, &target, true)) return 1;
        printf("PASS [M9c] %s: %zu legality and allocation checks with and without --trap-overflow\n",
               triples[i], edges.count + traps.count);
    }
    return 0;
}
