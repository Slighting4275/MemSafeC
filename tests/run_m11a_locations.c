#include "backend/enc.h"
#include "check/check.h"
#include "front/parse.h"
#include "front/pp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_span(const ScSourceManager *sources, ScSpan span) {
    const ScSourceFile *file = sc_srcmgr_get(sources, span.file_id);
    ScLineCol lc = sc_srcmgr_line_col(sources, span);
    const char *path = file == nullptr ? "-" : file->path;
    const char *slash = strrchr(path, '/');
    printf(" %s:%u:%u", slash == nullptr ? path : slash + 1, lc.line, lc.col);
}

int main(int argc, char **argv) {
    ScTargetInfo target = {};
    if (argc != 2 || !sc_target_parse(argv[1], &target)) return 1;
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
    ScLirProgram program = {};
    ScCodeObj object = {};

    ScFileId file = sc_srcmgr_load_file(&sources, "tests/m11a/unwind.sc");
    bool ok = file != SC_FILE_NONE &&
              sc_preprocess_file(&arena, &sources, &intern, &diag, file, nullptr, &tokens) &&
              sc_parse(&arena, &intern, &diag, &tokens, &tu) &&
              sc_typecheck(&arena, &intern, &diag, &target, &tu, &sema) && sc_run_vrp(&sema, &tu) &&
              sc_lir_lower(&arena, &intern, &diag, &target, &sema, &tu, &program);
    if (ok) {
        sc_lir_optimize(&arena, &program, &target);
        sc_lir_regalloc(&arena, &target, &program);
        ok = target.arch == SC_ARCH_AARCH64 ? sc_encode_aarch64(&intern, &target, &program, &object)
                                           : sc_encode_x86_64(&intern, &target, &program, &object);
    }

    if (ok) {
        for (size_t i = 0; i < object.func_count; ++i) {
            const ScFuncSpan *fn = &object.funcs[i];
            printf("function %s %x %x", sc_intern_str(&intern, fn->name), fn->start_off, fn->end_off);
            print_span(&sources, fn->source);
            putchar('\n');
        }
        for (size_t i = 0; i < object.location_count; ++i) {
            const ScCodeLocation *loc = &object.locations[i];
            printf("location %x %x", loc->start_off, loc->end_off);
            print_span(&sources, loc->source.span);
            for (const ScInlineSite *site = loc->source.inline_site; site != nullptr; site = site->parent) {
                printf(" %s", sc_intern_str(&intern, site->callee));
                print_span(&sources, site->call_site);
            }
            putchar('\n');
        }
    }

    sc_codeobj_destroy(&object);
    sc_lir_destroy(&program);
    sc_tokvec_destroy(&tokens);
    free(sema.structs);
    free(sema.enums);
    sc_srcmgr_destroy(&sources);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    return ok ? 0 : 1;
}
