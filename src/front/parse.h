#ifndef SC_FRONT_PARSE_H
#define SC_FRONT_PARSE_H

#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "front/ast.h"
#include "front/token.h"

[[nodiscard]] bool sc_parse(ScArena *arena,
                            ScInterner *intern,
                            ScDiagEngine *diag,
                            const ScTokenVec *tokens,
                            ScTranslationUnit *out_tu);

#endif /* SC_FRONT_PARSE_H */
