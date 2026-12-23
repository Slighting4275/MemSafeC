#include "backend/enc_driver.h"
#include "backend/select.h"

#include "backend/cfi.h"
#include "common/bitset.h"

#include <stdlib.h>

ScMachoImport sc_macho_runtime_import(ScLirOp op) {
    switch (op) {
    case LIR_SYSCALL_OPENAT: return SC_MACHO_OPEN;
    case LIR_SYSCALL_READ:
    case LIR_SYSCALL_READ_FD: return SC_MACHO_READ;
    case LIR_SYSCALL_WRITE:
    case LIR_SYSCALL_WRITE_FD: return SC_MACHO_WRITE;
    case LIR_SYSCALL_CLOSE: return SC_MACHO_CLOSE;
    case LIR_SYSCALL_MMAP: return SC_MACHO_MMAP;
    case LIR_SYSCALL_MUNMAP: return SC_MACHO_MUNMAP;
    default: return SC_MACHO_IMPORT_COUNT;
    }
}

bool sc_win_runtime_supported(ScLirOp op) {
    switch (op) {
    case LIR_SYSCALL_WRITE:
    case LIR_SYSCALL_MMAP:
    case LIR_SYSCALL_MUNMAP:
    case LIR_SYSCALL_EXIT:
    case LIR_SYSCALL_OPENAT:
    case LIR_SYSCALL_READ_FD:
    case LIR_SYSCALL_WRITE_FD:
    case LIR_SYSCALL_CLOSE:
        return true;
    default:
        return false;
    }
}

static void enc_function(const ScEncAdapter *adapter, const ScEncFunction *f) {
    ScCodeObj *obj = f->obj;
    const ScLirFunc *fn = f->fn;
    ScArena *arena = f->intern->arena;
    while (adapter->function_align > 1 && (obj->code_len % adapter->function_align) != 0)
        sc_codeobj_emit_u8(obj, adapter->align_fill);
    uint32_t fn_start = (uint32_t)obj->code_len;
    if (f->target->os == SC_OS_LINUX || (f->target->os == SC_OS_MACOS && f->prog->debug_info))
        sc_cfi_begin(obj, adapter->cfi_arch);
    adapter->prologue(f);

    obj->debug_pending = nullptr;
    obj->record_debug_moves = f->prog->debug_info;
    obj->debug_unmaterialized = nullptr;
    if (f->prog->debug_info) {
        obj->debug_unmaterialized = sc_arena_alloc(arena, ScBitSet);
        *obj->debug_unmaterialized = sc_bitset_new(arena, fn->vreg_count);
    }
    sc_codeobj_add_location(obj, arena, fn_start, (ScLirLocation){ .span = fn->span }, (ScLirDebugLive){});

    adapter->begin_body(f);
    uint32_t *block_offsets = calloc(fn->block_count, sizeof(uint32_t));
    if (block_offsets == nullptr) abort();
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        obj->debug_pending = nullptr;
        block_offsets[b] = (uint32_t)obj->code_len;
        const ScLirBlock *bb = &fn->blocks[b];
        adapter->begin_block(f, b);
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            uint32_t ins_start = (uint32_t)obj->code_len;
            i = adapter->instruction(f, bb, i);
            ScLirDebugLive live = ins->debug_live;
            if (ins != &bb->insts[i] && obj->debug_unmaterialized != nullptr) {
                /* No machine home was written for these folded intermediates. */
                for (const ScLirInst *folded = ins; folded < &bb->insts[i]; ++folded) {
                    if (!folded->is_dead) sc_bitset_set(obj->debug_unmaterialized, folded->dst);
                }
                live.through = nullptr;
                live.exit = bb->insts[i].debug_live.exit;
            }
            sc_codeobj_add_location(obj, arena, ins_start, bb->insts[i].location, live);
        }
        uint32_t term_start = (uint32_t)obj->code_len;
        adapter->terminator(f, bb, b);
        sc_codeobj_add_location(obj, arena, term_start, bb->term.location, bb->term.debug_live);
    }
    adapter->end_body(f, block_offsets);
    free(block_offsets);

    sc_cfi_end(obj);
    sc_codeobj_add_func(obj, fn->name, fn_start, (uint32_t)obj->code_len, fn->ra.frame_size);
    obj->funcs[obj->func_count - 1].source = fn->span;
    obj->funcs[obj->func_count - 1].debug_unmaterialized = obj->debug_unmaterialized;
}

void sc_enc_functions(ScCodeObj *obj, ScInterner *intern, const ScTargetInfo *target, const ScLirProgram *prog,
                      const ScEncAdapter *adapter, void *state) {
    for (size_t fi = 0; fi < prog->func_count; ++fi) {
        const ScEncFunction f = { .obj = obj, .intern = intern, .target = target, .prog = prog,
                                  .fn = &prog->funcs[fi], .state = state };
        enc_function(adapter, &f);
    }
}

void sc_lir_select(const ScTargetInfo *target, ScLirProgram *prog, bool optimized) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        ScLirFunc *fn = &prog->funcs[i];
        if (target->arch == SC_ARCH_X86_64) sc_x64_select(fn);
        else if (target->arch == SC_ARCH_AARCH64 && optimized) sc_a64_select(fn);
    }
}
