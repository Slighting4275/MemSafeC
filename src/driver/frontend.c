#define _XOPEN_SOURCE 700
#include "driver/frontend.h"

#include "check/check.h"
#include "front/lex.h"
#include "front/parse.h"
#include "front/pp.h"
#include "mir/lower.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

void sc_frontend_init(ScFrontend *fe, const ScFrontendOptions *options) {
    *fe = (ScFrontend){ .options = *options };
    sc_arena_init(&fe->arena, 64 * 1024);
    sc_intern_init(&fe->intern, &fe->arena, 256);
    sc_srcmgr_init(&fe->sources);
    sc_diag_init(&fe->diag, &fe->sources, options->diagnostics);
    fe->diag.warnings_as_errors = options->werror;
    fe->diag.recursion_limit = options->recursion_limit != 0 ? options->recursion_limit : SC_DEFAULT_RECURSION_LIMIT;
    sc_tokvec_init(&fe->tokens);
}

static bool frontend_parse_source(ScFrontend *fe, const ScFrontendSource *source, const ScPpOptions *pp,
                                  ScTranslationUnit *out) {
    ScFileId file = source->text != nullptr
        ? sc_srcmgr_add_buffer(&fe->sources, source->path, source->text, source->length)
        : sc_srcmgr_load_file(&fe->sources, source->path);
    if (file == SC_FILE_NONE) {
        sc_diag_error(&fe->diag, "SC0005", sc_span_make(SC_FILE_NONE, 0, 0), "failed to open input source file");
        return false;
    }
    fe->tokens.len = 0;
    return sc_preprocess_file(&fe->arena, &fe->sources, &fe->intern, &fe->diag, file, pp, &fe->tokens) &&
           sc_parse(&fe->arena, &fe->intern, &fe->diag, &fe->tokens, out);
}

typedef struct LibraryInput {
    ScFrontendSource source;
    const char *id;
} LibraryInput;

static int compare_inputs(const void *a, const void *b) {
    const LibraryInput *left = a, *right = b;
    return strcmp(left->id, right->id);
}

static char *slash_path(ScArena *arena, const char *path) {
    char *copy = sc_arena_strdup(arena, path);
    for (char *p = copy; *p; ++p) if (*p == '\\') *p = '/';
    return copy;
}

static bool within_root(const char *root, const char *path) {
    size_t n = strlen(root);
    return strncmp(root, path, n) == 0 && (n == 1 || path[n] == '/' || path[n] == '\0');
}

/* Resolve each prefix so neither ".." nor a symlink can leave the root
 * and re-enter it. Retain the input spelling for quoted include lookup. */
static const char *module_id(ScArena *arena, const char *root, char *path) {
    char *resolved = realpath(*path == '/' ? "/" : ".", nullptr);
    if (resolved == nullptr) return nullptr;
    bool inside = within_root(root, resolved);
    free(resolved);
    for (char *p = path; *p;) {
        p += strspn(p, "/");
        if (!*p) break;
        p += strcspn(p, "/");
        if (!*p) break;
        *p = '\0';
        resolved = realpath(path, nullptr);
        *p = '/';
        if (resolved == nullptr) return nullptr;
        bool was_inside = inside;
        inside = within_root(root, resolved);
        free(resolved);
        if (was_inside && !inside) return nullptr;
    }
    resolved = realpath(path, nullptr);
    if (resolved == nullptr) return nullptr;
    const char *id = nullptr;
    struct stat st;
    if (within_root(root, resolved) && stat(resolved, &st) == 0 && S_ISREG(st.st_mode)) {
        id = sc_arena_strdup(arena, resolved + strlen(root) + (strcmp(root, "/") != 0));
    }
    free(resolved);
    return id;
}

static bool order_library_inputs(ScFrontend *fe, const char **ids) {
    ScFrontendOptions *o = &fe->options;
    ScSpan none = sc_span_make(SC_FILE_NONE, 0, 0);
    char *root = realpath(o->library_root_dir ? slash_path(&fe->arena, o->library_root_dir) : "/", nullptr);
    struct stat st;
    if (!root || stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) {
        free(root);
        sc_diag_error(&fe->diag, "SC0016", none, "--lib-root must name an existing directory");
        return false;
    }
    LibraryInput *inputs = sc_arena_alloc_array(&fe->arena, LibraryInput, o->source_count);
    for (size_t i = 0; i < o->source_count; ++i) {
        char *path = slash_path(&fe->arena, o->sources[i].path);
        inputs[i].source = o->sources[i];
        inputs[i].source.path = path;
        inputs[i].id = module_id(&fe->arena, root, path);
        if (inputs[i].id && !o->library_root_dir) {
            const char *slash = strrchr(inputs[i].id, '/');
            if (slash) inputs[i].id = slash + 1;
        }
        if (!inputs[i].id) {
            free(root);
            sc_report_error(fe->diag.out, "SC0016", "expected a source within --lib-root: %s", path);
            return false;
        }
    }
    free(root);
    qsort(inputs, o->source_count, sizeof *inputs, compare_inputs);
    ScFrontendSource *sources = sc_arena_alloc_array(&fe->arena, ScFrontendSource, o->source_count);
    for (size_t i = 0; i < o->source_count; ++i) {
        ids[i] = inputs[i].id;
        if (i && strcmp(ids[i - 1], ids[i]) == 0) {
            sc_report_error(fe->diag.out, "SC0016", "duplicate library module: %s", ids[i]);
            return false;
        }
        sources[i] = inputs[i].source;
    }
    o->sources = sources;
    return true;
}

/* Each source is its own preprocessing unit; their declarations form one
 * whole-program translation unit in source order (Q19), with each top-level
 * declaration tagged by its originating tu_id. */
static bool frontend_parse(ScFrontend *fe) {
    const ScFrontendOptions *o = &fe->options;
    const char **ids = nullptr;
    if (o->emit_library && (o->library_root_dir || o->split_library) && o->source_count > 0) {
        ids = sc_arena_alloc_array(&fe->arena, const char *, o->source_count);
        if (!order_library_inputs(fe, ids)) return false;
    }
    ScTranslationUnit *units = calloc(o->source_count != 0 ? o->source_count : 1, sizeof *units);
    if (units == nullptr) abort();
    size_t total = 0;
    bool ok = true;
    bool *identifiers = nullptr;
    size_t capacity = 0;
    for (size_t i = 0; ok && i < o->source_count; ++i) {
        const ScPpOptions pp = {
            .include_dirs = o->include_dirs,
            .include_dir_count = o->include_dir_count,
            .tu_include_dirs = o->sources[i].include_dirs,
            .tu_include_dir_count = o->sources[i].include_dir_count,
            .target = o->target,
        };
        ok = frontend_parse_source(fe, &o->sources[i], &pp, &units[i]);
        if (ok && ids) {
            /* Include locals and macro expansions, but not string literals
             * that happen to contain a generated name. */
            if (capacity <= fe->intern.count) {
                size_t next = (size_t)fe->intern.entry_cap + 1;
                bool *grown = sc_arena_alloc_array(&fe->arena, bool, next);
                if (capacity) memcpy(grown, identifiers, capacity * sizeof *grown);
                identifiers = grown;
                capacity = next;
            }
            for (size_t j = 0; j < fe->tokens.len; ++j) {
                const ScToken *token = &fe->tokens.data[j];
                if (token->kind == SC_TOK_IDENT) identifiers[token->sym] = true;
            }
        }
        if (units[i].decl_count > SIZE_MAX - total) abort();
        total += units[i].decl_count;
    }
    if (ok) {
        bool has_filc_extern = false;
        for (size_t i = 0; i < o->source_count; ++i) {
            if (o->sources[i].filc_extern_symbol_count > 0) {
                has_filc_extern = true;
                break;
            }
        }
        ScTuFilcExtern *tu_filc_externs = nullptr;
        if (has_filc_extern && o->source_count > 0) {
            tu_filc_externs = sc_arena_alloc_array(&fe->arena, ScTuFilcExtern, o->source_count);
            for (size_t i = 0; i < o->source_count; ++i) {
                tu_filc_externs[i] = (ScTuFilcExtern){
                    .symbols = o->sources[i].filc_extern_symbols,
                    .count = o->sources[i].filc_extern_symbol_count,
                };
            }
        }
        fe->tu = (ScTranslationUnit){
            .decl_count = total,
            .decls = total > 0 ? sc_arena_alloc_array(&fe->arena, ScDecl *, total) : nullptr,
            .tu_count = (uint32_t)o->source_count,
            .tu_filc_externs = tu_filc_externs,
            .module_ids = ids,
            .source_identifiers = identifiers,
            .source_identifier_capacity = capacity,
        };
        size_t at = 0;
        for (size_t i = 0; i < o->source_count; ++i) {
            for (size_t j = 0; j < units[i].decl_count; ++j) {
                units[i].decls[j]->tu_id = (uint32_t)i;
            }
            if (units[i].decl_count > 0) memcpy(fe->tu.decls + at, units[i].decls, units[i].decl_count * sizeof(ScDecl *));
            at += units[i].decl_count;
        }
    }
    free(units);
    return ok;
}

static bool pass_typecheck(ScFrontend *fe) {
    return sc_typecheck(&fe->arena, &fe->intern, &fe->diag, fe->options.target, &fe->tu, &fe->sema);
}

static bool pass_ranges(ScFrontend *fe) { return sc_run_vrp(&fe->sema, &fe->tu); }

static bool pass_threads(ScFrontend *fe) { return sc_check_threads(&fe->diag, &fe->sema, &fe->tu); }

static bool pass_mir(ScFrontend *fe) {
    fe->mir.is_library = fe->options.emit_library;
    return sc_lower_to_mir(&fe->arena, &fe->intern, &fe->diag, &fe->sema, &fe->tu, &fe->mir);
}

static bool pass_locks(ScFrontend *fe) { return sc_check_locks(&fe->diag, &fe->mir); }

static bool pass_moves(ScFrontend *fe) { return sc_check_moves(&fe->diag, &fe->mir); }

static bool pass_borrows(ScFrontend *fe) { return sc_check_borrows(&fe->arena, &fe->diag, &fe->mir); }

static bool pass_flow(ScFrontend *fe) { return sc_check_flow(&fe->diag, &fe->mir); }

static bool pass_no_errors(ScFrontend *fe) { return !sc_diag_has_errors(&fe->diag); }

/* Every front-end pass, in order. A stage is reached when all of its passes
 * succeed. Within a stage every pass runs, so each reports its diagnostics,
 * unless a failed pass is marked required: later passes in the stage need its
 * output. */
typedef struct FrontendPass {
    ScFrontendStage stage;
    const char *name;
    bool (*run)(ScFrontend *fe);
    bool required;
} FrontendPass;

static const FrontendPass PASSES[] = {
    { SC_STAGE_PARSED, "preprocess, parse and merge", frontend_parse, true },
    { SC_STAGE_TYPED, "type check", pass_typecheck, true },
    /* Also annotates bounds_elided on the AST, which both backends read. */
    { SC_STAGE_ANALYZED, "value ranges", pass_ranges, false },
    { SC_STAGE_ANALYZED, "threads", pass_threads, false },
    { SC_STAGE_CHECKED, "MIR lowering", pass_mir, true },
    { SC_STAGE_CHECKED, "locks", pass_locks, false },
    { SC_STAGE_CHECKED, "moves", pass_moves, false },
    { SC_STAGE_CHECKED, "borrows and regions", pass_borrows, false },
    { SC_STAGE_CHECKED, "flow", pass_flow, false },
    { SC_STAGE_CHECKED, "no errors reported", pass_no_errors, false },
};

static bool frontend_step(ScFrontend *fe, ScFrontendStage next) {
    bool ok = true;
    for (size_t i = 0; i < sizeof PASSES / sizeof PASSES[0]; ++i) {
        const FrontendPass *pass = &PASSES[i];
        if (pass->stage != next) continue;
        bool passed = pass->run(fe);
        ok = ok && passed;
        if (!passed && pass->required) break;
    }
    return ok;
}

ScFrontendStage sc_frontend_run(ScFrontend *fe, ScFrontendStage until) {
    while (!fe->failed && fe->stage < until) {
        ScFrontendStage next = (ScFrontendStage)(fe->stage + 1);
        if (!frontend_step(fe, next)) {
            fe->failed = true;
            break;
        }
        fe->stage = next;
    }
    return fe->stage;
}

bool sc_frontend_complete(ScFrontend *fe) {
    if (sc_frontend_run(fe, SC_STAGE_CHECKED) != SC_STAGE_CHECKED) return false;
    if (fe->sema.static_slice == nullptr) return true;
    sc_diag_error(&fe->diag, "SC0214", fe->sema.static_slice->span,
                  "a slice with static storage cannot have an initializer; return it from a function");
    fe->failed = true;
    return false;
}

void sc_frontend_destroy(ScFrontend *fe) {
    sc_mir_program_destroy(&fe->mir);
    sc_sema_destroy(&fe->sema);
    sc_tokvec_destroy(&fe->tokens);
    sc_srcmgr_destroy(&fe->sources);
    sc_intern_destroy(&fe->intern);
    sc_arena_destroy(&fe->arena);
}
