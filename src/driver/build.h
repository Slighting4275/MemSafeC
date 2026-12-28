#ifndef SC_DRIVER_BUILD_H
#define SC_DRIVER_BUILD_H

/*
 * From a checked program to a file: an executable from either backend, or the
 * C23 that Backend A would compile. `safec23 build` and `safec23 pkg build`
 * both go through here, so a backend option or a failure means the same in
 * each. Every failure is reported through fe's diagnostics: SC0006 for an
 * output file, SC0801 for the C compiler, SC0802 to SC0805 for native code.
 */

#include "backend/native.h"
#include "driver/cbackend.h"
#include "driver/frontend.h"
#include "driver/options.h"

typedef struct ScBuildOptions {
    ScBackend backend;
    const char *c_compiler; /* The C compiler for SC_BACKEND_CC. */
    bool trap_overflow;
    bool debug_info;
    bool fp_reassociate;       /* Native only, as is retain_bounds_checks. */
    bool retain_bounds_checks;
    const char *output_path;
    ScFilcBridges bridges;     /* Backend A only; a package's [filc_c] parts. */
} ScBuildOptions;

/* The build a command line asks for. A caller may change fields afterwards. */
ScBuildOptions sc_build_options(const ScDriverOptions *options);

/* Builds an executable. fe must have passed sc_frontend_complete. */
[[nodiscard]] bool sc_build_program(ScFrontend *fe, const ScBuildOptions *options);

/* Writes the program's C23 to path, or to stdout if path is null. */
[[nodiscard]] bool sc_build_c_source(ScFrontend *fe, const char *path, bool trap_overflow);

/* Reports why native compilation stopped; true for SC_NATIVE_OK. Lowering has
 * already reported its own failures. */
[[nodiscard]] bool sc_build_native_ok(ScDiagEngine *diag, ScNativeStatus status, const char *reason);

#endif /* SC_DRIVER_BUILD_H */
