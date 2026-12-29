#include "driver/library.h"

#include "codegen/emit_c23.h"
#include "driver/output.h"

#include <ctype.h>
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

/* Resolve against source declarations only. In particular, a prototype's
 * resolved signature may say has_body because of a different declaration. */
static ScSymId export_definition(const ScFrontend *fe, const char *name, size_t length) {
    ScSymId found = SC_SYM_NONE;
    for (size_t i = 0; i < fe->tu.decl_count; ++i) {
        const ScDecl *d = fe->tu.decls[i];
        if (d->kind != SC_DECL_FUNC || sc_intern_len(&fe->intern, d->name) != length ||
            memcmp(sc_intern_str(&fe->intern, d->name), name, length) != 0) continue;
        const ScType *ft = d->func.resolved_signature;
        if (d->func.is_static || d->func.is_filc_extern || ft->func.is_foreign || ft->func.is_filc_extern)
            return SC_SYM_NONE;
        if (d->func.body == nullptr) continue;
        if (found != SC_SYM_NONE || !ft->func.has_body) return SC_SYM_NONE;
        found = d->name;
    }
    return found;
}

static bool export_identifier(const char *text, size_t length) {
    if (!length || isdigit((unsigned char)text[0])) return false;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] != '_' && !isalnum((unsigned char)text[i])) return false;
    }
    return true;
}

static bool read_exports(ScFrontend *fe, const char *path, bool *selected) {
    ScFileId id = sc_srcmgr_load_file(&fe->sources, path);
    const ScSourceFile *file = sc_srcmgr_get(&fe->sources, id);
    if (!file || !file->len) {
        sc_report_error(fe->diag.out, "SC0016", "unreadable or empty library export file '%s'", path);
        return false;
    }
    for (size_t start = 0, line = 1; start < file->len; ++line) {
        size_t end = start;
        while (end < file->len && file->content[end] != '\n') ++end;
        size_t length = end - start;
        if (end < file->len && length && file->content[end - 1] == '\r') --length;
        const char *name = file->content + start;
        if (!export_identifier(name, length)) {
            sc_report_error(fe->diag.out, "SC0016", "%s:%zu: expected one function identifier", path, line);
            return false;
        }
        ScSymId symbol = export_definition(fe, name, length);
        if (symbol == SC_SYM_NONE || selected[symbol]) {
            sc_report_error(fe->diag.out, "SC0016", "%s:%zu: %s", path, line,
                            symbol == SC_SYM_NONE ? "expected a unique non-static checked function definition"
                                                  : "duplicate library export");
            return false;
        }
        selected[symbol] = true;
        start = end + 1;
    }
    ScSymId hidden = sc_library_private_type(&fe->sema, &fe->tu, selected);
    if (hidden != SC_SYM_NONE) {
        sc_report_error(fe->diag.out, "SC0016", "exported signature exposes private type '%s'",
                        sc_intern_str(&fe->intern, hidden));
        return false;
    }
    return true;
}

bool sc_library_emit(ScFrontend *fe, const ScDriverOptions *options) {
    if (fe->stage != SC_STAGE_CHECKED || fe->failed || !fe->mir.is_library) {
        sc_diag_error(&fe->diag, "SC0016", sc_span_make(SC_FILE_NONE, 0, 0), "library emission requires a checked library");
        return false;
    }
    if (reject_main(fe)) return false;
    bool *selected = nullptr;
    if (options->library_exports_path) {
        selected = sc_arena_alloc_array(&fe->arena, bool, (size_t)fe->intern.count + 1);
        if (!read_exports(fe, options->library_exports_path, selected)) return false;
    }

    FILE *out = sc_output_open(&fe->diag, options->output_path);
    if (out == nullptr) return false;
    const ScEmitOptions emit = { .trap_overflow = options->trap_overflow, .library = true };
    if (!sc_output_close(&fe->diag, out, sc_emit_c23(&fe->intern, &fe->sema, &fe->tu, &emit, out))) return false;

    if (options->library_header_path == nullptr) return true;
    out = sc_output_open(&fe->diag, options->library_header_path);
    if (out == nullptr) return false;
    char *guard = header_guard(options->library_header_path);
    bool written = sc_emit_library_header(&fe->intern, &fe->sema, &fe->tu, selected, guard, out);
    free(guard);
    return sc_output_close(&fe->diag, out, written);
}
