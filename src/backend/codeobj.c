#include "backend/enc.h"
#include "common/bitset.h"

#include <stdlib.h>
#include <string.h>

/* The code object both encoders write and every linker reads. */

void sc_codeobj_init(ScCodeObj *obj) {
    memset(obj, 0, sizeof(*obj));
}

void sc_codeobj_destroy(ScCodeObj *obj) {
    free(obj->code);
    free(obj->funcs);
    free(obj->relocs);
    free(obj->rodata);
    free(obj->data);
    free(obj->locations);
    free(obj->debug_moves);
    free(obj->eh_frame.bytes);
    memset(obj, 0, sizeof(*obj));
}

void sc_codeobj_emit_u8(ScCodeObj *obj, uint8_t b) {
    if (obj->code_len >= obj->code_cap) {
        size_t nc = obj->code_cap == 0 ? 256 : obj->code_cap * 2;
        uint8_t *nb = realloc(obj->code, nc);
        if (nb == nullptr) abort();
        obj->code = nb;
        obj->code_cap = nc;
    }
    obj->code[obj->code_len++] = b;
}

void sc_codeobj_emit_u32(ScCodeObj *obj, uint32_t v) {
    sc_codeobj_emit_u8(obj, (uint8_t)(v & 0xFF));
    sc_codeobj_emit_u8(obj, (uint8_t)((v >> 8) & 0xFF));
    sc_codeobj_emit_u8(obj, (uint8_t)((v >> 16) & 0xFF));
    sc_codeobj_emit_u8(obj, (uint8_t)((v >> 24) & 0xFF));
}

void sc_codeobj_emit_u64(ScCodeObj *obj, uint64_t v) {
    sc_codeobj_emit_u32(obj, (uint32_t)(v & 0xFFFFFFFFULL));
    sc_codeobj_emit_u32(obj, (uint32_t)(v >> 32));
}

void sc_codeobj_add_reloc_addend(ScCodeObj *obj, ScRelocKind kind, uint32_t offset, ScSymId sym, uint32_t addend) {
    if (obj->reloc_count >= obj->reloc_cap) {
        size_t nc = obj->reloc_cap == 0 ? 16 : obj->reloc_cap * 2;
        ScReloc *nr = realloc(obj->relocs, nc * sizeof(ScReloc));
        if (nr == nullptr) abort();
        obj->relocs = nr;
        obj->reloc_cap = nc;
    }
    obj->relocs[obj->reloc_count++] = (ScReloc){
        .kind = kind,
        .offset = offset,
        .target_sym = sym,
        .addend = addend,
    };
}

void sc_codeobj_add_reloc(ScCodeObj *obj, ScRelocKind kind, uint32_t offset, ScSymId sym) {
    sc_codeobj_add_reloc_addend(obj, kind, offset, sym, 0);
}

void sc_codeobj_set_rodata(ScCodeObj *obj, const uint8_t *data, size_t len) {
    free(obj->rodata);
    obj->rodata = nullptr;
    obj->rodata_len = 0;
    if (len > 0 && data != nullptr) {
        obj->rodata = malloc(len);
        if (obj->rodata == nullptr) abort();
        memcpy(obj->rodata, data, len);
        obj->rodata_len = len;
    }
}

void sc_codeobj_set_data(ScCodeObj *obj, const uint8_t *data, size_t len) {
    free(obj->data);
    obj->data = nullptr;
    obj->data_len = 0;
    if (len > 0 && data != nullptr) {
        obj->data = malloc(len);
        if (obj->data == nullptr) abort();
        memcpy(obj->data, data, len);
        obj->data_len = len;
    }
}

void sc_codeobj_add_data_pointers(ScCodeObj *obj, const ScLirProgram *prog) {
    for (size_t i = 0; i < prog->data_pointer_count; ++i) {
        const ScLirDataPointer *pointer = &prog->data_pointers[i];
        sc_codeobj_add_reloc_addend(obj, pointer->in_rodata ? SC_RELOC_DATA_ABS64_RODATA : SC_RELOC_DATA_ABS64_DATA,
                                    pointer->offset, SC_SYM_NONE, pointer->target);
    }
}

void sc_codeobj_add_func(ScCodeObj *obj, ScSymId name, uint32_t start, uint32_t end, uint32_t frame) {
    if (obj->func_count >= obj->func_cap) {
        size_t nc = obj->func_cap == 0 ? 16 : obj->func_cap * 2;
        ScFuncSpan *nf = realloc(obj->funcs, nc * sizeof(ScFuncSpan));
        if (nf == nullptr) abort();
        obj->funcs = nf;
        obj->func_cap = nc;
    }
    obj->funcs[obj->func_count++] = (ScFuncSpan){
        .name = name,
        .start_off = start,
        .end_off = end,
        .frame_size = frame,
    };
}

void sc_codeobj_debug_move(ScCodeObj *obj, uint32_t start, uint32_t end, uint32_t vreg, uint8_t reg, bool defines) {
    if (!obj->record_debug_moves || start >= end) return;
    if (obj->debug_move_count == obj->debug_move_cap) {
        size_t cap = obj->debug_move_cap == 0 ? 128 : 2 * obj->debug_move_cap;
        ScDebugMove *moves = realloc(obj->debug_moves, cap * sizeof(*moves));
        if (moves == nullptr) abort();
        obj->debug_moves = moves;
        obj->debug_move_cap = cap;
    }
    obj->debug_moves[obj->debug_move_count++] = (ScDebugMove){ start, end, vreg, reg, defines };
}

void sc_codeobj_add_location(ScCodeObj *obj, ScArena *arena, uint32_t start, ScLirLocation source,
                            ScLirDebugLive live) {
    const ScBitSet *pending = obj->debug_pending;
    if (live.entry == nullptr) {
        live.entry = pending;
    } else if (pending != nullptr && !sc_bitset_equals(live.entry, pending)) {
        ScBitSet *merged = sc_arena_alloc(arena, ScBitSet);
        *merged = sc_bitset_clone(arena, live.entry);
        (void)sc_bitset_union_with(merged, pending);
        live.entry = merged;
    }
    if (start == obj->code_len) {
        /* Coalesced copies leave their input value at the same PC. */
        obj->debug_pending = live.entry;
        return;
    }
    obj->debug_pending = nullptr;
    size_t first_move = obj->next_debug_move;
    obj->next_debug_move = obj->debug_move_count;
    if (source.span.file_id == SC_FILE_NONE) return;
    if (obj->location_count == obj->location_cap) {
        size_t cap = obj->location_cap == 0 ? 128 : obj->location_cap * 2;
        ScCodeLocation *locations = realloc(obj->locations, cap * sizeof(*locations));
        if (locations == nullptr) abort();
        obj->locations = locations;
        obj->location_cap = cap;
    }
    obj->locations[obj->location_count++] = (ScCodeLocation){
        .start_off = start, .end_off = (uint32_t)obj->code_len, .source = source, .debug_live = live,
        .first_debug_move = first_move, .debug_move_count = obj->debug_move_count - first_move,
    };
}
