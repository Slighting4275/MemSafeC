#ifndef SC_FRONT_LEX_H
#define SC_FRONT_LEX_H

#include "common/diag.h"
#include "common/intern.h"
#include "common/span.h"
#include "front/token.h"

void sc_tokvec_init(ScTokenVec *v);
void sc_tokvec_destroy(ScTokenVec *v);
void sc_tokvec_push(ScTokenVec *v, ScToken tok);

[[nodiscard]] bool sc_lex_file(ScSourceManager *srcmgr,
                               ScInterner *intern,
                               ScDiagEngine *diag,
                               ScFileId file_id,
                               ScTokenVec *out_tokens);

#endif /* SC_FRONT_LEX_H */
