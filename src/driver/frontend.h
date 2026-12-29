#ifndef SC_DRIVER_FRONTEND_H
#define SC_DRIVER_FRONTEND_H

/*
 * The front end: sources to a checked whole program.
 *
 * Runs preprocessing, parsing, the merge of every source into one translation
 * unit, type checking, value-range analysis, the thread checks, MIR lowering
 * and the MIR safety checks (moves, borrows, flow), in that order. Every
 * caller that compiles a program goes through here, so the order lives in one
 * place.
 *
 * Value-range analysis annotates the AST (bounds_elided) that both backends
 * read, so a program handed to sc_emit_c23 or sc_native_compile must have
 * reached at least SC_STAGE_ANALYZED.
 *
 * Diagnostics go to options->diagnostics. The type checker keeps pointers into
 * the ScFrontend, so it must not be copied or moved after sc_frontend_init.
 */

#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "common/span.h"
#include "common/target.h"
#include "front/ast.h"
#include "front/token.h"
#include "mir/mir.h"
#include "sema/typeck.h"

#include <stdint.h>
#include <stdio.h>

typedef enum ScFrontendStage : uint8_t {
    SC_STAGE_NONE,     /* Nothing done, or a source failed to load, preprocess or parse. */
    SC_STAGE_PARSED,   /* Every source parsed and merged into one translation unit. */
    SC_STAGE_TYPED,    /* Type checked; sema is filled in. */
    SC_STAGE_ANALYZED, /* Value ranges annotated and thread checks passed: either backend may lower it. */
    SC_STAGE_CHECKED,  /* MIR lowered and the move, borrow and flow checks passed with no errors. */
} ScFrontendStage;

/* A source to compile: text, or the file at path when text is null.
 * Optional per-TU include directories are searched before global -I roots. */
typedef struct ScFrontendSource {
    const char *path;
    const char *text;
    size_t length;
    const char *const *include_dirs;
    size_t include_dir_count;
    /* Driver-internal (package-scoped, never CLI-settable): exact C symbol names
     * from [filc_c].exported_symbols that this TU's package may bind via [[sc::filc_extern]]. */
    const char *const *filc_extern_symbols;
    size_t filc_extern_symbol_count;
} ScFrontendSource;

typedef struct ScFrontendOptions {
    const ScFrontendSource *sources;
    size_t source_count;
    const char *const *include_dirs;
    size_t include_dir_count;
    const ScTargetInfo *target; /* Must outlive the ScFrontend. */
    FILE *diagnostics;
    bool werror;
    bool emit_library; /* Public functions must justify their outlives relationships. */
    const char *library_root_dir; /* Optional root for canonical library module IDs. */
    bool split_library; /* Without an explicit root, use unique resolved basenames. */
    uint32_t recursion_limit; /* 0: SC_DEFAULT_RECURSION_LIMIT. */
} ScFrontendOptions;

typedef struct ScFrontend {
    ScArena arena;
    ScInterner intern;
    ScSourceManager sources;
    ScDiagEngine diag;
    ScTranslationUnit tu;
    ScSemaContext sema;
    ScMirProgram mir;
    ScFrontendStage stage; /* The furthest stage reached. */
    bool failed;           /* A stage failed; later runs do nothing. */
    ScFrontendOptions options;
    ScTokenVec tokens;
} ScFrontend;

void sc_frontend_init(ScFrontend *fe, const ScFrontendOptions *options);

/* Advances to `until`, stopping at the first stage that fails, and returns the
 * furthest stage reached. Call again with a later stage to continue. */
ScFrontendStage sc_frontend_run(ScFrontend *fe, ScFrontendStage until);

/* Runs every stage, then rejects what is well typed but has no lowering in
 * either backend. True if the program can be compiled. */
[[nodiscard]] bool sc_frontend_complete(ScFrontend *fe);

void sc_frontend_destroy(ScFrontend *fe);

#endif /* SC_DRIVER_FRONTEND_H */
