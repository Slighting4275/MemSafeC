#define _POSIX_C_SOURCE 200809L

#include "backend/lir.h"
#include "driver/frontend.h"
#include "core.h"
#include "refinement.h"
#include "test_process.h"

#include <inttypes.h>
#include <stdlib.h>

static const char SOURCE[] =
    "unsigned probe(void) { unsigned cells[3] = {7u, 9u, 11u}; return cells[1u + 1u]; }\n";

static bool word_type(const ScType *type) {
    return type != nullptr && type->kind == SC_TY_PRIM && type->prim == SC_PRIM_U32;
}

static uint32_t word_literal(const ScExpr *expr) {
    REQUIRE(expr->kind == SC_EXPR_INT && word_type(expr->ty) && expr->int_lit.val <= UINT32_MAX);
    return (uint32_t)expr->int_lit.val;
}

static void check_lowering(ScFrontend *fe, const ScTargetInfo *target, bool retain) {
    ScLirProgram lir = { .retain_bounds_checks = retain };
    REQUIRE(sc_lir_lower(&fe->arena, &fe->intern, &fe->diag, target, &fe->sema, &fe->tu, &lir));
    REQUIRE(lir.func_count == 1);
    const ScLirFunc *fn = &lir.funcs[0];
    size_t traps = 0;
    for (size_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].inst_count; ++i) {
            traps += fn->blocks[b].insts[i].op == LIR_TRAP;
        }
    }
    REQUIRE(traps == (retain ? 1u : 0u));
    sc_lir_destroy(&lir);
}

static RefProof produce(ScFrontend *fe) {
    REQUIRE(fe->tu.decl_count == 1 && fe->tu.decls[0]->kind == SC_DECL_FUNC);
    const ScDecl *fn = fe->tu.decls[0];
    REQUIRE(fn->func.param_count == 0 && word_type(fn->func.resolved_ret_type));
    const ScStmt *block = fn->func.body;
    REQUIRE(block->kind == SC_STMT_BLOCK && block->block.count == 2);
    const ScStmt *decl = block->block.stmts[0], *ret = block->block.stmts[1];
    REQUIRE(decl->kind == SC_STMT_VAR && ret->kind == SC_STMT_RETURN);
    const ScExpr *read = ret->ret.expr;
    REQUIRE(read->kind == SC_EXPR_INDEX && read->index.bounds_elided && word_type(read->ty));
    const ScExpr *array = read->index.base, *sum = read->index.index;
    REQUIRE(array->kind == SC_EXPR_IDENT && array->ident == decl->var.name &&
            array->ty->kind == SC_TY_ARRAY && array->ty->array.len == CORE_CELL_COUNT);
    REQUIRE(decl->var.init->kind == SC_EXPR_INIT_LIST && decl->var.init->init_list.count == CORE_CELL_COUNT);
    for (size_t i = 0; i < CORE_CELL_COUNT; ++i) {
        REQUIRE(decl->var.init->init_list.items[i].destination == i);
        (void)word_literal(decl->var.init->init_list.items[i].value);
    }
    REQUIRE(sum->kind == SC_EXPR_BINARY && sum->binary.op == SC_TOK_PLUS && word_type(sum->ty));
    const uint32_t a = word_literal(sum->binary.lhs), b = word_literal(sum->binary.rhs);
    const uint32_t folded = (uint32_t)((uint64_t)a + b);
    return (RefProof){
        .terms = {
            { { .op = LITERAL, .literal = a }, false },
            { { .op = LITERAL, .literal = b }, false },
            { { .op = ADD, .first = 0, .second = 1 }, false },
            { { .op = READ, .first = 2 }, false },
            { { .op = LITERAL, .literal = folded }, false },
            { { .op = READ, .first = 4 }, false },
            { { .op = READ, .first = 4 }, true },
        },
        .ranges = {
            { LITERAL, { a, a } }, { LITERAL, { b, b } }, { ADD, { folded, folded } },
            { READ, { 0, UINT32_MAX } }, { LITERAL, { folded, folded } },
        },
        .steps = {
            { .rule = REF_FOLD, .left = 2, .right = 4 },
            { .rule = REF_CONGRUENCE, .left = 3, .right = 5, .first = 0 },
            { .rule = REF_BOUNDS, .left = 5, .right = 6 },
            { .rule = REF_TRANSITIVITY, .left = 3, .right = 6, .first = 1, .second = 2 },
        },
        .term_count = 7, .step_count = 4, .source = 3, .target = 6, .input = { 0, UINT32_MAX },
    };
}

static void write_certificate(const char *path, const RefProof *p) {
    FILE *out = fopen(path, "w");
    REQUIRE(out != nullptr);
    fprintf(out, "1 %zu %zu %zu %zu %" PRIu32 " %" PRIu32 "\n",
            p->term_count, p->step_count, p->source, p->target, p->input.low, p->input.high);
    for (size_t i = 0; i < p->term_count; ++i) {
        const RefTerm term = p->terms[i];
        const Symbol s = term.symbol;
        const Interval range = p->ranges[i].claim;
        fprintf(out, "%u %" PRIu32 " %zu %zu %zu %u %" PRIu32 " %" PRIu32 "\n",
                (unsigned)s.op, s.literal, s.first, s.second, s.third, (unsigned)term.unchecked, range.low, range.high);
    }
    for (size_t i = 0; i < p->step_count; ++i) {
        const RefStep s = p->steps[i];
        fprintf(out, "%u %zu %zu %zu %zu %zu\n", (unsigned)s.rule, s.left, s.right, s.first, s.second, s.third);
    }
    REQUIRE(!ferror(out) && fclose(out) == 0);
}

static void run_checker(const char *checker, const char *path, int expected) {
    Result result = run_command_timeout((const char *const[]){ checker, path, nullptr }, 10);
    if (result.status != expected) fprintf(stderr, "%s%s", result.out.data, result.err.data);
    REQUIRE(result.status == expected);
    if (expected == 0) REQUIRE(fputs(result.out.data, stdout) >= 0);
    free_result(result);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu", &target));
    const ScFrontendSource source = { .path = "refinement.sc", .text = SOURCE, .length = sizeof SOURCE - 1 };
    const ScFrontendOptions options = { .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr };
    ScFrontend fe;
    sc_frontend_init(&fe, &options);
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    const RefProof original = produce(&fe);
    check_lowering(&fe, &target, true);
    check_lowering(&fe, &target, false);
    sc_frontend_destroy(&fe);

    char dir[] = "build/refinement.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    char path[128];
    snprintf(path, sizeof path, "%s/accepted", dir);
    write_certificate(path, &original);
    run_checker(argv[1], path, 0);

    snprintf(path, sizeof path, "%s/rejected", dir);
    RefProof changed = original;
    changed.terms[4].symbol.literal = 3;
    write_certificate(path, &changed);
    run_checker(argv[1], path, 1);
    changed = original;
    changed.ranges[4].claim.high = UINT32_MAX;
    write_certificate(path, &changed);
    run_checker(argv[1], path, 1);
    changed = original;
    changed.steps[3].second = 3;
    write_certificate(path, &changed);
    run_checker(argv[1], path, 1);
    changed = original;
    changed.terms[3].unchecked = true;
    write_certificate(path, &changed);
    run_checker(argv[1], path, 1);
    changed = original;
    changed.source = 2;
    write_certificate(path, &changed);
    run_checker(argv[1], path, 1);

    write_certificate(path, &original);
    FILE *extra = fopen(path, "a");
    REQUIRE(extra != nullptr && fputs("0\n", extra) >= 0 && fclose(extra) == 0);
    run_checker(argv[1], path, 2);

    /* Eliminating the unselected division by zero must preserve laziness.
     * The condition and add's identity literal are independent nodes. */
    const RefProof lazy = {
        .terms = {
            { { .op = INPUT }, false },
            { { .op = LITERAL, .literal = 0 }, false },
            { { .op = DIVIDE, .first = 0, .second = 1 }, false },
            { { .op = LITERAL, .literal = 12 }, false },
            { { .op = LITERAL, .literal = 0 }, false },
            { { .op = IF_ZERO, .first = 4, .second = 3, .third = 2 }, false },
            { { .op = ADD, .first = 5, .second = 1 }, false },
        },
        .steps = {
            { .rule = REF_ADD_ZERO, .left = 6, .right = 5 },
            { .rule = REF_SELECT, .left = 5, .right = 3 },
            { .rule = REF_TRANSITIVITY, .left = 6, .right = 3, .first = 0, .second = 1 },
            { .rule = REF_SYMMETRY, .left = 3, .right = 6, .first = 2 },
            { .rule = REF_SYMMETRY, .left = 6, .right = 3, .first = 3 },
            { .rule = REF_SAME, .left = 3, .right = 3 },
            { .rule = REF_TRANSITIVITY, .left = 6, .right = 3, .first = 4, .second = 5 },
        },
        .term_count = 7, .step_count = 7, .source = 6, .target = 3, .input = { 0, UINT32_MAX },
    };
    snprintf(path, sizeof path, "%s/lazy", dir);
    write_certificate(path, &lazy);
    run_checker(argv[1], path, 0);
    changed = lazy;
    changed.terms[4].symbol.literal = 1;
    snprintf(path, sizeof path, "%s/rejected-branch", dir);
    write_certificate(path, &changed);
    run_checker(argv[1], path, 1);
    printf("PASS production AST/LIR observation, two checked certificates, seven rejected mutations in %s\n", dir);
}
