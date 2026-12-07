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

static const Expected cases[] = {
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
    bool should_vectorize = expected->load_bytes != 0 && !(trap_overflow && expected->traps_on_overflow);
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

static bool inspect_program(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                            const ScSemaContext *sema, const ScTranslationUnit *tu, bool trap_overflow) {
    ScLirProgram program = { .trap_overflow = trap_overflow };
    bool ok = sc_lir_lower(arena, intern, diag, sema->target, sema, tu, &program);
    for (size_t i = 0; ok && i < sizeof cases / sizeof cases[0]; ++i) {
        const Expected *expected = &cases[i];
        bool matched = false;
        for (size_t f = 0; f < program.func_count; ++f) {
            const ScLirFunc *fn = &program.funcs[f];
            if (strcmp(sc_intern_str(intern, fn->name), expected->name) != 0) continue;
            matched = inspect_case(fn, expected, trap_overflow);
            break;
        }
        if (!matched) {
            fprintf(stderr, "FAIL [M9a] unexpected LIR for %s (trap-overflow=%d)\n", expected->name, trap_overflow);
            ok = false;
        }
    }
    sc_lir_destroy(&program);
    return ok;
}

int main(void) {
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
    ScTargetInfo target = sc_target_default();

    ScFileId file = sc_srcmgr_load_file(&sources, "tests/m9a/vector_loops.sc");
    bool ok = file != SC_FILE_NONE && sc_preprocess_file(&arena, &sources, &intern, &diag, file, nullptr, &tokens) &&
              sc_parse(&arena, &intern, &diag, &tokens, &tu) &&
              sc_typecheck(&arena, &intern, &diag, &target, &tu, &sema) && sc_run_vrp(&sema, &tu) &&
              inspect_program(&arena, &intern, &diag, &sema, &tu, false) &&
              inspect_program(&arena, &intern, &diag, &sema, &tu, true);

    sc_tokvec_destroy(&tokens);
    free(sema.structs);
    free(sema.enums);
    sc_srcmgr_destroy(&sources);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    if (!ok) return 1;
    printf("PASS [M9a] %zu functions checked with and without --trap-overflow\n", sizeof cases / sizeof cases[0]);
    return 0;
}
