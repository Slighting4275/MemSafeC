/*
 * Pure diagnostic severity naming, emission state-machine planning, caret/indent
 * planning, tab-preserving gutter fill, edit-suggestion guarding, recursion-step
 * planning, and recursion-limit message formatting.
 *
 * The bootstrap emits this unit with `emit-c --lib`; diag_host.c owns FILE *
 * formatting, va_list reporting, Linux stack-floor probing, indirect edit
 * callback dispatch, diag_codes/srcmgr lookups, and the C API in diag.h.
 *
 * Stage 0 links diag.c instead, which build/safec23 does not link.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t DIAG_FILE_NONE = 0U;
static constexpr uint32_t DIAG_U32_MAX = 4294967295U;

/* Same values as ScDiagSeverity in diag.h; diag_host.c checks that. */
enum DiagSeverity : uint8_t {
    DIAG_SEV_ERROR = 0,
    DIAG_SEV_WARNING = 1,
    DIAG_SEV_NOTE = 2,
    DIAG_SEV_HELP = 3,
};

enum DiagRecursionStep : uint8_t {
    DIAG_RECURSION_ALLOW = 0,
    DIAG_RECURSION_SUPPRESSED = 1,
    DIAG_RECURSION_LIMIT_EXCEEDED = 2,
};

struct DiagEmitState {
    uint32_t error_count;
    uint32_t warning_count;
    bool warnings_as_errors;
    bool has_safety_error;
    bool recursion_limit_exceeded;
};

struct DiagEmitFlags {
    uint8_t severity;
    bool has_out;
    bool has_code;
    bool has_note;
    bool has_help;
    bool code_is_memory_safety;
    bool code_has_help;
};

struct DiagEmitPlan {
    uint32_t error_count;
    uint32_t warning_count;
    enum DiagSeverity display_severity;
    bool severity_valid;
    bool has_safety_error;
    bool suppressed;
    bool emit_output;
    bool emit_code;
    bool emit_note;
    bool emit_help;
    bool use_code_help;
};

struct DiagCaretPlan {
    uint32_t col0;
    uint32_t indent_len;
    uint32_t caret_len;
    uint8_t caret_char;
};

/* Returns a NUL-terminated severity label slice so C can use `.ptr` directly. */
const uint8_t[_Slice] diag_severity_name(uint8_t severity) {
    if (severity == (uint8_t)DIAG_SEV_WARNING) {
        return "warning\0";
    }
    if (severity == (uint8_t)DIAG_SEV_NOTE) {
        return "note\0";
    }
    if (severity == (uint8_t)DIAG_SEV_HELP) {
        return "help\0";
    }
    return "error\0";
}

/* Pure state-machine transition for sc_diag_emit. */
struct DiagEmitPlan diag_plan_emit(struct DiagEmitState state, struct DiagEmitFlags flags) {
    bool raw_valid = flags.severity <= (uint8_t)DIAG_SEV_HELP;
    if (state.recursion_limit_exceeded) {
        return (struct DiagEmitPlan){
            .error_count = state.error_count,
            .warning_count = state.warning_count,
            .display_severity = DIAG_SEV_ERROR,
            .severity_valid = raw_valid,
            .has_safety_error = state.has_safety_error,
            .suppressed = true,
            .emit_output = false,
            .emit_code = false,
            .emit_note = false,
            .emit_help = false,
            .use_code_help = false,
        };
    }

    uint8_t eff = flags.severity;
    if (eff == (uint8_t)DIAG_SEV_WARNING && state.warnings_as_errors) {
        eff = (uint8_t)DIAG_SEV_ERROR;
    }

    bool valid = eff <= (uint8_t)DIAG_SEV_HELP;
    enum DiagSeverity disp = valid ? (enum DiagSeverity)eff : DIAG_SEV_ERROR;
    uint32_t errors = state.error_count;
    uint32_t warnings = state.warning_count;
    bool safety = state.has_safety_error;
    bool use_code_help = false;

    if (eff == (uint8_t)DIAG_SEV_ERROR) {
        errors = errors + 1U;
        if (flags.code_is_memory_safety) {
            safety = true;
        }
        if (!flags.has_help && flags.code_has_help) {
            use_code_help = true;
        }
    } else if (eff == (uint8_t)DIAG_SEV_WARNING) {
        warnings = warnings + 1U;
    }

    bool emit_out = flags.has_out;
    return (struct DiagEmitPlan){
        .error_count = errors,
        .warning_count = warnings,
        .display_severity = disp,
        .severity_valid = valid,
        .has_safety_error = safety,
        .suppressed = false,
        .emit_output = emit_out,
        .emit_code = emit_out && flags.has_code,
        .emit_note = emit_out && flags.has_note,
        .emit_help = emit_out && (flags.has_help || use_code_help),
        .use_code_help = use_code_help,
    };
}

/* Overflow-safe caret length and gutter indent plan. Clamps caret_len to
 * line_len - col0 whenever col0 < line_len without adding col0 + caret_len,
 * while preserving exact diag.c behavior when col0 >= line_len. */
struct DiagCaretPlan diag_plan_caret(uint32_t col, size_t line_len, uint32_t span_len, bool is_primary) {
    uint32_t col0 = col > 0U ? col - 1U : 0U;
    uint32_t indent_len = (size_t)col0 < line_len ? col0 : (uint32_t)line_len;
    uint32_t caret_len = span_len > 0U ? span_len : 1U;
    if ((size_t)col0 < line_len) {
        size_t rem = line_len - (size_t)col0;
        if ((size_t)caret_len > rem) {
            caret_len = rem > (size_t)DIAG_U32_MAX ? DIAG_U32_MAX : (uint32_t)rem;
            if (caret_len == 0U) {
                caret_len = 1U;
            }
        }
    }
    return (struct DiagCaretPlan){
        .col0 = col0,
        .indent_len = indent_len,
        .caret_len = caret_len,
        .caret_char = is_primary ? (uint8_t)'^' : (uint8_t)'-',
    };
}

/* Writes min(col0, line_bytes.len) gutter bytes into out_indent, preserving
 * '\t' and mapping every other byte (including UTF-8 and '\0') to ' '. */
uint32_t diag_fill_indent(const uint8_t[_Slice] line_bytes, uint8_t[_Slice] out_indent, uint32_t col0) {
    size_t n = (size_t)col0 < line_bytes.len ? (size_t)col0 : line_bytes.len;
    for (size_t i = 0; i < n; ++i) {
        out_indent[i] = line_bytes[i] == (uint8_t)'\t' ? (uint8_t)'\t' : (uint8_t)' ';
    }
    return (uint32_t)n;
}

/* Whether an edit suggestion callback should fire for this span. */
bool diag_should_suggest_edit(bool has_cb, uint32_t file_id, uint32_t macro_origin) {
    return has_cb && file_id != DIAG_FILE_NONE && macro_origin == 0U;
}

/* Deterministic recursion-guard state transition. */
enum DiagRecursionStep diag_recursion_step(bool exceeded, uint32_t depth, uint32_t limit) {
    if (exceeded) {
        return DIAG_RECURSION_SUPPRESSED;
    }
    if (depth >= limit) {
        return DIAG_RECURSION_LIMIT_EXCEEDED;
    }
    return DIAG_RECURSION_ALLOW;
}

bool diag_has_errors(uint32_t error_count) {
    return error_count > 0U;
}

/* Checked decimal formatter for sc_diag_recursion_limit; writes trailing NUL
 * and returns the message length excluding the NUL terminator. */
size_t diag_format_recursion_limit(uint32_t limit, uint8_t[_Slice] out) {
    const uint8_t[_Slice] prefix = "compiler recursion depth limit exceeded (limit ";
    size_t pos = 0;
    for (size_t i = 0; i < prefix.len; ++i) {
        out[pos] = prefix[i];
        ++pos;
    }
    uint8_t digits[10] = {};
    size_t d = sizeof(digits);
    uint32_t rest = limit;
    do {
        --d;
        digits[d] = (uint8_t)((uint32_t)'0' + (rest % 10U));
        rest /= 10U;
    } while (rest != 0U);
    for (size_t i = d; i < sizeof(digits); ++i) {
        out[pos] = digits[i];
        ++pos;
    }
    out[pos] = (uint8_t)')';
    ++pos;
    out[pos] = 0U;
    return pos;
}
