#ifndef SC_CHECK_REGIONCK_H
#define SC_CHECK_REGIONCK_H

/* Internal to the borrow checker: region and outlives checks, run as part of
 * sc_check_borrows. */

#include "common/diag.h"
#include "mir/mir.h"

[[nodiscard]] bool sc_check_regions(ScArena *storage, ScDiagEngine *diag, const ScMirProgram *prog);

#endif /* SC_CHECK_REGIONCK_H */
