#include "backend/lir.h"

#include <stdlib.h>

/*
 * M4a Loop-Aware Linear-Scan Register & Stack Frame Allocator
 *
 * Computes live intervals [start, end] for every virtual register, extends
 * intervals across all backward loop edges, sorts intervals by start point,
 * and allocates callee-saved physical registers via linear scan:
 *   - x86-64:  5 regs (rbx, r12..r15)
 *   - AArch64: 8 regs (x19..x26)
 * Spilling remaining vregs to 16-byte-aligned negative FP slots.
 */

static constexpr int SC_MAX_CALLEE_REGS = 8;

static uint32_t ra_align_up(uint32_t v, uint32_t a) {
    uint32_t rem = v % a;
    return rem == 0 ? v : v + (a - rem);
}

typedef struct RaInterval {
    uint32_t vreg;
    uint32_t start;
    uint32_t end;
} RaInterval;

static int cmp_interval(const void *a, const void *b) {
    const RaInterval *ia = a;
    const RaInterval *ib = b;
    if (ia->start != ib->start) return ia->start < ib->start ? -1 : 1;
    return ia->end < ib->end ? -1 : (ia->end > ib->end ? 1 : 0);
}

static void ra_assign_regs(ScArena *arena, ScLirFunc *fn, int num_regs) {
    uint32_t n = fn->vreg_count;
    fn->ra.vreg_to_reg = n > 0 ? sc_arena_alloc_array(arena, int8_t, n) : nullptr;
    for (uint32_t v = 0; v < n; ++v) {
        fn->ra.vreg_to_reg[v] = -1;
    }
    if (n == 0 || fn->block_count == 0) return;

    uint32_t *start = malloc(n * sizeof(uint32_t));
    uint32_t *end = calloc(n, sizeof(uint32_t));
    uint32_t *bb_start = calloc(fn->block_count, sizeof(uint32_t));
    uint32_t *bb_end = calloc(fn->block_count, sizeof(uint32_t));
    if (start == nullptr || end == nullptr || bb_start == nullptr || bb_end == nullptr) abort();
    for (uint32_t v = 0; v < n; ++v) start[v] = UINT32_MAX;

    uint32_t pos = 0;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        bb_start[b] = pos + 1;
        const ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            pos++;
            if (ins->dst < n) {
                if (start[ins->dst] == UINT32_MAX) start[ins->dst] = pos;
                if (pos > end[ins->dst]) end[ins->dst] = pos;
            }
            if ((ins->op == LIR_CALL || ins->op == LIR_CALL_INDIRECT ||
                 ins->op == LIR_CKD_ADD || ins->op == LIR_CKD_SUB || ins->op == LIR_CKD_MUL) &&
                ins->dst2 < n) {
                if (start[ins->dst2] == UINT32_MAX) start[ins->dst2] = pos;
                if (pos > end[ins->dst2]) end[ins->dst2] = pos;
            }
            if (ins->a < n) {
                if (start[ins->a] == UINT32_MAX) start[ins->a] = pos;
                if (pos > end[ins->a]) end[ins->a] = pos;
            }
            if (ins->b < n) {
                if (start[ins->b] == UINT32_MAX) start[ins->b] = pos;
                if (pos > end[ins->b]) end[ins->b] = pos;
            }
            for (size_t k = 0; k < ins->arg_count; ++k) {
                if (ins->args[k] < n) {
                    if (start[ins->args[k]] == UINT32_MAX) start[ins->args[k]] = pos;
                    if (pos > end[ins->args[k]]) end[ins->args[k]] = pos;
                }
            }
        }
        pos++;
        if (bb->term.kind == LIR_TERM_JNZ && bb->term.cond < n && pos > end[bb->term.cond]) {
            end[bb->term.cond] = pos;
        }
        if (bb->term.kind == LIR_TERM_RET && bb->term.ret_val < n && pos > end[bb->term.ret_val]) {
            end[bb->term.ret_val] = pos;
        }
        if (bb->term.kind == LIR_TERM_RET && bb->term.ret_val2 < n && pos > end[bb->term.ret_val2]) {
            end[bb->term.ret_val2] = pos;
        }
        bb_end[b] = pos;
    }

    /* Extend live intervals across all backward loop edges (fixed-point) */
    bool changed = true;
    while (changed) {
        changed = false;
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            const ScLirTerm t = fn->blocks[b].term;
            uint32_t targets[2] = { UINT32_MAX, UINT32_MAX };
            if (t.kind == LIR_TERM_JMP) {
                targets[0] = t.target;
            } else if (t.kind == LIR_TERM_JNZ) {
                targets[0] = t.target;
                targets[1] = t.false_target;
            }
            for (int ti = 0; ti < 2; ++ti) {
                uint32_t hdr = targets[ti];
                if (hdr == UINT32_MAX || hdr > b || hdr >= fn->block_count) continue;
                uint32_t loop_s = bb_start[hdr];
                uint32_t loop_e = bb_end[b];
                for (uint32_t v = 0; v < n; ++v) {
                    if (start[v] < loop_s && end[v] >= loop_s && end[v] < loop_e) {
                        end[v] = loop_e;
                        changed = true;
                    }
                }
            }
        }
    }

    RaInterval *ivs = malloc(n * sizeof(RaInterval));
    if (ivs == nullptr) abort();
    uint32_t iv_count = 0;
    for (uint32_t v = 0; v < n; ++v) {
        if (start[v] != UINT32_MAX) {
            ivs[iv_count++] = (RaInterval){ .vreg = v, .start = start[v], .end = end[v] };
        }
    }
    if (iv_count > 1) {
        qsort(ivs, iv_count, sizeof(RaInterval), cmp_interval);
    }

    uint32_t reg_free_at[SC_MAX_CALLEE_REGS] = {};
    for (uint32_t i = 0; i < iv_count; ++i) {
        for (int r = 0; r < num_regs; ++r) {
            if (reg_free_at[r] <= ivs[i].start) {
                fn->ra.vreg_to_reg[ivs[i].vreg] = (int8_t)r;
                fn->ra.used_callee_regs |= (uint16_t)(1U << r);
                reg_free_at[r] = ivs[i].end + 1;
                break;
            }
        }
    }

    free(ivs);
    free(start);
    free(end);
    free(bb_start);
    free(bb_end);
}

void sc_lir_regalloc(ScArena *arena, const ScTargetInfo *target, ScLirProgram *prog) {
    for (size_t fi = 0; fi < prog->func_count; ++fi) {
        ScLirFunc *fn = &prog->funcs[fi];
        uint32_t n = fn->vreg_count;
        fn->ra.vreg_to_slot = n > 0 ? sc_arena_alloc_array(arena, int32_t, n) : nullptr;
        fn->ra.alloca_slot = n > 0 ? sc_arena_alloc_array(arena, int32_t, n) : nullptr;
        fn->ra.used_callee_regs = 0;

        int num_regs = 0;
        if (target->arch == SC_ARCH_X86_64)       num_regs = 5;
        else if (target->arch == SC_ARCH_AARCH64) num_regs = 8;

        if (num_regs > 0) {
            ra_assign_regs(arena, fn, num_regs);
        }

        uint32_t cur_off = 0;

        /* Reserve space at top of frame for saved callee-saved regs */
        for (int r = 0; r < num_regs; ++r) {
            if (fn->ra.used_callee_regs & (1U << r)) {
                cur_off += 8;
            }
        }

        /* Allocate stack buffers for LIR_ALLOCA */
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

        /* Assign 8-byte home slots only for spilled vregs */
        for (uint32_t v = 0; v < n; ++v) {
            if (fn->ra.vreg_to_reg != nullptr && fn->ra.vreg_to_reg[v] >= 0) {
                fn->ra.vreg_to_slot[v] = 0;
            } else {
                cur_off += 8;
                fn->ra.vreg_to_slot[v] = -(int32_t)cur_off;
            }
        }

        /* Add Win64 32-byte shadow space and align frame to 16 bytes */
        cur_off += target->shadow_space;
        fn->ra.frame_size = ra_align_up(cur_off, 16);
    }
}
