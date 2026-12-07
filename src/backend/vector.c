#include "backend/cfg.h"

#include <stdlib.h>

static bool sc_vector_def(ScLirOp op) {
    return op == LIR_VSPLAT || op == LIR_VLOAD || op == LIR_VBINARY;
}

static void sc_scalar_binary(ScLirBlock *block, ScLirOp op, uint32_t dst, uint32_t a, uint32_t b) {
    sc_lir_append(block, (ScLirInst){ .op = op, .dst = dst, .a = a, .b = b, .dst2 = SC_VREG_NONE });
}

static uint32_t sc_lane_address(ScLirFunc *fn, ScLirBlock *block, uint32_t base, uint8_t lane, uint8_t size) {
    if (lane == 0) return base;
    uint32_t offset = fn->vreg_count++;
    sc_lir_append(block, (ScLirInst){ .op = LIR_CONST, .dst = offset, .imm = lane * size,
                                    .a = SC_VREG_NONE, .b = SC_VREG_NONE, .dst2 = SC_VREG_NONE });
    uint32_t address = fn->vreg_count++;
    sc_scalar_binary(block, LIR_ADD, address, base, offset);
    return address;
}

static void sc_scalarize(ScLirFunc *fn, ScLirBlock *block, const ScLirInst *ins, const uint32_t *base) {
    if (ins->op == LIR_VSUM) {
        bool narrow = ins->lane_bytes == 4;
        uint32_t sum = base[ins->a];
        for (uint8_t lane = 1; lane < ins->vector_lanes; ++lane) {
            uint32_t dst = !narrow && lane + 1 == ins->vector_lanes ? ins->dst : fn->vreg_count++;
            sc_scalar_binary(block, LIR_ADD, dst, sum, base[ins->a] + lane);
            sum = dst;
        }
        if (narrow) {
            uint32_t mask = fn->vreg_count++;
            sc_lir_append(block, (ScLirInst){ .op = LIR_CONST, .dst = mask, .imm = UINT32_MAX,
                                           .a = SC_VREG_NONE, .b = SC_VREG_NONE, .dst2 = SC_VREG_NONE });
            sc_scalar_binary(block, LIR_AND, ins->dst, sum, mask);
        }
        return;
    }

    /* The supported operations depend only on the low lane-width bits.
     * Scalar LOAD provides the widening and STORE truncates to lane width. */
    for (uint8_t lane = 0; lane < ins->vector_lanes; ++lane) {
        ScLirInst scalar = { .dst = SC_VREG_NONE, .a = SC_VREG_NONE, .b = SC_VREG_NONE, .dst2 = SC_VREG_NONE };
        switch (ins->op) {
            case LIR_VSPLAT:
                scalar.op = LIR_COPY;
                scalar.dst = base[ins->dst] + lane;
                scalar.a = ins->a;
                break;
            case LIR_VLOAD:
                scalar.op = LIR_LOAD;
                scalar.dst = base[ins->dst] + lane;
                scalar.a = sc_lane_address(fn, block, ins->a, lane, ins->size_bytes);
                scalar.size_bytes = ins->size_bytes;
                scalar.is_unsigned = ins->is_unsigned;
                break;
            case LIR_VSTORE:
                scalar.op = LIR_STORE;
                scalar.a = sc_lane_address(fn, block, ins->a, lane, ins->size_bytes);
                scalar.b = base[ins->b] + lane;
                scalar.size_bytes = ins->size_bytes;
                break;
            case LIR_VBINARY:
                scalar.op = (ScLirOp)ins->imm;
                scalar.dst = base[ins->dst] + lane;
                scalar.a = base[ins->a] + lane;
                scalar.b = base[ins->b] + lane;
                scalar.mutable_def = ins->mutable_def;
                break;
            default:
                abort();
        }
        sc_lir_append(block, scalar);
    }
}

/* M9a retains an executable path through the existing scalar encoders.
 * Expand lanes only at the boundary to the scalar optimization pipeline. */
void sc_lir_legalize_vectors(ScLirFunc *fn) {
    if (!fn->has_vectors) return;
    uint32_t count = fn->vreg_count;
    uint32_t *base = malloc(count * sizeof(*base));
    if (base == nullptr) abort();
    for (uint32_t v = 0; v < count; ++v) base[v] = SC_VREG_NONE;

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (sc_vector_def(ins->op) && base[ins->dst] == SC_VREG_NONE) {
                base[ins->dst] = fn->vreg_count;
                fn->vreg_count += ins->vector_lanes;
            }
        }
    }

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *block = &fn->blocks[b];
        ScLirBlock lowered = { .id = block->id, .term = block->term };
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (ins->vector_lanes != 0) sc_scalarize(fn, &lowered, ins, base);
            else sc_lir_append(&lowered, *ins);
        }
        free(block->insts);
        *block = lowered;
    }

    free(base);
    fn->has_vectors = false;
}
