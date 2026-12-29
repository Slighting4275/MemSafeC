/*
 * The bootstrap compiler, build/safec23-stage0: the front end and the C23
 * emitter, for `emit-c --lib` only. It holds no Safe C23 module, so it builds
 * from C23 sources alone and emits the ones that build/safec23 links.
 */

#include "common/diag.h"
#include "driver/frontend.h"
#include "driver/library.h"
#include "driver/options.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    ScDriverOptions o = {};
    int status = sc_driver_parse(argc, argv, &o, stdout, stderr);
    if (status >= 0) return status;
    if (o.command != SC_CMD_EMIT_C || !o.emit_library || o.dump_layouts) {
        sc_report_error(stderr, "SC0001", "the stage 0 compiler only supports 'emit-c --lib'");
        sc_driver_options_destroy(&o);
        return 2;
    }

    ScFrontendSource *sources = calloc(o.input_count, sizeof(*sources));
    if (sources == nullptr) abort();
    for (size_t i = 0; i < o.input_count; ++i) sources[i] = (ScFrontendSource){ .path = o.inputs[i] };
    const ScFrontendOptions frontend = {
        .sources = sources, .source_count = o.input_count,
        .include_dirs = o.include_dirs, .include_dir_count = o.include_dir_count,
        .target = &o.target, .diagnostics = stderr,
        .werror = o.werror, .recursion_limit = o.recursion_limit,
        .emit_library = o.emit_library,
        .library_root_dir = o.library_root_dir,
        .split_library = o.library_split_dir != nullptr,
    };
    ScFrontend fe;
    sc_frontend_init(&fe, &frontend);
    bool ok = sc_frontend_complete(&fe) && sc_library_emit(&fe, &o);
    sc_frontend_destroy(&fe);
    free(sources);
    sc_driver_options_destroy(&o);
    return ok ? 0 : 1;
}
