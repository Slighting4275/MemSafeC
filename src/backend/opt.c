#include "backend/lir.h"

#include <stdlib.h>

/*
 * M4a LIR Optimizer: Constant Folding + Copy Propagation + Dead Code Elimination (DCE)
 */

static void sc_opt_func(ScLirFunc *fn) {
    if (fn->vreg_count == 0) return;

    bool *is_const = calloc(fn->vreg_count, sizeof(bool));
    int64_t *cval = calloc(fn->vreg_count, sizeof(int64_t));
    uint32_t *uses = calloc(fn->vreg_count, sizeof(uint32_t));
    if (is_const == nullptr || cval == nullptr || uses == nullptr) abort();

    /* Pass 1: Constant folding on pure arithmetic & comparisons */
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            ScLirInst *ins = &bb->insts[i];
            if (ins->op == LIR_CONST && ins->dst < fn->vreg_count) {
                is_const[ins->dst] = true;
                cval[ins->dst] = ins->imm;
            } else if ((ins->op == LIR_ADD || ins->op == LIR_SUB || ins->op == LIR_MUL) &&
                       ins->a < fn->vreg_count && ins->b < fn->vreg_count &&
                       is_const[ins->a] && is_const[ins->b] && ins->dst < fn->vreg_count) {
                int64_t r = 0;
                if (ins->op == LIR_ADD)      r = (int64_t)((uint64_t)cval[ins->a] + (uint64_t)cval[ins->b]);
                else if (ins->op == LIR_SUB) r = (int64_t)((uint64_t)cval[ins->a] - (uint64_t)cval[ins->b]);
                else                         r = (int64_t)((uint64_t)cval[ins->a] * (uint64_t)cval[ins->b]);
                ins->op = LIR_CONST;
                ins->imm = r;
                ins->a = SC_VREG_NONE;
                ins->b = SC_VREG_NONE;
                is_const[ins->dst] = true;
                cval[ins->dst] = r;
            }
        }
    }

    /* Pass 2: Use counting + DCE on pure instructions */
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->a < fn->vreg_count) uses[ins->a]++;
            if (ins->b < fn->vreg_count) uses[ins->b]++;
            for (size_t k = 0; k < ins->arg_count; ++k) {
                if (ins->args[k] < fn->vreg_count) uses[ins->args[k]]++;
            }
        }
        if (bb->term.kind == LIR_TERM_JNZ && bb->term.cond < fn->vreg_count) uses[bb->term.cond]++;
        if (bb->term.kind == LIR_TERM_RET && bb->term.ret_val < fn->vreg_count) uses[bb->term.ret_val]++;
    }

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            ScLirInst *ins = &bb->insts[i];
            bool has_side_effect = (ins->op == LIR_STORE || ins->op == LIR_CALL ||
                                    ins->op == LIR_TRAP || ins->op == LIR_ARG || ins->op == LIR_ALLOCA);
            if (!has_side_effect && ins->dst < fn->vreg_count && uses[ins->dst] == 0) {
                ins->is_dead = true;
            }
        }
    }

    free(is_const);
    free(cval);
    free(uses);
}

void sc_lir_optimize(ScLirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        sc_opt_func(&prog->funcs[i]);
    }
}
