#include "driver/library.h"

#include "codegen/emit_c23.h"

#include <stdlib.h>
#include <string.h>

/* SC_LIB_ and the header's file name, with every other character an underscore. */
static char *header_guard(const char *path) {
    static constexpr char prefix[] = "SC_LIB_";
    const char *slash = strrchr(path, '/');
    const char *name = slash != nullptr ? slash + 1 : path;
    size_t length = strlen(name);
    char *guard = malloc(sizeof prefix + length);
    if (guard == nullptr) abort();
    memcpy(guard, prefix, sizeof prefix - 1);
    char *out = guard + sizeof prefix - 1;
    for (size_t i = 0; i < length; ++i) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') out[i] = (char)(c - 'a' + 'A');
        else out[i] = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_';
    }
    out[length] = '\0';
    return guard;
}

static bool reject_main(ScFrontend *fe) {
    for (size_t i = 0; i < fe->tu.decl_count; ++i) {
        const ScDecl *d = fe->tu.decls[i];
        if ((d->kind == SC_DECL_FUNC || d->kind == SC_DECL_GLOBAL) &&
            strcmp(sc_intern_str(&fe->intern, d->name), "main") == 0) {
            sc_diag_error(&fe->diag, "SC0016", d->span, "emit-c --lib emits a library unit, which cannot declare main");
            return true;
        }
    }
    return false;
}

/* Closes a stream opened for path; false if any write to it failed. */
static bool finish(ScFrontend *fe, FILE *out, bool written) {
    written &= fflush(out) == 0 && ferror(out) == 0;
    if (out != stdout) written &= fclose(out) == 0;
    if (!written) sc_diag_error(&fe->diag, "SC0006", sc_span_make(SC_FILE_NONE, 0, 0), "failed to write output file");
    return written;
}

static FILE *open_output(ScFrontend *fe, const char *path) {
    if (path == nullptr) return stdout;
    FILE *out = fopen(path, "wb");
    if (out == nullptr) {
        sc_diag_error(&fe->diag, "SC0006", sc_span_make(SC_FILE_NONE, 0, 0), "failed to open output file");
    }
    return out;
}

bool sc_library_emit(ScFrontend *fe, const ScDriverOptions *options) {
    if (reject_main(fe)) return false;

    FILE *out = open_output(fe, options->output_path);
    if (out == nullptr) return false;
    const ScEmitOptions emit = { .trap_overflow = options->trap_overflow, .library = true };
    if (!finish(fe, out, sc_emit_c23(&fe->intern, &fe->sema, &fe->tu, &emit, out))) return false;

    if (options->library_header_path == nullptr) return true;
    out = open_output(fe, options->library_header_path);
    if (out == nullptr) return false;
    char *guard = header_guard(options->library_header_path);
    bool written = sc_emit_library_header(&fe->intern, &fe->sema, &fe->tu, guard, out);
    free(guard);
    return finish(fe, out, written);
}
