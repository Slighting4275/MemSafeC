#include "backend/cfg.h"

#include <stdckdint.h>

typedef struct ScLirDef {
    uint32_t count, block;
    size_t index;
    bool unique_slice_word;
} ScLirDef;

static void sc_note_def(ScLirDef *defs, uint32_t vreg, uint32_t block, size_t index,
                        bool mutable_def, bool slice_word) {
    if (vreg == SC_VREG_NONE) return;
    defs[vreg].unique_slice_word = defs[vreg].count == 0 && slice_word;
    defs[vreg].count += mutable_def ? 2u : 1u;
    defs[vreg].block = block;
    defs[vreg].index = index;
}

static ScLirDef *sc_find_defs(ScArena *arena, const ScLirFunc *fn) {
    ScLirDef *defs = sc_arena_alloc_array(arena, ScLirDef, fn->vreg_count);
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            sc_note_def(defs, ins->dst, b, i, ins->mutable_def, ins->slice_descriptor && ins->op == LIR_COPY);
            sc_note_def(defs, ins->dst2, b, i, false, false);
        }
    }
    return defs;
}

static const ScLirInst *sc_single_def(const ScLirFunc *fn, const ScLirDef *defs, uint32_t v) {
    if (v == SC_VREG_NONE || defs[v].count != 1) return nullptr;
    return &fn->blocks[defs[v].block].insts[defs[v].index];
}

typedef struct ScStackAddr {
    uint32_t root; /* Allocation vreg plus one, so zero means unknown. */
    int64_t offset;
} ScStackAddr;

typedef struct ScStackSlot {
    uint8_t words;
    uint8_t width;
    bool escapes;
    bool is_unsigned;
    bool slice_descriptor;
    uint32_t first_vreg;
} ScStackSlot;

static bool sc_address_step(const ScLirFunc *fn, const ScLirDef *defs, const ScStackAddr *addr,
                            const ScLirInst *ins, ScStackAddr *out) {
    if (ins->op != LIR_ADD || ins->trap_ovf || ins->dst == SC_VREG_NONE ||
        defs[ins->dst].count != 1) return false;
    uint32_t base = ins->a, offset = ins->b;
    if (base == SC_VREG_NONE || offset == SC_VREG_NONE) return false;
    if (addr[base].root == 0) { base = ins->b; offset = ins->a; }
    const ScLirInst *k = sc_single_def(fn, defs, offset);
    if (addr[base].root == 0 || k == nullptr || k->op != LIR_CONST) return false;
    ScStackAddr result = addr[base];
    if (ckd_add(&result.offset, result.offset, k->imm)) return false;
    *out = result;
    return true;
}

static void sc_mark_escape(ScStackSlot *slots, const ScStackAddr *addr, uint32_t v) {
    if (v != SC_VREG_NONE && addr[v].root != 0) slots[addr[v].root - 1].escapes = true;
}

static bool sc_local_word(const ScLirInst *ins, const ScStackAddr *addr, const ScStackSlot *slots,
                          uint32_t *root, uint32_t *word) {
    if ((ins->op != LIR_LOAD && ins->op != LIR_STORE) || ins->a == SC_VREG_NONE ||
        addr[ins->a].root == 0 || ins->is_f32) return false;
    ScStackAddr mem = addr[ins->a];
    *root = mem.root - 1;
    const ScStackSlot *slot = &slots[*root];
    if (ins->size_bytes != slot->width ||
        (slot->width < 8 && ins->op == LIR_LOAD && ins->is_unsigned != slot->is_unsigned)) return false;
    if (mem.offset < 0 || mem.offset % 8 != 0 || (uint64_t)mem.offset / 8 >= slots[*root].words) return false;
    *word = (uint32_t)mem.offset / 8;
    return true;
}

static void sc_find_slot_escapes(const ScLirFunc *fn, const ScLirCfg *cfg, const ScLirDef *defs,
                                 const ScStackAddr *addr, ScStackSlot *slots) {
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        if (cfg->order[b] == SC_VREG_NONE) continue;
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            ScStackAddr derived;
            bool local_derivation = sc_address_step(fn, defs, addr, ins, &derived);
            uint32_t root, word;
            bool local_access = sc_local_word(ins, addr, slots, &root, &word);
            uint32_t inputs[] = { ins->a, ins->b };
            for (size_t j = 0; j < 2; ++j) {
                uint32_t v = inputs[j];
                if (v == SC_VREG_NONE || addr[v].root == 0) continue;
                bool dominates = defs[v].block == b ? defs[v].index < i : sc_lir_dominates(cfg, defs[v].block, b);
                if (!dominates || (!local_derivation && !(j == 0 && local_access))) {
                    sc_mark_escape(slots, addr, v);
                }
            }
            for (size_t j = 0; j < ins->arg_count; ++j) sc_mark_escape(slots, addr, ins->args[j]);
        }
        if (block->term.kind == LIR_TERM_JNZ) sc_mark_escape(slots, addr, block->term.cond);
        if (block->term.kind == LIR_TERM_RET) {
            sc_mark_escape(slots, addr, block->term.ret_val);
            sc_mark_escape(slots, addr, block->term.ret_val2);
        }
    }
}

static void sc_init_transfer(const ScLirBlock *bb, const ScStackAddr *addr, ScStackSlot *slots,
                             ScBitSet *values, bool check) {
    for (size_t i = 0; i < bb->inst_count; ++i) {
        const ScLirInst *ins = &bb->insts[i];
        if (ins->is_dead) continue;
        if (ins->op == LIR_ALLOCA && slots[ins->dst].words != 0) {
            uint32_t v = slots[ins->dst].first_vreg;
            if (v == SC_VREG_NONE) continue;
            for (uint32_t j = 0; j < slots[ins->dst].words; ++j) sc_bitset_clear(values, v + j);
        }
        uint32_t root, word;
        if (!sc_local_word(ins, addr, slots, &root, &word) || slots[root].first_vreg == SC_VREG_NONE) continue;
        uint32_t bit = slots[root].first_vreg + word;
        if (ins->op == LIR_STORE) sc_bitset_set(values, bit);
        else if (check && !sc_bitset_test(values, bit)) slots[root].escapes = true;
    }
}

static void sc_init_in(const ScLirCfg *cfg, const ScBitSet *out, uint32_t b, ScBitSet *values) {
    sc_bitset_clear_all(values);
    uint32_t first = cfg->pred_start[b], end = cfg->pred_start[b + 1];
    if (b == 0 || first == end) return;
    (void)sc_bitset_union_with(values, &out[cfg->preds[first]]);
    for (uint32_t j = first + 1; j < end; ++j) (void)sc_bitset_intersect_with(values, &out[cfg->preds[j]]);
}

static void sc_check_stack_init(ScArena *arena, const ScLirFunc *fn, const ScLirCfg *cfg,
                                const ScStackAddr *addr, ScStackSlot *slots, uint32_t count) {
    ScBitSet *out = sc_arena_alloc_array(arena, ScBitSet, cfg->count);
    ScBitSet values = sc_bitset_new(arena, count);
    for (uint32_t i = 0; i < cfg->reachable; ++i) {
        uint32_t b = cfg->rpo[i];
        out[b] = sc_bitset_new(arena, count);
        if (b != 0) {
            for (uint32_t bit = 0; bit < count; ++bit) sc_bitset_set(&out[b], bit);
        }
    }
    bool changed;
    do {
        changed = false;
        for (uint32_t i = 0; i < cfg->reachable; ++i) {
            uint32_t b = cfg->rpo[i];
            sc_init_in(cfg, out, b, &values);
            sc_init_transfer(&fn->blocks[b], addr, slots, &values, false);
            changed |= sc_bitset_intersect_with(&out[b], &values);
            if (b == 0) changed |= sc_bitset_union_with(&out[b], &values);
        }
    } while (changed);
    for (uint32_t i = 0; i < cfg->reachable; ++i) {
        uint32_t b = cfg->rpo[i];
        sc_init_in(cfg, out, b, &values);
        sc_init_transfer(&fn->blocks[b], addr, slots, &values, true);
    }
}

void sc_lir_promote_stack(ScLirFunc *fn) {
    if (fn->vreg_count == 0 || fn->block_count == 0) return;
    ScArena arena;
    sc_arena_init(&arena, 0);
    ScLirCfg cfg = sc_lir_build_cfg(&arena, fn);
    uint32_t n = fn->vreg_count;
    ScLirDef *defs = sc_find_defs(&arena, fn);
    ScStackAddr *addr = sc_arena_alloc_array(&arena, ScStackAddr, n);
    ScStackSlot *slots = sc_arena_alloc_array(&arena, ScStackSlot, n);
    for (uint32_t v = 0; v < n; ++v) {
        const ScLirInst *ins = sc_single_def(fn, defs, v);
        slots[v].first_vreg = SC_VREG_NONE;
        /* SPEC-LIMIT-M18B-SIMD-NARROW: the vector path and its scalar
         * continuation share one allocation. Leave their established
         * interference graph intact. */
        if (ins != nullptr && ins->op == LIR_ALLOCA && ins->narrow_slot && !fn->has_vectors) {
            addr[v].root = v + 1;
            slots[v].words = 1;
            slots[v].width = ins->size_bytes;
            slots[v].is_unsigned = ins->is_unsigned;
        } else if (ins != nullptr && ins->op == LIR_ALLOCA && (ins->imm == 8 || ins->imm == 16)) {
            addr[v].root = v + 1;
            slots[v].words = (uint8_t)(ins->imm / 8);
            slots[v].width = 8;
            slots[v].slice_descriptor = ins->slice_descriptor;
        }
    }
    bool changed;
    do {
        changed = false;
        for (uint32_t v = 0; v < n; ++v) {
            if (addr[v].root != 0) continue;
            const ScLirInst *ins = sc_single_def(fn, defs, v);
            if (ins != nullptr && sc_address_step(fn, defs, addr, ins, &addr[v])) changed = true;
        }
    } while (changed);
    sc_find_slot_escapes(fn, &cfg, defs, addr, slots);

    uint32_t bits = 0;
    for (uint32_t v = 0; v < n; ++v) {
        if (slots[v].words == 0 || slots[v].escapes) continue;
        slots[v].first_vreg = bits;
        bits += slots[v].words;
    }
    if (bits == 0) {
        sc_arena_destroy(&arena);
        return;
    }
    sc_check_stack_init(&arena, fn, &cfg, addr, slots, bits);
    for (uint32_t v = 0; v < n; ++v) {
        if (slots[v].first_vreg == SC_VREG_NONE || slots[v].escapes) continue;
        slots[v].first_vreg = fn->vreg_count;
        fn->vreg_count += slots[v].words;
    }
    for (ScLirDebugVar *var = fn->debug_vars; var != nullptr; var = var->next) {
        ScStackSlot slot = slots[var->slot];
        if (slot.first_vreg == SC_VREG_NONE || slot.escapes || slot.words < var->value_count) continue;
        for (uint8_t j = 0; j < var->value_count; ++j) var->values[j].vreg = slot.first_vreg + j;
    }

    /* The new virtual registers have ordinary reaching definitions on every
     * path, including back edges. They deliberately retain multiple defs
     * instead of inserting SSA phi nodes and edge copies. */
    for (uint32_t b = 0; b < cfg.reachable; ++b) {
        ScLirBlock *bb = &fn->blocks[cfg.rpo[b]];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            uint32_t root, word;
            if (sc_local_word(ins, addr, slots, &root, &word) && !slots[root].escapes) {
                uint32_t reg = slots[root].first_vreg + word;
                bool load = ins->op == LIR_LOAD;
                uint32_t dst = load ? ins->dst : reg;
                uint32_t src = load ? reg : ins->b;
                bool narrow = !load && slots[root].width < 8;
                *ins = (ScLirInst){ .op = narrow ? LIR_EXTEND : LIR_COPY, .dst = dst, .dst2 = SC_VREG_NONE,
                                    .a = src, .b = SC_VREG_NONE,
                                    .size_bytes = narrow ? slots[root].width : 0,
                                    .is_unsigned = narrow && slots[root].is_unsigned,
                                    .location = ins->location,
                                    .slice_descriptor = !load && slots[root].slice_descriptor,
                                    .mutable_def = !load && (bb->id != 0 || cfg.pred_start[1] != 0) };
            } else if (ins->dst < n && addr[ins->dst].root != 0 &&
                       !slots[addr[ins->dst].root - 1].escapes) {
                ins->is_dead = true;
            }
        }
    }
    sc_arena_destroy(&arena);
}

static bool sc_can_speculate(const ScLirInst *i) {
    if (i->trap_ovf) return false;
    switch (i->op) {
        case LIR_CONST: case LIR_COPY: case LIR_EXTEND: case LIR_FUNC_ADDR: case LIR_STR_ADDR: case LIR_DATA_ADDR:
        case LIR_ADD: case LIR_SUB: case LIR_MUL: case LIR_SHL: case LIR_SAR: case LIR_SHR:
        case LIR_AND: case LIR_OR: case LIR_XOR: case LIR_NEG: case LIR_NOT:
        case LIR_CMP_EQ: case LIR_CMP_NE: case LIR_CMP_LT: case LIR_CMP_LE:
        case LIR_CMP_GT: case LIR_CMP_GE: case LIR_UCMP_LT: case LIR_UCMP_LE:
        case LIR_UCMP_GT: case LIR_UCMP_GE: case LIR_CLZ64: case LIR_CTZ64: case LIR_BSWAP64:
        case LIR_ROTL64: case LIR_ROTR64: case LIR_MIN_I64: case LIR_MAX_I64: case LIR_ABS_I64:
            return true;
        default:
            return false;
    }
}

static bool sc_loop_invariant(const ScLirCfg *cfg, const ScBitSet *loop, const ScLirDef *defs,
                              const ScBitSet *moved, uint32_t v, uint32_t header) {
    if (v == SC_VREG_NONE) return true;
    /* Promoted slice words can be initialized again on an outer back edge.
     * A single definition dominating this header is invariant in this loop. */
    if (defs[v].count != 1 && !defs[v].unique_slice_word) return false;
    if (sc_bitset_test(moved, v)) return true;
    return !sc_bitset_test(loop, defs[v].block) && sc_lir_dominates(cfg, defs[v].block, header);
}

static uint32_t sc_loop_preheader(ScLirFunc *fn, const ScLirCfg *cfg, const ScBitSet *loop,
                                  uint32_t header) {
    uint32_t single = SC_VREG_NONE, count = 0;
    for (uint32_t i = cfg->pred_start[header]; i < cfg->pred_start[header + 1]; ++i) {
        uint32_t p = cfg->preds[i];
        if (!sc_bitset_test(loop, p)) { single = p; ++count; }
    }
    bool simd_tail = false;
    for (uint32_t b = 0; fn->has_vectors && b < fn->block_count; ++b) {
        simd_tail |= fn->blocks[b].simd_tail_plus_one == header + 1;
    }
    if (!simd_tail && count == 1 && fn->blocks[single].term.kind == LIR_TERM_JMP) return single;
    uint32_t pre = sc_lir_add_block(fn);
    fn->blocks[pre].term = (ScLirTerm){ .kind = LIR_TERM_JMP, .target = header,
                                       .location = fn->blocks[header].term.location };
    for (uint32_t b = 0; simd_tail && b < pre; ++b) {
        if (fn->blocks[b].simd_tail_plus_one == header + 1) fn->blocks[b].simd_tail_plus_one = pre + 1;
    }
    for (uint32_t i = cfg->pred_start[header]; i < cfg->pred_start[header + 1]; ++i) {
        uint32_t p = cfg->preds[i];
        if (sc_bitset_test(loop, p)) continue;
        ScLirTerm *term = &fn->blocks[p].term;
        if (term->target == header) term->target = pre;
        if (term->kind == LIR_TERM_JNZ && term->false_target == header) term->false_target = pre;
    }
    return pre;
}

void sc_lir_hoist_loops(ScLirFunc *fn) {
    if (fn->block_count <= 1 || fn->vreg_count == 0) return;
    ScArena outer;
    sc_arena_init(&outer, 0);
    ScLirCfg initial = sc_lir_build_cfg(&outer, fn);
    uint32_t *headers = sc_arena_alloc_array(&outer, uint32_t, initial.reachable);
    ScBitSet hoisted = sc_bitset_new(&outer, fn->vreg_count);
    size_t count = 0;
    for (uint32_t i = initial.reachable; i > 1; --i) {
        uint32_t h = initial.rpo[i - 1];
        for (uint32_t j = initial.pred_start[h]; j < initial.pred_start[h + 1]; ++j) {
            if (sc_lir_dominates(&initial, h, initial.preds[j])) {
                headers[count++] = h;
                break;
            }
        }
    }

    for (size_t i = 0; i < count; ++i) {
        ScArena arena;
        sc_arena_init(&arena, 0);
        ScLirCfg cfg = sc_lir_build_cfg(&arena, fn);
        uint32_t h = headers[i];
        ScBitSet loop = sc_bitset_new(&arena, cfg.count);
        uint32_t *work = sc_arena_alloc_array(&arena, uint32_t, cfg.count);
        (void)sc_lir_natural_loop(&cfg, h, &loop, work);
        bool has_call = false;
        for (uint32_t b = 0; b < cfg.count && !has_call; ++b) {
            if (!sc_bitset_test(&loop, b)) continue;
            for (size_t j = 0; j < fn->blocks[b].inst_count; ++j) {
                const ScLirInst *ins = &fn->blocks[b].insts[j];
                if (!ins->is_dead && (ins->op == LIR_CALL || ins->op == LIR_CALL_INDIRECT ||
                    (ins->op >= LIR_SYSCALL_WRITE && ins->op <= LIR_SYSCALL_RENAMEAT2))) {
                    has_call = true;
                    break;
                }
            }
        }
        ScLirDef *defs = sc_find_defs(&arena, fn);
        ScBitSet moved = sc_bitset_new(&arena, fn->vreg_count);
        uint32_t pre = SC_VREG_NONE;
        bool changed;
        do {
            changed = false;
            for (uint32_t k = 0; k < cfg.reachable; ++k) {
                uint32_t b = cfg.rpo[k];
                if (!sc_bitset_test(&loop, b)) continue;
                /* Preheader insertion can reallocate the block table. */
                for (size_t j = 0; j < fn->blocks[b].inst_count; ++j) {
                    ScLirInst *ins = &fn->blocks[b].insts[j];
                    if (ins->is_dead || ins->dst == SC_VREG_NONE || defs[ins->dst].count != 1 ||
                        (has_call && sc_bitset_test(&hoisted, ins->dst)) ||
                        !sc_can_speculate(ins) || !sc_loop_invariant(&cfg, &loop, defs, &moved, ins->a, h) ||
                        !sc_loop_invariant(&cfg, &loop, defs, &moved, ins->b, h)) continue;
                    /* Keep inner-loop invariants out of the outer loop's call live range. */
                    if (pre == SC_VREG_NONE) pre = sc_loop_preheader(fn, &cfg, &loop, h);
                    sc_lir_append(&fn->blocks[pre], *ins);
                    sc_bitset_set(&hoisted, ins->dst);
                    sc_bitset_set(&moved, ins->dst);
                    ins->is_dead = true;
                    changed = true;
                }
            }
        } while (changed);
        sc_arena_destroy(&arena);
    }
    sc_arena_destroy(&outer);
}

static bool sc_rotation_test(const ScLirInst *ins) {
    return ins->op >= LIR_CMP_EQ && ins->op <= LIR_UCMP_GE;
}

static bool sc_test_value(const ScLirDef *defs, uint32_t h, uint32_t v) {
    return v != SC_VREG_NONE && defs[v].count == 1 && defs[v].block == h;
}

static bool sc_test_escapes(const ScLirFunc *fn, const ScLirDef *defs, uint32_t h) {
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        if (b == h) continue;
        const ScLirBlock *bb = &fn->blocks[b];
        if (bb->term.kind == LIR_TERM_JNZ && sc_test_value(defs, h, bb->term.cond)) return true;
        if (bb->term.kind == LIR_TERM_RET &&
            (sc_test_value(defs, h, bb->term.ret_val) || sc_test_value(defs, h, bb->term.ret_val2))) return true;
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            if (sc_test_value(defs, h, ins->a) || sc_test_value(defs, h, ins->b)) return true;
            for (size_t j = 0; j < ins->arg_count; ++j) {
                if (sc_test_value(defs, h, ins->args[j])) return true;
            }
        }
    }
    return false;
}

static uint32_t sc_clone_operand(const ScLirDef *defs, uint32_t h, uint32_t v, const uint32_t *mapped) {
    return sc_test_value(defs, h, v) ? mapped[v] : v;
}

/* Retain the initial test, then repeat a small, pure test at the latch.
 * The zero-trip path still bypasses every body instruction. Tests that
 * read memory, compute a trapping value, or define a value used outside
 * the header are left in place. */
void sc_lir_rotate_loops(ScLirFunc *fn) {
    if (fn->block_count <= 1 || fn->vreg_count == 0) return;
    ScArena arena;
    sc_arena_init(&arena, 0);
    ScLirCfg cfg = sc_lir_build_cfg(&arena, fn);
    ScBitSet loop = sc_bitset_new(&arena, cfg.count);
    uint32_t *work = sc_arena_alloc_array(&arena, uint32_t, cfg.count);
    for (uint32_t k = cfg.reachable; k > 1; --k) {
        uint32_t h = cfg.rpo[k - 1];
        ScLirBlock *header = &fn->blocks[h];
        if (header->term.kind != LIR_TERM_JNZ || header->simd_tail_plus_one != 0) continue;
        if (!sc_lir_natural_loop(&cfg, h, &loop, work)) continue;
        uint32_t a = header->term.target, b = header->term.false_target;
        if (a == h || b == h || sc_bitset_test(&loop, a) == sc_bitset_test(&loop, b)) continue;

        uint32_t latch = SC_VREG_NONE;
        for (uint32_t j = cfg.pred_start[h]; j < cfg.pred_start[h + 1]; ++j) {
            uint32_t p = cfg.preds[j];
            if (!sc_bitset_test(&loop, p)) continue;
            if (latch != SC_VREG_NONE || fn->blocks[p].term.kind != LIR_TERM_JMP) {
                latch = SC_VREG_NONE;
                break;
            }
            latch = p;
        }
        if (latch == SC_VREG_NONE || fn->blocks[latch].term.target != h) continue;

        size_t instructions = 0;
        const ScLirInst *last = nullptr;
        bool pure = true;
        for (size_t i = 0; i < header->inst_count; ++i) {
            const ScLirInst *ins = &header->insts[i];
            if (ins->is_dead) continue;
            ++instructions;
            last = ins;
            if (ins->trap_ovf || (ins->op != LIR_COPY && !sc_rotation_test(ins))) pure = false;
        }
        if (!pure || instructions > 4 || last == nullptr || !sc_rotation_test(last) ||
            last->dst != header->term.cond) continue;
        /* Re-evaluate def sites after any earlier (inner) rotation. */
        ScArena attempt;
        sc_arena_init(&attempt, 0);
        ScLirDef *defs = sc_find_defs(&attempt, fn);
        if (!sc_test_escapes(fn, defs, h)) {
            for (size_t i = 0; i < header->inst_count; ++i) {
                const ScLirInst *ins = &header->insts[i];
                if (ins->is_dead) continue;
                if (!sc_test_value(defs, h, ins->dst) ||
                    (sc_test_value(defs, h, ins->a) && defs[ins->a].index >= i) ||
                    (sc_test_value(defs, h, ins->b) && defs[ins->b].index >= i)) {
                    pure = false;
                    break;
                }
            }
            if (pure) {
                uint32_t *mapped = sc_arena_alloc_array(&attempt, uint32_t, fn->vreg_count);
                for (size_t i = 0; i < header->inst_count; ++i) {
                    ScLirInst ins = header->insts[i];
                    if (ins.is_dead) continue;
                    ins.a = sc_clone_operand(defs, h, ins.a, mapped);
                    ins.b = sc_clone_operand(defs, h, ins.b, mapped);
                    mapped[ins.dst] = fn->vreg_count;
                    ins.dst = fn->vreg_count++;
                    sc_lir_append(&fn->blocks[latch], ins);
                }
                fn->blocks[latch].term = header->term;
                fn->blocks[latch].term.cond = mapped[header->term.cond];
            }
        }
        sc_arena_destroy(&attempt);
    }
    sc_arena_destroy(&arena);
}
