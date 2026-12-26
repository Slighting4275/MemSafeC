#ifndef SC_FRONT_PP_H
#define SC_FRONT_PP_H

#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "common/span.h"
#include "common/target.h"
#include "front/lex.h"

typedef struct ScPpOptions {
    const char *const *include_dirs;
    size_t include_dir_count;
    const char *const *tu_include_dirs;
    size_t tu_include_dir_count;
    const ScTargetInfo *target; /* Sets the types of the <stdint.h> limits; null for the host. */
} ScPpOptions;

[[nodiscard]] bool sc_preprocess_file(ScArena *arena,
                                      ScSourceManager *srcmgr,
                                      ScInterner *intern,
                                      ScDiagEngine *diag,
                                      ScFileId root_file,
                                      const ScPpOptions *opts,
                                      ScTokenVec *out_tokens);

#endif /* SC_FRONT_PP_H */
