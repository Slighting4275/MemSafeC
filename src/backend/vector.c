#include "backend/cfg.h"

uint8_t sc_lir_vector_bytes(const ScTargetInfo *target) {
    return target->x86_avx2 ? 32 : 16;
}

uint8_t sc_lir_simd_width(const ScLirInst *ins, uint8_t vector_bytes) {
    if (ins->op == LIR_VSPLAT || ins->op == LIR_VINSERT_LOW || ins->op == LIR_VPAIR_ACCUM ||
        ins->op == LIR_VPEAK_ACCUM || ins->op == LIR_VTRUNC_BYTE || ins->op == LIR_VF32_INDEX_LOAD ||
        ins->op == LIR_VBYTE_WEIGHTED || ins->op == LIR_VBYTE_SUM_ACC ||
        ins->op == LIR_VBYTE_EXTREME) return 1;
    if (ins->op != LIR_VLOAD && ins->op != LIR_VBINARY && ins->op != LIR_VDOT_ACCUM) return 0;
    return ins->vector_lanes * ins->lane_bytes > vector_bytes ? 2 : 1;
}

/* The scalar continuation already handles the whole trip count if entered
 * directly. Remove the SIMD edges before retrying register allocation. */
void sc_lir_disable_vectors(ScArena *arena, ScLirFunc *fn) {
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *block = &fn->blocks[b];
        if (block->simd_tail_plus_one == 0 || block->term.kind == LIR_TERM_NONE) continue;
        block->term = (ScLirTerm){ .kind = LIR_TERM_JMP, .target = block->simd_tail_plus_one - 1,
                                   .location = block->term.location };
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
    fn->has_planar_vectors = false;
    fn->has_byte_metrics = false;
}
