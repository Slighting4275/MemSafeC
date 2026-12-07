#include "backend/cfg.h"

#include <stdlib.h>

/*
 * M4a LIR Optimizer: Constant Folding + Algebraic Peepholes + Copy Propagation + DCE
 */

static uint32_t opt_resolve_copy(uint32_t v, const uint32_t *copy_of, uint32_t n) {
    uint32_t steps = 0;
    while (v < n && copy_of[v] != SC_VREG_NONE && steps < 64) {
        v = copy_of[v];
        steps++;
    }
    return v;
}

static void sc_opt_func(ScLirFunc *fn) {
    uint32_t n = fn->vreg_count;
    if (n == 0) return;

    uint32_t *defs = calloc(n, sizeof(uint32_t));
    bool *is_const = calloc(n, sizeof(bool));
    int64_t *cval = calloc(n, sizeof(int64_t));
    uint32_t *copy_of = malloc(n * sizeof(uint32_t));
    uint32_t *uses = calloc(n, sizeof(uint32_t));
    if (defs == nullptr || is_const == nullptr || cval == nullptr || copy_of == nullptr || uses == nullptr) abort();

    for (uint32_t v = 0; v < n; ++v) copy_of[v] = SC_VREG_NONE;

    /* Count definitions per vreg so folding/copy-prop only apply to single-def (SSA) vregs */
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (!ins->is_dead && ins->dst < n) {
                defs[ins->dst] += ins->mutable_def ? 2u : 1u;
            }
            if (!ins->is_dead &&
                (ins->op == LIR_CALL || ins->op == LIR_CALL_INDIRECT ||
                 ins->op == LIR_CKD_ADD || ins->op == LIR_CKD_SUB || ins->op == LIR_CKD_MUL) &&
                ins->dst2 < n) {
                defs[ins->dst2]++;
            }
        }
    }

    /* Pass 1: Constant folding (arithmetic + comparisons) & algebraic peepholes */
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;

            if (ins->op == LIR_CONST && ins->dst < n && defs[ins->dst] == 1) {
                is_const[ins->dst] = true;
                cval[ins->dst] = ins->imm;
                continue;
            }

            if (ins->op == LIR_COPY && ins->dst < n && ins->a < n &&
                defs[ins->dst] == 1 && defs[ins->a] == 1) {
                copy_of[ins->dst] = ins->a;
                if (is_const[ins->a]) {
                    is_const[ins->dst] = true;
                    cval[ins->dst] = cval[ins->a];
                }
                continue;
            }

            if (ins->dst >= n || defs[ins->dst] != 1 || ins->trap_ovf) continue;

            bool a_c = ins->a < n && is_const[ins->a];
            bool b_c = ins->b < n && is_const[ins->b];

            /* Unary constant folding */
            if (a_c) {
                bool ufolded = true;
                int64_t r = 0;
                uint64_t ua = (uint64_t)cval[ins->a];
                switch (ins->op) {
                    case LIR_NEG:     r = (int64_t)(0ULL - ua); break;
                    case LIR_NOT:     r = (ua == 0ULL) ? 1 : 0; break;
                    case LIR_CLZ64:   r = (ua == 0ULL) ? 64 : (int64_t)__builtin_clzll(ua); break;
                    case LIR_CTZ64:   r = (ua == 0ULL) ? 64 : (int64_t)__builtin_ctzll(ua); break;
                    case LIR_BSWAP64: r = (int64_t)__builtin_bswap64(ua); break;
                    case LIR_ABS_I64: r = (cval[ins->a] < 0) ? (int64_t)(0ULL - ua) : cval[ins->a]; break;
                    default:          ufolded = false; break;
                }
                if (ufolded) {
                    ins->op = LIR_CONST;
                    ins->imm = r;
                    ins->a = SC_VREG_NONE;
                    ins->b = SC_VREG_NONE;
                    is_const[ins->dst] = true;
                    cval[ins->dst] = r;
                    continue;
                }
            }

            if (a_c && b_c) {
                bool folded = true;
                int64_t r = 0;
                int64_t va = cval[ins->a];
                int64_t vb = cval[ins->b];
                uint64_t ua = (uint64_t)va;
                uint64_t ub = (uint64_t)vb;
                switch (ins->op) {
                    case LIR_ADD:    r = (int64_t)(ua + ub); break;
                    case LIR_SUB:    r = (int64_t)(ua - ub); break;
                    case LIR_MUL:    r = (int64_t)(ua * ub); break;
                    case LIR_SDIV:
                        if (vb != 0 && !(va == INT64_MIN && vb == -1)) r = va / vb;
                        else folded = false;
                        break;
                    case LIR_SREM:
                        if (vb != 0 && !(va == INT64_MIN && vb == -1)) r = va % vb;
                        else folded = false;
                        break;
                    case LIR_UDIV:
                        if (ub != 0ULL) r = (int64_t)(ua / ub);
                        else folded = false;
                        break;
                    case LIR_UREM:
                        if (ub != 0ULL) r = (int64_t)(ua % ub);
                        else folded = false;
                        break;
                    case LIR_AND:    r = va & vb; break;
                    case LIR_OR:     r = va | vb; break;
                    case LIR_XOR:    r = va ^ vb; break;
                    case LIR_SHL:    r = (vb >= 0 && vb < 64) ? (int64_t)(ua << ub) : 0; break;
                    case LIR_SHR:    r = (vb >= 0 && vb < 64) ? (int64_t)(ua >> ub) : 0; break;
                    case LIR_SAR:    r = (vb >= 0 && vb < 64) ? (va >> vb) : 0; break;
                    case LIR_ROTL64: {
                        uint64_t s = ub & 63ULL;
                        r = (int64_t)(s == 0 ? ua : ((ua << s) | (ua >> (64ULL - s))));
                        break;
                    }
                    case LIR_ROTR64: {
                        uint64_t s = ub & 63ULL;
                        r = (int64_t)(s == 0 ? ua : ((ua >> s) | (ua << (64ULL - s))));
                        break;
                    }
                    case LIR_CMP_EQ: r = (va == vb) ? 1 : 0; break;
                    case LIR_CMP_NE: r = (va != vb) ? 1 : 0; break;
                    case LIR_CMP_LT: r = (va < vb) ? 1 : 0; break;
                    case LIR_CMP_LE: r = (va <= vb) ? 1 : 0; break;
                    case LIR_CMP_GT: r = (va > vb) ? 1 : 0; break;
                    case LIR_CMP_GE: r = (va >= vb) ? 1 : 0; break;
                    case LIR_UCMP_LT: r = (ua < ub) ? 1 : 0; break;
                    case LIR_UCMP_LE: r = (ua <= ub) ? 1 : 0; break;
                    case LIR_UCMP_GT: r = (ua > ub) ? 1 : 0; break;
                    case LIR_UCMP_GE: r = (ua >= ub) ? 1 : 0; break;
                    case LIR_MIN_I64: r = (va < vb) ? va : vb; break;
                    case LIR_MAX_I64: r = (va > vb) ? va : vb; break;
                    default:         folded = false; break;
                }
                if (folded) {
                    ins->op = LIR_CONST;
                    ins->imm = r;
                    ins->a = SC_VREG_NONE;
                    ins->b = SC_VREG_NONE;
                    is_const[ins->dst] = true;
                    cval[ins->dst] = r;
                    continue;
                }
            }

            /* Algebraic & identity peepholes */
            if ((ins->op == LIR_ADD || ins->op == LIR_OR || ins->op == LIR_XOR) &&
                b_c && cval[ins->b] == 0 && ins->a < n) {
                ins->op = LIR_COPY;
                ins->b = SC_VREG_NONE;
                if (defs[ins->a] == 1) copy_of[ins->dst] = ins->a;
            } else if ((ins->op == LIR_ADD || ins->op == LIR_OR || ins->op == LIR_XOR) &&
                       a_c && cval[ins->a] == 0 && ins->b < n) {
                ins->op = LIR_COPY;
                ins->a = ins->b;
                ins->b = SC_VREG_NONE;
                if (defs[ins->a] == 1) copy_of[ins->dst] = ins->a;
            } else if ((ins->op == LIR_SUB || ins->op == LIR_SHL || ins->op == LIR_SHR ||
                        ins->op == LIR_SAR || ins->op == LIR_ROTL64 || ins->op == LIR_ROTR64) &&
                       b_c && cval[ins->b] == 0 && ins->a < n) {
                ins->op = LIR_COPY;
                ins->b = SC_VREG_NONE;
                if (defs[ins->a] == 1) copy_of[ins->dst] = ins->a;
            } else if ((ins->op == LIR_MUL || ins->op == LIR_SDIV || ins->op == LIR_UDIV) &&
                       b_c && cval[ins->b] == 1 && ins->a < n) {
                ins->op = LIR_COPY;
                ins->b = SC_VREG_NONE;
                if (defs[ins->a] == 1) copy_of[ins->dst] = ins->a;
            } else if (ins->op == LIR_MUL && a_c && cval[ins->a] == 1 && ins->b < n) {
                ins->op = LIR_COPY;
                ins->a = ins->b;
                ins->b = SC_VREG_NONE;
                if (defs[ins->a] == 1) copy_of[ins->dst] = ins->a;
            } else if (((ins->op == LIR_MUL || ins->op == LIR_AND) &&
                        ((a_c && cval[ins->a] == 0) || (b_c && cval[ins->b] == 0))) ||
                       ((ins->op == LIR_SREM || ins->op == LIR_UREM) && b_c && cval[ins->b] == 1)) {
                ins->op = LIR_CONST;
                ins->imm = 0;
                ins->a = SC_VREG_NONE;
                ins->b = SC_VREG_NONE;
                is_const[ins->dst] = true;
                cval[ins->dst] = 0;
            } else if (ins->a < n && ins->a == ins->b && defs[ins->a] == 1) {
                if (ins->op == LIR_SUB || ins->op == LIR_XOR || ins->op == LIR_CMP_NE ||
                    ins->op == LIR_CMP_LT || ins->op == LIR_CMP_GT ||
                    ins->op == LIR_UCMP_LT || ins->op == LIR_UCMP_GT) {
                    ins->op = LIR_CONST;
                    ins->imm = 0;
                    ins->a = SC_VREG_NONE;
                    ins->b = SC_VREG_NONE;
                    is_const[ins->dst] = true;
                    cval[ins->dst] = 0;
                } else if (ins->op == LIR_CMP_EQ || ins->op == LIR_CMP_LE || ins->op == LIR_CMP_GE ||
                           ins->op == LIR_UCMP_LE || ins->op == LIR_UCMP_GE) {
                    ins->op = LIR_CONST;
                    ins->imm = 1;
                    ins->a = SC_VREG_NONE;
                    ins->b = SC_VREG_NONE;
                    is_const[ins->dst] = true;
                    cval[ins->dst] = 1;
                } else if (ins->op == LIR_AND || ins->op == LIR_OR) {
                    ins->op = LIR_COPY;
                    ins->b = SC_VREG_NONE;
                    copy_of[ins->dst] = ins->a;
                }
            }
        }
    }

    /* Pass 2: Copy propagation */
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            if (ins->a < n) ins->a = opt_resolve_copy(ins->a, copy_of, n);
            if (ins->b < n) ins->b = opt_resolve_copy(ins->b, copy_of, n);
            for (size_t k = 0; k < ins->arg_count; ++k) {
                if (ins->args[k] < n) ins->args[k] = opt_resolve_copy(ins->args[k], copy_of, n);
            }
        }
        if (bb->term.kind == LIR_TERM_JNZ && bb->term.cond < n) {
            bb->term.cond = opt_resolve_copy(bb->term.cond, copy_of, n);
            if (is_const[bb->term.cond]) {
                uint32_t chosen = cval[bb->term.cond] != 0 ? bb->term.target : bb->term.false_target;
                bb->term.kind = LIR_TERM_JMP;
                bb->term.target = chosen;
                bb->term.cond = SC_VREG_NONE;
            }
        }
        if (bb->term.kind == LIR_TERM_RET && bb->term.ret_val < n) {
            bb->term.ret_val = opt_resolve_copy(bb->term.ret_val, copy_of, n);
        }
        if (bb->term.kind == LIR_TERM_RET && bb->term.ret_val2 < n) {
            bb->term.ret_val2 = opt_resolve_copy(bb->term.ret_val2, copy_of, n);
        }
    }

    /* Pass 2.5: CFG reachability BFS from block 0 (prune unreachable blocks after const-branch folding) */
    if (fn->block_count > 1) {
        bool *reach = calloc(fn->block_count, sizeof(bool));
        uint32_t *q = malloc(fn->block_count * sizeof(uint32_t));
        if (reach == nullptr || q == nullptr) abort();
        uint32_t qh = 0, qt = 0;
        reach[0] = true;
        q[qt++] = 0;
        while (qh < qt) {
            uint32_t cur = q[qh++];
            const ScLirTerm t = fn->blocks[cur].term;
            if (t.kind == LIR_TERM_JMP) {
                if (t.target < fn->block_count && !reach[t.target]) {
                    reach[t.target] = true;
                    q[qt++] = t.target;
                }
            } else if (t.kind == LIR_TERM_JNZ) {
                if (t.target < fn->block_count && !reach[t.target]) {
                    reach[t.target] = true;
                    q[qt++] = t.target;
                }
                if (t.false_target < fn->block_count && !reach[t.false_target]) {
                    reach[t.false_target] = true;
                    q[qt++] = t.false_target;
                }
            }
        }
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            if (!reach[b]) {
                ScLirBlock *bb = &fn->blocks[b];
                for (size_t i = 0; i < bb->inst_count; ++i) {
                    bb->insts[i].is_dead = true;
                }
                bb->term.kind = LIR_TERM_NONE;
            }
        }
        free(reach);
        free(q);
    }

    /* Pass 3: Use counting + DCE on pure instructions */
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            if (ins->a < n) uses[ins->a]++;
            if (ins->b < n) uses[ins->b]++;
            for (size_t k = 0; k < ins->arg_count; ++k) {
                if (ins->args[k] < n) uses[ins->args[k]]++;
            }
        }
        if (bb->term.kind == LIR_TERM_JNZ && bb->term.cond < n) uses[bb->term.cond]++;
        if (bb->term.kind == LIR_TERM_RET && bb->term.ret_val < n) uses[bb->term.ret_val]++;
        if (bb->term.kind == LIR_TERM_RET && bb->term.ret_val2 < n) uses[bb->term.ret_val2]++;
    }

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            bool has_side_effect = (ins->op == LIR_STORE || ins->op == LIR_LOAD ||
                                    ins->op == LIR_SDIV || ins->op == LIR_SREM ||
                                    ins->op == LIR_UDIV || ins->op == LIR_UREM || ins->op == LIR_CALL ||
                                    ins->op == LIR_CALL_INDIRECT ||
                                    ins->op == LIR_SYSCALL_WRITE ||
                                    ins->op == LIR_SYSCALL_READ ||
                                    ins->op == LIR_SYSCALL_MMAP ||
                                    ins->op == LIR_SYSCALL_MUNMAP ||
                                    ins->op == LIR_SYSCALL_EXIT ||
                                    ins->op == LIR_SYSCALL_CLOCK_NS ||
                                    ins->op == LIR_SYSCALL_OPENAT ||
                                    ins->op == LIR_SYSCALL_READ_FD ||
                                    ins->op == LIR_SYSCALL_WRITE_FD ||
                                    ins->op == LIR_SYSCALL_CLOSE ||
                                    ins->op == LIR_SYSCALL_GETPID ||
                                    ins->op == LIR_SYSCALL_GETRANDOM ||
                                    ins->op == LIR_SYSCALL_NANOSLEEP ||
                                    ins->op == LIR_SYSCALL_UNLINKAT ||
                                    ins->op == LIR_SYSCALL_RENAMEAT2 ||
                                    ins->op == LIR_CKD_ADD || ins->op == LIR_CKD_SUB || ins->op == LIR_CKD_MUL ||
                                    ins->op == LIR_TRAP || ins->op == LIR_ARG || ins->op == LIR_ALLOCA ||
                                    ins->trap_ovf);
            if (!has_side_effect && ins->dst < n && uses[ins->dst] == 0) {
                ins->is_dead = true;
            }
        }
    }

    free(defs);
    free(is_const);
    free(cval);
    free(copy_of);
    free(uses);
}

void sc_lir_optimize(ScLirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        ScLirFunc *fn = &prog->funcs[i];
        sc_opt_func(fn);
        sc_lir_promote_stack(fn);
        sc_opt_func(fn);
        sc_lir_hoist_loops(fn);
        sc_opt_func(fn);
        sc_lir_rotate_loops(fn);
    }
}
