#include "backend/cfg.h"

#include <stdlib.h>
#include <string.h>

enum {
    INLINE_SITE_COST = 64,
    INLINE_CALLER_COST = 240,
    INLINE_SITE_STACK = 128,
    INLINE_CALLER_STACK = 256,
    INLINE_MAX_BLOCKS = 40,
    INLINE_MAX_VREGS = 320,
};

typedef struct ScInlineTarget {
    const ScLirFunc *fn;
    ScLirFunc template;
    const ScLirInst *child;
    unsigned calls;
    unsigned cost, stack;
    size_t arg_count;
    unsigned live_blocks;
    bool duplicate;
} ScInlineTarget;

static int inline_compare_target(const void *a, const void *b) {
    const ScInlineTarget *x = a, *y = b;
    return (x->fn->name > y->fn->name) - (x->fn->name < y->fn->name);
}

static const ScInlineTarget *inline_find(const ScInlineTarget *targets, size_t count, ScSymId name) {
    const ScLirFunc key = { .name = name };
    const ScInlineTarget search = { .fn = &key };
    const ScInlineTarget *match = bsearch(&search, targets, count, sizeof(*targets), inline_compare_target);
    return match != nullptr && !match->duplicate ? match : nullptr;
}

static bool inline_is_call(const ScLirInst *ins) {
    return ins->op == LIR_CALL || ins->op == LIR_CALL_INDIRECT;
}

static void inline_count_calls(ScInlineTarget *target) {
    const ScLirFunc *fn = target->fn;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (!inline_is_call(ins)) continue;
            if (target->calls++ != 0) return;
            target->child = ins;
        }
    }
}

static void inline_prepare(ScArena *scratch, ScInlineTarget *entry, const ScInlineTarget *targets, size_t count) {
    const ScLirFunc *fn = entry->fn;
    if (entry->duplicate || !fn->inline_scalar_return || sc_lir_has(fn, SC_LIR_VECTORS) || sc_lir_has(fn, SC_LIR_VOLATILE_ACCESS) || fn->block_count == 0 ||
        fn->block_count > INLINE_MAX_BLOCKS || fn->vreg_count > INLINE_MAX_VREGS || entry->calls > 1) return;
    if (entry->child != nullptr) {
        const ScLirInst *call = entry->child;
        const ScInlineTarget *child = call->op == LIR_CALL ? inline_find(targets, count, call->callee) : nullptr;
        /* Leaf and one direct call to a known leaf. This also excludes every call cycle. */
        if (child == nullptr || child->calls != 0) return;
    }

    unsigned cost = 1, bytes = 0, live = 0;
    size_t arg_count = 0;
    bool saw_return = false;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        if (block->term.kind == LIR_TERM_NONE) continue;
        ++live;
        ++cost; /* Terminator. */
        uint32_t successors[2];
        size_t edges = sc_lir_successors(&block->term, successors);
        for (size_t j = 0; j < edges; ++j) {
            if (successors[j] == 0 || fn->blocks[successors[j]].term.kind == LIR_TERM_NONE) return;
        }
        if (block->term.kind == LIR_TERM_RET) {
            saw_return = true;
            cost += 2; /* Return move, including a possible narrow floating-point result. */
        }
        bool seen_body = false;
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (ins->is_dead) continue;
            if (ins->op == LIR_ARG) {
                if (b != 0 || seen_body) return;
                ++arg_count;
                ++cost; /* The call-site ABI may require extra instructions. */
            } else {
                seen_body = true;
                ++cost;
                if (ins->op == LIR_ALLOCA) {
                    if (ins->imm <= 0 || ins->imm > INLINE_SITE_STACK) return;
                    bytes += ((unsigned)ins->imm + 7u) & ~7u;
                }
            }
            if (cost > INLINE_SITE_COST || bytes > INLINE_SITE_STACK) return;
        }
    }
    if (!saw_return || cost > INLINE_SITE_COST) return;

    /* Snapshot the original bodies. Inline sites never clone earlier expansions. */
    entry->cost = cost;
    entry->stack = bytes;
    entry->arg_count = arg_count;
    entry->live_blocks = live;
    entry->template = *fn;
    entry->template.blocks = sc_arena_alloc_array(scratch, ScLirBlock, fn->block_count);
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *src = &fn->blocks[b];
        ScLirBlock *dst = &entry->template.blocks[b];
        dst->term = src->term;
        if (src->term.kind == LIR_TERM_NONE) continue;
        size_t live_count = 0;
        for (size_t i = 0; i < src->inst_count; ++i) live_count += !src->insts[i].is_dead;
        dst->insts = sc_arena_alloc_array(scratch, ScLirInst, live_count);
        for (size_t i = 0; i < src->inst_count; ++i) {
            if (!src->insts[i].is_dead) dst->insts[dst->inst_count++] = src->insts[i];
        }
    }
}

static bool inline_same_location(const ScLirAbiLoc *a, const ScLirAbiLoc *b) {
    if (a->file != b->file || a->width != b->width) return false;
    if (a->width != 1 && a->width != 2 && a->width != 4 && a->width != 8) return false;
    if (a->file == SC_ABI_STACK) return a->stack_off == b->stack_off;
    return (a->file == SC_ABI_GPR || a->file == SC_ABI_FPR) && a->reg == b->reg;
}

static uint8_t inline_capture_width(const ScLirAbiLoc *loc, const ScTargetInfo *target) {
    return loc->file == SC_ABI_FPR || (loc->file == SC_ABI_STACK && target->arch == SC_ARCH_AARCH64) ?
           loc->width : 8;
}

static unsigned inline_site_cost(const ScInlineTarget *entry, const ScLirInst *call, const ScTargetInfo *target) {
    unsigned cost = entry->cost;
    for (size_t i = 0; i < call->arg_count; ++i) {
        const ScLirAbiLoc *loc = &call->abi[i];
        uint8_t width = inline_capture_width(loc, target);
        if (loc->from_mem) {
            if (loc->mem_off != 0) cost += 2;
            if (loc->file != SC_ABI_FPR && width != 8) cost += 2;
        } else if (width != 8) {
            ++cost;
        }
    }
    return cost;
}

static bool inline_compatible(const ScInlineTarget *entry, const ScLirInst *call) {
    const ScLirFunc *body = &entry->template;
    if (call->dst2 != SC_VREG_NONE || call->arg_count != entry->arg_count || call->ret_count > 1) return false;
    if (call->ret_count == 1 && call->rets[0].from_mem) return false;
    for (size_t i = 0; i < call->arg_count; ++i) {
        if (!inline_same_location(&call->abi[i], &body->blocks[0].insts[i].loc)) return false;
    }
    for (uint32_t b = 0; b < body->block_count; ++b) {
        const ScLirTerm *term = &body->blocks[b].term;
        if (term->kind != LIR_TERM_RET) continue;
        if (term->ret_loc_count != call->ret_count || term->ret_val2 != SC_VREG_NONE ||
            (term->ret_val == SC_VREG_NONE) != (call->ret_count == 0)) return false;
        if (call->ret_count == 1 && (term->ret_locs[0].from_mem ||
            !inline_same_location(&call->rets[0], &term->ret_locs[0]))) return false;
    }
    return true;
}

static uint32_t inline_vreg(uint32_t base, uint32_t vreg) {
    return vreg == SC_VREG_NONE ? vreg : base + vreg;
}

static uint32_t inline_constant(ScLirFunc *fn, ScLirBlock *block, uint64_t bits) {
    uint32_t dst = fn->vreg_count++;
    sc_lir_append(block, (ScLirInst){ .op = LIR_CONST, .dst = dst, .dst2 = SC_VREG_NONE,
                                    .a = SC_VREG_NONE, .b = SC_VREG_NONE, .imm = (int64_t)bits });
    return dst;
}

static void inline_move(ScLirFunc *fn, ScLirBlock *block, uint32_t dst, uint32_t src, uint8_t width) {
    ScLirInst move = { .op = LIR_COPY, .dst = dst, .dst2 = SC_VREG_NONE, .a = src, .b = SC_VREG_NONE };
    if (width < 8) {
        move.op = LIR_AND;
        move.b = inline_constant(fn, block, (UINT64_C(1) << (width * 8)) - 1);
    }
    sc_lir_append(block, move);
}

static void inline_bind_args(ScLirFunc *fn, ScLirBlock *block, const ScLirBlock *entry,
                             const ScLirInst *call, uint32_t base, const ScTargetInfo *target) {
    const ScAbiFile order[] = { SC_ABI_STACK, SC_ABI_FPR, SC_ABI_GPR };
    for (size_t p = 0; p < sizeof order / sizeof *order; ++p) {
        for (size_t i = 0; i < call->arg_count; ++i) {
            const ScLirAbiLoc *loc = &call->abi[i];
            if (loc->file != order[p]) continue;
            uint32_t src = call->args[i], dst = inline_vreg(base, entry->insts[i].dst);
            uint8_t capture_width = inline_capture_width(loc, target);
            if (loc->from_mem) {
                if (loc->mem_off != 0) {
                    uint32_t offset = inline_constant(fn, block, loc->mem_off);
                    uint32_t addr = fn->vreg_count++;
                    sc_lir_append(block, (ScLirInst){ .op = LIR_ADD, .dst = addr, .dst2 = SC_VREG_NONE,
                                                    .a = src, .b = offset });
                    src = addr;
                }
                uint8_t load_width = loc->file == SC_ABI_FPR ? loc->width : 8;
                uint32_t result = load_width == capture_width ? dst : fn->vreg_count++;
                sc_lir_append(block, (ScLirInst){ .op = LIR_LOAD, .dst = result, .dst2 = SC_VREG_NONE,
                                                .a = src, .b = SC_VREG_NONE, .size_bytes = load_width,
                                                .is_unsigned = true });
                if (result != dst) inline_move(fn, block, dst, result, capture_width);
            } else {
                inline_move(fn, block, dst, src, capture_width);
            }
        }
    }
}

static void inline_inst(ScArena *arena, ScLirBlock *dst, ScLirInst ins, uint32_t base, const ScInlineSite *site) {
    ins.dst = inline_vreg(base, ins.dst);
    ins.dst2 = inline_vreg(base, ins.dst2);
    ins.a = inline_vreg(base, ins.a);
    ins.b = inline_vreg(base, ins.b);
    ins.location.inline_site = site;
    if (ins.arg_count != 0) {
        uint32_t *args = sc_arena_alloc_array(arena, uint32_t, ins.arg_count);
        for (size_t i = 0; i < ins.arg_count; ++i) args[i] = inline_vreg(base, ins.args[i]);
        ins.args = args;
    }
    sc_lir_append(dst, ins);
}

static void inline_result(ScLirFunc *fn, ScLirBlock *dst, const ScLirInst *call,
                          const ScLirTerm *term, uint32_t base, const ScInlineSite *site) {
    if (call->ret_count == 1) {
        uint8_t width = call->rets[0].file == SC_ABI_FPR ? call->rets[0].width : 8;
        size_t first = dst->inst_count;
        inline_move(fn, dst, call->dst, inline_vreg(base, term->ret_val), width);
        for (size_t i = first; i < dst->inst_count; ++i) {
            dst->insts[i].location = (ScLirLocation){ .span = term->location.span, .inline_site = site };
        }
    }
}

static void inline_site(ScArena *arena, ScLirFunc *fn, uint32_t b, size_t at,
                        const ScInlineTarget *entry, const ScTargetInfo *target, uint32_t *next) {
    ScLirBlock original = fn->blocks[b];
    const ScLirInst *call = &original.insts[at];
    const ScLirFunc *body = &entry->template;
    ScInlineSite *site = sc_arena_alloc(arena, ScInlineSite);
    fn->contents |= body->contents & SC_LIR_BYTE_WINDOWS;
    *site = (ScInlineSite){ .call_site = call->location.span, .callee = call->callee,
                            .parent = call->location.inline_site };
    uint32_t base = fn->vreg_count;
    fn->vreg_count += body->vreg_count;

    ScLirBlock prefix = { .id = b };
    for (size_t i = 0; i < at; ++i) sc_lir_append(&prefix, original.insts[i]);
    inline_bind_args(fn, &prefix, &body->blocks[0], call, base, target);
    for (size_t i = at; i < prefix.inst_count; ++i) prefix.insts[i].location = call->location;

    uint32_t resume = b;
    fn->blocks[b] = prefix;
    if (entry->live_blocks == 1) {
        const ScLirBlock *src = &body->blocks[0];
        for (size_t i = entry->arg_count; i < src->inst_count; ++i) {
            inline_inst(arena, &fn->blocks[b], src->insts[i], base, site);
        }
        inline_result(fn, &fn->blocks[b], call, &src->term, base, site);
    } else {
        uint32_t ids[INLINE_MAX_BLOCKS] = { b };
        uint32_t last = b, old_next = next[b];
        for (uint32_t i = 1; i < body->block_count; ++i) {
            if (body->blocks[i].term.kind == LIR_TERM_NONE) continue;
            ids[i] = sc_lir_add_block(fn);
            next[last] = ids[i];
            last = ids[i];
        }
        resume = sc_lir_add_block(fn);
        next[last] = resume;
        next[resume] = old_next;
        for (uint32_t j = 0; j < body->block_count; ++j) {
            const ScLirBlock *src = &body->blocks[j];
            ScLirTerm term = src->term;
            if (term.kind == LIR_TERM_NONE) continue;
            ScLirBlock *dst = &fn->blocks[ids[j]];
            for (size_t i = j == 0 ? entry->arg_count : 0; i < src->inst_count; ++i) {
                inline_inst(arena, dst, src->insts[i], base, site);
            }
            if (term.kind == LIR_TERM_RET) {
                inline_result(fn, dst, call, &src->term, base, site);
                term = (ScLirTerm){ .kind = LIR_TERM_JMP, .target = resume, .location = term.location };
            } else {
                term.target = ids[term.target];
                if (term.kind == LIR_TERM_JNZ) {
                    term.cond = inline_vreg(base, term.cond);
                    term.false_target = ids[term.false_target];
                }
            }
            term.location.inline_site = site;
            dst->term = term;
        }
    }

    ScLirBlock *tail = &fn->blocks[resume];
    for (size_t i = at + 1; i < original.inst_count; ++i) sc_lir_append(tail, original.insts[i]);
    tail->term = original.term;
    tail->simd_tail_plus_one = original.simd_tail_plus_one;
    tail->simd_body = original.simd_body;
    free(original.insts);
}

static void inline_apply_layout(ScLirFunc *fn, const uint32_t *next) {
    uint32_t n = fn->block_count;
    uint32_t *ids = malloc(n * sizeof(*ids));
    ScLirBlock *blocks = malloc(n * sizeof(*blocks));
    if (ids == nullptr || blocks == nullptr) abort();
    for (uint32_t i = 0, b = 0; i < n; ++i, b = next[b]) {
        ids[b] = i;
        blocks[i] = fn->blocks[b];
        blocks[i].id = i;
    }
    for (uint32_t i = 0; i < n; ++i) {
        ScLirBlock *block = &blocks[i];
        if (block->term.kind == LIR_TERM_JMP || block->term.kind == LIR_TERM_JNZ) {
            block->term.target = ids[block->term.target];
        }
        if (block->term.kind == LIR_TERM_JNZ) block->term.false_target = ids[block->term.false_target];
        if (block->simd_tail_plus_one != 0) block->simd_tail_plus_one = ids[block->simd_tail_plus_one - 1] + 1;
    }
    free(ids);
    free(fn->blocks);
    fn->blocks = blocks;
    fn->block_cap = n;
}

static bool inline_calls(ScArena *arena, ScLirFunc *fn, const ScInlineTarget *targets, size_t count,
                         const ScTargetInfo *target) {
    /* Stack promotion after inlining can expose originally escaped memory. */
    if (sc_lir_has(fn, SC_LIR_VOLATILE_ACCESS)) return false;
    unsigned budget = INLINE_CALLER_COST, stack = INLINE_CALLER_STACK;
    uint32_t originals = fn->block_count;
    uint32_t *next = nullptr;
    for (uint32_t b = 0; b < fn->block_count && budget > 0; ++b) {
        for (size_t i = 0; i < fn->blocks[b].inst_count && budget > 0;) {
            const ScLirInst *ins = &fn->blocks[b].insts[i];
            const ScInlineTarget *entry = !ins->is_dead && ins->op == LIR_CALL ?
                inline_find(targets, count, ins->callee) : nullptr;
            if (entry == nullptr || entry->fn == fn || entry->cost == 0 || entry->cost > budget ||
                entry->stack > stack || !inline_compatible(entry, ins)) {
                ++i;
                continue;
            }
            unsigned cost = inline_site_cost(entry, ins, target);
            if (cost > INLINE_SITE_COST || cost > budget) {
                ++i;
                continue;
            }
            if (entry->live_blocks > 1 && next == nullptr) {
                next = malloc(((size_t)originals + INLINE_CALLER_COST) * sizeof(*next));
                if (next == nullptr) abort();
                for (uint32_t j = 0; j < originals; ++j) next[j] = j + 1;
                next[originals - 1] = SC_VREG_NONE;
            }
            budget -= cost;
            stack -= entry->stack;
            /* A copied near leaf can expose its leaf call. It spends the
             * same caller budget, and no copied body introduces a cycle. */
            inline_site(arena, fn, b, i, entry, target, next);
        }
    }
    if (next != nullptr) inline_apply_layout(fn, next);
    free(next);
    return budget != INLINE_CALLER_COST;
}

void sc_lir_inline(ScArena *arena, ScLirProgram *prog, const ScTargetInfo *target, bool *changed) {
    if (prog->func_count < 2) return;
    ScArena scratch = {};
    sc_arena_init(&scratch, 0);
    ScInlineTarget *targets = sc_arena_alloc_array(&scratch, ScInlineTarget, prog->func_count);
    for (size_t i = 0; i < prog->func_count; ++i) targets[i].fn = &prog->funcs[i];
    qsort(targets, prog->func_count, sizeof(*targets), inline_compare_target);
    for (size_t i = 1; i < prog->func_count; ++i) {
        if (targets[i - 1].fn->name == targets[i].fn->name) targets[i - 1].duplicate = targets[i].duplicate = true;
    }
    for (size_t i = 0; i < prog->func_count; ++i) inline_count_calls(&targets[i]);
    for (size_t i = 0; i < prog->func_count; ++i) inline_prepare(&scratch, &targets[i], targets, prog->func_count);
    for (size_t i = 0; i < prog->func_count; ++i) changed[i] = inline_calls(arena, &prog->funcs[i], targets, prog->func_count, target);
    sc_arena_destroy(&scratch);
}
