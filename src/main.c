#define _POSIX_C_SOURCE 200809L

#include "backend/native.h"
#include "codegen/emit_c23.h"
#include "driver/cbackend.h"
#include "driver/frontend.h"
#include "driver/library.h"
#include "driver/options.h"
#include "driver/review.h"
#include "pkg/pkg.h"
#include "sema/layout.h"
#include "tools/bindgen.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *output_or_default(const ScDriverOptions *o) {
    return o->output_path != nullptr ? o->output_path : "build/a.out";
}

static int run_bindgen(const ScDriverOptions *o) {
    FILE *out = stdout;
    if (o->output_path != nullptr) {
        out = fopen(o->output_path, "wb");
        if (out == nullptr) {
            fprintf(stderr, "error[SC0006]: failed to open output file '%s'\n", o->output_path);
            return 1;
        }
    }
    bool ok = sc_run_bindgen(o->inputs[0], out);
    if (o->output_path != nullptr) fclose(out);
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

static bool emit_c(ScFrontend *fe, const ScDriverOptions *o) {
    FILE *out = stdout;
    if (o->output_path != nullptr) {
        out = fopen(o->output_path, "wb");
        if (out == nullptr) {
            sc_diag_error(&fe->diag, "SC0006", sc_span_make(SC_FILE_NONE, 0, 0), "failed to open output C file");
            return false;
        }
    }
    const ScEmitOptions emit = { .trap_overflow = o->trap_overflow };
    (void)sc_emit_c23(&fe->intern, &fe->sema, &fe->tu, &emit, out);
    if (o->output_path != nullptr) fclose(out);
    return true;
}

static bool build_native(ScFrontend *fe, const ScDriverOptions *o) {
    const ScNativeOptions native = { .trap_overflow = o->trap_overflow, .debug_info = o->debug_info,
                                     .fp_reassociate = o->fp_reassociate,
                                     .retain_bounds_checks = o->retain_bounds_checks };
    ScNativeImage image;
    char lerr[512] = {};
    const ScSpan nowhere = sc_span_make(SC_FILE_NONE, 0, 0);
    bool ok = false;
    switch (sc_native_compile(&fe->arena, &fe->intern, &fe->diag, &fe->sema, &fe->tu, &native, &image, lerr,
                              sizeof lerr)) {
    case SC_NATIVE_OK:
        ok = sc_native_write_executable(&image, &o->target, &fe->intern, &fe->sources, o->debug_info,
                                        output_or_default(o));
        if (!ok) sc_diag_error(&fe->diag, "SC0803", nowhere, "native cross-linker failed to write executable");
        break;
    case SC_NATIVE_LOWERING_FAILED: break;
    case SC_NATIVE_ENCODING_FAILED:
        sc_diag_error(&fe->diag, "SC0802", nowhere, "native machine-code encoder failed");
        break;
    case SC_NATIVE_FOREIGN_OBJECT_FAILED: sc_diag_error(&fe->diag, "SC0804", nowhere, lerr); break;
    case SC_NATIVE_RESOLUTION_FAILED: sc_diag_error(&fe->diag, "SC0805", nowhere, lerr); break;
    }
    sc_native_image_destroy(&image);
    return ok;
}

static bool build_c(ScFrontend *fe, const ScDriverOptions *o) {
    bool filc = o->command == SC_CMD_VERIFY_FILC || o->backend == SC_BACKEND_FILCC;
    const char *strict = getenv("SC_BACKEND_WERROR");
    const ScCBackendOptions c = {
        .compiler = filc ? "/opt/fil/bin/filcc" : o->c_compiler,
        .filc = filc,
        .warnings_as_errors = strict != nullptr && strcmp(strict, "1") == 0,
        .trap_overflow = o->trap_overflow,
        .debug_info = o->debug_info,
        .output_path = output_or_default(o),
    };
    return sc_cbackend_build(fe, &c);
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
    };
    bool interactive = !o.no_review && (o.command == SC_CMD_BUILD || o.command == SC_CMD_VERIFY_FILC) &&
                       sc_review_is_interactive();
    for (;;) {
        ScFrontend fe;
        ScReview review = {};
        sc_frontend_init(&fe, &frontend);
        if (interactive) sc_review_attach(&review, &fe.diag);
        if (o.dump_layouts && sc_frontend_run(&fe, SC_STAGE_TYPED) == SC_STAGE_TYPED) dump_layouts(&fe, &o.target);
        bool ok = sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED;
        bool retry = !ok && interactive && sc_review_choose(&review, &fe);
        if (ok) {
            switch (o.command) {
            case SC_CMD_CHECK: break;
            case SC_CMD_EMIT_C: ok = o.emit_library ? sc_library_emit(&fe, &o) : emit_c(&fe, &o); break;
            case SC_CMD_BUILD: ok = o.backend == SC_BACKEND_NATIVE ? build_native(&fe, &o) : build_c(&fe, &o); break;
            case SC_CMD_VERIFY_FILC: ok = build_c(&fe, &o); break;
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
