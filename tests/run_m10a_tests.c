#include "backend/lir.h"
#include "check/check.h"
#include "front/lex.h"
#include "front/parse.h"
#include "front/pp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct CallCase {
    const char *caller;
    const char *callee;
    bool retained;
} CallCase;

static const CallCase internal_cases[] = {
    { "loop_leaf", "leaf", false },
    { "loop_near_leaf", "near_leaf", false },
    { "near_leaf", "leaf", false },
    { "proof_caller", "proven", false },
    { "volatile_caller", "volatile_load", true },
    { "volatile_local", "leaf", true },
    { "recursive", "recursive", true },
    { "first", "second", true },
    { "second", "first", true },
    { "retained", "recursive", true },
    { "retained", "first", true },
    { "retained", "large", true },
    { "abi_caller", "stack_args", false },
    { "abi_caller", "float_return", false },
    { "abi_caller", "write_value", false },
    { "abi_caller", "aggregate_return", true },
    { "ordered_caller", "mark", false },
    { "ordered_caller", "ordered", false },
};

static const CallCase external_cases[] = {
    { "unresolved_caller", "external_dependency", true },
    { "unresolved_wrapper", "unresolved_caller", true },
};

static const ScLirFunc *find_function(ScInterner *intern, const ScLirProgram *program, const char *name) {
    for (size_t i = 0; i < program->func_count; ++i) {
        const ScLirFunc *fn = &program->funcs[i];
        if (strcmp(sc_intern_str(intern, fn->name), name) == 0) return fn;
    }
    return nullptr;
}

static bool has_call(ScInterner *intern, const ScLirFunc *fn, const char *callee) {
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (!ins->is_dead && ins->op == LIR_CALL && strcmp(sc_intern_str(intern, ins->callee), callee) == 0) {
                return true;
            }
        }
    }
    return false;
}

static size_t count_op(const ScLirFunc *fn, ScLirOp op) {
    size_t count = 0;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            count += !ins->is_dead && ins->op == op;
        }
    }
    return count;
}

static bool verify_calls(ScInterner *intern, const ScLirProgram *program, const CallCase *cases,
                         size_t count, bool optimized, const ScTargetInfo *target) {
    for (size_t i = 0; i < count; ++i) {
        const CallCase *test = &cases[i];
        const ScLirFunc *fn = find_function(intern, program, test->caller);
        bool expected = !optimized || test->retained;
        if (fn == nullptr || has_call(intern, fn, test->callee) != expected) {
            fprintf(stderr, "FAIL [M10a] %s -> %s on %s (optimized=%d, expected call=%d)\n",
                    test->caller, test->callee, target->triple, optimized, expected);
            return false;
        }
    }
    return true;
}

static bool run_fixture(const ScTargetInfo *target, bool external, bool trap_overflow) {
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
    ScLirProgram program = { .trap_overflow = trap_overflow };
    const char *path = external ? "tests/m10a/external.sc" : "tests/m10a/inlining.sc";
    const CallCase *cases = external ? external_cases : internal_cases;
    size_t count = external ? sizeof external_cases / sizeof *external_cases :
                              sizeof internal_cases / sizeof *internal_cases;
    ScFileId file = sc_srcmgr_load_file(&sources, path);
    bool ok = file != SC_FILE_NONE && sc_preprocess_file(&arena, &sources, &intern, &diag, file, nullptr, &tokens) &&
              sc_parse(&arena, &intern, &diag, &tokens, &tu) &&
              sc_typecheck(&arena, &intern, &diag, target, &tu, &sema) && sc_run_vrp(&sema, &tu) &&
              sc_lir_lower(&arena, &intern, &diag, target, &sema, &tu, &program) &&
              verify_calls(&intern, &program, cases, count, false, target);
    if (ok) {
        sc_lir_optimize(&arena, &program, target);
        ok = verify_calls(&intern, &program, cases, count, true, target);
    }
    if (ok && !external) {
        const ScLirFunc *proof = find_function(&intern, &program, "proof_caller");
        const ScLirFunc *ordered = find_function(&intern, &program, "ordered_caller");
        ok = count_op(proof, LIR_TRAP) == 0 && count_op(ordered, LIR_TRAP) >= 2 &&
             count_op(ordered, LIR_SYSCALL_WRITE) == 5;
        if (!ok) fprintf(stderr, "FAIL [M10a] VRP or effects on %s (trap-overflow=%d)\n", target->triple, trap_overflow);
    }

    sc_lir_destroy(&program);
    sc_tokvec_destroy(&tokens);
    free(sema.structs);
    free(sema.enums);
    sc_srcmgr_destroy(&sources);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    return ok;
}

int main(void) {
    static const char *const triples[] = { "x86_64-linux-gnu", "aarch64-linux-gnu", "x86_64-windows-msvc" };
    for (size_t i = 0; i < sizeof triples / sizeof *triples; ++i) {
        ScTargetInfo target = {};
        if (!sc_target_parse(triples[i], &target) || !run_fixture(&target, false, false) ||
            !run_fixture(&target, false, true) || !run_fixture(&target, true, false)) return 1;
        printf("PASS [M10a] %s inlining legality, ABI cases, VRP and side effects\n", triples[i]);
    }
    return 0;
}
