#ifndef SC_CHECK_CHECK_H
#define SC_CHECK_CHECK_H

#include "common/arena.h"
#include "common/diag.h"
#include "front/ast.h"
#include "mir/mir.h"
#include "sema/typeck.h"

[[nodiscard]] bool sc_check_moves(ScDiagEngine *diag, const ScMirProgram *prog);
[[nodiscard]] bool sc_check_borrows(ScArena *arena, ScDiagEngine *diag, const ScMirProgram *prog);
[[nodiscard]] bool sc_check_regions(ScDiagEngine *diag, const ScMirProgram *prog);
[[nodiscard]] bool sc_check_flow(ScDiagEngine *diag, const ScMirProgram *prog);
[[nodiscard]] bool sc_run_vrp(const ScSemaContext *sema, ScTranslationUnit *tu);
[[nodiscard]] bool sc_check_threads(ScDiagEngine *diag, const ScSemaContext *sema, const ScTranslationUnit *tu);

#endif /* SC_CHECK_CHECK_H */
