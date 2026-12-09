#include "backend/cfg.h"

#include <stdlib.h>

static uint32_t ra_align_up(uint32_t v, uint32_t a) {
    uint32_t rem = v % a;
    return rem == 0 ? v : v + (a - rem);
}

typedef struct ScLiveBlock {
    ScBitSet use, def, in, out;
} ScLiveBlock;

typedef struct ScRegNode {
    uint32_t *neighbors;
    size_t count, cap;
    uint32_t prefer;
    uint64_t weight;
    bool no_caller;
    uint16_t forbidden;
    uint8_t simd_width;
    uint32_t defs;
    const ScLirInst *definition;
} ScRegNode;

typedef struct ScRegOrder {
    uint32_t vreg;
    uint64_t weight;
    size_t degree;
} ScRegOrder;

static void ra_block_use(ScLiveBlock *b, uint32_t v) {
    if (v != SC_VREG_NONE && !sc_bitset_test(&b->def, v)) sc_bitset_set(&b->use, v);
}

static void ra_compute_liveness(ScArena *arena, const ScLirFunc *fn, const ScLirCfg *cfg,
                                ScLiveBlock *blocks) {
    uint32_t n = fn->vreg_count;
    ScBitSet scratch = sc_bitset_new(arena, n);
    for (uint32_t k = 0; k < cfg->reachable; ++k) {
        uint32_t b = cfg->rpo[k];
        ScLiveBlock *state = &blocks[b];
        const ScLirBlock *block = &fn->blocks[b];
        *state = (ScLiveBlock){ .use = sc_bitset_new(arena, n), .def = sc_bitset_new(arena, n),
                                .in = sc_bitset_new(arena, n), .out = sc_bitset_new(arena, n) };
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            ra_block_use(state, ins->a);
            ra_block_use(state, ins->b);
            if (ins->a64_form == SC_A64_INDEXED) ra_block_use(state, ins->a64_index);
            for (size_t j = 0; j < ins->arg_count; ++j) ra_block_use(state, ins->args[j]);
            if (ins->dst != SC_VREG_NONE) sc_bitset_set(&state->def, ins->dst);
            if (ins->dst2 != SC_VREG_NONE) sc_bitset_set(&state->def, ins->dst2);
        }
        if (block->term.kind == LIR_TERM_JNZ) ra_block_use(state, block->term.cond);
        if (block->term.kind == LIR_TERM_RET) {
            ra_block_use(state, block->term.ret_val);
            ra_block_use(state, block->term.ret_val2);
        }
    }

    bool changed;
    do {
        changed = false;
        for (uint32_t k = cfg->reachable; k > 0; --k) {
            uint32_t b = cfg->rpo[k - 1], edges[2];
            ScLiveBlock *state = &blocks[b];
            size_t count = sc_lir_successors(&fn->blocks[b].term, edges);
            for (size_t j = 0; j < count; ++j) (void)sc_bitset_union_with(&state->out, &blocks[edges[j]].in);
            sc_bitset_clear_all(&scratch);
            (void)sc_bitset_union_with(&scratch, &state->out);
            (void)sc_bitset_diff_with(&scratch, &state->def);
            (void)sc_bitset_union_with(&scratch, &state->use);
            changed |= sc_bitset_union_with(&state->in, &scratch);
        }
    } while (changed);
}

static const ScBitSet *ra_debug_live(ScArena *arena, const ScLirFunc *fn, const ScBitSet *live) {
    ScBitSet *named = nullptr;
    for (const ScLirDebugVar *var = fn->debug_vars; var != nullptr; var = var->next) {
        for (uint8_t i = 0; i < var->value_count; ++i) {
            uint32_t v = var->values[i].vreg;
            if (var->values[i].is_constant || v == SC_VREG_NONE || !sc_bitset_test(live, v)) continue;
            if (named == nullptr) {
                named = sc_arena_alloc(arena, ScBitSet);
                *named = sc_bitset_new(arena, fn->debug_value_count);
            }
            sc_bitset_set(named, var->live_index + i);
        }
    }
    return named;
}

static void ra_debug_use(ScBitSet *live, uint32_t vreg) {
    if (vreg != SC_VREG_NONE) sc_bitset_set(live, vreg);
}

typedef struct ScDebugDefinition {
    const ScLirInst *inst;
    bool has_multiple;
} ScDebugDefinition;

static bool ra_debug_constant(const ScLirFunc *fn, const ScDebugDefinition *defs,
                              uint32_t vreg, int64_t *constant) {
    /* Single syntactic definitions that repeat on back edges still prove
     * a constant when every execution copies the same literal. */
    for (uint32_t i = 0; i < fn->vreg_count && vreg != SC_VREG_NONE; ++i) {
        const ScDebugDefinition *def = &defs[vreg];
        if (def->has_multiple || def->inst == nullptr) break;
        if (def->inst->op == LIR_CONST) {
            *constant = def->inst->imm;
            return true;
        }
        if (def->inst->op != LIR_COPY) break;
        vreg = def->inst->a;
    }
    return false;
}

static void ra_debug_constants(ScArena *arena, ScLirFunc *fn, const ScLirCfg *cfg) {
    ScDebugDefinition *defs = sc_arena_alloc_array(arena, ScDebugDefinition, fn->vreg_count);
    for (uint32_t k = 0; k < cfg->reachable; ++k) {
        const ScLirBlock *block = &fn->blocks[cfg->rpo[k]];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            if (ins->dst != SC_VREG_NONE) {
                ScDebugDefinition *def = &defs[ins->dst];
                def->has_multiple |= def->inst != nullptr;
                def->inst = ins;
            }
            if (ins->dst2 != SC_VREG_NONE) defs[ins->dst2].has_multiple = true;
        }
    }
    for (ScLirDebugVar *var = fn->debug_vars; var != nullptr; var = var->next) {
        if (!var->has_initializer) continue;
        for (uint8_t i = 0; i < var->value_count; ++i) {
            ScLirDebugValue *value = &var->values[i];
            if (value->is_constant || value->vreg == SC_VREG_NONE || defs[value->vreg].inst == nullptr)
                continue;
            ScSpan span = defs[value->vreg].inst->location.span;
            if (span.file_id == var->decl.file_id && span.offset >= var->decl.offset &&
                span.offset - var->decl.offset < var->decl.len)
                value->is_constant = ra_debug_constant(fn, defs, value->vreg, &value->constant);
        }
    }
}

static void ra_debug_stack_scopes(ScArena *arena, ScArena *scratch, ScLirFunc *fn, const ScLirCfg *cfg) {
    uint32_t *local_bits = sc_arena_alloc_array(scratch, uint32_t, fn->vreg_count);
    for (const ScLirDebugVar *var = fn->debug_vars; var != nullptr; var = var->next) {
        if (!var->parameter && !var->in_data && fn->ra.alloca_slot[var->slot] != 0)
            local_bits[var->slot] = var->live_index + 1;
    }
    for (uint32_t k = 0; k < cfg->reachable; ++k) {
        uint32_t b = cfg->rpo[k];
        ScLirBlock *block = &fn->blocks[b];
        /* Vectorized paths can inherit a scalar statement's source span without
         * executing the declaration that owns its frame slot. In reverse
         * postorder the immediate dominator has already recorded its slots. */
        const ScBitSet *stack = b == 0 ? nullptr : fn->blocks[cfg->idom[b]].term.debug_live.stack_scope;
        for (size_t i = 0; i < block->inst_count; ++i) {
            ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            ins->debug_live.stack_scope = stack;
            if (ins->op == LIR_ALLOCA && local_bits[ins->dst] != 0) {
                ScBitSet *after = sc_arena_alloc(arena, ScBitSet);
                *after = stack == nullptr ? sc_bitset_new(arena, fn->debug_value_count) : sc_bitset_clone(arena, stack);
                sc_bitset_set(after, local_bits[ins->dst] - 1);
                stack = after;
            }
        }
        block->term.debug_live.stack_scope = stack;
    }
}

static void ra_record_debug_liveness(ScArena *arena, ScLirFunc *fn) {
    ScArena scratch;
    sc_arena_init(&scratch, 0);
    ScLirCfg cfg = sc_lir_build_cfg(&scratch, fn);
    ra_debug_stack_scopes(arena, &scratch, fn, &cfg);
    bool promoted = false;
    for (const ScLirDebugVar *var = fn->debug_vars; var != nullptr; var = var->next) {
        for (uint8_t i = 0; i < var->value_count; ++i) {
            promoted |= var->values[i].vreg != SC_VREG_NONE && !var->values[i].is_constant;
        }
    }
    if (!promoted) {
        sc_arena_destroy(&scratch);
        return;
    }
    ra_debug_constants(&scratch, fn, &cfg);
    ScLiveBlock *blocks = sc_arena_alloc_array(&scratch, ScLiveBlock, cfg.count);
    ra_compute_liveness(&scratch, fn, &cfg, blocks);
    for (uint32_t k = 0; k < cfg.reachable; ++k) {
        uint32_t b = cfg.rpo[k];
        ScLirBlock *block = &fn->blocks[b];
        ScBitSet *live = &blocks[b].out;
        block->term.debug_live.through = ra_debug_live(arena, fn, live);
        if (block->term.kind == LIR_TERM_JNZ) ra_debug_use(live, block->term.cond);
        if (block->term.kind == LIR_TERM_RET) {
            ra_debug_use(live, block->term.ret_val);
            ra_debug_use(live, block->term.ret_val2);
        }
        block->term.debug_live.entry = ra_debug_live(arena, fn, live);
        for (size_t i = block->inst_count; i > 0; --i) {
            ScLirInst *ins = &block->insts[i - 1];
            if (ins->is_dead) continue;
            ins->debug_live.exit = ra_debug_live(arena, fn, live);
            if (ins->dst != SC_VREG_NONE) sc_bitset_clear(live, ins->dst);
            if (ins->dst2 != SC_VREG_NONE) sc_bitset_clear(live, ins->dst2);
            /* Register allocation guarantees the homes of these live-through
             * operands survive the expansion, including calls. */
            ins->debug_live.through = ra_debug_live(arena, fn, live);
            ra_debug_use(live, ins->a);
            ra_debug_use(live, ins->b);
            if (ins->a64_form == SC_A64_INDEXED) ra_debug_use(live, ins->a64_index);
            for (size_t j = 0; j < ins->arg_count; ++j) ra_debug_use(live, ins->args[j]);
            ins->debug_live.entry = ra_debug_live(arena, fn, live);
        }
    }
    sc_arena_destroy(&scratch);
}

static void ra_list_append(ScRegNode *node, uint32_t v) {
    if (node->count == node->cap) {
        size_t cap = node->cap == 0 ? 8 : node->cap * 2;
        uint32_t *p = realloc(node->neighbors, cap * sizeof(*p));
        if (p == nullptr) abort();
        node->neighbors = p;
        node->cap = cap;
    }
    node->neighbors[node->count++] = v;
}

static void ra_interfere(ScRegNode *nodes, uint32_t a, uint32_t b) {
    if (a == b || (nodes[a].simd_width == 0) != (nodes[b].simd_width == 0)) return;
    const ScRegNode *small = nodes[a].count < nodes[b].count ? &nodes[a] : &nodes[b];
    uint32_t other = small == &nodes[a] ? b : a;
    for (size_t j = 0; j < small->count; ++j) {
        if (small->neighbors[j] == other) return;
    }
    ra_list_append(&nodes[a], b);
    ra_list_append(&nodes[b], a);
}

static void ra_def(ScRegNode *nodes, ScBitSet *live, uint32_t v, uint32_t copy, uint64_t weight) {
    if (v == SC_VREG_NONE) return;
    nodes[v].weight += weight;
    for (uint32_t w = 0; w < live->num_words; ++w) {
        uint64_t bits = live->words[w];
        while (bits != 0) {
            uint32_t other = w * 64u + (uint32_t)__builtin_ctzll(bits);
            if (other != copy) ra_interfere(nodes, v, other);
            bits &= bits - 1;
        }
    }
    sc_bitset_clear(live, v);
}

static void ra_use(ScRegNode *nodes, ScBitSet *live, uint32_t v, uint64_t weight) {
    if (v == SC_VREG_NONE) return;
    nodes[v].weight += weight;
    sc_bitset_set(live, v);
}

static uint64_t *ra_loop_weights(ScArena *arena, const ScLirCfg *cfg) {
    uint64_t *weights = sc_arena_alloc_array(arena, uint64_t, cfg->count);
    for (uint32_t b = 0; b < cfg->count; ++b) weights[b] = 1;
    ScBitSet loop = sc_bitset_new(arena, cfg->count);
    uint32_t *work = sc_arena_alloc_array(arena, uint32_t, cfg->count);
    for (uint32_t i = 0; i < cfg->reachable; ++i) {
        if (!sc_lir_natural_loop(cfg, cfg->rpo[i], &loop, work)) continue;
        for (uint32_t b = 0; b < cfg->count; ++b) {
            if (weights[b] < 4096 && sc_bitset_test(&loop, b)) weights[b] *= 8;
        }
    }
    return weights;
}

/* These operations use rax/rcx/rdx or vector scratch registers on x86-64.
 * Keeping the whitelist local to the allocator prevents a future ABI call
 * or intrinsic from silently clobbering persistent values in r8-r11. */
static bool ra_leaf_scratch_ok(ScLirOp op) {
    return op <= LIR_STORE || op >= LIR_F64_TO_F32;
}

/* x12-x15 are disjoint from the encoder's scratch and ABI argument registers. */
static void ra_across_call(ScRegNode *nodes, const ScBitSet *live) {
    for (uint32_t w = 0; w < live->num_words; ++w) {
        uint64_t bits = live->words[w];
        while (bits != 0) {
            nodes[w * 64u + (uint32_t)__builtin_ctzll(bits)].no_caller = true;
            bits &= bits - 1;
        }
    }
}

static int ra_compare_priority(const void *a, const void *b) {
    const ScRegOrder *x = a, *y = b;
    if (x->weight != y->weight) return x->weight > y->weight ? -1 : 1;
    if (x->degree != y->degree) return x->degree > y->degree ? -1 : 1;
    return (x->vreg > y->vreg) - (x->vreg < y->vreg);
}

static int ra_simd_register(const ScLirFunc *fn, const ScRegNode *nodes, uint32_t v,
                            int first, int limit) {
    const ScRegNode *node = &nodes[v];
    if (node->no_caller) return -1;
    uint32_t occupied = 0;
    for (size_t j = 0; j < node->count; ++j) {
        uint32_t neighbor = node->neighbors[j];
        int reg = fn->ra.vreg_to_simd[neighbor];
        if (reg >= 0) occupied |= ((1u << nodes[neighbor].simd_width) - 1u) << reg;
    }
    uint32_t mask = (1u << node->simd_width) - 1u;
    int preferred = node->prefer == SC_VREG_NONE ? -1 : fn->ra.vreg_to_simd[node->prefer];
    if (preferred >= first && preferred + node->simd_width <= limit &&
        preferred % node->simd_width == 0 && (occupied & (mask << preferred)) == 0) return preferred;
    for (int reg = first; reg + node->simd_width <= limit; reg += node->simd_width) {
        if ((occupied & (mask << reg)) == 0) return reg;
    }
    return -1;
}

static bool ra_spilled(const ScLirFunc *fn, uint32_t v) {
    return v != SC_VREG_NONE && fn->ra.vreg_to_reg[v] < 0 && fn->ra.vreg_to_simd[v] < 0 &&
           !fn->ra.remat[v].active;
}

static bool ra_simd_body_fits(const ScLirFunc *fn) {
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        if (!block->simd_body || block->term.kind == LIR_TERM_NONE) continue;
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            if (ins->op == LIR_LOAD || ins->op == LIR_STORE || ra_spilled(fn, ins->a) ||
                ra_spilled(fn, ins->b) || ra_spilled(fn, ins->dst) ||
                (ins->a64_form == SC_A64_INDEXED && ra_spilled(fn, ins->a64_index))) return false;
            for (size_t k = 0; k < ins->arg_count; ++k) {
                if (ra_spilled(fn, ins->args[k])) return false;
            }
        }
        if (ra_spilled(fn, block->term.cond)) return false;
    }
    return true;
}

static bool ra_assign_regs(ScArena *arena, ScLirFunc *fn, int preserved, const ScTargetInfo *target) {
    bool x64 = target->arch == SC_ARCH_X86_64;
    uint8_t vector_bytes = sc_lir_vector_bytes(target);
    uint32_t n = fn->vreg_count;
    fn->ra.vreg_to_reg = sc_arena_alloc_array(arena, int8_t, n);
    for (uint32_t v = 0; v < n; ++v) fn->ra.vreg_to_reg[v] = -1;
    if (n == 0 || fn->block_count == 0) return true;

    ScArena scratch;
    sc_arena_init(&scratch, 0);
    ScLirCfg cfg = sc_lir_build_cfg(&scratch, fn);
    ScLiveBlock *blocks = sc_arena_alloc_array(&scratch, ScLiveBlock, cfg.count);
    ra_compute_liveness(&scratch, fn, &cfg, blocks);
    uint64_t *weights = ra_loop_weights(&scratch, &cfg);
    ScRegNode *nodes = sc_arena_alloc_array(&scratch, ScRegNode, n);
    for (uint32_t v = 0; v < n; ++v) nodes[v].prefer = SC_VREG_NONE;
    if (fn->has_vectors) {
        fn->ra.vreg_to_simd = sc_arena_alloc_array(arena, int8_t, n);
        fn->ra.simd_width = sc_arena_alloc_array(arena, uint8_t, n);
        for (uint32_t v = 0; v < n; ++v) fn->ra.vreg_to_simd[v] = -1;
        for (uint32_t k = 0; k < cfg.reachable; ++k) {
            const ScLirBlock *block = &fn->blocks[cfg.rpo[k]];
            for (size_t i = 0; i < block->inst_count; ++i) {
                const ScLirInst *ins = &block->insts[i];
                if (ins->is_dead) continue;
                uint8_t width = sc_lir_simd_width(ins, vector_bytes);
                if (width != 0 && width > nodes[ins->dst].simd_width) {
                    nodes[ins->dst].simd_width = width;
                    fn->ra.simd_width[ins->dst] = width;
                }
            }
        }
    }
    ScBitSet live = sc_bitset_new(&scratch, n);
    bool x64_leaf = x64;
    fn->ra.narrow_integer = false;

    for (uint32_t k = 0; k < cfg.reachable; ++k) {
        uint32_t b = cfg.rpo[k];
        const ScLirBlock *block = &fn->blocks[b];
        uint64_t weight = weights[b];
        uint16_t pending_args = 0;
        /* Keeping a loop's operands in registers takes precedence over
         * values only needed in its checked scalar continuation. */
        if (fn->has_byte_metrics && block->simd_body) weight *= 32;
        sc_bitset_clear_all(&live);
        (void)sc_bitset_union_with(&live, &blocks[b].out);
        if (block->term.kind == LIR_TERM_JNZ) ra_use(nodes, &live, block->term.cond, weight);
        if (block->term.kind == LIR_TERM_RET) {
            ra_use(nodes, &live, block->term.ret_val, weight);
            ra_use(nodes, &live, block->term.ret_val2, weight);
        }
        for (size_t j = block->inst_count; j > 0; --j) {
            const ScLirInst *ins = &block->insts[j - 1];
            if (ins->is_dead) continue;
            bool call = ins->op == LIR_CALL || ins->op == LIR_CALL_INDIRECT;
            if (x64) {
                bool address = fn->has_planar_vectors &&
                    (ins->op == LIR_STR_ADDR || ins->op == LIR_DATA_ADDR || ins->op == LIR_FUNC_ADDR);
                bool planar_call = call && fn->has_byte_metrics;
                /* Call setup itself overwrites r8-r11 before all operands
                 * have been consumed. Keep its inputs and live-through
                 * values out of those registers, even on a cold edge. */
                if (planar_call) {
                    if (ins->a != SC_VREG_NONE) nodes[ins->a].no_caller = true;
                    for (size_t k = 0; k < ins->arg_count; ++k) {
                        if (ins->args[k] != SC_VREG_NONE) nodes[ins->args[k]].no_caller = true;
                    }
                }
                bool select = (fn->has_byte_metrics || fn->has_byte_windows) &&
                              (ins->op == LIR_MIN_I64 || ins->op == LIR_MAX_I64);
                bool trap = fn->has_byte_windows && ins->op == LIR_TRAP;
                x64_leaf &= address || planar_call || select || trap || ra_leaf_scratch_ok(ins->op);
            }
            uint32_t copy = ins->op == LIR_COPY ? ins->a : SC_VREG_NONE;
            if (copy != SC_VREG_NONE) {
                nodes[ins->dst].prefer = copy;
                if (nodes[copy].prefer == SC_VREG_NONE) nodes[copy].prefer = ins->dst;
            }
            if (x64 && ins->op == LIR_ARG) {
                /* Incoming r8/r9 may still be needed by later captures. Our
                 * volatile allocation bank has r8-r11 at indices 5-8. */
                nodes[ins->dst].forbidden |= pending_args;
                if (ins->loc.file == SC_ABI_GPR && ins->loc.reg >= 8 && ins->loc.reg <= 11) {
                    pending_args |= (uint16_t)(1u << (ins->loc.reg - 8 + preserved));
                }
            }
            fn->ra.narrow_integer |= ins->op == LIR_EXTEND;
            if (ins->dst != SC_VREG_NONE) {
                ++nodes[ins->dst].defs;
                nodes[ins->dst].definition = ins;
            }
            if (ins->dst2 != SC_VREG_NONE) ++nodes[ins->dst2].defs;
            if (ins->dst != SC_VREG_NONE && ins->dst2 != SC_VREG_NONE) ra_interfere(nodes, ins->dst, ins->dst2);
            if (ins->op == LIR_VBINARY) {
                uint32_t dst = ins->dst;
                nodes[dst].prefer = ins->a;
                /* A broadcast used by both halves stays intact until both
                 * instructions have read it. Aligned pairs cannot overlap partially. */
                if (nodes[dst].simd_width == 2) {
                    if (nodes[ins->a].simd_width == 1) ra_interfere(nodes, dst, ins->a);
                    if (nodes[ins->b].simd_width == 1) ra_interfere(nodes, dst, ins->b);
                }
            }
            if (ins->op == LIR_VDOT_ACCUM) {
                /* Both halves consume both packed inputs. */
                ra_interfere(nodes, ins->dst, ins->b);
                ra_interfere(nodes, ins->dst, ins->args[0]);
            }
            ra_def(nodes, &live, ins->dst, copy, weight);
            ra_def(nodes, &live, ins->dst2, SC_VREG_NONE, weight);
            if ((!x64 || fn->has_vectors) && (call ||
                         (ins->op >= LIR_SYSCALL_WRITE && ins->op <= LIR_SYSCALL_RENAMEAT2))) {
                ra_across_call(nodes, &live);
            }
            ra_use(nodes, &live, ins->a, weight);
            ra_use(nodes, &live, ins->b, weight);
            if (ins->a64_form == SC_A64_INDEXED) ra_use(nodes, &live, ins->a64_index, weight);
            for (size_t a = 0; a < ins->arg_count; ++a) ra_use(nodes, &live, ins->args[a], weight);
        }
    }

    ScRegOrder *priority = sc_arena_alloc_array(&scratch, ScRegOrder, n);
    size_t count = 0;
    fn->ra.remat = sc_arena_alloc_array(arena, ScRematConstant, n);
    int32_t remat_min = x64 ? INT32_MIN : -65536;
    int32_t remat_max = x64 ? INT32_MAX : 65535;
    for (uint32_t v = 0; v < n; ++v) {
        const ScLirInst *def = nodes[v].definition;
        if (nodes[v].defs == 1 && def != nullptr && def->op == LIR_CONST &&
            (x64 || !def->mutable_def) && def->imm >= remat_min && def->imm <= remat_max) {
            fn->ra.remat[v] = (ScRematConstant){ .value = (int32_t)def->imm, .active = true };
            continue;
        }
        if (nodes[v].weight != 0) {
            priority[count++] = (ScRegOrder){ .vreg = v, .weight = nodes[v].weight, .degree = nodes[v].count };
        }
    }
    qsort(priority, count, sizeof(*priority), ra_compare_priority);
    bool vectors_fit = true;
    for (size_t k = 0; k < count; ++k) {
        uint32_t v = priority[k].vreg;
        const ScRegNode *node = &nodes[v];
        if (node->simd_width != 0) {
            /* Win64 has six volatile XMM registers. All three ABIs leave the
             * selected vector bank caller-saved. The encoders reserve 0 and 1. */
            int limit = x64 ? (target->shadow_space == 0 ? 16 : 6) : 32;
            int reg = ra_simd_register(fn, nodes, v, x64 ? 2 : 16, limit);
            fn->ra.vreg_to_simd[v] = (int8_t)reg;
            vectors_fit &= reg >= 0;
            continue;
        }
        int callers = x64 ? (x64_leaf ? 4 : 0) : SC_A64_CALLER_REGS;
        bool fixed_capture = x64 && !fn->ra.narrow_integer && node->definition != nullptr &&
                             node->definition->op == LIR_ARG;
        int limit = node->no_caller || fixed_capture ? preserved : preserved + callers;
        uint16_t forbidden = node->forbidden;
        for (size_t j = 0; j < node->count; ++j) {
            int r = fn->ra.vreg_to_reg[node->neighbors[j]];
            if (r >= 0) forbidden |= (uint16_t)(1u << r);
        }
        int preferred = node->prefer == SC_VREG_NONE ? -1 : fn->ra.vreg_to_reg[node->prefer];
        int reg = -1;
        if (preferred >= 0 && preferred < limit && !(forbidden & (1u << preferred))) {
            reg = preferred;
        } else {
            /* On AArch64, use an available volatile register before paying to save a callee register. */
            for (int k = 0; k < limit; ++k) {
                int r = !x64 && limit > preserved ? (k + preserved) % limit : k;
                if (!(forbidden & (1u << r))) { reg = r; break; }
            }
        }
        if (reg < 0) continue;
        fn->ra.vreg_to_reg[v] = (int8_t)reg;
        if (reg < preserved) fn->ra.used_callee_regs |= (uint16_t)(1u << reg);
    }

    for (uint32_t v = 0; v < n; ++v) free(nodes[v].neighbors);
    sc_arena_destroy(&scratch);
    return vectors_fit && (!fn->has_vectors || ra_simd_body_fits(fn));
}
void sc_lir_regalloc(ScArena *arena, const ScTargetInfo *target, ScLirProgram *prog) {
    for (size_t fi = 0; fi < prog->func_count; ++fi) {
        ScLirFunc *fn = &prog->funcs[fi];
        uint32_t n = fn->vreg_count;
        fn->ra.vreg_to_slot = n > 0 ? sc_arena_alloc_array(arena, int32_t, n) : nullptr;
        fn->ra.alloca_slot = n > 0 ? sc_arena_alloc_array(arena, int32_t, n) : nullptr;
        fn->ra.remat = nullptr;
        fn->ra.used_callee_regs = 0;

        int num_regs = 0;
        if (target->arch == SC_ARCH_X86_64)       num_regs = 5;
        else if (target->arch == SC_ARCH_AARCH64) num_regs = SC_A64_CALLEE_REGS;

        if (num_regs > 0) {
            if (!ra_assign_regs(arena, fn, num_regs, target)) {
                ScArena scratch;
                sc_arena_init(&scratch, 0);
                sc_lir_disable_vectors(&scratch, fn);
                sc_arena_destroy(&scratch);
                fn->ra.vreg_to_simd = nullptr;
                fn->ra.simd_width = nullptr;
                fn->ra.used_callee_regs = 0;
                (void)ra_assign_regs(arena, fn, num_regs, target);
            }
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
            if ((fn->ra.vreg_to_reg != nullptr && fn->ra.vreg_to_reg[v] >= 0) ||
                (fn->ra.vreg_to_simd != nullptr && fn->ra.vreg_to_simd[v] >= 0) ||
                (fn->ra.remat != nullptr && fn->ra.remat[v].active)) {
                fn->ra.vreg_to_slot[v] = 0;
            } else {
                cur_off += 8;
                fn->ra.vreg_to_slot[v] = -(int32_t)cur_off;
            }
        }

        /* Add Win64 32-byte shadow space and align frame to 16 bytes */
        cur_off += target->shadow_space;
        fn->ra.frame_size = ra_align_up(cur_off, 16);
        if (fn->debug_vars != nullptr) ra_record_debug_liveness(arena, fn);
    }
}
