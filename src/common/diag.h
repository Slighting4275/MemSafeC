#ifndef SC_COMMON_DIAG_H
#define SC_COMMON_DIAG_H

#include "common/span.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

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

typedef struct ScDiagEngine {
    const ScSourceManager *srcmgr;
    FILE *out;
    uint32_t error_count;
    uint32_t warning_count;
    bool warnings_as_errors;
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

[[nodiscard]] bool sc_diag_has_errors(const ScDiagEngine *diag);

#endif /* SC_COMMON_DIAG_H */
