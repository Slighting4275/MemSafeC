#define _POSIX_C_SOURCE 200809L

#include "driver/build.h"
#include "driver/frontend.h"
#include "driver/library.h"
#include "driver/options.h"
#include "driver/output.h"
#include "driver/review.h"
#include "pkg/pkg.h"
#include "sema/layout.h"
#include "tools/bindgen.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int run_bindgen(const ScDriverOptions *o) {
    ScSourceManager sources = {};
    sc_srcmgr_init(&sources);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &sources, stderr);
    FILE *out = sc_output_open(&diag, o->output_path);
    bool ok = out != nullptr && sc_run_bindgen(o->inputs[0], out);
    if (out != nullptr) ok = sc_output_close(&diag, out, true) && ok;
    sc_srcmgr_destroy(&sources);
    return ok ? 0 : 1;
}

/* M5b: record layouts for differential checks against clang -fdump-record-layouts */
static void dump_layouts(ScFrontend *fe, const ScTargetInfo *target) {
    for (size_t si_i = 0; si_i < fe->sema.struct_count; ++si_i) {
        ScStructInfo *si = fe->sema.structs[si_i];
        if (si->value_nesting_depth == 0) continue;
        sc_layout_compute_struct(target, si);
        printf("struct %s size=%llu align=%u\n", sc_intern_str(&fe->intern, si->name),
               (unsigned long long)si->byte_size, si->byte_align);
        for (size_t f = 0; f < si->field_count; ++f) {
            const ScStructField *sf = &si->fields[f];
            const char *fname = sf->name == SC_SYM_NONE ? "<anon>" : sc_intern_str(&fe->intern, sf->name);
            if (sf->is_bitfield) {
                printf("  field %s bit=%" PRIu64 " width=%u\n", fname, sf->bit_offset, sf->bit_width);
            } else {
                printf("  field %s byte=%llu\n", fname, (unsigned long long)sf->byte_offset);
            }
        }
    }
}

static bool build(ScFrontend *fe, const ScDriverOptions *o) {
    ScBuildOptions options = sc_build_options(o);
    if (o->command == SC_CMD_VERIFY_FILC) options.backend = SC_BACKEND_FILCC;
    return sc_build_program(fe, &options);
}

int main(int argc, char **argv) {
    ScDriverOptions o = {};
    int status = sc_driver_parse(argc, argv, &o, stdout, stderr);
    if (status >= 0) return status;
    if (o.command == SC_CMD_BINDGEN) {
        int rc = run_bindgen(&o);
        sc_driver_options_destroy(&o);
        return rc;
    }
    if (o.command == SC_CMD_PKG) {
        int rc = sc_pkg_run(&o, stdout, stderr);
        sc_driver_options_destroy(&o);
        return rc;
    }

    ScFrontendSource *sources = calloc(o.input_count > 0 ? o.input_count : 1, sizeof(*sources));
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
    bool interactive = !o.no_review && (o.command == SC_CMD_BUILD || o.command == SC_CMD_VERIFY_FILC) &&
                       sc_review_is_interactive();
    for (;;) {
        ScFrontend fe;
        ScReview review = {};
        sc_frontend_init(&fe, &frontend);
        if (interactive) sc_review_attach(&review, &fe.diag);
        if (o.dump_layouts && sc_frontend_run(&fe, SC_STAGE_TYPED) == SC_STAGE_TYPED) dump_layouts(&fe, &o.target);
        bool ok = sc_frontend_complete(&fe);
        bool retry = !ok && interactive && sc_review_choose(&review, &fe);
        if (ok) {
            switch (o.command) {
            case SC_CMD_CHECK: break;
            case SC_CMD_EMIT_C:
                ok = o.emit_library ? sc_library_emit(&fe, &o) : sc_build_c_source(&fe, o.output_path, o.trap_overflow);
                break;
            case SC_CMD_BUILD: case SC_CMD_VERIFY_FILC: ok = build(&fe, &o); break;
            case SC_CMD_NONE: case SC_CMD_EMIT_LL: case SC_CMD_BINDGEN: case SC_CMD_PKG: ok = false; break;
            }
        }
        sc_frontend_destroy(&fe);
        if (!retry) {
            free(sources);
            sc_driver_options_destroy(&o);
            return ok ? 0 : 1;
        }
    }
}
