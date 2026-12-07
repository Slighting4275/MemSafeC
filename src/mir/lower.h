#ifndef SC_MIR_LOWER_H
#define SC_MIR_LOWER_H

#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "front/ast.h"
#include "mir/mir.h"
#include "sema/typeck.h"

[[nodiscard]] bool sc_lower_to_mir(ScArena *arena,
                                   ScInterner *intern,
                                   ScDiagEngine *diag,
                                   const ScSemaContext *sema,
                                   const ScTranslationUnit *tu,
                                   ScMirProgram *out_prog);

#endif /* SC_MIR_LOWER_H */
