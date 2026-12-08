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
