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

bool sc_lir_eliminate_unused(ScLirFunc *fn, const ScLirValue *values) {
    uint32_t n = fn->vreg_count;
    bool changed = false;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            bool has_side_effect = sc_lir_op_is(ins->op, SC_OP_EFFECT) || ins->trap_ovf;
            if (!has_side_effect && ins->dst < n && values[ins->dst].uses == 0) {
                ins->is_dead = true;
                changed = true;
            }
        }
    }
    return changed;
}

/* Scope the width-aware peepholes to functions with integer slot promotion.
 * The general scalar and SIMD lowering paths otherwise keep their old forms. */
static void sc_fold_narrow_shifts(ScLirFunc *fn, const ScLirValue *values) {
    uint32_t n = fn->vreg_count;
    bool narrow = false;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            narrow |= !block->insts[i].is_dead && block->insts[i].op == LIR_EXTEND;
        }
    }
    if (!narrow) return;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            ScLirInst *ins = &block->insts[i];
            if (ins->is_dead || (ins->op != LIR_SHR && ins->op != LIR_SAR) ||
                ins->a >= n || ins->b >= n) continue;
            const ScLirInst *left = sc_lir_single_def(fn, values, ins->a);
            const ScLirInst *shift = sc_lir_single_def(fn, values, ins->b);
            if (left == nullptr || left->op != LIR_SHL || left->b >= n ||
                left->a >= n || values[left->a].defs != 1 ||
                shift == nullptr || shift->op != LIR_CONST) continue;
            const ScLirInst *left_shift = sc_lir_single_def(fn, values, left->b);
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

static void sc_opt_func(ScLirFunc *fn) {
    uint32_t n = fn->vreg_count;
    if (n == 0) return;

    ScLirValue *values = calloc(n, sizeof(*values));
    bool *is_const = calloc(n, sizeof(bool));
    int64_t *cval = calloc(n, sizeof(int64_t));
    uint32_t *copy_of = malloc(n * sizeof(uint32_t));
    if (values == nullptr || is_const == nullptr || cval == nullptr || copy_of == nullptr) abort();

    /* Folding and copy propagation apply only to vregs with one SSA definition. */
    sc_lir_count_values(fn, values);
    for (uint32_t v = 0; v < n; ++v) copy_of[v] = SC_VREG_NONE;


    sc_fold_narrow_shifts(fn, values);

    /* Pass 1: Constant folding (arithmetic + comparisons) & algebraic peepholes */
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;

            if (ins->op == LIR_CONST && ins->dst < n && values[ins->dst].defs == 1) {
                is_const[ins->dst] = true;
                cval[ins->dst] = ins->imm;
                continue;
            }

            if (ins->op == LIR_COPY && !ins->keep_copy && ins->dst < n && ins->a < n &&
                values[ins->dst].defs == 1 && values[ins->a].defs == 1) {
                copy_of[ins->dst] = ins->a;
                if (is_const[ins->a]) {
                    is_const[ins->dst] = true;
                    cval[ins->dst] = cval[ins->a];
                }
                continue;
            }

            if (ins->dst >= n || values[ins->dst].defs != 1 || ins->trap_ovf) continue;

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
                    case LIR_SHL:
                        if (vb >= 0 && vb < 64) r = (int64_t)(ua << ub);
                        else folded = false;
                        break;
                    case LIR_SHR:
                        if (vb >= 0 && vb < 64) r = (int64_t)(ua >> ub);
                        else folded = false;
                        break;
                    case LIR_SAR:
                        if (vb >= 0 && vb < 64) r = (va >> vb);
                        else folded = false;
                        break;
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
                if (values[ins->a].defs == 1) copy_of[ins->dst] = ins->a;
            } else if ((ins->op == LIR_ADD || ins->op == LIR_OR || ins->op == LIR_XOR) &&
                       a_c && cval[ins->a] == 0 && ins->b < n) {
                ins->op = LIR_COPY;
                ins->a = ins->b;
                ins->b = SC_VREG_NONE;
                if (values[ins->a].defs == 1) copy_of[ins->dst] = ins->a;
            } else if ((ins->op == LIR_SUB || ins->op == LIR_SHL || ins->op == LIR_SHR ||
                        ins->op == LIR_SAR || ins->op == LIR_ROTL64 || ins->op == LIR_ROTR64) &&
                       b_c && cval[ins->b] == 0 && ins->a < n) {
                ins->op = LIR_COPY;
                ins->b = SC_VREG_NONE;
                if (values[ins->a].defs == 1) copy_of[ins->dst] = ins->a;
            } else if ((ins->op == LIR_MUL || ins->op == LIR_SDIV || ins->op == LIR_UDIV) &&
                       b_c && cval[ins->b] == 1 && ins->a < n) {
                ins->op = LIR_COPY;
                ins->b = SC_VREG_NONE;
                if (values[ins->a].defs == 1) copy_of[ins->dst] = ins->a;
            } else if (ins->op == LIR_MUL && a_c && cval[ins->a] == 1 && ins->b < n) {
                ins->op = LIR_COPY;
                ins->a = ins->b;
                ins->b = SC_VREG_NONE;
                if (values[ins->a].defs == 1) copy_of[ins->dst] = ins->a;
            } else if (((ins->op == LIR_MUL || ins->op == LIR_AND) &&
                        ((a_c && cval[ins->a] == 0) || (b_c && cval[ins->b] == 0))) ||
                       ((ins->op == LIR_SREM || ins->op == LIR_UREM) && b_c && cval[ins->b] == 1)) {
                ins->op = LIR_CONST;
                ins->imm = 0;
                ins->a = SC_VREG_NONE;
                ins->b = SC_VREG_NONE;
                is_const[ins->dst] = true;
                cval[ins->dst] = 0;
            } else if (ins->a < n && ins->a == ins->b && values[ins->a].defs == 1) {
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
            if (var->has_initializer && values[v].defs == 1 && is_const[v]) {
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

    sc_lir_count_values(fn, values);
    (void)sc_lir_eliminate_unused(fn, values);

    free(values);
    free(is_const);
    free(cval);
    free(copy_of);
}

void sc_lir_optimize_observed(ScArena *arena, ScLirProgram *prog, const ScTargetInfo *target,
                              ScLirFoldObserver observer, ScLirPassObserver pass_observer, void *context) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        ScLirFunc *fn = &prog->funcs[i];
        if (observer != nullptr) observer(fn, i, false, context);
        sc_opt_func(fn);
        if (observer != nullptr) observer(fn, i, true, context);
        if (pass_observer != nullptr) pass_observer(fn, i, SC_LIR_FIRST_FOLD, context);
        sc_lir_promote_stack(fn);
        if (pass_observer != nullptr) pass_observer(fn, i, SC_LIR_PROMOTE_STACK, context);
        sc_opt_func(fn);
        if (pass_observer != nullptr) pass_observer(fn, i, SC_LIR_FOLD_PROMOTED, context);
    }

    bool *inlined = calloc(prog->func_count == 0 ? 1 : prog->func_count, sizeof(*inlined));
    if (inlined == nullptr) abort();
    sc_lir_inline(arena, prog, target, inlined);
    if (pass_observer != nullptr)
        for (size_t i = 0; i < prog->func_count; ++i)
            pass_observer(&prog->funcs[i], i, SC_LIR_INLINE_PASS, context);
    for (size_t i = 0; i < prog->func_count; ++i) {
        ScLirFunc *fn = &prog->funcs[i];
        if (inlined[i]) {
            sc_opt_func(fn);
            if (pass_observer != nullptr) pass_observer(fn, i, SC_LIR_FOLD_INLINED, context);
            sc_lir_promote_stack(fn);
            if (pass_observer != nullptr) pass_observer(fn, i, SC_LIR_PROMOTE_INLINED, context);
            sc_opt_func(fn);
            if (pass_observer != nullptr) pass_observer(fn, i, SC_LIR_FOLD_REPROMOTED, context);
        }
        sc_lir_hoist_loops(fn);
        if (pass_observer != nullptr) pass_observer(fn, i, SC_LIR_HOIST, context);
        sc_opt_func(fn);
        if (pass_observer != nullptr) pass_observer(fn, i, SC_LIR_FOLD_HOISTED, context);
        sc_lir_rotate_loops(fn);
        if (pass_observer != nullptr) pass_observer(fn, i, SC_LIR_ROTATE, context);
    }
    free(inlined);
}

void sc_lir_optimize(ScArena *arena, ScLirProgram *prog, const ScTargetInfo *target) {
    sc_lir_optimize_observed(arena, prog, target, nullptr, nullptr, nullptr);
}
