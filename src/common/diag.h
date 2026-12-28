#ifndef SC_COMMON_DIAG_H
#define SC_COMMON_DIAG_H

#include "common/span.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static constexpr uint32_t SC_DEFAULT_RECURSION_LIMIT = 128;
/* Leave stack space for helper frames between guarded calls. */
static constexpr uint32_t SC_MAX_RECURSION_LIMIT = 256;

typedef enum ScDiagSeverity : uint8_t {
    SC_DIAG_ERROR = 0,
    SC_DIAG_WARNING = 1,
    SC_DIAG_NOTE = 2,
    SC_DIAG_HELP = 3,
} ScDiagSeverity;

typedef struct ScDiagLabel {
    ScSpan span;
    const char *message;
    bool is_primary;
} ScDiagLabel;

/* The title string must outlive the diagnostic engine. A callback that
 * retains the replacement must copy it. */
typedef void (*ScDiagEditFn)(void *context, ScSpan span, const char *title, const char *replacement);

typedef struct ScDiagEngine {
    const ScSourceManager *srcmgr;
    FILE *out;
    uint32_t error_count;
    uint32_t warning_count;
    bool warnings_as_errors;
    bool has_safety_error;
    ScDiagEditFn offer_edit;
    void *edit_context;
    uint32_t recursion_limit;
    uint32_t recursion_depth;
    uintptr_t recursion_stack_floor;
    bool recursion_limit_exceeded;
} ScDiagEngine;

void sc_diag_init(ScDiagEngine *diag, const ScSourceManager *srcmgr, FILE *out);

void sc_diag_emit(ScDiagEngine *diag,
                  ScDiagSeverity severity,
                  const char *code,
                  ScSpan primary_span,
                  const char *message,
                  const ScDiagLabel *labels,
                  size_t label_count,
                  const char *note,
                  const char *help);

void sc_diag_error(ScDiagEngine *diag, const char *code, ScSpan span, const char *message);
void sc_diag_warning(ScDiagEngine *diag, const char *code, ScSpan span, const char *message);

/* An error in the command line, a package or a tool that runs, where there is
 * no source to point to and no engine: `error[SC0901]: ...` and the help of the
 * code. The format has no new line at its end. */
[[gnu::format(printf, 3, 4)]]
void sc_report_error(FILE *out, const char *code, const char *format, ...);
void sc_diag_suggest_edit(ScDiagEngine *diag, ScSpan span, const char *title, const char *replacement);

void sc_diag_recursion_limit(ScDiagEngine *diag, ScSpan span);
[[nodiscard]] bool sc_recursion_enter(ScDiagEngine *diag, ScSpan span);
static inline void sc_recursion_leave(ScDiagEngine *diag) { --diag->recursion_depth; }

[[nodiscard]] bool sc_diag_has_errors(const ScDiagEngine *diag);

#endif /* SC_COMMON_DIAG_H */
