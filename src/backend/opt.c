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

static void sc_count_uses(const ScLirFunc *fn, uint32_t *uses) {
    uint32_t n = fn->vreg_count;
    for (uint32_t v = 0; v < n; ++v) uses[v] = 0;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            if (ins->a < n) uses[ins->a]++;
            if (ins->b < n) uses[ins->b]++;
            if (ins->a64_form == SC_A64_INDEXED) uses[ins->a64_index]++;
            for (size_t k = 0; k < ins->arg_count; ++k) {
                if (ins->args[k] < n) uses[ins->args[k]]++;
            }
        }
        if (bb->term.kind == LIR_TERM_JNZ && bb->term.cond < n) uses[bb->term.cond]++;
        if (bb->term.kind == LIR_TERM_RET && bb->term.ret_val < n) uses[bb->term.ret_val]++;
        if (bb->term.kind == LIR_TERM_RET && bb->term.ret_val2 < n) uses[bb->term.ret_val2]++;
    }
}

static bool sc_eliminate_unused(ScLirFunc *fn, const uint32_t *uses) {
    uint32_t n = fn->vreg_count;
    bool changed = false;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            bool has_side_effect = (ins->op == LIR_STORE || ins->op == LIR_LOAD ||
                                    ins->op == LIR_VSTORE || ins->op == LIR_VLOAD ||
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
                changed = true;
            }
        }
    }
    return changed;
}

/* Scope the width-aware peepholes to functions with integer slot promotion.
 * The general scalar and SIMD lowering paths otherwise keep their old forms. */
static void sc_fold_narrow_shifts(ScLirFunc *fn, const uint32_t *defs) {
    uint32_t n = fn->vreg_count;
    const ScLirInst **unique = calloc(n, sizeof(*unique));
    if (unique == nullptr) abort();
    bool narrow = false;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            narrow |= ins->op == LIR_EXTEND;
            if (ins->dst < n && defs[ins->dst] == 1) unique[ins->dst] = ins;
        }
    }
    if (narrow) {
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            ScLirBlock *block = &fn->blocks[b];
            for (size_t i = 0; i < block->inst_count; ++i) {
                ScLirInst *ins = &block->insts[i];
                if (ins->is_dead || (ins->op != LIR_SHR && ins->op != LIR_SAR) ||
                    ins->a >= n || ins->b >= n) continue;
                const ScLirInst *left = unique[ins->a], *shift = unique[ins->b];
                if (left == nullptr || left->op != LIR_SHL || left->b >= n ||
                    left->a >= n || defs[left->a] != 1 ||
                    shift == nullptr || shift->op != LIR_CONST) continue;
                const ScLirInst *left_shift = unique[left->b];
                if (left_shift == nullptr || left_shift->op != LIR_CONST || left_shift->imm != shift->imm ||
                    (shift->imm != 32 && shift->imm != 48 && shift->imm != 56)) continue;
                ins->is_unsigned = ins->op == LIR_SHR;
                ins->size_bytes = (uint8_t)((64 - shift->imm) / 8);
                ins->op = LIR_EXTEND;
                ins->a = left->a;
                ins->b = SC_VREG_NONE;
            }
        }
    }
    free(unique);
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

    sc_fold_narrow_shifts(fn, defs);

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

            if (ins->op == LIR_COPY && !ins->keep_copy && ins->dst < n && ins->a < n &&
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
                    case LIR_EXTEND: {
                        unsigned shift = 64 - (unsigned)ins->size_bytes * 8;
                        uint64_t low = ua << shift;
                        r = ins->is_unsigned ? (int64_t)(low >> shift) : ((int64_t)low >> shift);
                        break;
                    }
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
                    case LIR_MIN_I64: r = (ins->is_unsigned ? ua < ub : va < vb) ? va : vb; break;
                    case LIR_MAX_I64: r = (ins->is_unsigned ? ua > ub : va > vb) ? va : vb; break;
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

    for (ScLirDebugVar *var = fn->debug_vars; var != nullptr; var = var->next) {
        for (uint8_t j = 0; j < var->value_count; ++j) {
            ScLirDebugValue *value = &var->values[j];
            if (value->is_constant || value->vreg >= n) continue;
            uint32_t v = opt_resolve_copy(value->vreg, copy_of, n);
            value->vreg = v;
            if (var->has_initializer && defs[v] == 1 && is_const[v]) {
                value->is_constant = true;
                value->constant = cval[v];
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

    sc_count_uses(fn, uses);
    (void)sc_eliminate_unused(fn, uses);

    free(defs);
    free(is_const);
    free(cval);
    free(copy_of);
    free(uses);
}

typedef struct ScA64Value {
    uint32_t defs;
    const ScLirInst *literal;
    const ScLirBlock *block;
    size_t index;
} ScA64Value;

static bool a64_constant(const ScA64Value *values, uint32_t v, int64_t *value) {
    if (v == SC_VREG_NONE || values[v].defs != 1 || values[v].literal == nullptr) return false;
    *value = values[v].literal->imm;
    return true;
}

static bool a64_arithmetic_imm(int64_t value) {
    return value >= 0 && (value <= 4095 || (value <= 0xfff000 && (value & 4095) == 0));
}

/* Logical immediates are a repeated power-of-two element containing a rotated run of ones. */
static bool a64_logical_imm(uint64_t value, int64_t *encoding) {
    if (value == 0 || value == UINT64_MAX) return false;
    for (unsigned width = 2; width <= 64; width *= 2) {
        uint64_t mask = UINT64_MAX >> (64 - width);
        uint64_t element = value & mask;
        uint64_t repeated = element;
        for (unsigned bits = width; bits < 64; bits *= 2) repeated |= repeated << bits;
        if (repeated != value) continue;
        unsigned ones = (unsigned)__builtin_popcountll(element);
        for (unsigned rotation = 0; rotation < width; ++rotation) {
            uint64_t run = ((element << rotation) | (element >> ((width - rotation) % width))) & mask;
            if ((run & (run + 1)) != 0) continue;
            unsigned imms = ((~(width * 2 - 1u)) | (ones - 1u)) & 63u;
            *encoding = (int64_t)(((width == 64 ? 1u : 0u) << 12) | (rotation << 6) | imms);
            return true;
        }
        return false;
    }
    return false;
}

/* A folded expression must see the same inputs at the consumer as at its
 * definition. Promoted loop locals can be assigned more than once. */
static ScLirInst *a64_local_def(const ScA64Value *values, const ScLirBlock *block, uint32_t v) {
    if (v == SC_VREG_NONE || values[v].block != block) return nullptr;
    size_t at = values[v].index;
    ScLirInst *def = &block->insts[at];
    if (def->dst != v || def->trap_ovf) return nullptr;
    uint32_t inputs[] = { def->a, def->b };
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i) {
        uint32_t input = inputs[i];
        if (input != SC_VREG_NONE && values[input].block == block && values[input].index >= at) return nullptr;
    }
    return def;
}

static const ScLirInst *a64_shift_def(const ScA64Value *values, const ScLirBlock *block,
                                    const ScLirBlock *pred, uint32_t v) {
    const ScLirInst *def = a64_local_def(values, block, v);
    if (def == nullptr && pred != nullptr && v != SC_VREG_NONE &&
        values[v].defs == 1 && values[v].block == pred) {
        size_t at = values[v].index;
        def = &pred->insts[at];
        if (def->op != LIR_SHL || def->dst != v || def->a64_form != SC_A64_IMMEDIATE ||
            def->trap_ovf || values[def->a].block == block) return nullptr;
        /* A bounds-check edge can separate a pure shift from the byte load
         * and its consumer. Keep the check and load in their original order. */
        for (size_t i = at + 1; i < pred->inst_count; ++i) {
            const ScLirInst *next = &pred->insts[i];
            if (!next->is_dead && (next->dst == def->a || next->dst2 == def->a)) return nullptr;
        }
    }
    return def != nullptr && def->op == LIR_SHL && def->a64_form == SC_A64_IMMEDIATE ? def : nullptr;
}

static bool a64_trap_only(const ScLirBlock *block) {
    bool trap = false;
    if (block->term.kind != LIR_TERM_JMP) return false;
    for (size_t i = 0; i < block->inst_count; ++i) {
        const ScLirInst *ins = &block->insts[i];
        if (ins->is_dead) continue;
        if (ins->op != LIR_TRAP) return false;
        trap = true;
    }
    return trap;
}

/* A generated check has two CFG paths to the load because the trap block
 * carries a synthetic jump. Both paths must originate at the same block. */
static const ScLirBlock *a64_fold_predecessor(const ScLirFunc *fn, const ScLirCfg *cfg, uint32_t b) {
    uint32_t first = cfg->pred_start[b], count = cfg->pred_start[b + 1] - first;
    if (b == 0 || count == 0 || count > 2) return nullptr;
    uint32_t pred = cfg->preds[first];
    if (count == 2) {
        uint32_t other = cfg->preds[first + 1];
        if (a64_trap_only(&fn->blocks[pred])) {
            uint32_t swap = pred;
            pred = other;
            other = swap;
        }
        uint32_t via = cfg->pred_start[other];
        if (!a64_trap_only(&fn->blocks[other]) || cfg->pred_start[other + 1] != via + 1 ||
            cfg->preds[via] != pred) return nullptr;
    }
    return pred == b ? nullptr : &fn->blocks[pred];
}

static void a64_select_memory(ScLirInst *ins, const ScLirInst *address) {
    if (address == nullptr || (address->op != LIR_ADD && address->op != LIR_SUB)) return;
    unsigned width = ins->size_bytes == 0 ? 8 : ins->size_bytes;
    if (ins->vector_lanes != 0) width *= ins->vector_lanes;
    if (address->a64_form == SC_A64_IMMEDIATE) {
        int64_t offset = address->op == LIR_ADD ? address->imm : -address->imm;
        if (!((offset >= -256 && offset <= 255) ||
              (offset >= 0 && offset % width == 0 && offset / width <= 4095))) return;
        ins->a64_form = SC_A64_IMMEDIATE;
        ins->imm = offset;
    } else if (address->op == LIR_ADD &&
               (address->a64_form == SC_A64_DEFAULT ||
                (address->a64_form == SC_A64_LSL && (UINT64_C(1) << address->imm) == width))) {
        ins->a64_form = SC_A64_INDEXED;
        ins->a64_index = address->b;
        ins->imm = address->a64_form == SC_A64_LSL ? address->imm : 0;
    } else {
        return;
    }
    ins->a = address->a;
}

static bool a64_commutative(ScLirOp op) {
    return op == LIR_ADD || op == LIR_MUL || op == LIR_AND || op == LIR_OR || op == LIR_XOR ||
           op == LIR_CMP_EQ || op == LIR_CMP_NE;
}

static void a64_select_inst(ScLirInst *ins, const ScLirBlock *block, const ScLirBlock *pred,
                            const ScA64Value *values) {
    if (ins->op == LIR_LOAD || ins->op == LIR_STORE || ins->op == LIR_VLOAD || ins->op == LIR_VSTORE) {
        a64_select_memory(ins, a64_local_def(values, block, ins->a));
        return;
    }

    int64_t imm;
    bool constant = a64_constant(values, ins->b, &imm);
    if (!constant && a64_commutative(ins->op) && a64_constant(values, ins->a, &imm)) {
        uint32_t swap = ins->a;
        ins->a = ins->b;
        ins->b = swap;
        constant = true;
    }
    if (constant) {
        bool immediate = false;
        switch (ins->op) {
            case LIR_ADD: case LIR_SUB:
            case LIR_CMP_EQ: case LIR_CMP_NE: case LIR_CMP_LT: case LIR_CMP_LE:
            case LIR_CMP_GT: case LIR_CMP_GE: case LIR_UCMP_LT: case LIR_UCMP_LE:
            case LIR_UCMP_GT: case LIR_UCMP_GE:
                immediate = a64_arithmetic_imm(imm);
                break;
            case LIR_AND: case LIR_OR: case LIR_XOR:
                immediate = a64_logical_imm((uint64_t)imm, &imm);
                break;
            case LIR_SHL: case LIR_SHR: case LIR_SAR:
                immediate = imm >= 0 && imm < 64;
                break;
            case LIR_MUL:
                if (!ins->trap_ovf && imm > 2 && ((imm - 1) & (imm - 2)) == 0) {
                    ins->op = LIR_ADD;
                    ins->b = ins->a;
                    ins->a64_form = SC_A64_LSL;
                    ins->imm = __builtin_ctzll((uint64_t)(imm - 1));
                }
                return;
            default:
                break;
        }
        if (immediate) {
            ins->a64_form = SC_A64_IMMEDIATE;
            ins->imm = imm;
            ins->b = SC_VREG_NONE;
            return;
        }
    }

    if (ins->op != LIR_ADD && ins->op != LIR_OR) return;
    uint32_t plain = ins->a;
    const ScLirInst *shift = a64_shift_def(values, block, pred, ins->b);
    if (shift == nullptr) {
        plain = ins->b;
        shift = a64_shift_def(values, block, pred, ins->a);
        if (shift == nullptr) return;
    }
    ins->a = plain;
    ins->b = shift->a;
    ins->a64_form = SC_A64_LSL;
    ins->imm = shift->imm;
}

static void sc_select_aarch64(ScLirFunc *fn) {
    if (fn->vreg_count == 0) return;
    ScArena arena;
    sc_arena_init(&arena, 0);
    ScLirCfg cfg = sc_lir_build_cfg(&arena, fn);
    ScA64Value *values = sc_arena_alloc_array(&arena, ScA64Value, fn->vreg_count);
    uint32_t *uses = sc_arena_alloc_array(&arena, uint32_t, fn->vreg_count);
    bool *pairwise = fn->has_vectors ? sc_arena_alloc_array(&arena, bool, fn->vreg_count) : nullptr;
    if (pairwise != nullptr) sc_count_uses(fn, uses);
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            if (ins->dst != SC_VREG_NONE) {
                values[ins->dst].defs += ins->mutable_def ? 2u : 1u;
                if (ins->op == LIR_CONST) values[ins->dst].literal = ins;
            }
            if (ins->dst2 != SC_VREG_NONE) values[ins->dst2].defs++;
        }
    }

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *block = &fn->blocks[b];
        const ScLirBlock *pred = a64_fold_predecessor(fn, &cfg, b);
        for (size_t i = 0; i < block->inst_count; ++i) {
            ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            a64_select_inst(ins, block, pred, values);
            /* A widening sum can accumulate adjacent dword pairs in one
             * NEON instruction. Both partial sums are exact before the
             * modular 64-bit accumulation. Leave other widening uses alone. */
            if (ins->op == LIR_VBINARY && ins->imm == LIR_ADD && ins->mutable_def &&
                ins->dst == ins->a && ins->lane_bytes == 8 && ins->vector_lanes == 4 &&
                uses[ins->b] == 1 && values[ins->b].defs == 1) {
                ScLirInst *load = a64_local_def(values, block, ins->b);
                if (load != nullptr && load->op == LIR_VLOAD && load->size_bytes == 4) {
                    load->lane_bytes = 4;
                    ins->op = LIR_VPAIR_ACCUM;
                    ins->is_unsigned = load->is_unsigned;
                    ins->vector_lanes = 2;
                    pairwise[ins->dst] = true;
                }
            }
            uint32_t outputs[] = { ins->dst, ins->dst2 };
            for (size_t j = 0; j < sizeof(outputs) / sizeof(outputs[0]); ++j) {
                if (outputs[j] == SC_VREG_NONE) continue;
                values[outputs[j]].block = block;
                values[outputs[j]].index = i;
            }
        }
    }

    if (pairwise != nullptr) {
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            ScLirBlock *block = &fn->blocks[b];
            for (size_t i = 0; i < block->inst_count; ++i) {
                ScLirInst *ins = &block->insts[i];
                if ((ins->op == LIR_VSPLAT && pairwise[ins->dst]) ||
                    (ins->op == LIR_VSUM && pairwise[ins->a])) ins->vector_lanes = 2;
            }
        }
    }

    do {
        sc_count_uses(fn, uses);
    } while (sc_eliminate_unused(fn, uses));

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *block = &fn->blocks[b];
        uint32_t cond = block->term.cond;
        if (block->term.kind != LIR_TERM_JNZ || cond >= fn->vreg_count ||
            values[cond].defs != 1 || uses[cond] != 1) continue;
        for (size_t i = block->inst_count; i > 0; --i) {
            ScLirInst *last = &block->insts[i - 1];
            if (last->is_dead) continue;
            last->a64_flags_only = last->dst == cond && last->op >= LIR_CMP_EQ && last->op <= LIR_UCMP_GE;
            break;
        }
    }

    sc_arena_destroy(&arena);
}

void sc_lir_optimize(ScArena *arena, ScLirProgram *prog, const ScTargetInfo *target) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        ScLirFunc *fn = &prog->funcs[i];
        sc_opt_func(fn);
        sc_lir_promote_stack(fn);
        sc_opt_func(fn);
    }

    bool *inlined = calloc(prog->func_count == 0 ? 1 : prog->func_count, sizeof(*inlined));
    if (inlined == nullptr) abort();
    sc_lir_inline(arena, prog, target, inlined);
    for (size_t i = 0; i < prog->func_count; ++i) {
        ScLirFunc *fn = &prog->funcs[i];
        if (inlined[i]) {
            sc_opt_func(fn);
            sc_lir_promote_stack(fn);
            sc_opt_func(fn);
        }
        sc_lir_hoist_loops(fn);
        sc_opt_func(fn);
        sc_lir_rotate_loops(fn);
        if (target->arch == SC_ARCH_AARCH64) sc_select_aarch64(fn);
    }
    free(inlined);
}
