#ifndef SC_BACKEND_CFG_H
#define SC_BACKEND_CFG_H

#include "backend/lir.h"
#include "common/bitset.h"

typedef struct ScLirCfg {
    uint32_t count;
    uint32_t reachable;
    uint32_t *rpo;
    uint32_t *order;
    uint32_t *pred_start;
    uint32_t *preds;
    uint32_t *idom;
} ScLirCfg;

/* What one function's live instructions do to each vreg. defs counts writes, with a
 * mutable_def write counted twice, so defs == 1 means exactly one SSA definition.
 * uses counts reads by instructions (a selected index operand included) and by
 * terminators. block and index place the last write. */
typedef struct ScLirValue {
    uint32_t defs, uses, block, index;
} ScLirValue;

void sc_lir_count_values(const ScLirFunc *fn, ScLirValue *values);
ScLirValue *sc_lir_values(ScArena *arena, const ScLirFunc *fn);
const ScLirInst *sc_lir_single_def(const ScLirFunc *fn, const ScLirValue *values, uint32_t v);
/* Marks pure instructions whose result has no uses dead; true if any changed.
 * Recount values before calling again. */
bool sc_lir_eliminate_unused(ScLirFunc *fn, const ScLirValue *values);

size_t sc_lir_successors(const ScLirTerm *term, uint32_t out[2]);
ScLirCfg sc_lir_build_cfg(ScArena *arena, const ScLirFunc *fn);
bool sc_lir_dominates(const ScLirCfg *cfg, uint32_t a, uint32_t b);
bool sc_lir_natural_loop(const ScLirCfg *cfg, uint32_t header, ScBitSet *members, uint32_t *work);
uint32_t sc_lir_add_block(ScLirFunc *fn);
void sc_lir_append(ScLirBlock *block, ScLirInst inst);
void sc_lir_promote_stack(ScLirFunc *fn);
void sc_lir_inline(ScArena *arena, ScLirProgram *prog, const ScTargetInfo *target, bool *changed);
void sc_lir_hoist_loops(ScLirFunc *fn);
void sc_lir_rotate_loops(ScLirFunc *fn);

#endif
