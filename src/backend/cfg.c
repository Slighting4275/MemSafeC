#include "backend/cfg.h"

#include <stdlib.h>

uint32_t sc_lir_add_block(ScLirFunc *fn) {
    if (fn->block_count == fn->block_cap) {
        uint32_t cap = fn->block_cap == 0 ? 8 : fn->block_cap * 2;
        ScLirBlock *blocks = realloc(fn->blocks, cap * sizeof(*blocks));
        if (blocks == nullptr) abort();
        fn->blocks = blocks;
        fn->block_cap = cap;
    }
    uint32_t id = fn->block_count++;
    fn->blocks[id] = (ScLirBlock){ .id = id };
    return id;
}

void sc_lir_append(ScLirBlock *block, ScLirInst inst) {
    if (block->inst_count == block->inst_cap) {
        size_t cap = block->inst_cap == 0 ? 16 : block->inst_cap * 2;
        ScLirInst *insts = realloc(block->insts, cap * sizeof(*insts));
        if (insts == nullptr) abort();
        block->insts = insts;
        block->inst_cap = cap;
    }
    block->insts[block->inst_count++] = inst;
}

size_t sc_lir_successors(const ScLirTerm *term, uint32_t out[2]) {
    if (term->kind == LIR_TERM_JMP) {
        out[0] = term->target;
        return 1;
    }
    if (term->kind == LIR_TERM_JNZ) {
        out[0] = term->target;
        out[1] = term->false_target;
        return out[0] == out[1] ? 1 : 2;
    }
    return 0;
}

static uint32_t sc_lir_common_dom(const ScLirCfg *cfg, uint32_t a, uint32_t b) {
    while (a != b) {
        while (cfg->order[a] > cfg->order[b]) a = cfg->idom[a];
        while (cfg->order[b] > cfg->order[a]) b = cfg->idom[b];
    }
    return a;
}

ScLirCfg sc_lir_build_cfg(ScArena *arena, const ScLirFunc *fn) {
    uint32_t n = fn->block_count;
    ScLirCfg cfg = { .count = n };
    if (n == 0) return cfg;
    cfg.rpo = sc_arena_alloc_array(arena, uint32_t, n);
    cfg.order = sc_arena_alloc_array(arena, uint32_t, n);
    cfg.idom = sc_arena_alloc_array(arena, uint32_t, n);
    cfg.pred_start = sc_arena_alloc_array(arena, uint32_t, (size_t)n + 1);
    uint32_t *stack = sc_arena_alloc_array(arena, uint32_t, n);
    uint8_t *next_edge = sc_arena_alloc_array(arena, uint8_t, n);
    for (uint32_t b = 0; b < n; ++b) {
        cfg.order[b] = SC_VREG_NONE;
        cfg.idom[b] = SC_VREG_NONE;
    }

    /* Iterative DFS keeps compiler stack use independent of CFG size. */
    size_t depth = 1;
    stack[0] = 0;
    cfg.order[0] = 0;
    uint32_t post = n;
    while (depth > 0) {
        uint32_t b = stack[depth - 1];
        uint32_t edges[2];
        size_t count = sc_lir_successors(&fn->blocks[b].term, edges);
        if (next_edge[b] >= count) {
            cfg.rpo[--post] = b;
            --depth;
            continue;
        }
        uint32_t dst = edges[next_edge[b]++];
        if (cfg.order[dst] == SC_VREG_NONE) {
            cfg.order[dst] = 0;
            stack[depth++] = dst;
        }
    }
    cfg.rpo += post;
    cfg.reachable = n - post;
    for (uint32_t i = 0; i < cfg.reachable; ++i) {
        uint32_t b = cfg.rpo[i];
        cfg.order[b] = i;
        uint32_t edges[2];
        size_t count = sc_lir_successors(&fn->blocks[b].term, edges);
        for (size_t e = 0; e < count; ++e) ++cfg.pred_start[edges[e] + 1];
    }
    for (uint32_t b = 0; b < n; ++b) cfg.pred_start[b + 1] += cfg.pred_start[b];
    cfg.preds = sc_arena_alloc_array(arena, uint32_t, cfg.pred_start[n]);
    for (uint32_t b = 0; b < n; ++b) stack[b] = cfg.pred_start[b];
    for (uint32_t i = 0; i < cfg.reachable; ++i) {
        uint32_t b = cfg.rpo[i], edges[2];
        size_t count = sc_lir_successors(&fn->blocks[b].term, edges);
        for (size_t e = 0; e < count; ++e) cfg.preds[stack[edges[e]]++] = b;
    }

    cfg.idom[0] = 0;
    bool changed;
    do {
        changed = false;
        for (uint32_t i = 1; i < cfg.reachable; ++i) {
            uint32_t b = cfg.rpo[i], dom = SC_VREG_NONE;
            for (uint32_t j = cfg.pred_start[b]; j < cfg.pred_start[b + 1]; ++j) {
                uint32_t p = cfg.preds[j];
                if (cfg.idom[p] == SC_VREG_NONE) continue;
                dom = dom == SC_VREG_NONE ? p : sc_lir_common_dom(&cfg, p, dom);
            }
            if (dom != cfg.idom[b]) {
                cfg.idom[b] = dom;
                changed = true;
            }
        }
    } while (changed);
    return cfg;
}

bool sc_lir_dominates(const ScLirCfg *cfg, uint32_t a, uint32_t b) {
    if (cfg->order[a] == SC_VREG_NONE || cfg->order[b] == SC_VREG_NONE) return false;
    while (cfg->order[b] > cfg->order[a]) b = cfg->idom[b];
    return a == b;
}

bool sc_lir_natural_loop(const ScLirCfg *cfg, uint32_t header, ScBitSet *members, uint32_t *work) {
    sc_bitset_clear_all(members);
    sc_bitset_set(members, header);
    bool back_edge = false;
    size_t count = 0;
    for (uint32_t i = cfg->pred_start[header]; i < cfg->pred_start[header + 1]; ++i) {
        uint32_t p = cfg->preds[i];
        if (!sc_lir_dominates(cfg, header, p)) continue;
        back_edge = true;
        if (!sc_bitset_test(members, p)) {
            sc_bitset_set(members, p);
            work[count++] = p;
        }
    }
    while (count > 0) {
        uint32_t b = work[--count];
        for (uint32_t i = cfg->pred_start[b]; i < cfg->pred_start[b + 1]; ++i) {
            uint32_t p = cfg->preds[i];
            if (!sc_bitset_test(members, p)) {
                sc_bitset_set(members, p);
                work[count++] = p;
            }
        }
    }
    return back_edge;
}

static void sc_lir_note_write(ScLirValue *values, uint32_t n, uint32_t v, uint32_t weight,
                              uint32_t block, size_t index) {
    if (v >= n) return;
    values[v].defs += weight;
    values[v].block = block;
    values[v].index = (uint32_t)index;
}

static void sc_lir_note_read(ScLirValue *values, uint32_t n, uint32_t v) {
    if (v < n) values[v].uses++;
}

void sc_lir_count_values(const ScLirFunc *fn, ScLirValue *values) {
    uint32_t n = fn->vreg_count;
    for (uint32_t v = 0; v < n; ++v) values[v] = (ScLirValue){};
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            sc_lir_note_write(values, n, ins->dst, ins->mutable_def ? 2u : 1u, b, i);
            sc_lir_note_write(values, n, ins->dst2, 1, b, i);
            for (size_t k = 0; k < sc_lir_use_count(ins); ++k) sc_lir_note_read(values, n, sc_lir_use(ins, k));
        }
        if (bb->term.kind == LIR_TERM_JNZ) sc_lir_note_read(values, n, bb->term.cond);
        if (bb->term.kind == LIR_TERM_RET) {
            sc_lir_note_read(values, n, bb->term.ret_val);
            sc_lir_note_read(values, n, bb->term.ret_val2);
        }
    }
}

ScLirValue *sc_lir_values(ScArena *arena, const ScLirFunc *fn) {
    ScLirValue *values = sc_arena_alloc_array(arena, ScLirValue, fn->vreg_count == 0 ? 1 : fn->vreg_count);
    sc_lir_count_values(fn, values);
    return values;
}

const ScLirInst *sc_lir_single_def(const ScLirFunc *fn, const ScLirValue *values, uint32_t v) {
    if (v >= fn->vreg_count || values[v].defs != 1) return nullptr;
    return &fn->blocks[values[v].block].insts[values[v].index];
}
