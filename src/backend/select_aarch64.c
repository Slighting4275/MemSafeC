#include "backend/select.h"
#include "backend/cfg.h"

/*
 * AArch64 instruction selection: immediate, shifted-register and indexed operand
 * forms, flag-only comparisons, and paired widening sums. Runs after optimization
 * and before register allocation.
 */

/* The AArch64 selector reads whole-function def and use counts, and where the
 * walk has seen each vreg written so far. Promoted loop locals can be assigned
 * more than once, so a fold looks only at writes already selected. */
typedef struct ScA64Seen {
    const ScLirBlock *block;
    size_t index;
} ScA64Seen;

typedef struct ScA64Values {
    const ScLirFunc *fn;
    const ScLirValue *facts;
    ScA64Seen *seen;
} ScA64Values;

static bool a64_constant(const ScA64Values *values, uint32_t v, int64_t *value) {
    const ScLirInst *def = sc_lir_single_def(values->fn, values->facts, v);
    if (def == nullptr || def->op != LIR_CONST) return false;
    *value = def->imm;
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
static ScLirInst *a64_local_def(const ScA64Values *values, const ScLirBlock *block, uint32_t v) {
    if (v == SC_VREG_NONE || values->seen[v].block != block) return nullptr;
    size_t at = values->seen[v].index;
    ScLirInst *def = &block->insts[at];
    if (def->dst != v || def->trap_ovf) return nullptr;
    uint32_t inputs[] = { def->a, def->b };
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i) {
        uint32_t input = inputs[i];
        if (input != SC_VREG_NONE && values->seen[input].block == block && values->seen[input].index >= at) return nullptr;
    }
    return def;
}

static const ScLirInst *a64_shift_def(const ScA64Values *values, const ScLirBlock *block,
                                    const ScLirBlock *pred, uint32_t v) {
    const ScLirInst *def = a64_local_def(values, block, v);
    if (def == nullptr && pred != nullptr && v != SC_VREG_NONE &&
        values->facts[v].defs == 1 && values->seen[v].block == pred) {
        size_t at = values->seen[v].index;
        def = &pred->insts[at];
        if (def->op != LIR_SHL || def->dst != v || def->sel.form != SC_A64_IMMEDIATE ||
            def->trap_ovf || values->seen[def->a].block == block) return nullptr;
        /* A bounds-check edge can separate a pure shift from the byte load
         * and its consumer. Keep the check and load in their original order. */
        for (size_t i = at + 1; i < pred->inst_count; ++i) {
            const ScLirInst *next = &pred->insts[i];
            if (!next->is_dead && (next->dst == def->a || next->dst2 == def->a)) return nullptr;
        }
    }
    return def != nullptr && def->op == LIR_SHL && def->sel.form == SC_A64_IMMEDIATE ? def : nullptr;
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
    if (address->sel.form == SC_A64_IMMEDIATE) {
        int64_t offset = address->op == LIR_ADD ? address->imm : -address->imm;
        if (!((offset >= -256 && offset <= 255) ||
              (offset >= 0 && offset % width == 0 && offset / width <= 4095))) return;
        ins->sel.form = SC_A64_IMMEDIATE;
        ins->imm = offset;
    } else if (address->op == LIR_ADD &&
               (address->sel.form == SC_A64_DEFAULT ||
                (address->sel.form == SC_A64_LSL && (UINT64_C(1) << address->imm) == width))) {
        ins->sel.form = SC_A64_INDEXED;
        ins->sel.reads_index = true;
        ins->sel.index = address->b;
        ins->imm = address->sel.form == SC_A64_LSL ? address->imm : 0;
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
                            const ScA64Values *values) {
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
                    ins->sel.form = SC_A64_LSL;
                    ins->imm = __builtin_ctzll((uint64_t)(imm - 1));
                }
                return;
            default:
                break;
        }
        if (immediate) {
            ins->sel.form = SC_A64_IMMEDIATE;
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
    ins->sel.form = SC_A64_LSL;
    ins->imm = shift->imm;
}

void sc_a64_select(ScLirFunc *fn) {
    if (fn->vreg_count == 0) return;
    ScArena arena;
    sc_arena_init(&arena, 0);
    ScLirCfg cfg = sc_lir_build_cfg(&arena, fn);
    ScA64Values values = {
        .fn = fn,
        .facts = sc_lir_values(&arena, fn),
        .seen = sc_arena_alloc_array(&arena, ScA64Seen, fn->vreg_count),
    };
    bool *pairwise = sc_lir_has(fn, SC_LIR_VECTORS) ? sc_arena_alloc_array(&arena, bool, fn->vreg_count) : nullptr;

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *block = &fn->blocks[b];
        const ScLirBlock *pred = a64_fold_predecessor(fn, &cfg, b);
        for (size_t i = 0; i < block->inst_count; ++i) {
            ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            a64_select_inst(ins, block, pred, &values);
            /* A widening sum can accumulate adjacent dword pairs in one
             * NEON instruction. Both partial sums are exact before the
             * modular 64-bit accumulation. Leave other widening uses alone. */
            if (ins->op == LIR_VBINARY && ins->imm == LIR_ADD && ins->mutable_def &&
                ins->dst == ins->a && ins->lane_bytes == 8 && ins->vector_lanes == 4 &&
                pairwise != nullptr && values.facts[ins->b].uses == 1 && values.facts[ins->b].defs == 1) {
                ScLirInst *load = a64_local_def(&values, block, ins->b);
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
                values.seen[outputs[j]] = (ScA64Seen){ .block = block, .index = i };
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

    /* Dead-code removal recounts uses. Def counts stay as selection saw them, which can only overcount. */
    ScLirValue *live = sc_arena_alloc_array(&arena, ScLirValue, fn->vreg_count);
    do {
        sc_lir_count_values(fn, live);
    } while (sc_lir_eliminate_unused(fn, live));

    for (uint32_t b = 0; b < fn->block_count; ++b) {
        ScLirBlock *block = &fn->blocks[b];
        uint32_t cond = block->term.cond;
        if (block->term.kind != LIR_TERM_JNZ || cond >= fn->vreg_count ||
            values.facts[cond].defs != 1 || live[cond].uses != 1) continue;
        for (size_t i = block->inst_count; i > 0; --i) {
            ScLirInst *last = &block->insts[i - 1];
            if (last->is_dead) continue;
            last->sel.flags_only = last->dst == cond && last->op >= LIR_CMP_EQ && last->op <= LIR_UCMP_GE;
            break;
        }
    }

    sc_arena_destroy(&arena);
}
