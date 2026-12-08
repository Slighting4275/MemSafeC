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
} Expected;

typedef struct Fixture {
    const char *path;
    const Expected *cases;
    size_t count;
} Fixture;

static const Expected m9a_cases[] = {
    { "widening", 4, 8, false, false, true, false },
    { "unsigned_widening", 4, 8, true, false, false, false },
    { "signed_sum", 4, 4, false, false, true, false },
    { "ulong_sum", 8, 8, true, false, false, false },
    { "inplace", 4, 4, true, true, false, false },
    { .name = "possible_overlap" },
    { .name = "escaped_accumulator" },
    { .name = "unproven", .scalar_trap = true },
    { .name = "strided" },
    { .name = "divide", .scalar_trap = true },
    { .name = "narrow_product", .traps_on_overflow = true },
    { .name = "call_in_body" },
    { .name = "volatile_input" },
};

static const Expected edge_cases[] = {
    { "sum_widen_i32", 4, 8, false, false, true, false },
    { "sum_widen_u32", 4, 8, true, false, false, false },
    { "sum_i32", 4, 4, false, false, true, false },
    { "sum_u32", 4, 4, true, false, false, false },
    { "sum_i64", 8, 8, false, false, true, false },
    { "sum_u64", 8, 8, true, false, false, false },
    { "update_i32", 4, 4, false, true, true, false },
    { "update_u32", 4, 4, true, true, false, false },
    { "update_i64", 8, 8, false, true, true, false },
    { "update_u64", 8, 8, true, true, false, false },
    { .name = "dependent_overlap" },
};

static const Expected trap_cases[] = {
    { "overflow_i32", 4, 4, false, false, true, false },
    { "overflow_i64", 8, 8, false, false, true, false },
    { "overflow_widen", 4, 8, false, false, true, false },
    { "overflow_update", 4, 4, false, true, true, false },
    { "unsigned_control", 8, 8, true, false, false, false },
    { .name = "unproven_bounds", .scalar_trap = true },
};

static bool expects_vectors(const Expected *expected, bool trap_overflow) {
    return expected->load_bytes != 0 && !(trap_overflow && expected->traps_on_overflow);
}

static size_t count_ops(const ScLirBlock *block, ScLirOp op) {
    size_t count = 0;
    for (size_t i = 0; i < block->inst_count; ++i) count += block->insts[i].op == op;
    return count;
}

static bool inspect_cfg(const ScLirFunc *fn, const ScLirBlock *body, const Expected *expected) {
    if (body->term.kind != LIR_TERM_JNZ || body->term.target != body->id ||
        count_ops(body, LIR_UCMP_LT) != 1) return false;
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
        if (setup->term.kind != LIR_TERM_JMP || setup->term.target != body->id) continue;
        for (size_t i = 0; i < guard->inst_count; ++i) {
            const ScLirInst *ins = &guard->insts[i];
            if (ins->dst != guard->term.cond || ins->op != LIR_AND) continue;
            for (size_t k = 0; k < i; ++k) {
                const ScLirInst *mask = &guard->insts[k];
                if (mask->dst == ins->b && mask->op == LIR_CONST &&
                    mask->imm == -(16 / expected->load_bytes)) return true;
            }
        }
    }
    return false;
}

static bool inspect_case(const ScLirFunc *fn, const Expected *expected, bool trap_overflow) {
    bool should_vectorize = expects_vectors(expected, trap_overflow);
    if (fn->has_vectors != should_vectorize) return false;

    size_t loads = 0, stores = 0, traps = 0, overflow = 0;
    const ScLirBlock *body = nullptr;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            traps += ins->op == LIR_TRAP;
            overflow += ins->trap_ovf;
            if (ins->vector_lanes == 0) continue;
            if (!should_vectorize || ins->vector_lanes != 16 / expected->load_bytes ||
                ins->lane_bytes != expected->lane_bytes) return false;
            if (ins->op == LIR_VLOAD) {
                if (ins->size_bytes != expected->load_bytes || ins->is_unsigned != expected->unsigned_load) return false;
                loads++;
                body = block;
            }
            stores += ins->op == LIR_VSTORE;
        }
    }

    if (trap_overflow && expected->traps_on_overflow) return overflow != 0;
    if (!should_vectorize) return (traps != 0) == expected->scalar_trap;
    return loads == 1 && stores == expected->store && traps == 0 && inspect_cfg(fn, body, expected);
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
        if (fn == nullptr || !inspect_case(fn, expected, trap_overflow)) {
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
    if (argc != 2 || strcmp(argv[1], "--m9c") != 0) return 2;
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
