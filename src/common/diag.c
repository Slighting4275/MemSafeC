#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "common/diag.h"

#include "common/diag_codes.h"

#ifdef __linux__
#include <pthread.h>
#endif
#include <stdarg.h>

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

static const char *sc_severity_str(ScDiagSeverity sev) {
    switch (sev) {
        case SC_DIAG_ERROR:   return "error";
        case SC_DIAG_WARNING: return "warning";
        case SC_DIAG_NOTE:    return "note";
        case SC_DIAG_HELP:    return "help";
    }
    return "error";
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

    uint32_t col0 = lc.col > 0 ? lc.col - 1 : 0;
    for (uint32_t i = 0; i < col0 && i < line_len; ++i) {
        fputc(line_text[i] == '\t' ? '\t' : ' ', out);
    }
    uint32_t caret_len = span.len > 0 ? span.len : 1;
    if (col0 + caret_len > line_len && line_len > col0) {
        caret_len = (uint32_t)(line_len - col0);
        if (caret_len == 0) {
            caret_len = 1;
        }
    }
    char ch = is_primary ? '^' : '-';
    for (uint32_t i = 0; i < caret_len; ++i) {
        fputc(ch, out);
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
    /* Abandon the current compilation after a recursion failure. */
    if (diag->recursion_limit_exceeded) return;
    if (severity == SC_DIAG_WARNING && diag->warnings_as_errors) {
        severity = SC_DIAG_ERROR;
    }
    if (severity == SC_DIAG_ERROR) {
        diag->error_count++;
        const ScDiagCode *row = sc_diag_code(code);
        if (row != nullptr) {
            if (row->memory_safety) diag->has_safety_error = true;
            if (help == nullptr || help[0] == '\0') help = row->help;
        }
    } else if (severity == SC_DIAG_WARNING) {
        diag->warning_count++;
    }

    FILE *out = diag->out;
    if (out == nullptr) return;
    if (code != nullptr && code[0] != '\0') {
        fprintf(out, "%s[%s]: %s\n", sc_severity_str(severity), code, message);
    } else {
        fprintf(out, "%s: %s\n", sc_severity_str(severity), message);
    }

    if (primary_span.file_id != SC_FILE_NONE) {
        sc_diag_render_span(out, diag->srcmgr, primary_span, nullptr, true);
    }

    for (size_t i = 0; i < label_count; ++i) {
        sc_diag_render_span(out, diag->srcmgr, labels[i].span,
                            labels[i].message, labels[i].is_primary);
    }

    if (note != nullptr && note[0] != '\0') {
        fprintf(out, "   = note: %s\n", note);
    }
    if (help != nullptr && help[0] != '\0') {
        fprintf(out, "   = help: %s\n", help);
    }
}

void sc_report_error(FILE *out, const char *code, const char *format, ...) {
    va_list args;
    va_start(args, format);
    fprintf(out, "error[%s]: ", code);
    vfprintf(out, format, args);
    fputc('\n', out);
    va_end(args);
    const ScDiagCode *row = sc_diag_code(code);
    if (row != nullptr && row->help != nullptr) fprintf(out, "   = help: %s\n", row->help);
}

void sc_diag_error(ScDiagEngine *diag, const char *code, ScSpan span, const char *message) {
    sc_diag_emit(diag, SC_DIAG_ERROR, code, span, message, nullptr, 0, nullptr, nullptr);
}

void sc_diag_warning(ScDiagEngine *diag, const char *code, ScSpan span, const char *message) {
    sc_diag_emit(diag, SC_DIAG_WARNING, code, span, message, nullptr, 0, nullptr, nullptr);
}

void sc_diag_suggest_edit(ScDiagEngine *diag, ScSpan span, const char *title, const char *replacement) {
    if (diag->offer_edit != nullptr && span.file_id != SC_FILE_NONE && span.macro_origin == 0) {
        diag->offer_edit(diag->edit_context, span, title, replacement);
    }
}

bool sc_diag_has_errors(const ScDiagEngine *diag) {
    return diag->error_count > 0;
}

void sc_diag_recursion_limit(ScDiagEngine *diag, ScSpan span) {
    char message[80];
    snprintf(message, sizeof message, "compiler recursion depth limit exceeded (limit %u)",
             diag->recursion_limit);
    sc_diag_error(diag, "SC0011", span, message);
    diag->recursion_limit_exceeded = true;
}

bool sc_recursion_enter(ScDiagEngine *diag, ScSpan span) {
    if (diag->recursion_limit_exceeded) return false;
    if (diag->recursion_depth >= diag->recursion_limit) {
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
