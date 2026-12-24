#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "common/diag.h"

#ifdef __linux__
#include <pthread.h>
#endif
#include <string.h>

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

static const char *sc_safety_help(const char *code) {
    if (code == nullptr) return nullptr;
    static const struct { const char *code; const char *help; } hints[] = {
        { "SC0201", "Use a tagged union and test its tag before reading a variant." },
        { "SC0202", "Use a checked slice for a buffer or dereference a live, non-null pointer for one object." },
        { "SC0203", "Keep the reference's original type. For values, use a checked conversion or an eligible sc_bit_cast." },
        { "SC0204", "Use a checked built-in for this operation or implement it in checked Safe C23." },
        { "SC0205", "Use a checked function with a fixed set of typed parameters." },
        { "SC0209", "Use equal-size scalar bit casts for representations, or copy and convert aggregate fields by their declared types." },
        { "SC0214", "Use a value compatible with the destination type. For pointers, match the pointee, nullability, and ownership." },
        { "SC0221", "Move the label so execution reaches the declaration before the jump, or use structured control flow." },
        { "SC0225", "Use a live buffer with a proven byte extent, a proven NUL-terminated string, or a checked arena as appropriate." },
        { "SC0226", "Provide the implementation as checked Safe C23 source or use a checked built-in." },
        { "SC0236", "Put the case body in its own block so cleanup has a scope." },
        { "SC0237", "Use _Take on a nullable owned slot or move the whole owner." },
        { "SC0238", "Use a nullable owned field where _Take is required, or let generated drop glue release the field." },
        { "SC0241", "Replace unchecked operations with checked slices, scoped arenas, or checked calls." },
        { "SC0301", "Initialize the value on every path before using it." },
        { "SC0302", "Borrow the value if the caller keeps ownership, or use the value's new owner after the move." },
        { "SC0303", "Use the value before cleanup or create a new live value." },
        { "SC0305", "Borrow the active variant for temporary access, or move the complete tagged value." },
        { "SC0306", "Use _Take on a nullable owned field, or move the complete owner." },
        { "SC0307", "Move the complete owner or use _Take to empty an eligible nullable owned slot." },
        { "SC0309", "Put the assignment in its own statement before using the new value." },
        { "SC0401", "End one borrow before taking the other, or use disjoint storage." },
        { "SC0402", "Return an owned value or borrow storage that outlives the call." },
        { "SC0403", "Keep the reference within its arena, or use storage with a longer lifetime." },
        { "SC0404", "Return a reference whose storage satisfies the function's declared lifetime." },
        { "SC0405", "Keep the reference in a slot whose lifetime fits the borrowed storage." },
        { "SC0406", "Finish using the view before resetting or freeing the arena, or allocate and borrow again." },
        { "SC0407", "Allocate in an active arena." },
        { "SC0501", "Check for nullptr before dereferencing and handle the null case explicitly." },
        { "SC0502", "Replace the entire tagged value with the desired tag and variant." },
        { "SC0503", "Update the pointer and its bound together as a checked value." },
        { "SC0504", "Test the tag before using a variant, or construct the whole tagged value with the active variant." },
        { "SC0505", "Prove the pointer is non-null before assigning it, or use a nullable slot and handle nullptr." },
        { "SC0601", "Use a valid index or range, or guard it against the buffer length before accessing it." },
        { "SC0602", "Check that the index is nonnegative and in range before converting it to size_t." },
        { "SC0701", "Use a Send type when transferring or protecting data across threads or mutex boundaries." },
        { "SC0702", "Use a Sync type such as an appropriate atomic type for a global shared value." },
        { "SC0703", "Acquire the required mutex before accessing the protected value." },
        { "SC0704", "Keep [[sc::cell]] payloads Copy-only and access them by value via sc_cell_get, sc_cell_set, or sc_cell_replace." },
    };
    for (size_t i = 0; i < sizeof hints / sizeof hints[0]; ++i) {
        if (strcmp(code, hints[i].code) == 0) return hints[i].help;
    }
    return nullptr;
}

static const char *sc_pkg_help(const char *code) {
    if (code == nullptr) return nullptr;
    static const struct { const char *code; const char *help; } hints[] = {
        { "SC0901", "Verify target directory permissions, path length, and that safec23.toml does not already exist." },
        { "SC0902", "Use a valid [a-z][a-z0-9_-]* package name and specify --bin <name> when multiple [[bin]] targets exist." },
        { "SC0903", "Fix the manifest, dependency cycle, safety-tier constraint, or archive integrity error and re-run 'safec23 pkg fetch'." },
        { "SC0904", "Run 'safec23 pkg fetch' to regenerate safec23.lock, or revert unexpected changes before using --locked." },
        { "SC0905", "Resolve the SemVer version conflict, registry configuration, min_compiler, or yanked-version error and re-run 'safec23 pkg update'." },
        { "SC0906", "Build packages with effective_safety = \"filc-c\" using --backend=filcc instead of --backend=native." },
        { "SC0907", "Legacy diagnostic code reserved from pre-Wave-1C [filc_c] builds; use --backend=filcc with safec23 pkg check/build." },
        { "SC0908", "Fix the sparse registry config, bucket layout, duplicate version, tarball checksum, or output directory and re-run 'safec23 pkg registry-verify'." },
    };
    for (size_t i = 0; i < sizeof hints / sizeof hints[0]; ++i) {
        if (strcmp(code, hints[i].code) == 0) return hints[i].help;
    }
    return nullptr;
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
        const char *safety_help = sc_safety_help(code);
        if (safety_help != nullptr) {
            diag->has_safety_error = true;
            if (help == nullptr || help[0] == '\0') help = safety_help;
        } else if (help == nullptr || help[0] == '\0') {
            const char *pkg_help = sc_pkg_help(code);
            if (pkg_help != nullptr) help = pkg_help;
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
