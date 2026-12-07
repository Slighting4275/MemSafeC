#ifndef SC_CODEGEN_EMIT_C23_H
#define SC_CODEGEN_EMIT_C23_H

#include "common/intern.h"
#include "front/ast.h"
#include "sema/typeck.h"

#include <stdio.h>

typedef struct ScEmitOptions {
    bool trap_overflow;
} ScEmitOptions;

[[nodiscard]] bool sc_emit_c23(const ScInterner *intern,
                               const ScSemaContext *sema,
                               const ScTranslationUnit *tu,
                               const ScEmitOptions *opts,
                               FILE *out);

#endif /* SC_CODEGEN_EMIT_C23_H */
