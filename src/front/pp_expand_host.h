#ifndef SC_FRONT_PP_EXPAND_HOST_H
#define SC_FRONT_PP_EXPAND_HOST_H

#include "front/pp_expand.h"
#include "pp_expand_sc.h" /* Generated from pp_expand.sc by the bootstrap. */

/* For pp_wf_test, which checks what holds in the middle of an expansion. The compiler does
 * not use it, and stage 0's pp_expand.c does not have it. */

/* Called each time the module stops, before it gets its answer. It can only look. */
typedef void (*ScPpWatchFn)(void *context, const struct PmRun *run, const struct PmTables *tables, enum PmStatus status);
void sc_pp_expander_watch(ScPpExpander *pp, ScPpWatchFn watch, void *context);

/* The token `at` of an expansion under way, as the module numbers them. */
[[nodiscard]] const ScPpToken *sc_pp_expander_item(const ScPpExpander *pp, size_t at);

#endif /* SC_FRONT_PP_EXPAND_HOST_H */
