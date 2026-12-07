#include "backend/lir.h"

/*
 * M4a Stack Frame & Register Slot Allocator
 *
 * Assigns deterministic, 16-byte-aligned negative FP offsets for every live
 * virtual register and LIR_ALLOCA stack buffer, reserving target shadow space
 * (32 bytes on Win64) for calls.
 */

static uint32_t ra_align_up(uint32_t v, uint32_t a) {
    uint32_t rem = v % a;
    return rem == 0 ? v : v + (a - rem);
}

void sc_lir_regalloc(ScArena *arena, const ScTargetInfo *target, ScLirProgram *prog) {
    for (size_t fi = 0; fi < prog->func_count; ++fi) {
        ScLirFunc *fn = &prog->funcs[fi];
        uint32_t n = fn->vreg_count;
        fn->ra.vreg_to_slot = n > 0 ? sc_arena_alloc_array(arena, int32_t, n) : nullptr;
        fn->ra.alloca_slot = n > 0 ? sc_arena_alloc_array(arena, int32_t, n) : nullptr;

        uint32_t cur_off = 0;

        /* Allocate stack buffers for LIR_ALLOCA first */
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            const ScLirBlock *bb = &fn->blocks[b];
            for (size_t i = 0; i < bb->inst_count; ++i) {
                const ScLirInst *ins = &bb->insts[i];
                if (ins->is_dead) continue;
                if (ins->op == LIR_ALLOCA && ins->dst < n) {
                    uint32_t sz = ins->imm > 0 ? (uint32_t)ins->imm : 8;
                    sz = ra_align_up(sz, 8);
                    cur_off += sz;
                    fn->ra.alloca_slot[ins->dst] = -(int32_t)cur_off;
                }
            }
        }

        /* Assign 8-byte home slots for every vreg */
        for (uint32_t v = 0; v < n; ++v) {
            cur_off += 8;
            fn->ra.vreg_to_slot[v] = -(int32_t)cur_off;
        }

        /* Add Win64 32-byte shadow space and align frame to 16 bytes */
        cur_off += target->shadow_space;
        fn->ra.frame_size = ra_align_up(cur_off, 16);
    }
}
