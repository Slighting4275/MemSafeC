#define _POSIX_C_SOURCE 200809L

#include "backend/lir.h"
#include "backend/native.h"
#include "driver/frontend.h"
#include "core.h"
#include "evidence.h"
#include "refinement.h"
#include "test_process.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

static const char SOURCE[] =
    "unsigned probe(void) { unsigned cells[3] = {7u, 9u, 11u}; return cells[1u + 1u]; }\n"
    "int main(void) { return (int)probe(); }\n";

static bool word_type(const ScType *type) {
    return type != nullptr && type->kind == SC_TY_PRIM && type->prim == SC_PRIM_U32;
}

static uint32_t word_literal(const ScExpr *expr) {
    REQUIRE(expr->kind == SC_EXPR_INT && word_type(expr->ty) && expr->int_lit.val <= UINT32_MAX);
    return (uint32_t)expr->int_lit.val;
}

static FILE *open_artifact(const char *dir, const char *name) {
    char path[EVIDENCE_PATH_CAPACITY];
    REQUIRE(evidence_path(path, sizeof path, dir, name));
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr);
    return file;
}

static void bytes_artifact(const char *dir, const char *name, const void *data, size_t size) {
    FILE *file = open_artifact(dir, name);
    REQUIRE(fwrite(data, 1, size, file) == size && fclose(file) == 0);
}

static void record_lir(const char *dir, const char *name, const ScLirProgram *lir) {
    FILE *file = open_artifact(dir, name);
    for (size_t f = 0; f < lir->func_count; ++f) {
        const ScLirFunc *fn = &lir->funcs[f];
        fprintf(file, "function %zu\n", f);
        for (size_t b = 0; b < fn->block_count; ++b) {
            const ScLirBlock *block = &fn->blocks[b];
            fprintf(file, "block %u\n", block->id);
            for (size_t i = 0; i < block->inst_count; ++i) {
                const ScLirInst *ins = &block->insts[i];
                fprintf(file, "%s dst=%u a=%u b=%u imm=%" PRId64 " width=%u dead=%u\n",
                        sc_lir_op_name(ins->op), ins->dst, ins->a, ins->b, ins->imm,
                        (unsigned)ins->size_bytes, (unsigned)ins->is_dead);
            }
            fprintf(file, "term %u cond=%u goto=%u else=%u ret=%u\n", (unsigned)block->term.kind,
                    block->term.cond, block->term.target, block->term.false_target, block->term.ret_val);
        }
    }
    REQUIRE(!ferror(file) && fclose(file) == 0);
}

static void record_mir(const char *dir, const ScMirProgram *mir) {
    FILE *file = open_artifact(dir, "mir.txt");
    for (size_t f = 0; f < mir->func_count; ++f) {
        const ScMirFunc *fn = &mir->funcs[f];
        fprintf(file, "function %zu locals %u\n", f, fn->local_count);
        for (size_t b = 0; b < fn->block_count; ++b) {
            const ScMirBlock *block = &fn->blocks[b];
            fprintf(file, "block %u\n", block->id);
            for (size_t i = 0; i < block->stmt_count; ++i) {
                const ScMirStmt *stmt = &block->stmts[i];
                fprintf(file, "stmt %u dst=%u src=%u\n", (unsigned)stmt->kind, stmt->dst.local, stmt->src.local);
            }
            fprintf(file, "term %u goto=%u else=%u cond=%u\n", (unsigned)block->term.kind,
                    block->term.target, block->term.false_target, block->term.cond_local);
        }
    }
    REQUIRE(!ferror(file) && fclose(file) == 0);
}

static void check_lowering(ScFrontend *fe, const ScTargetInfo *target, const char *dir, bool retain) {
    ScLirProgram lir = { .retain_bounds_checks = retain };
    REQUIRE(sc_lir_lower(&fe->arena, &fe->intern, &fe->diag, target, &fe->sema, &fe->tu, &lir));
    REQUIRE(lir.func_count == 2);
    const ScLirFunc *fn = &lir.funcs[0];
    size_t traps = 0;
    for (size_t b = 0; b < fn->block_count; ++b) {
        for (size_t i = 0; i < fn->blocks[b].inst_count; ++i) {
            traps += fn->blocks[b].insts[i].op == LIR_TRAP;
        }
    }
    REQUIRE(traps == (retain ? 1u : 0u));
    if (!retain) record_lir(dir, "lowered-lir.txt", &lir);
    sc_lir_destroy(&lir);
}

static RefProof produce(ScFrontend *fe, const char *dir) {
    REQUIRE(fe->tu.decl_count == 2 && fe->tu.decls[0]->kind == SC_DECL_FUNC);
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
    FILE *ast = open_artifact(dir, "typed-ast.txt");
    fprintf(ast, "probe() -> Word\ncells[%u] = ", CORE_CELL_COUNT);
    for (size_t i = 0; i < CORE_CELL_COUNT; ++i) {
        REQUIRE(decl->var.init->init_list.items[i].destination == i);
        fprintf(ast, "%s%" PRIu32, i == 0 ? "" : " ", word_literal(decl->var.init->init_list.items[i].value));
    }
    REQUIRE(sum->kind == SC_EXPR_BINARY && sum->binary.op == SC_TOK_PLUS && word_type(sum->ty));
    const uint32_t a = word_literal(sum->binary.lhs), b = word_literal(sum->binary.rhs);
    fprintf(ast, "\nread(add(%" PRIu32 ", %" PRIu32 ")) bounds_elided=1\n", a, b);
    REQUIRE(!ferror(ast) && fclose(ast) == 0);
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
    REQUIRE(argc == 3);
    char dir[] = "build/refinement.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    bytes_artifact(dir, "source.sc", SOURCE, sizeof SOURCE - 1);
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu", &target));
    const ScFrontendSource source = { .path = "refinement.sc", .text = SOURCE, .length = sizeof SOURCE - 1 };
    const ScFrontendOptions options = { .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr };
    ScFrontend fe;
    sc_frontend_init(&fe, &options);
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    const RefProof original = produce(&fe, dir);
    record_mir(dir, &fe.mir);
    check_lowering(&fe, &target, dir, true);
    check_lowering(&fe, &target, dir, false);
    ScNativeImage image;
    char diagnostic[512];
    const ScNativeOptions native_options = {};
    const ScNativeStatus status = sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema, &fe.tu,
                                                    &native_options, &image, diagnostic, sizeof diagnostic);
    if (status != SC_NATIVE_OK) fputs(diagnostic, stderr);
    REQUIRE(status == SC_NATIVE_OK);
    record_lir(dir, "optimized-lir.txt", &image.lir);
    bytes_artifact(dir, "native-code.bin", image.obj.code, image.obj.code_len);
    char executable[128], source_path[128], cli_path[128];
    REQUIRE(evidence_path(executable, sizeof executable, dir, "native-image"));
    REQUIRE(evidence_path(source_path, sizeof source_path, dir, "source.sc"));
    REQUIRE(evidence_path(cli_path, sizeof cli_path, dir, "driver-image"));
    REQUIRE(sc_native_write_executable(&image, &target, &fe.intern, &fe.sources, false, executable));
    sc_native_image_destroy(&image);
    sc_frontend_destroy(&fe);
    Result built = run_command_timeout((const char *const[]){
        argv[2], "build", "--backend=native", "--no-review", "-o", cli_path, source_path, nullptr,
    }, 25);
    if (built.status != 0) fprintf(stderr, "%s%s", built.out.data, built.err.data);
    REQUIRE(built.status == 0 && evidence_same_file(executable, cli_path));
    free_result(built);
    Result ran = run_command_timeout((const char *const[]){ executable, nullptr }, 10);
    REQUIRE(ran.status == 11 && ran.out.size == 0 && ran.err.size == 0);
    free_result(ran);

    Blob version = command_output((const char *const[]){ argv[2], "--version", nullptr });
    bytes_artifact(dir, "compiler-version.txt", version.data, version.size);
    free(version.data);
    char path[128];
    snprintf(path, sizeof path, "%s/accepted", dir);
    write_certificate(path, &original);
    run_checker(argv[1], path, 0);
    REQUIRE(evidence_seal(dir, argv[2], argv[0]));
    Result bound = run_command_timeout((const char *const[]){ argv[1], "--bundle", dir, argv[2], argv[0], nullptr }, 10);
    REQUIRE(bound.status == 0);
    free_result(bound);
    bound = run_command_timeout((const char *const[]){ argv[1], "--bundle", dir, argv[0], argv[0], nullptr }, 10);
    REQUIRE(bound.status == 1);
    free_result(bound);
    char typed[128], saved[128];
    REQUIRE(evidence_path(typed, sizeof typed, dir, "typed-ast.txt"));
    REQUIRE(evidence_path(saved, sizeof saved, dir, "typed-ast.saved"));
    REQUIRE(rename(typed, saved) == 0);
    bytes_artifact(dir, "typed-ast.txt", "different\n", sizeof "different\n" - 1);
    bound = run_command_timeout((const char *const[]){ argv[1], "--bundle", dir, argv[2], argv[0], nullptr }, 10);
    REQUIRE(bound.status == 1);
    free_result(bound);
    REQUIRE(rename(saved, typed) == 0 && evidence_verify(dir, argv[2], argv[0]));

    char source_subject[128];
    REQUIRE(evidence_path(source_subject, sizeof source_subject, dir, "source.sc"));
    REQUIRE(rename(source_subject, saved) == 0);
    static const char changed_source[] =
        "unsigned probe(void) { unsigned cells[3] = {7u, 9u, 19u}; return cells[1u + 1u]; }\n"
        "int main(void) { return (int)probe(); }\n";
    bytes_artifact(dir, "source.sc", changed_source, sizeof changed_source - 1);
    REQUIRE(evidence_seal(dir, argv[2], argv[0]));
    bound = run_command_timeout((const char *const[]){ argv[1], "--bundle", dir, argv[2], argv[0], nullptr }, 10);
    REQUIRE(bound.status == 1 && strstr(bound.err.data, "LIR witness rejected") != nullptr);
    free_result(bound);
    REQUIRE(rename(saved, source_subject) == 0);

    static const char one_past_read[] =
        "CONST dst=120 a=4294967295 b=4294967295 imm=12 width=0 dead=0\n"
        "ADD dst=121 a=0 b=120 imm=0 width=0 dead=0\n"
        "LOAD dst=122 a=121 b=4294967295 imm=0 width=4 dead=0\n";
    const char *const witnesses[] = { "lowered-lir.txt", "optimized-lir.txt" };
    for (size_t i = 0; i < sizeof witnesses / sizeof witnesses[0]; ++i) {
        char lir_path[128];
        REQUIRE(evidence_path(lir_path, sizeof lir_path, dir, witnesses[i]));
        REQUIRE(rename(lir_path, saved) == 0);
        FILE *valid_lir = fopen(saved, "r");
        FILE *bad_lir = open_artifact(dir, witnesses[i]);
        REQUIRE(valid_lir != nullptr);
        char line[180];
        bool added = false;
        while (fgets(line, sizeof line, valid_lir) != nullptr) {
            if (!added && strncmp(line, "term ", 5) == 0) {
                REQUIRE(fputs(one_past_read, bad_lir) >= 0);
                added = true;
            }
            REQUIRE(fputs(line, bad_lir) >= 0);
        }
        REQUIRE(added && !ferror(valid_lir) && fclose(valid_lir) == 0 && fclose(bad_lir) == 0);
        REQUIRE(evidence_seal(dir, argv[2], argv[0]));
        bound = run_command_timeout((const char *const[]){ argv[1], "--bundle", dir, argv[2], argv[0], nullptr }, 10);
        REQUIRE(bound.status == 1 && strstr(bound.err.data, "LIR witness rejected") != nullptr);
        free_result(bound);
        REQUIRE(rename(saved, lir_path) == 0);
    }
    REQUIRE(evidence_seal(dir, argv[2], argv[0]));
    puts("PASS source and both LIR witnesses; different compiler, altered AST, resealed source and one-past loads rejected");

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
