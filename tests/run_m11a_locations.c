#include "backend/native.h"
#include "driver/frontend.h"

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
    const ScFrontendSource source = { .path = "tests/m11a/unwind.sc" };
    const ScFrontendOptions frontend = { .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr };
    ScFrontend fe;
    sc_frontend_init(&fe, &frontend);
    bool parsed = sc_frontend_run(&fe, SC_STAGE_ANALYZED) == SC_STAGE_ANALYZED;
    char err[256];
    const ScNativeOptions options = {};
    ScNativeImage image = {};
    bool ok = parsed &&
              sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema, &fe.tu, &options, &image, err, sizeof err) == SC_NATIVE_OK;
    const ScCodeObj object = image.obj;

    if (ok) {
        for (size_t i = 0; i < object.func_count; ++i) {
            const ScFuncSpan *fn = &object.funcs[i];
            printf("function %s %x %x", sc_intern_str(&fe.intern, fn->name), fn->start_off, fn->end_off);
            print_span(&fe.sources, fn->source);
            putchar('\n');
        }
        for (size_t i = 0; i < object.location_count; ++i) {
            const ScCodeLocation *loc = &object.locations[i];
            printf("location %x %x", loc->start_off, loc->end_off);
            print_span(&fe.sources, loc->source.span);
            for (const ScInlineSite *site = loc->source.inline_site; site != nullptr; site = site->parent) {
                printf(" %s", sc_intern_str(&fe.intern, site->callee));
                print_span(&fe.sources, site->call_site);
            }
            putchar('\n');
        }
    }

    sc_native_image_destroy(&image);
    sc_frontend_destroy(&fe);
    return ok ? 0 : 1;
}
