#ifndef SC_FRONT_LEX_H
#define SC_FRONT_LEX_H

#include "common/diag.h"
#include "common/intern.h"
#include "common/span.h"
#include "front/token.h"

void sc_tokvec_init(ScTokenVec *v);
void sc_tokvec_destroy(ScTokenVec *v);
void sc_tokvec_push(ScTokenVec *v, ScToken tok);

bool sc_lex_is_pp_number(const char *text, size_t len);

/* The warning for a `//` comment that takes in the next line. */
static inline void sc_lex_warn_long_comment(ScDiagEngine *diag, ScSpan span) {
    sc_diag_emit(diag, SC_DIAG_WARNING, "SC0106", span, "this comment ends in `\\`, so the next line is part of it", nullptr, 0,
                 nullptr, "Remove the `\\` if the next line is code.");
}

[[nodiscard]] bool sc_lex_file(ScSourceManager *srcmgr,
                               ScInterner *intern,
                               ScDiagEngine *diag,
                               ScFileId file_id,
                               ScTokenVec *out_tokens);

#endif /* SC_FRONT_LEX_H */
