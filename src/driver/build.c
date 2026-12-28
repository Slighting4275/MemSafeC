#include "driver/build.h"

#include "driver/output.h"

#include <stdlib.h>
#include <string.h>

ScBuildOptions sc_build_options(const ScDriverOptions *options) {
    return (ScBuildOptions){
        .backend = options->backend,
        .c_compiler = options->c_compiler,
        .trap_overflow = options->trap_overflow,
        .debug_info = options->debug_info,
        .fp_reassociate = options->fp_reassociate,
        .retain_bounds_checks = options->retain_bounds_checks,
        .output_path = options->output_path != nullptr ? options->output_path : "build/a.out",
    };
}

bool sc_build_native_ok(ScDiagEngine *diag, ScNativeStatus status, const char *reason) {
    const ScSpan nowhere = sc_span_make(SC_FILE_NONE, 0, 0);
    switch (status) {
        case SC_NATIVE_OK: return true;
        case SC_NATIVE_LOWERING_FAILED: break;
        case SC_NATIVE_ENCODING_FAILED:
            sc_diag_error(diag, "SC0802", nowhere, "native machine-code encoder failed");
            break;
        case SC_NATIVE_FOREIGN_OBJECT_FAILED: sc_diag_error(diag, "SC0804", nowhere, reason); break;
        case SC_NATIVE_RESOLUTION_FAILED: sc_diag_error(diag, "SC0805", nowhere, reason); break;
    }
    return false;
}

static bool build_native(ScFrontend *fe, const ScBuildOptions *o) {
    const ScNativeOptions native = {
        .trap_overflow = o->trap_overflow,
        .debug_info = o->debug_info,
        .fp_reassociate = o->fp_reassociate,
        .retain_bounds_checks = o->retain_bounds_checks,
    };
    ScNativeImage image = {};
    char reason[512] = {};
    ScNativeStatus status = sc_native_compile(&fe->arena, &fe->intern, &fe->diag, &fe->sema, &fe->tu, &native, &image,
                                              reason, sizeof reason);
    bool ok = sc_build_native_ok(&fe->diag, status, reason);
    if (ok && !sc_native_write_executable(&image, fe->options.target, &fe->intern, &fe->sources, o->debug_info,
                                          o->output_path)) {
        sc_diag_error(&fe->diag, "SC0803", sc_span_make(SC_FILE_NONE, 0, 0),
                      "native cross-linker failed to write executable");
        ok = false;
    }
    sc_native_image_destroy(&image);
    return ok;
}

bool sc_build_program(ScFrontend *fe, const ScBuildOptions *o) {
    if (o->backend == SC_BACKEND_NATIVE) return build_native(fe, o);
    bool filc = o->backend == SC_BACKEND_FILCC;
    const char *strict = getenv("SC_BACKEND_WERROR");
    const ScCBackendOptions c = {
        .compiler = filc ? "/opt/fil/bin/filcc" : o->c_compiler,
        .filc = filc,
        .warnings_as_errors = strict != nullptr && strcmp(strict, "1") == 0,
        .trap_overflow = o->trap_overflow,
        .debug_info = o->debug_info,
        .output_path = o->output_path,
        .bridges = o->bridges,
    };
    return sc_cbackend_build(fe, &c);
}

bool sc_build_c_source(ScFrontend *fe, const char *path, bool trap_overflow) {
    FILE *out = sc_output_open(&fe->diag, path);
    if (out == nullptr) return false;
    const ScEmitOptions emit = { .trap_overflow = trap_overflow };
    return sc_output_close(&fe->diag, out, sc_emit_c23(&fe->intern, &fe->sema, &fe->tu, &emit, out));
}
