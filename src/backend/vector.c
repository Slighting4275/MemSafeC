#include "backend/cfg.h"

uint8_t sc_lir_simd_width(const ScLirInst *ins) {
    if (ins->op == LIR_VSPLAT || ins->op == LIR_VPAIR_ACCUM) return 1;
    if (ins->op != LIR_VLOAD && ins->op != LIR_VBINARY && ins->op != LIR_VDOT_ACCUM) return 0;
    return ins->vector_lanes * ins->lane_bytes > 16 ? 2 : 1;
}

/* The scalar continuation already handles the whole trip count if entered
 * directly. Remove the SIMD edges before retrying register allocation. */
void sc_lir_disable_vectors(ScArena *arena, ScLirFunc *fn) {
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *block = &fn->blocks[b];
        if (block->simd_tail_plus_one == 0 || block->term.kind == LIR_TERM_NONE) continue;
        block->term = (ScLirTerm){ .kind = LIR_TERM_JMP, .target = block->simd_tail_plus_one - 1 };
        block->simd_tail_plus_one = 0;
    }
    ScLirCfg cfg = sc_lir_build_cfg(arena, fn);
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        if (cfg.order[b] != SC_VREG_NONE) continue;
        ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) block->insts[i].is_dead = true;
        block->term.kind = LIR_TERM_NONE;
    }
    fn->has_vectors = false;
}
