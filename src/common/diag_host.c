/*
 * The C API of diag.h over the Safe C23 diagnostic state-machine, caret/indent
 * planning, edit-guard, and recursion-step routines in diag.sc. This host keeps
 * FILE * formatting, va_list reporting, Linux stack-floor probing, indirect edit
 * callback dispatch, and srcmgr/diag_codes lookups in C.
 *
 * build/safec23 links this file with selfhost/diag_sc.o. Stage 0 links diag.c.
 */

#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "common/diag.h"

#include "common/diag_codes.h"
#include "diag_sc.h" /* Generated from diag.sc by the bootstrap. */

#ifdef __linux__
#include <pthread.h>
#endif
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static_assert(sizeof(ScDiagSeverity) == sizeof(uint8_t));
static_assert(sizeof(enum DiagSeverity) == sizeof(ScDiagSeverity));
static_assert((uint8_t)SC_DIAG_ERROR == (uint8_t)DIAG_SEV_ERROR);
static_assert((uint8_t)SC_DIAG_WARNING == (uint8_t)DIAG_SEV_WARNING);
static_assert((uint8_t)SC_DIAG_NOTE == (uint8_t)DIAG_SEV_NOTE);
static_assert((uint8_t)SC_DIAG_HELP == (uint8_t)DIAG_SEV_HELP);
static_assert(SC_FILE_NONE == 0U);
static_assert(SC_DEFAULT_RECURSION_LIMIT == 128U);
static_assert(sizeof(enum DiagRecursionStep) == sizeof(uint8_t));
static_assert((uint8_t)DIAG_RECURSION_ALLOW == 0U);
static_assert((uint8_t)DIAG_RECURSION_SUPPRESSED == 1U);
static_assert((uint8_t)DIAG_RECURSION_LIMIT_EXCEEDED == 2U);

#ifdef __linux__
/* Fil-C debug frames can be tens of KiB. Reserve room for the intervening
 * helper frames and for rendering the diagnostic on a constrained stack. */
static uintptr_t sc_recursion_stack_floor(void) {
    pthread_attr_t attr;
    if (pthread_getattr_np(pthread_self(), &attr) != 0) return 0;
    void *base = nullptr;
    size_t size = 0;
    int rc = pthread_attr_getstack(&attr, &base, &size);
    pthread_attr_destroy(&attr);
    if (rc != 0 || base == nullptr) return 0;

    static constexpr size_t reserve = 256 * 1024;
    return (uintptr_t)base + (size < reserve ? size : reserve);
}
#endif

void sc_diag_init(ScDiagEngine *diag, const ScSourceManager *srcmgr, FILE *out) {
    diag->srcmgr = srcmgr;
    diag->out = out != nullptr ? out : stderr;
    diag->error_count = 0;
    diag->warning_count = 0;
    diag->warnings_as_errors = false;
    diag->has_safety_error = false;
    diag->offer_edit = nullptr;
    diag->edit_context = nullptr;
    diag->recursion_limit = SC_DEFAULT_RECURSION_LIMIT;
    diag->recursion_depth = 0;
    diag->recursion_stack_floor = 0;
#ifdef __linux__
    diag->recursion_stack_floor = sc_recursion_stack_floor();
#endif
    diag->recursion_limit_exceeded = false;
}

static void sc_diag_render_span(FILE *out, const ScSourceManager *sm,
                                ScSpan span, const char *label_msg, bool is_primary) {
    if (sm == nullptr || span.file_id == SC_FILE_NONE) {
        return;
    }
    const ScSourceFile *f = sc_srcmgr_get(sm, span.file_id);
    if (f == nullptr) {
        return;
    }
    ScLineCol lc = sc_srcmgr_line_col(sm, span);
    if (lc.line == 0) {
        return;
    }
    size_t line_len = 0;
    const char *line_text = sc_srcmgr_line_slice(sm, span.file_id, lc.line, &line_len);

    fprintf(out, "  --> %s:%u:%u\n", f->path, lc.line, lc.col);
    fprintf(out, "   |\n");
    fprintf(out, "%3u | %.*s\n", lc.line, (int)line_len, line_text);
    fprintf(out, "   | ");

    struct DiagCaretPlan caret = diag_plan_caret(lc.col, line_len, span.len, is_primary);
    uint8_t indent_buf[256];
    uint32_t written = 0;
    while (written < caret.indent_len) {
        uint32_t chunk = caret.indent_len - written;
        if (chunk > (uint32_t)sizeof(indent_buf)) {
            chunk = (uint32_t)sizeof(indent_buf);
        }
        const sc_slice_c_uint8_t line_chunk = {
            .ptr = (const uint8_t *)line_text + written,
            .len = (size_t)chunk,
        };
        const sc_slice_uint8_t out_chunk = {
            .ptr = indent_buf,
            .len = (size_t)chunk,
        };
        uint32_t n = diag_fill_indent(line_chunk, out_chunk, chunk);
        (void)fwrite(indent_buf, 1, (size_t)n, out);
        written += n;
    }
    for (uint32_t i = 0; i < caret.caret_len; ++i) {
        fputc((int)caret.caret_char, out);
    }
    if (label_msg != nullptr && label_msg[0] != '\0') {
        fprintf(out, " %s", label_msg);
    }
    fputc('\n', out);
}

void sc_diag_emit(ScDiagEngine *diag,
                  ScDiagSeverity severity,
                  const char *code,
                  ScSpan primary_span,
                  const char *message,
                  const ScDiagLabel *labels,
                  size_t label_count,
                  const char *note,
                  const char *help) {
    const ScDiagCode *row = (!diag->recursion_limit_exceeded && code != nullptr)
                                ? sc_diag_code(code)
                                : nullptr;
    const struct DiagEmitState state = {
        .error_count = diag->error_count,
        .warning_count = diag->warning_count,
        .warnings_as_errors = diag->warnings_as_errors,
        .has_safety_error = diag->has_safety_error,
        .recursion_limit_exceeded = diag->recursion_limit_exceeded,
    };
    const struct DiagEmitFlags flags = {
        .severity = (uint8_t)severity,
        .has_out = diag->out != nullptr,
        .has_code = code != nullptr && code[0] != '\0',
        .has_note = note != nullptr && note[0] != '\0',
        .has_help = help != nullptr && help[0] != '\0',
        .code_is_memory_safety = row != nullptr && row->memory_safety,
        .code_has_help = row != nullptr && row->help != nullptr && row->help[0] != '\0',
    };
    const struct DiagEmitPlan plan = diag_plan_emit(state, flags);
    if (plan.suppressed) {
        return;
    }
    diag->error_count = plan.error_count;
    diag->warning_count = plan.warning_count;
    diag->has_safety_error = plan.has_safety_error;
    if (!plan.emit_output) {
        return;
    }

    FILE *out = diag->out;
    const char *sev_str = (const char *)diag_severity_name((uint8_t)plan.display_severity).ptr;
    if (plan.emit_code) {
        fprintf(out, "%s[%s]: %s\n", sev_str, code, message);
    } else {
        fprintf(out, "%s: %s\n", sev_str, message);
    }

    if (primary_span.file_id != SC_FILE_NONE) {
        sc_diag_render_span(out, diag->srcmgr, primary_span, nullptr, true);
    }

    for (size_t i = 0; i < label_count; ++i) {
        sc_diag_render_span(out, diag->srcmgr, labels[i].span,
                            labels[i].message, labels[i].is_primary);
    }

    if (plan.emit_note) {
        fprintf(out, "   = note: %s\n", note);
    }
    if (plan.emit_help) {
        const char *final_help = (plan.use_code_help && row != nullptr) ? row->help : help;
        fprintf(out, "   = help: %s\n", final_help);
    }
}

void sc_report_error(FILE *out, const char *code, const char *format, ...) {
    va_list args;
    va_start(args, format);
    const char *sev_str = (const char *)diag_severity_name((uint8_t)DIAG_SEV_ERROR).ptr;
    fprintf(out, "%s[%s]: ", sev_str, code);
    vfprintf(out, format, args);
    fputc('\n', out);
    va_end(args);
    const ScDiagCode *row = sc_diag_code(code);
    if (row != nullptr && row->help != nullptr) {
        fprintf(out, "   = help: %s\n", row->help);
    }
}

void sc_diag_error(ScDiagEngine *diag, const char *code, ScSpan span, const char *message) {
    sc_diag_emit(diag, SC_DIAG_ERROR, code, span, message, nullptr, 0, nullptr, nullptr);
}

void sc_diag_warning(ScDiagEngine *diag, const char *code, ScSpan span, const char *message) {
    sc_diag_emit(diag, SC_DIAG_WARNING, code, span, message, nullptr, 0, nullptr, nullptr);
}

void sc_diag_suggest_edit(ScDiagEngine *diag, ScSpan span, const char *title, const char *replacement) {
    if (diag_should_suggest_edit(diag->offer_edit != nullptr, span.file_id, span.macro_origin)) {
        diag->offer_edit(diag->edit_context, span, title, replacement);
    }
}

bool sc_diag_has_errors(const ScDiagEngine *diag) {
    return diag_has_errors(diag->error_count);
}

void sc_diag_recursion_limit(ScDiagEngine *diag, ScSpan span) {
    uint8_t message[80];
    (void)diag_format_recursion_limit(diag->recursion_limit,
                                      (sc_slice_uint8_t){ .ptr = message, .len = sizeof message });
    sc_diag_error(diag, "SC0011", span, (const char *)message);
    diag->recursion_limit_exceeded = true;
}

bool sc_recursion_enter(ScDiagEngine *diag, ScSpan span) {
    const enum DiagRecursionStep step =
        diag_recursion_step(diag->recursion_limit_exceeded, diag->recursion_depth, diag->recursion_limit);
    if (step == DIAG_RECURSION_SUPPRESSED) {
        return false;
    }
    if (step == DIAG_RECURSION_LIMIT_EXCEEDED) {
        sc_diag_recursion_limit(diag, span);
        return false;
    }
#ifdef __linux__
    if ((uintptr_t)__builtin_frame_address(0) < diag->recursion_stack_floor) {
        sc_diag_error(diag, "SC0011", span, "compiler recursion exhausted the available stack space");
        diag->recursion_limit_exceeded = true;
        return false;
    }
#endif
    ++diag->recursion_depth;
    return true;
}
