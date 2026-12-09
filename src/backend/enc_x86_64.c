#include "backend/cfi.h"
#include "common/bitset.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* x86-64 register encodings */
enum {
    X64_RAX = 0, X64_RCX = 1, X64_RDX = 2, X64_RBX = 3,
    X64_RSP = 4, X64_RBP = 5, X64_RSI = 6, X64_RDI = 7,
    X64_R8  = 8, X64_R9  = 9, X64_R10 = 10, X64_R11 = 11,
    X64_R12 = 12, X64_R13 = 13, X64_R14 = 14, X64_R15 = 15,
};

static const uint8_t X64_ALLOC_REGS[] = { X64_RBX, X64_R12, X64_R13, X64_R14, X64_R15,
                                         X64_R8, X64_R9, X64_R10, X64_R11 };
enum { X64_DWARF_RBP = 6, X64_DWARF_RSP = 7, X64_DWARF_RIP = 16 };
/* RBX and R12–R15 have the same numbers in DWARF and machine operands. */

static uint8_t x64_dwarf_reg(uint8_t reg) {
    static const uint8_t dwarf[] = { 0, 2, 1, 3, 7, 6, 4, 5, 8, 9, 10, 11, 12, 13, 14, 15 };
    return dwarf[reg];
}

static uint8_t x64_rex(bool w, uint8_t reg, uint8_t rm) {
    return (uint8_t)(0x40 | (w ? 8 : 0) | ((reg >> 3) << 2) | (rm >> 3));
}

/* mov dst_reg, src_reg */
static void x64_mov_rr(ScCodeObj *o, uint8_t dst, uint8_t src) {
    if (dst == src) return;
    sc_codeobj_emit_u8(o, x64_rex(true, src, dst));
    sc_codeobj_emit_u8(o, 0x89);
    sc_codeobj_emit_u8(o, (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7)));
}

/* mov reg, [rbp + disp32] */
static void x64_load_slot(ScCodeObj *o, uint8_t reg, int32_t disp) {
    sc_codeobj_emit_u8(o, x64_rex(true, reg, X64_RBP));
    sc_codeobj_emit_u8(o, 0x8B);
    sc_codeobj_emit_u8(o, (uint8_t)(0x80 | ((reg & 7) << 3) | 5));
    sc_codeobj_emit_u32(o, (uint32_t)disp);
}

/* mov [rbp + disp32], reg */
static void x64_store_slot(ScCodeObj *o, int32_t disp, uint8_t reg) {
    sc_codeobj_emit_u8(o, x64_rex(true, reg, X64_RBP));
    sc_codeobj_emit_u8(o, 0x89);
    sc_codeobj_emit_u8(o, (uint8_t)(0x80 | ((reg & 7) << 3) | 5));
    sc_codeobj_emit_u32(o, (uint32_t)disp);
}

static void x64_mov_imm32(ScCodeObj *o, uint8_t dst, int32_t imm) {
    if (imm >= 0) {
        if (dst >= 8) sc_codeobj_emit_u8(o, 0x41);
        sc_codeobj_emit_u8(o, (uint8_t)(0xB8 + (dst & 7)));
    } else {
        sc_codeobj_emit_u8(o, x64_rex(true, 0, dst));
        sc_codeobj_emit_u8(o, 0xC7);
        sc_codeobj_emit_u8(o, (uint8_t)(0xC0 | (dst & 7)));
    }
    sc_codeobj_emit_u32(o, (uint32_t)imm);
}

/* Load vreg (from allocated callee-saved register OR stack slot) into `dst_reg` */
static void x64_load_vreg(ScCodeObj *o, const ScLirFunc *fn, uint8_t dst_reg, uint32_t vreg) {
    if (vreg >= fn->vreg_count) { o->bad_vreg = true; return; }
    if (fn->ra.remat != nullptr && fn->ra.remat[vreg].active) {
        x64_mov_imm32(o, dst_reg, fn->ra.remat[vreg].value);
    } else if (fn->ra.vreg_to_reg != nullptr && fn->ra.vreg_to_reg[vreg] >= 0) {
        x64_mov_rr(o, dst_reg, X64_ALLOC_REGS[fn->ra.vreg_to_reg[vreg]]);
    } else {
        x64_load_slot(o, dst_reg, fn->ra.vreg_to_slot[vreg]);
        uint32_t pc = (uint32_t)o->code_len;
        sc_codeobj_debug_move(o, pc, pc + 1, vreg, x64_dwarf_reg(dst_reg), false);
    }
}

/* Store `src_reg` into vreg (either allocated callee-saved register OR stack slot) */
static void x64_store_vreg(ScCodeObj *o, const ScLirFunc *fn, uint32_t vreg, uint8_t src_reg) {
    if (vreg >= fn->vreg_count) { o->bad_vreg = true; return; }
    if (fn->ra.vreg_to_reg != nullptr && fn->ra.vreg_to_reg[vreg] >= 0) {
        uint32_t pc = (uint32_t)o->code_len;
        x64_mov_rr(o, X64_ALLOC_REGS[fn->ra.vreg_to_reg[vreg]], src_reg);
        sc_codeobj_debug_move(o, pc, (uint32_t)o->code_len, vreg, x64_dwarf_reg(src_reg), true);
    } else {
        uint32_t pc = (uint32_t)o->code_len;
        x64_store_slot(o, fn->ra.vreg_to_slot[vreg], src_reg);
        sc_codeobj_debug_move(o, pc, (uint32_t)o->code_len, vreg, x64_dwarf_reg(src_reg), true);
    }
}

/* lea reg, [rbp + disp32] */
static void x64_lea_slot(ScCodeObj *o, uint8_t reg, int32_t disp) {
    sc_codeobj_emit_u8(o, x64_rex(true, reg, X64_RBP));
    sc_codeobj_emit_u8(o, 0x8D);
    sc_codeobj_emit_u8(o, (uint8_t)(0x80 | ((reg & 7) << 3) | 5));
    sc_codeobj_emit_u32(o, (uint32_t)disp);
}

/* movabs reg, imm64 */
static void x64_mov_imm64(ScCodeObj *o, uint8_t reg, uint64_t imm) {
    sc_codeobj_emit_u8(o, x64_rex(true, 0, reg));
    sc_codeobj_emit_u8(o, (uint8_t)(0xB8 + (reg & 7)));
    sc_codeobj_emit_u64(o, imm);
}

/* ---------------------------------------------------------------------------
 * M5a C-ABI move helpers. Memory operands use [r11 + disp32] (r11 is never an
 * argument or return register in SysV AMD64 or Win64).
 * ------------------------------------------------------------------------- */

static void x64_modrm_r11(ScCodeObj *o, uint8_t reg, uint32_t disp) {
    sc_codeobj_emit_u8(o, (uint8_t)(0x80 | ((reg & 7) << 3) | (X64_R11 & 7)));
    sc_codeobj_emit_u32(o, disp);
}

/* mov reg, qword [r11 + disp] */
static void x64_load_r11(ScCodeObj *o, uint8_t reg, uint32_t disp) {
    sc_codeobj_emit_u8(o, x64_rex(true, reg, X64_R11));
    sc_codeobj_emit_u8(o, 0x8B);
    x64_modrm_r11(o, reg, disp);
}

/* mov qword [r11 + disp], reg */
static void x64_store_r11(ScCodeObj *o, uint32_t disp, uint8_t reg) {
    sc_codeobj_emit_u8(o, x64_rex(true, reg, X64_R11));
    sc_codeobj_emit_u8(o, 0x89);
    x64_modrm_r11(o, reg, disp);
}

/* movq/movd xmmN, [r11 + disp] */
static void x64_load_xmm_r11(ScCodeObj *o, uint8_t xmm, uint32_t disp, uint8_t width) {
    sc_codeobj_emit_u8(o, width == 4 ? 0x66 : 0xF3);
    sc_codeobj_emit_u8(o, x64_rex(false, xmm, X64_R11));
    sc_codeobj_emit_u8(o, 0x0F);
    sc_codeobj_emit_u8(o, width == 4 ? 0x6E : 0x7E);
    x64_modrm_r11(o, xmm, disp);
}

/* movq/movd [r11 + disp], xmmN */
static void x64_store_xmm_r11(ScCodeObj *o, uint32_t disp, uint8_t xmm, uint8_t width) {
    sc_codeobj_emit_u8(o, 0x66);
    sc_codeobj_emit_u8(o, x64_rex(false, xmm, X64_R11));
    sc_codeobj_emit_u8(o, 0x0F);
    sc_codeobj_emit_u8(o, width == 4 ? 0x7E : 0xD6);
    x64_modrm_r11(o, xmm, disp);
}

/* movq/movd xmmN, gpr */
static void x64_mov_xmm_gpr(ScCodeObj *o, uint8_t xmm, uint8_t gpr, uint8_t width) {
    sc_codeobj_emit_u8(o, 0x66);
    sc_codeobj_emit_u8(o, x64_rex(width != 4, xmm, gpr));
    sc_codeobj_emit_u8(o, 0x0F);
    sc_codeobj_emit_u8(o, 0x6E);
    sc_codeobj_emit_u8(o, (uint8_t)(0xC0 | ((xmm & 7) << 3) | (gpr & 7)));
}

/* movq/movd gpr, xmmN (movd zero-extends into the full 64-bit register) */
static void x64_mov_gpr_xmm(ScCodeObj *o, uint8_t gpr, uint8_t xmm, uint8_t width) {
    sc_codeobj_emit_u8(o, 0x66);
    sc_codeobj_emit_u8(o, x64_rex(width != 4, xmm, gpr));
    sc_codeobj_emit_u8(o, 0x0F);
    sc_codeobj_emit_u8(o, 0x7E);
    sc_codeobj_emit_u8(o, (uint8_t)(0xC0 | ((xmm & 7) << 3) | (gpr & 7)));
}

/* mov qword [rsp + disp32], rax */
static void x64_store_rsp_rax(ScCodeObj *o, uint32_t disp) {
    sc_codeobj_emit_u8(o, 0x48); sc_codeobj_emit_u8(o, 0x89);
    sc_codeobj_emit_u8(o, 0x84); sc_codeobj_emit_u8(o, 0x24);
    sc_codeobj_emit_u32(o, disp);
}

static void x64_cvtss2sd_xmm0(ScCodeObj *o) {
    sc_codeobj_emit_u8(o, 0xF3); sc_codeobj_emit_u8(o, 0x0F); sc_codeobj_emit_u8(o, 0x5A); sc_codeobj_emit_u8(o, 0xC0);
}

static void x64_cvtsd2ss_xmm0(ScCodeObj *o) {
    sc_codeobj_emit_u8(o, 0xF2); sc_codeobj_emit_u8(o, 0x0F); sc_codeobj_emit_u8(o, 0x5A); sc_codeobj_emit_u8(o, 0xC0);
}

/* ---- M5d: Win64 lowering of the OS-service ops --------------------------
 * Before v5.3.0 a PE32+ image issued raw Linux `syscall`s for these, which
 * Windows (and wine) treat as NT system calls: sc_print wrote nothing and an
 * arena's mapping came back as an NTSTATUS. They now call kernel32 through
 * the IAT. Live values sit in callee-saved registers or rbp-relative slots,
 * and the frame keeps rsp 16-byte aligned with 32 bytes of shadow space. */
static void x64_emit_bytes(ScCodeObj *o, const uint8_t *b, size_t n) {
    for (size_t i = 0; i < n; ++i) sc_codeobj_emit_u8(o, b[i]);
}

static void x64_call_win_import(ScCodeObj *o, ScWinImport imp) {
    sc_codeobj_emit_u8(o, 0xFF); sc_codeobj_emit_u8(o, 0x15); /* call qword ptr [rip + disp32] */
    sc_codeobj_add_reloc_addend(o, SC_RELOC_X64_WIN64_IMPORT_RIP32, (uint32_t)o->code_len, SC_SYM_NONE, imp);
    sc_codeobj_emit_u32(o, 0);
}

static size_t x64_jump_short(ScCodeObj *o, uint8_t opcode) {
    sc_codeobj_emit_u8(o, opcode);
    size_t displacement = o->code_len;
    sc_codeobj_emit_u8(o, 0);
    return displacement;
}

static void x64_patch_short(ScCodeObj *o, size_t displacement, size_t target) {
    ptrdiff_t delta = (ptrdiff_t)target - (ptrdiff_t)(displacement + 1);
    if (delta < INT8_MIN || delta > INT8_MAX) abort();
    o->code[displacement] = (uint8_t)delta;
}

/* The public descriptor is int32_t. Store the full HANDLE separately, using
 * the same 3..34 descriptor range as Backend A. Allocate the table on demand. */
static constexpr uint32_t X64_WIN_FD_COUNT = 32;

static void x64_win_fd_table_addr(ScCodeObj *o, uint32_t *offset) {
    if (*offset == UINT32_MAX) {
        size_t aligned = (o->data_len + 7) & ~(size_t)7;
        size_t size = aligned + X64_WIN_FD_COUNT * 8;
        if (size > UINT32_MAX) abort();
        uint8_t *data = realloc(o->data, size);
        if (data == nullptr) abort();
        memset(data + o->data_len, 0, size - o->data_len);
        o->data = data;
        o->data_len = size;
        *offset = (uint32_t)aligned;
    }
    static const uint8_t LEA_R10[] = { 0x4C, 0x8D, 0x15 }; /* lea r10,[rip+disp32] */
    x64_emit_bytes(o, LEA_R10, sizeof LEA_R10);
    sc_codeobj_add_reloc_addend(o, SC_RELOC_X64_DATA_RIP32, (uint32_t)o->code_len, SC_SYM_NONE, *offset);
    sc_codeobj_emit_u32(o, 0);
}

static void x64_win_open(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, uint32_t *table) {
    bool write = ins->imm != 0;
    /* Reserve with INVALID_HANDLE_VALUE before CREATE_ALWAYS can truncate a file. */
    x64_win_fd_table_addr(o, table);
    x64_mov_imm32(o, X64_RDX, -1);
    static const uint8_t FIRST[] = { 0x31, 0xC9 }; /* xor ecx,ecx */
    x64_emit_bytes(o, FIRST, sizeof FIRST);
    size_t again = o->code_len;
    static const uint8_t CLAIM[] = {
        0x31, 0xC0,                         /* xor eax,eax */
        0xF0, 0x49, 0x0F, 0xB1, 0x14, 0xCA, /* lock cmpxchg [r10+rcx*8],rdx */
    };
    x64_emit_bytes(o, CLAIM, sizeof CLAIM);
    size_t claimed = x64_jump_short(o, 0x74);
    static const uint8_t NEXT[] = { 0xFF, 0xC1, 0x83, 0xF9, X64_WIN_FD_COUNT }; /* inc ecx; cmp ecx,32 */
    x64_emit_bytes(o, NEXT, sizeof NEXT);
    x64_patch_short(o, x64_jump_short(o, 0x72), again);

    x64_mov_imm32(o, X64_RAX, -1);
    size_t full = x64_jump_short(o, 0xEB);
    x64_patch_short(o, claimed, o->code_len);

    static const uint8_t ARGUMENTS[] = {
        0x48, 0x83, 0xEC, 0x40,                         /* sub rsp,64 */
        0x89, 0x4C, 0x24, 0x38,                         /* mov [rsp+56],ecx: save slot */
        0x45, 0x31, 0xC9,                               /* xor r9d,r9d: security */
        0x48, 0xC7, 0x44, 0x24, 0x28, 0x80, 0, 0, 0, /* flags: FILE_ATTRIBUTE_NORMAL */
        0x48, 0xC7, 0x44, 0x24, 0x30, 0, 0, 0, 0,    /* template: NULL */
    };
    x64_emit_bytes(o, ARGUMENTS, sizeof ARGUMENTS);
    x64_load_vreg(o, fn, X64_RCX, ins->a);
    x64_mov_imm32(o, X64_RDX, write ? 0x40000000 : INT32_MIN); /* GENERIC_WRITE / GENERIC_READ */
    x64_mov_imm32(o, X64_R8, 7); /* FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE */
    x64_mov_imm32(o, X64_RAX, write ? 2 : 3); /* CREATE_ALWAYS / OPEN_EXISTING */
    x64_store_rsp_rax(o, 32);
    x64_call_win_import(o, SC_WIN_CREATEFILE);
    x64_win_fd_table_addr(o, table);
    static const uint8_t PUBLISH[] = {
        0x8B, 0x4C, 0x24, 0x38,       /* mov ecx,[rsp+56] */
        0x48, 0x89, 0xC2,              /* mov rdx,rax */
        0x45, 0x31, 0xDB,              /* xor r11d,r11d */
        0x48, 0x83, 0xF8, 0xFF,       /* cmp rax,-1 */
        0x49, 0x0F, 0x44, 0xD3,       /* cmove rdx,r11: release the slot on failure */
        0x49, 0x89, 0x14, 0xCA,       /* mov [r10+rcx*8],rdx */
    };
    x64_emit_bytes(o, PUBLISH, sizeof PUBLISH);
    size_t invalid = x64_jump_short(o, 0x74);
    static const uint8_t DESCRIPTOR[] = { 0x8D, 0x41, 0x03 }; /* lea eax,[rcx+3] */
    x64_emit_bytes(o, DESCRIPTOR, sizeof DESCRIPTOR);
    x64_patch_short(o, invalid, o->code_len);
    static const uint8_t RESTORE[] = { 0x48, 0x83, 0xC4, 0x40 };
    x64_emit_bytes(o, RESTORE, sizeof RESTORE);
    x64_patch_short(o, full, o->code_len);
    x64_store_vreg(o, fn, ins->dst, X64_RAX);
}

static void x64_win_fd_op(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, uint32_t *table) {
    bool close = ins->op == LIR_SYSCALL_CLOSE;
    x64_load_vreg(o, fn, X64_RAX, ins->a);
    static const uint8_t CHECK_FD[] = {
        0x83, 0xE8, 0x03,              /* sub eax,3 */
        0x83, 0xF8, X64_WIN_FD_COUNT, /* cmp eax,32 */
    };
    x64_emit_bytes(o, CHECK_FD, sizeof CHECK_FD);
    size_t bad_fd = x64_jump_short(o, 0x73); /* jae */
    x64_win_fd_table_addr(o, table);
    static const uint8_t LOOKUP[] = {
        0x4D, 0x8D, 0x1C, 0xC2,       /* lea r11,[r10+rax*8] */
        0x49, 0x8B, 0x03,              /* mov rax,[r11] */
        0x48, 0x89, 0xC1,              /* mov rcx,rax */
        0x48, 0x8D, 0x50, 0x01,       /* lea rdx,[rax+1] */
        0x48, 0x83, 0xFA, 0x01,       /* cmp rdx,1: zero (empty) or -1 (reserved) */
    };
    x64_emit_bytes(o, LOOKUP, sizeof LOOKUP);
    size_t unused = x64_jump_short(o, 0x76); /* jbe */

    size_t failed;
    size_t changed = 0;
    if (close) {
        static const uint8_t RELEASE[] = {
            0x31, 0xD2,                         /* xor edx,edx */
            0xF0, 0x49, 0x0F, 0xB1, 0x13,     /* lock cmpxchg [r11],rdx */
        };
        x64_emit_bytes(o, RELEASE, sizeof RELEASE);
        changed = x64_jump_short(o, 0x75); /* jne */
        x64_call_win_import(o, SC_WIN_CLOSEHANDLE);
        static const uint8_t TEST_CLOSE[] = { 0x85, 0xC0 }; /* test eax,eax */
        x64_emit_bytes(o, TEST_CLOSE, sizeof TEST_CLOSE);
        failed = x64_jump_short(o, 0x74);
        x64_mov_imm32(o, X64_RAX, 0);
    } else {
        x64_load_vreg(o, fn, X64_RDX, ins->b);
        x64_load_vreg(o, fn, X64_R8, ins->args[0]);
        static const uint8_t CALL_ARGS[] = {
            0xB8, 0xFF, 0xFF, 0xFF, 0xFF,                /* mov eax,DWORD_MAX */
            0x49, 0x39, 0xC0,                             /* cmp r8,rax */
            0x4C, 0x0F, 0x47, 0xC0,                      /* cmova r8,rax */
            0x48, 0x83, 0xEC, 0x30,                      /* sub rsp,48 */
            0x48, 0xC7, 0x44, 0x24, 0x20, 0, 0, 0, 0, /* overlapped: NULL */
            0xC7, 0x44, 0x24, 0x28, 0, 0, 0, 0,        /* transferred = 0 */
            0x4C, 0x8D, 0x4C, 0x24, 0x28,                /* lea r9,[rsp+40]: bytes transferred */
        };
        x64_emit_bytes(o, CALL_ARGS, sizeof CALL_ARGS);
        x64_call_win_import(o, ins->op == LIR_SYSCALL_READ_FD ? SC_WIN_READFILE : SC_WIN_WRITEFILE);
        static const uint8_t RESULT[] = {
            0x89, 0xC1,                /* mov ecx,eax: Win32 BOOL */
            0x8B, 0x44, 0x24, 0x28,   /* mov eax,[rsp+40] */
            0x48, 0x83, 0xC4, 0x30,   /* add rsp,48 */
            0x85, 0xC9,                /* test ecx,ecx */
        };
        x64_emit_bytes(o, RESULT, sizeof RESULT);
        failed = x64_jump_short(o, 0x74);
    }
    size_t success = x64_jump_short(o, 0xEB);
    x64_patch_short(o, bad_fd, o->code_len);
    x64_patch_short(o, unused, o->code_len);
    if (close) x64_patch_short(o, changed, o->code_len);
    x64_patch_short(o, failed, o->code_len);
    x64_mov_imm64(o, X64_RAX, UINT64_MAX);
    x64_patch_short(o, success, o->code_len);
    x64_store_vreg(o, fn, ins->dst, X64_RAX);
}

/* dst = bytes written: WriteFile(GetStdHandle(fd == 2 ? -12 : -11), buf, len, &n, NULL) */
static void x64_win_write(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    static const uint8_t SUB48[] = { 0x48, 0x83, 0xEC, 0x30 };          /* sub rsp, 48 */
    static const uint8_t ADD48[] = { 0x48, 0x83, 0xC4, 0x30 };          /* add rsp, 48 */
    static const uint8_t RCX_RAX[] = { 0x48, 0x89, 0xC1 };              /* mov rcx, rax */
    static const uint8_t LEA_R9[] = { 0x4C, 0x8D, 0x4C, 0x24, 0x28 };   /* lea r9, [rsp+40] */
    static const uint8_t ARG5_0[] = { 0x48, 0xC7, 0x44, 0x24, 0x20, 0, 0, 0, 0 }; /* mov qword [rsp+32], 0 */
    static const uint8_t ZERO_N[] = { 0x48, 0xC7, 0x44, 0x24, 0x28, 0, 0, 0, 0 }; /* mov qword [rsp+40], 0 */
    static const uint8_t EAX_N[] = { 0x8B, 0x44, 0x24, 0x28 };          /* mov eax, [rsp+40] */
    int32_t std_handle = ins->imm == 2 ? -12 : -11;
    x64_emit_bytes(o, SUB48, sizeof SUB48);
    x64_emit_bytes(o, ZERO_N, sizeof ZERO_N);
    sc_codeobj_emit_u8(o, 0xB9); sc_codeobj_emit_u32(o, (uint32_t)std_handle); /* mov ecx, STD_*_HANDLE */
    x64_call_win_import(o, SC_WIN_GETSTDHANDLE);
    x64_emit_bytes(o, RCX_RAX, sizeof RCX_RAX);
    x64_load_vreg(o, fn, X64_RDX, ins->a);
    x64_load_vreg(o, fn, X64_R8, ins->b);
    x64_emit_bytes(o, LEA_R9, sizeof LEA_R9);
    x64_emit_bytes(o, ARG5_0, sizeof ARG5_0);
    x64_call_win_import(o, SC_WIN_WRITEFILE);
    x64_emit_bytes(o, EAX_N, sizeof EAX_N);
    x64_emit_bytes(o, ADD48, sizeof ADD48);
    x64_store_vreg(o, fn, ins->dst, X64_RAX);
}

/* dst = VirtualAlloc(NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE): zeroed, 0 on failure */
static void x64_win_mmap(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    x64_load_vreg(o, fn, X64_RDX, ins->a);
    sc_codeobj_emit_u8(o, 0x31); sc_codeobj_emit_u8(o, 0xC9);                         /* xor ecx, ecx */
    sc_codeobj_emit_u8(o, 0x41); sc_codeobj_emit_u8(o, 0xB8); sc_codeobj_emit_u32(o, 0x3000); /* mov r8d */
    sc_codeobj_emit_u8(o, 0x41); sc_codeobj_emit_u8(o, 0xB9); sc_codeobj_emit_u32(o, 0x04);   /* mov r9d */
    x64_call_win_import(o, SC_WIN_VIRTUALALLOC);
    x64_store_vreg(o, fn, ins->dst, X64_RAX);
}

/* Normalize the Win32 BOOL to the sc_free_pages convention: 0 or -1. */
static void x64_win_munmap(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    x64_load_vreg(o, fn, X64_RCX, ins->a);
    sc_codeobj_emit_u8(o, 0x31); sc_codeobj_emit_u8(o, 0xD2);                         /* xor edx, edx */
    sc_codeobj_emit_u8(o, 0x41); sc_codeobj_emit_u8(o, 0xB8); sc_codeobj_emit_u32(o, 0x8000); /* mov r8d */
    x64_call_win_import(o, SC_WIN_VIRTUALFREE);
    static const uint8_t NORMALIZE[] = {
        0x85, 0xC0,       /* test eax, eax */
        0x0F, 0x94, 0xC0, /* sete al */
        0x0F, 0xB6, 0xC0, /* movzx eax, al */
        0x48, 0xF7, 0xD8, /* neg rax */
    };
    x64_emit_bytes(o, NORMALIZE, sizeof NORMALIZE);
    x64_store_vreg(o, fn, ins->dst, X64_RAX);
}

/* ExitProcess(code) */
static void x64_win_exit(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    x64_load_vreg(o, fn, X64_RCX, ins->a);
    x64_call_win_import(o, SC_WIN_EXITPROCESS);
    sc_codeobj_emit_u8(o, 0x0F); sc_codeobj_emit_u8(o, 0x0B); /* ud2 */
}

/* Full C-ABI call sequence for LIR_CALL / LIR_CALL_INDIRECT. */
static void x64_emit_abi_call(ScCodeObj *o, const ScTargetInfo *target, const ScLirFunc *fn,
                              const ScLirInst *ins, bool indirect) {
    uint32_t shadow = target->shadow_space;
    uint32_t stack_alloc = (shadow + (uint32_t)ins->imm + 15U) & ~15U;
    if (stack_alloc > 0) {
        sc_codeobj_emit_u8(o, 0x48); sc_codeobj_emit_u8(o, 0x81);
        sc_codeobj_emit_u8(o, 0xEC); sc_codeobj_emit_u32(o, stack_alloc); /* sub rsp, imm32 */
    }
    /* 1. Stack arguments (rax / r11 scratch). */
    for (size_t k = 0; k < ins->arg_count; ++k) {
        const ScLirAbiLoc *l = &ins->abi[k];
        if (l->file != SC_ABI_STACK) continue;
        if (l->from_mem) {
            x64_load_vreg(o, fn, X64_R11, ins->args[k]);
            x64_load_r11(o, X64_RAX, l->mem_off);
        } else {
            x64_load_vreg(o, fn, X64_RAX, ins->args[k]);
        }
        x64_store_rsp_rax(o, shadow + l->stack_off);
    }
    /* 2. Vector-register arguments. */
    for (size_t k = 0; k < ins->arg_count; ++k) {
        const ScLirAbiLoc *l = &ins->abi[k];
        if (l->file != SC_ABI_FPR) continue;
        x64_load_vreg(o, fn, X64_R11, ins->args[k]);
        if (l->from_mem) x64_load_xmm_r11(o, l->reg, l->mem_off, l->width);
        else x64_mov_xmm_gpr(o, l->reg, X64_R11, l->width);
    }
    /* 3. General-purpose register arguments (never used as scratch above). */
    for (size_t k = 0; k < ins->arg_count; ++k) {
        const ScLirAbiLoc *l = &ins->abi[k];
        if (l->file != SC_ABI_GPR) continue;
        if (l->from_mem) {
            x64_load_vreg(o, fn, X64_R11, ins->args[k]);
            x64_load_r11(o, l->reg, l->mem_off);
        } else {
            x64_load_vreg(o, fn, l->reg, ins->args[k]);
        }
    }
    if (target->call_conv == SC_CC_SYSV_AMD64) {
        sc_codeobj_emit_u8(o, 0xB8); sc_codeobj_emit_u32(o, ins->fpr_used); /* mov eax, #vector regs */
    }
    if (indirect) {
        x64_load_vreg(o, fn, X64_R11, ins->a);
        sc_codeobj_emit_u8(o, 0x41); sc_codeobj_emit_u8(o, 0xFF); sc_codeobj_emit_u8(o, 0xD3); /* call r11 */
    } else {
        sc_codeobj_emit_u8(o, 0xE8);
        sc_codeobj_add_reloc(o, SC_RELOC_X64_CALL_REL32, (uint32_t)o->code_len, ins->callee);
        sc_codeobj_emit_u32(o, 0);
    }
    if (stack_alloc > 0) {
        sc_codeobj_emit_u8(o, 0x48); sc_codeobj_emit_u8(o, 0x81);
        sc_codeobj_emit_u8(o, 0xC4); sc_codeobj_emit_u32(o, stack_alloc); /* add rsp, imm32 */
    }
    /* 4. Results. */
    if (ins->ret_count == 0) {
        if (ins->dst < fn->vreg_count) x64_store_vreg(o, fn, ins->dst, X64_RAX);
        return;
    }
    if (!ins->rets[0].from_mem) {
        const ScLirAbiLoc *l = &ins->rets[0];
        if (l->file == SC_ABI_FPR) {
            x64_mov_gpr_xmm(o, X64_RAX, l->reg, l->width);
            x64_store_vreg(o, fn, ins->dst, X64_RAX);
        } else {
            x64_store_vreg(o, fn, ins->dst, l->reg);
        }
        return;
    }
    for (size_t k = 0; k < ins->arg_count; ++k) {
        if (ins->abi[k].file != SC_ABI_RETBUF) continue;
        x64_load_vreg(o, fn, X64_R11, ins->args[k]);
        for (uint8_t p = 0; p < ins->ret_count; ++p) {
            const ScLirAbiLoc *l = &ins->rets[p];
            if (l->file == SC_ABI_FPR) x64_store_xmm_r11(o, l->mem_off, l->reg, l->width);
            else x64_store_r11(o, l->mem_off, l->reg);
        }
        break;
    }
}

/* Emit inline 4 KB stack probe loop for Win64 frames > 4096 bytes (Q21) */
static void x64_emit_win64_chkstk(ScCodeObj *o, uint32_t frame_size) {
    /* mov r11, frame_size */
    x64_mov_imm64(o, X64_R11, frame_size);
    uint32_t loop_pos = (uint32_t)o->code_len;
    /* sub rsp, 4096 (48 81 EC 00 10 00 00) */
    sc_codeobj_emit_u8(o, 0x48); sc_codeobj_emit_u8(o, 0x81); sc_codeobj_emit_u8(o, 0xEC);
    sc_codeobj_emit_u32(o, 4096);
    /* test byte ptr [rsp], al (84 04 24) */
    sc_codeobj_emit_u8(o, 0x84); sc_codeobj_emit_u8(o, 0x04); sc_codeobj_emit_u8(o, 0x24);
    /* sub r11, 4096 (49 81 EB 00 10 00 00) */
    sc_codeobj_emit_u8(o, 0x49); sc_codeobj_emit_u8(o, 0x81); sc_codeobj_emit_u8(o, 0xEB);
    sc_codeobj_emit_u32(o, 4096);
    /* cmp r11, 4096 (49 81 FB 00 10 00 00) */
    sc_codeobj_emit_u8(o, 0x49); sc_codeobj_emit_u8(o, 0x81); sc_codeobj_emit_u8(o, 0xFB);
    sc_codeobj_emit_u32(o, 4096);
    /* ja loop_pos (0F 87 rel32) */
    sc_codeobj_emit_u8(o, 0x0F); sc_codeobj_emit_u8(o, 0x87);
    int32_t rel = (int32_t)loop_pos - (int32_t)(o->code_len + 4);
    sc_codeobj_emit_u32(o, (uint32_t)rel);
    /* sub rsp, r11 (4C 29 DC) */
    sc_codeobj_emit_u8(o, 0x4C); sc_codeobj_emit_u8(o, 0x29); sc_codeobj_emit_u8(o, 0xDC);
    /* test byte ptr [rsp], al */
    sc_codeobj_emit_u8(o, 0x84); sc_codeobj_emit_u8(o, 0x04); sc_codeobj_emit_u8(o, 0x24);
}

static void x64_patch_rel32(ScCodeObj *o, uint32_t disp_off, uint32_t target_off) {
    int32_t rel = (int32_t)target_off - (int32_t)(disp_off + 4);
    o->code[disp_off + 0] = (uint8_t)(rel & 0xFF);
    o->code[disp_off + 1] = (uint8_t)((rel >> 8) & 0xFF);
    o->code[disp_off + 2] = (uint8_t)((rel >> 16) & 0xFF);
    o->code[disp_off + 3] = (uint8_t)((rel >> 24) & 0xFF);
}

typedef struct X64JumpFixup {
    uint32_t disp_off;
    uint32_t target_bb;
} X64JumpFixup;

static void x64_jump_fixup(ScCodeObj *o, X64JumpFixup **fixups, size_t *count,
                            size_t *cap, uint32_t target) {
    if (*count == *cap) {
        *cap = *cap == 0 ? 16 : *cap * 2;
        X64JumpFixup *items = realloc(*fixups, *cap * sizeof(*items));
        if (items == nullptr) abort();
        *fixups = items;
    }
    (*fixups)[(*count)++] = (X64JumpFixup){ .disp_off = (uint32_t)o->code_len, .target_bb = target };
    sc_codeobj_emit_u32(o, 0);
}

typedef struct X64Value {
    const ScLirInst *definition;
    uint32_t defs, uses;
} X64Value;

static void x64_note_use(X64Value *values, uint32_t vreg) {
    if (vreg != SC_VREG_NONE) ++values[vreg].uses;
}

static X64Value *x64_select_values(const ScLirFunc *fn) {
    X64Value *values = calloc(fn->vreg_count == 0 ? 1 : fn->vreg_count, sizeof(*values));
    if (values == nullptr) abort();
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *bb = &fn->blocks[b];
        for (size_t i = 0; i < bb->inst_count; ++i) {
            const ScLirInst *ins = &bb->insts[i];
            if (ins->is_dead) continue;
            if (ins->dst != SC_VREG_NONE) {
                X64Value *v = &values[ins->dst];
                v->definition = ins;
                ++v->defs;
            }
            if (ins->dst2 != SC_VREG_NONE) ++values[ins->dst2].defs;
            x64_note_use(values, ins->a);
            x64_note_use(values, ins->b);
            for (size_t j = 0; j < ins->arg_count; ++j) x64_note_use(values, ins->args[j]);
        }
        if (bb->term.kind == LIR_TERM_JNZ) x64_note_use(values, bb->term.cond);
        if (bb->term.kind == LIR_TERM_RET) {
            x64_note_use(values, bb->term.ret_val);
            x64_note_use(values, bb->term.ret_val2);
        }
    }
    return values;
}

static bool x64_imm32(const X64Value *values, uint32_t vreg, int32_t *imm) {
    if (vreg == SC_VREG_NONE || values[vreg].defs != 1) return false;
    const ScLirInst *ins = values[vreg].definition;
    if (ins == nullptr || ins->op != LIR_CONST || ins->imm < INT32_MIN || ins->imm > INT32_MAX) return false;
    *imm = (int32_t)ins->imm;
    return true;
}

static uint8_t x64_phys(const ScLirFunc *fn, uint32_t vreg, uint8_t scratch) {
    return vreg < fn->vreg_count && fn->ra.vreg_to_reg[vreg] >= 0
               ? X64_ALLOC_REGS[fn->ra.vreg_to_reg[vreg]] : scratch;
}

static uint8_t x64_operand(ScCodeObj *o, const ScLirFunc *fn, uint32_t vreg, uint8_t scratch) {
    uint8_t r = x64_phys(fn, vreg, scratch);
    if (r == scratch) x64_load_vreg(o, fn, scratch, vreg);
    return r;
}

static void x64_rr(ScCodeObj *o, uint8_t op, uint8_t dst, uint8_t src) {
    sc_codeobj_emit_u8(o, x64_rex(true, src, dst));
    sc_codeobj_emit_u8(o, op);
    sc_codeobj_emit_u8(o, (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7)));
}

static void x64_alu_imm(ScCodeObj *o, uint8_t group, uint8_t dst, int32_t imm) {
    bool small = imm >= INT8_MIN && imm <= INT8_MAX;
    sc_codeobj_emit_u8(o, x64_rex(true, 0, dst));
    sc_codeobj_emit_u8(o, small ? 0x83 : 0x81);
    sc_codeobj_emit_u8(o, (uint8_t)(0xC0 | (group << 3) | (dst & 7)));
    if (small) sc_codeobj_emit_u8(o, (uint8_t)imm);
    else sc_codeobj_emit_u32(o, (uint32_t)imm);
}

static void x64_compare(ScCodeObj *o, const ScLirFunc *fn, const X64Value *values, const ScLirInst *ins) {
    uint8_t a = x64_operand(o, fn, ins->a, X64_RAX);
    int32_t imm;
    if (x64_imm32(values, ins->b, &imm)) x64_alu_imm(o, 7, a, imm);
    else x64_rr(o, 0x39, a, x64_operand(o, fn, ins->b, X64_RCX));
}

static uint8_t x64_compare_cc(ScLirOp op) {
    switch (op) {
        case LIR_CMP_EQ: return 4;
        case LIR_CMP_NE: return 5;
        case LIR_CMP_LT: return 12;
        case LIR_CMP_LE: return 14;
        case LIR_CMP_GT: return 15;
        case LIR_CMP_GE: return 13;
        case LIR_UCMP_LT: return 2;
        case LIR_UCMP_LE: return 6;
        case LIR_UCMP_GT: return 7;
        case LIR_UCMP_GE: return 3;
        default: return UINT8_MAX;
    }
}

static void x64_overflow_trap(ScCodeObj *o) {
    sc_codeobj_emit_u8(o, 0x71); sc_codeobj_emit_u8(o, 0x02); /* jno +2 */
    sc_codeobj_emit_u8(o, 0x0F); sc_codeobj_emit_u8(o, 0x0B); /* ud2 */
}

/* An address is base + index * 2^scale + displacement. UINT8_MAX means no index. */
static void x64_mem_address(ScCodeObj *o, uint8_t reg, uint8_t base, uint8_t index,
                            uint8_t scale, int32_t displacement) {
    bool sib = index != UINT8_MAX || (base & 7) == 4;
    uint8_t mod = displacement == 0 && (base & 7) != 5 ? 0 :
                  (displacement >= INT8_MIN && displacement <= INT8_MAX ? 1 : 2);
    sc_codeobj_emit_u8(o, (uint8_t)((mod << 6) | ((reg & 7) << 3) | (sib ? 4 : base & 7)));
    if (sib) {
        uint8_t ix = index == UINT8_MAX ? 4 : index & 7;
        sc_codeobj_emit_u8(o, (uint8_t)((scale << 6) | (ix << 3) | (base & 7)));
    }
    if (mod == 1) sc_codeobj_emit_u8(o, (uint8_t)displacement);
    else if (mod == 2) sc_codeobj_emit_u32(o, (uint32_t)displacement);
}

static void x64_mem(ScCodeObj *o, bool wide, bool escape, uint8_t op, uint8_t reg,
                    uint8_t base, uint8_t index, uint8_t scale, int32_t displacement) {
    uint8_t rex = x64_rex(wide, reg, base);
    if (index != UINT8_MAX) rex |= (uint8_t)((index >> 3) << 1);
    sc_codeobj_emit_u8(o, rex);
    if (escape) sc_codeobj_emit_u8(o, 0x0F);
    sc_codeobj_emit_u8(o, op);
    x64_mem_address(o, reg, base, index, scale, displacement);
}

static void x64_load_integer(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *load,
                             uint8_t base, uint8_t index, uint8_t scale) {
    uint8_t dst = x64_phys(fn, load->dst, X64_RAX);
    bool short_load = load->size_bytes == 1 || load->size_bytes == 2;
    bool wide = load->size_bytes != 4 || !load->is_unsigned;
    uint8_t op = 0x8B;
    if (short_load) op = (uint8_t)((load->is_unsigned ? 0xB6 : 0xBE) + (load->size_bytes == 2));
    else if (load->size_bytes == 4 && !load->is_unsigned) op = 0x63;
    x64_mem(o, wide, short_load, op, dst, base, index, scale, 0);
    x64_store_vreg(o, fn, load->dst, dst);
}

static void x64_simd_rr(ScCodeObj *o, uint8_t prefix, uint8_t op, uint8_t dst, uint8_t src) {
    if (prefix != 0) sc_codeobj_emit_u8(o, prefix);
    if ((dst | src) >= 8) sc_codeobj_emit_u8(o, x64_rex(false, dst, src));
    sc_codeobj_emit_u8(o, 0x0f);
    sc_codeobj_emit_u8(o, op);
    sc_codeobj_emit_u8(o, (uint8_t)(0xc0 | ((dst & 7) << 3) | (src & 7)));
}

static void x64_sse2_rr(ScCodeObj *o, uint8_t op, uint8_t dst, uint8_t src) {
    x64_simd_rr(o, 0x66, op, dst, src);
}

static uint8_t x64_fp_binary_opcode(ScLirOp op) {
    switch (op) {
        case LIR_FADD: return 0x58;
        case LIR_FSUB: return 0x5c;
        case LIR_FMUL: return 0x59;
        case LIR_FDIV: return 0x5e;
        default: abort();
    }
}

static void x64_sse2_copy(ScCodeObj *o, uint8_t dst, uint8_t src) {
    if (dst != src) x64_sse2_rr(o, 0x6f, dst, src); /* movdqa */
}

static void x64_sse2_shift(ScCodeObj *o, uint8_t op, uint8_t group, uint8_t reg, uint8_t count) {
    x64_sse2_rr(o, op, group, reg);
    sc_codeobj_emit_u8(o, count);
}

static void x64_sse2_shuffle(ScCodeObj *o, uint8_t dst, uint8_t src, uint8_t mask) {
    x64_sse2_rr(o, 0x70, dst, src); /* pshufd */
    sc_codeobj_emit_u8(o, mask);
}

static uint8_t x64_simd_reg(const ScLirFunc *fn, uint32_t v, uint8_t half) {
    return (uint8_t)(fn->ra.vreg_to_simd[v] + (fn->ra.simd_width[v] == 2 ? half : 0));
}

enum {
    X64_VEX_0F = 1, X64_VEX_0F38 = 2, X64_VEX_0F3A = 3,
    X64_VEX_66 = 1, X64_VEX_F3 = 2, X64_VEX_F2 = 3, X64_VEX_256 = 4, X64_VEX_W = 128,
};

static void x64_vex_prefix(ScCodeObj *o, uint8_t map, uint8_t flags, uint8_t reg,
                           uint8_t vsrc, uint8_t rm, uint8_t index) {
    uint8_t r = reg < 8 ? 0x80 : 0;
    uint8_t x = index < 8 || index == UINT8_MAX ? 0x40 : 0;
    uint8_t b = rm < 8 ? 0x20 : 0;
    uint8_t ext = (uint8_t)(((vsrc ^ 15) << 3) | flags);
    if (map == X64_VEX_0F && (flags & X64_VEX_W) == 0 && x && b) {
        sc_codeobj_emit_u8(o, 0xc5);
        sc_codeobj_emit_u8(o, r | ext);
    } else {
        sc_codeobj_emit_u8(o, 0xc4);
        sc_codeobj_emit_u8(o, r | x | b | map);
        sc_codeobj_emit_u8(o, ext);
    }
}

/* vsrc=0 encodes the reserved VEX.vvvv field for two-operand forms. */
static void x64_vex_rr(ScCodeObj *o, uint8_t map, uint8_t flags, uint8_t op,
                       uint8_t reg, uint8_t vsrc, uint8_t rm) {
    x64_vex_prefix(o, map, flags, reg, vsrc, rm, UINT8_MAX);
    sc_codeobj_emit_u8(o, op);
    sc_codeobj_emit_u8(o, (uint8_t)(0xc0 | ((reg & 7) << 3) | (rm & 7)));
}

static void x64_vex_mem(ScCodeObj *o, uint8_t map, uint8_t flags, uint8_t op, uint8_t reg,
                        uint8_t base, uint8_t index, uint8_t scale, int32_t displacement) {
    x64_vex_prefix(o, map, flags, reg, 0, base, index);
    sc_codeobj_emit_u8(o, op);
    x64_mem_address(o, reg, base, index, scale, displacement);
}

static void x64_vzeroupper(ScCodeObj *o) {
    static const uint8_t bytes[] = { 0xc5, 0xf8, 0x77 };
    x64_emit_bytes(o, bytes, sizeof bytes);
}

static void x64_avx2_load(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins,
                          uint8_t base, uint8_t index, uint8_t scale) {
    uint8_t dst = x64_simd_reg(fn, ins->dst, 0);
    if (ins->vector_float) {
        uint8_t flags = X64_VEX_256 | (ins->lane_bytes == 8 ? X64_VEX_66 : 0);
        x64_vex_mem(o, X64_VEX_0F, flags, 0x10, dst, base, index, scale, 0); /* vmovups/vmovupd */
        return;
    }
    if (ins->size_bytes == ins->lane_bytes) {
        x64_vex_mem(o, X64_VEX_0F, X64_VEX_F3 | X64_VEX_256, 0x6f, dst, base, index, scale, 0); /* vmovdqu */
        return;
    }
    uint8_t op = ins->size_bytes == 2 ? 0x23 : ins->is_unsigned ? 0x35 : 0x25;
    for (uint8_t half = 0; half < fn->ra.simd_width[ins->dst]; ++half) {
        x64_vex_mem(o, X64_VEX_0F38, X64_VEX_66 | X64_VEX_256, op, (uint8_t)(dst + half),
                    base, index, scale, 16 * half);
    }
}

static void x64_avx2_splat(ScCodeObj *o, const ScLirFunc *fn, const X64Value *values, const ScLirInst *ins) {
    uint8_t dst = x64_simd_reg(fn, ins->dst, 0);
    int32_t value;
    if (x64_imm32(values, ins->a, &value) && value == 0) {
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | X64_VEX_256, 0xef, dst, dst, dst); /* vpxor */
    } else {
        bool wide = ins->lane_bytes == 8;
        uint8_t src = x64_operand(o, fn, ins->a, X64_RAX);
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | (wide ? X64_VEX_W : 0), 0x6e, dst, 0, src); /* vmovd/q */
        x64_vex_rr(o, X64_VEX_0F38, X64_VEX_66 | X64_VEX_256, wide ? 0x59 : 0x58, dst, 0, dst);
    }
    if (fn->ra.simd_width[ins->dst] == 2) {
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | X64_VEX_256, 0x6f, (uint8_t)(dst + 1), 0, dst); /* vmovdqa */
    }
}

static void x64_avx2_shiftq(ScCodeObj *o, uint8_t dst, uint8_t src, uint8_t group) {
    /* For immediate shifts, VEX.vvvv names the destination. */
    x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | X64_VEX_256, 0x73, group, dst, src);
    sc_codeobj_emit_u8(o, 32);
}

static void x64_avx2_multiply_qwords(ScCodeObj *o, uint8_t dst, uint8_t a, uint8_t b) {
    uint8_t flags = X64_VEX_66 | X64_VEX_256;
    x64_avx2_shiftq(o, 0, a, 2); /* vpsrlq */
    x64_avx2_shiftq(o, 1, b, 2);
    x64_vex_rr(o, X64_VEX_0F, flags, 0xf4, 0, 0, b); /* vpmuludq */
    x64_vex_rr(o, X64_VEX_0F, flags, 0xf4, 1, 1, a);
    x64_vex_rr(o, X64_VEX_0F, flags, 0xd4, 0, 0, 1); /* vpaddq */
    x64_avx2_shiftq(o, 0, 0, 6); /* vpsllq */
    x64_vex_rr(o, X64_VEX_0F, flags, 0xf4, dst, a, b);
    x64_vex_rr(o, X64_VEX_0F, flags, 0xd4, dst, dst, 0);
}

static void x64_avx2_dot_accum(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint8_t even = x64_simd_reg(fn, ins->dst, 0), odd = x64_simd_reg(fn, ins->dst, 1);
    uint8_t a = x64_simd_reg(fn, ins->b, 0), b = x64_simd_reg(fn, ins->args[0], 0);
    uint8_t flags = X64_VEX_66 | X64_VEX_256;
    uint8_t map = ins->is_unsigned ? X64_VEX_0F : X64_VEX_0F38;
    uint8_t op = ins->is_unsigned ? 0xf4 : 0x28; /* vpmuludq/vpmuldq */
    x64_vex_rr(o, map, flags, op, 0, a, b);
    x64_vex_rr(o, X64_VEX_0F, flags, 0xd4, even, even, 0);
    x64_avx2_shiftq(o, 0, a, 2);
    x64_avx2_shiftq(o, 1, b, 2);
    x64_vex_rr(o, map, flags, op, 0, 0, 1);
    x64_vex_rr(o, X64_VEX_0F, flags, 0xd4, odd, odd, 0);
}

static void x64_avx2_sum(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    bool wide = ins->lane_bytes == 8;
    uint8_t op = wide ? 0xd4 : 0xfe;
    uint8_t a = x64_simd_reg(fn, ins->a, 0);
    if (fn->ra.simd_width[ins->a] == 2) {
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | X64_VEX_256, op, 0, a, (uint8_t)(a + 1));
        a = 0;
    }
    x64_vex_rr(o, X64_VEX_0F3A, X64_VEX_66 | X64_VEX_256, 0x39, a, 0, 1); /* vextracti128 */
    sc_codeobj_emit_u8(o, 1);
    x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, op, 0, a, 1);
    x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, 0x70, 1, 0, 0); /* vpshufd */
    sc_codeobj_emit_u8(o, 0x4e);
    x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, op, 0, 0, 1);
    if (!wide) {
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, 0x70, 1, 0, 0);
        sc_codeobj_emit_u8(o, 0xb1);
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, op, 0, 0, 1);
    }
    uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
    x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | (wide ? X64_VEX_W : 0), 0x7e, 0, 0, dst); /* vmovd/q */
    x64_store_vreg(o, fn, ins->dst, dst);
}

static void x64_fp_insert_low(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx2) {
    uint8_t dst = x64_simd_reg(fn, ins->dst, 0);
    uint8_t src = x64_operand(o, fn, ins->b, X64_RAX);
    bool wide = ins->lane_bytes == 8;
    if (avx2) {
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | (wide ? X64_VEX_W : 0), 0x6e, 0, 0, src);
        x64_vex_rr(o, X64_VEX_0F3A, X64_VEX_66 | X64_VEX_256, wide ? 0x0d : 0x0c, dst, dst, 0);
        sc_codeobj_emit_u8(o, 1); /* vblendps/vblendpd replaces lane zero. */
    } else {
        x64_mov_xmm_gpr(o, 0, src, ins->lane_bytes);
        x64_simd_rr(o, wide ? 0xf2 : 0xf3, 0x10, dst, 0); /* movsd/movss */
    }
}

static void x64_fp_sum(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx2) {
    uint8_t a = x64_simd_reg(fn, ins->a, 0);
    uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
    bool wide = ins->lane_bytes == 8;
    if (avx2) {
        /* Fold corresponding lanes in the low and high halves, then
         * reduce adjacent pairs in the resulting XMM register. */
        x64_vex_rr(o, X64_VEX_0F3A, X64_VEX_66 | X64_VEX_256, 0x19, a, 0, 0); /* vextractf128 */
        sc_codeobj_emit_u8(o, 1);
        x64_vex_rr(o, X64_VEX_0F, wide ? X64_VEX_66 : 0, 0x58, 1, a, 0); /* vaddps/vaddpd */
        if (!wide) {
            x64_vex_rr(o, X64_VEX_0F, 0, 0xc6, 0, 1, 1); /* vshufps */
            sc_codeobj_emit_u8(o, 0xb1);
            x64_vex_rr(o, X64_VEX_0F, 0, 0x58, 1, 1, 0); /* vaddps */
        }
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, 0x15, 0, 1, 1); /* vunpckhpd */
        x64_vex_rr(o, X64_VEX_0F, wide ? X64_VEX_F2 : X64_VEX_F3, 0x58, 1, 1, 0);
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | (wide ? X64_VEX_W : 0), 0x7e, 1, 0, dst); /* vmovd/q */
    } else {
        x64_sse2_copy(o, 1, a);
        if (!wide) {
            x64_sse2_copy(o, 0, a);
            x64_simd_rr(o, 0, 0xc6, 0, a); /* shufps */
            sc_codeobj_emit_u8(o, 0xb1);
            x64_simd_rr(o, 0, 0x58, 1, 0); /* addps */
        }
        x64_sse2_copy(o, 0, 1);
        x64_simd_rr(o, 0x66, 0x15, 0, 1); /* unpckhpd */
        x64_simd_rr(o, wide ? 0xf2 : 0xf3, 0x58, 1, 0); /* addsd/addss */
        x64_mov_gpr_xmm(o, dst, 1, ins->lane_bytes);
    }
    x64_store_vreg(o, fn, ins->dst, dst);
}

static void x64_sse2_load(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins,
                          uint8_t base, uint8_t index, uint8_t scale) {
    uint8_t dst = x64_simd_reg(fn, ins->dst, 0);
    if (ins->vector_float) {
        if (ins->lane_bytes == 8) sc_codeobj_emit_u8(o, 0x66);
        x64_mem(o, false, true, 0x10, dst, base, index, scale, 0); /* movups/movupd */
        return;
    }
    bool full = ins->size_bytes * ins->vector_lanes == 16;
    sc_codeobj_emit_u8(o, 0xf3);  /* movdqu for a full register, movq for exactly eight bytes */
    x64_mem(o, false, true, full ? 0x6f : 0x7e, dst, base, index, scale, 0);
    if (ins->size_bytes == ins->lane_bytes) return;
    if (ins->size_bytes == 2) {
        x64_sse2_rr(o, 0x61, dst, dst); /* punpcklwd */
        x64_sse2_shift(o, 0x72, 4, dst, 16);
        return;
    }

    if (ins->is_unsigned) {
        x64_sse2_rr(o, 0xef, 0, 0);  /* pxor */
    } else {
        x64_sse2_copy(o, 0, dst);
        x64_sse2_shift(o, 0x72, 4, 0, 31);  /* psrad */
    }
    if (full) {
        uint8_t high = x64_simd_reg(fn, ins->dst, 1);
        x64_sse2_copy(o, high, dst);
        x64_sse2_rr(o, 0x6a, high, 0); /* punpckhdq */
    }
    x64_sse2_rr(o, 0x62, dst, 0); /* punpckldq */
}

static void x64_vector_load(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *load,
                            uint8_t base, uint8_t index, uint8_t scale, bool avx2) {
    if (avx2) x64_avx2_load(o, fn, load, base, index, scale);
    else x64_sse2_load(o, fn, load, base, index, scale);
}

static void x64_vector_store(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *store,
                             uint8_t base, uint8_t index, uint8_t scale, bool avx2) {
    uint8_t src = x64_simd_reg(fn, store->b, 0);
    if (avx2) {
        uint8_t prefix = store->vector_float ? (store->lane_bytes == 8 ? X64_VEX_66 : 0) : X64_VEX_F3;
        x64_vex_mem(o, X64_VEX_0F, prefix | X64_VEX_256, store->vector_float ? 0x11 : 0x7f,
                    src, base, index, scale, 0);
        return;
    }
    if (store->vector_float) {
        if (store->lane_bytes == 8) sc_codeobj_emit_u8(o, 0x66);
        x64_mem(o, false, true, 0x11, src, base, index, scale, 0); /* movups/movupd */
        return;
    }
    sc_codeobj_emit_u8(o, 0xf3); /* movdqu */
    x64_mem(o, false, true, 0x7f, src, base, index, scale, 0);
}

static void x64_pcm_extend(ScCodeObj *o, uint8_t reg, bool high) {
    x64_sse2_rr(o, high ? 0x69 : 0x61, reg, reg); /* punpckhwd/punpcklwd */
    x64_sse2_shift(o, 0x72, 4, reg, 16); /* psrad */
}

static void x64_pcm_decode(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx2) {
    uint8_t src = x64_operand(o, fn, ins->a, X64_RAX);
    uint8_t dst = x64_operand(o, fn, ins->b, X64_RCX);
    if (avx2) {
        for (uint8_t half = 0; half < 2; ++half) {
            x64_vex_mem(o, X64_VEX_0F38, X64_VEX_66 | X64_VEX_256, 0x23, 0, src, UINT8_MAX, 0,
                        16 * half); /* vpmovsxwd */
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_256, 0x5b, 0, 0, 0); /* vcvtdq2ps */
            x64_vex_mem(o, X64_VEX_0F, X64_VEX_256, 0x11, 0, dst, UINT8_MAX, 0, 32 * half);
        }
    } else {
        sc_codeobj_emit_u8(o, 0xf3);
        x64_mem(o, false, true, 0x6f, 0, src, UINT8_MAX, 0, 0); /* movdqu */
        x64_sse2_copy(o, 1, 0);
        for (uint8_t half = 0; half < 2; ++half) {
            x64_pcm_extend(o, half, half != 0);
            x64_simd_rr(o, 0, 0x5b, half, half); /* cvtdq2ps */
            x64_mem(o, false, true, 0x11, half, dst, UINT8_MAX, 0, 16 * half);
        }
    }
}

static void x64_pcm_stereo(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx2) {
    uint8_t src = x64_operand(o, fn, ins->a, X64_RAX);
    uint8_t left = x64_operand(o, fn, ins->b, X64_RCX);
    uint8_t right = x64_operand(o, fn, ins->args[0], X64_RDX);
    if (avx2) {
        uint8_t packed = X64_VEX_66 | X64_VEX_256;
        x64_vex_mem(o, X64_VEX_0F, X64_VEX_F3 | X64_VEX_256, 0x6f, 0, src, UINT8_MAX, 0, 0);
        x64_vex_rr(o, X64_VEX_0F, packed, 0x72, 6, 1, 0); /* vpslld left, interleaved, 16 */
        sc_codeobj_emit_u8(o, 16);
        for (uint8_t reg = 0; reg < 2; ++reg) {
            x64_vex_rr(o, X64_VEX_0F, packed, 0x72, 4, reg, reg); /* vpsrad */
            sc_codeobj_emit_u8(o, 16);
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_256, 0x5b, reg, 0, reg); /* vcvtdq2ps */
            x64_vex_mem(o, X64_VEX_0F, X64_VEX_256, 0x11, reg, reg == 0 ? right : left, UINT8_MAX, 0, 0);
        }
    } else {
        sc_codeobj_emit_u8(o, 0xf3);
        x64_mem(o, false, true, 0x6f, 0, src, UINT8_MAX, 0, 0);
        x64_sse2_copy(o, 1, 0);
        x64_sse2_shift(o, 0x72, 6, 0, 16); /* pslld */
        for (uint8_t reg = 0; reg < 2; ++reg) {
            x64_sse2_shift(o, 0x72, 4, reg, 16);
            x64_simd_rr(o, 0, 0x5b, reg, reg);
            x64_mem(o, false, true, 0x11, reg, reg == 0 ? left : right, UINT8_MAX, 0, 0);
        }
    }
}

static void x64_pcm_interleave(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx2) {
    uint8_t frame = x64_operand(o, fn, ins->args[1], X64_RDX);
    if (avx2) {
        uint8_t packed = X64_VEX_66 | X64_VEX_256;
        uint8_t unaligned = X64_VEX_F3 | X64_VEX_256;
        uint8_t left = x64_operand(o, fn, ins->a, X64_RAX);
        x64_vex_mem(o, X64_VEX_0F, unaligned, 0x6f, 0, left, frame, 1, 0);
        uint8_t right = x64_operand(o, fn, ins->args[0], X64_RAX);
        x64_vex_mem(o, X64_VEX_0F, unaligned, 0x6f, 1, right, frame, 1, 0);
        x64_vex_rr(o, X64_VEX_0F, packed, 0x61, 2, 0, 1); /* frames 0..3 and 8..11 */
        x64_vex_rr(o, X64_VEX_0F, packed, 0x69, 0, 0, 1); /* frames 4..7 and 12..15 */
        x64_vex_rr(o, X64_VEX_0F3A, packed, 0x46, 1, 2, 0);
        sc_codeobj_emit_u8(o, 0x20); /* vperm2i128: join the two low halves */
        x64_vex_rr(o, X64_VEX_0F3A, packed, 0x46, 2, 2, 0);
        sc_codeobj_emit_u8(o, 0x31); /* vperm2i128: join the two high halves */
        uint8_t dst = x64_operand(o, fn, ins->b, X64_RAX);
        x64_vex_mem(o, X64_VEX_0F, unaligned, 0x7f, 1, dst, frame, 2, 0);
        x64_vex_mem(o, X64_VEX_0F, unaligned, 0x7f, 2, dst, frame, 2, 32);
    } else {
        uint8_t left = x64_operand(o, fn, ins->a, X64_RAX);
        sc_codeobj_emit_u8(o, 0xf3);
        x64_mem(o, false, true, 0x6f, 0, left, frame, 1, 0);
        uint8_t right = x64_operand(o, fn, ins->args[0], X64_RAX);
        sc_codeobj_emit_u8(o, 0xf3);
        x64_mem(o, false, true, 0x6f, 1, right, frame, 1, 0);
        x64_sse2_copy(o, 2, 0);
        x64_sse2_rr(o, 0x61, 0, 1); /* punpcklwd */
        x64_sse2_rr(o, 0x69, 2, 1); /* punpckhwd */
        uint8_t dst = x64_operand(o, fn, ins->b, X64_RAX);
        sc_codeobj_emit_u8(o, 0xf3);
        x64_mem(o, false, true, 0x7f, 0, dst, frame, 2, 0);
        sc_codeobj_emit_u8(o, 0xf3);
        x64_mem(o, false, true, 0x7f, 2, dst, frame, 2, 16);
    }
}

static void x64_byte_widen(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx2) {
    uint8_t src = x64_operand(o, fn, ins->a, X64_RAX);
    uint8_t pixel = x64_operand(o, fn, ins->args[0], X64_RDX);
    uint8_t channels = (uint8_t)ins->imm;
    uint8_t indexed = pixel;
    uint8_t scale = channels == 4 ? 2 : 0;
    uint8_t packed = X64_VEX_66 | X64_VEX_256;
    if (channels == 3) {
        x64_mem(o, true, false, 0x8d, X64_RCX, pixel, pixel, 1, 0); /* 3 * pixel */
        indexed = X64_RCX;
    }
    if (channels == 1) {
        if (avx2) {
            x64_vex_mem(o, X64_VEX_0F38, packed, 0x31, 1, src, pixel, 0, 0); /* vpmovzxbd */
        } else {
            sc_codeobj_emit_u8(o, 0x66);
            x64_mem(o, false, true, 0x6e, 1, src, pixel, 0, 0); /* movd */
            x64_sse2_rr(o, 0xef, 0, 0); /* pxor */
            x64_sse2_rr(o, 0x60, 1, 0); /* punpcklbw */
            x64_sse2_rr(o, 0x61, 1, 0); /* punpcklwd */
        }
    } else if (avx2 && channels == 3) {
        /* Two overlapping exact-width loads cover the 24 bytes. Align
         * each group of four pixels at the start of its 128-bit lane. */
        x64_vex_mem(o, X64_VEX_0F, X64_VEX_F3, 0x6f, 0, src, indexed, 0, 0);
        x64_vex_mem(o, X64_VEX_0F, X64_VEX_F3, 0x6f, 1, src, indexed, 0, 8);
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, 0x73, 3, 1, 1); /* vpsrldq */
        sc_codeobj_emit_u8(o, 4);
        x64_vex_rr(o, X64_VEX_0F3A, packed, 0x38, 0, 0, 1); /* vinserti128 */
        sc_codeobj_emit_u8(o, 1);
    } else if (channels == 3) {
        /* Read four overlapping dwords within the 12-byte group, moving the
         * last pixel up from the end of the final dword. */
        sc_codeobj_emit_u8(o, 0x66);
        x64_mem(o, false, true, 0x6e, 0, src, indexed, 0, 6);
        sc_codeobj_emit_u8(o, 0x66);
        x64_mem(o, false, true, 0x6e, 1, src, indexed, 0, 8);
        x64_sse2_shift(o, 0x72, 2, 1, 8);
        x64_sse2_rr(o, 0x62, 0, 1);
        x64_sse2_shift(o, 0x73, 7, 0, 8);
        sc_codeobj_emit_u8(o, 0x66);
        x64_mem(o, false, true, 0x6e, 1, src, indexed, 0, 3);
        x64_sse2_shift(o, 0x73, 7, 1, 4);
        x64_sse2_rr(o, 0xeb, 0, 1);
        sc_codeobj_emit_u8(o, 0x66);
        x64_mem(o, false, true, 0x6e, 1, src, indexed, 0, 0);
        x64_sse2_rr(o, 0xeb, 0, 1);
    } else if (avx2) {
        x64_vex_mem(o, X64_VEX_0F, X64_VEX_F3 | X64_VEX_256, 0x6f, 0, src, indexed, scale, 0);
    } else {
        sc_codeobj_emit_u8(o, 0xf3);
        x64_mem(o, false, true, 0x6f, 0, src, indexed, scale, 0);
    }
    for (uint8_t c = 0; c < channels; ++c) {
        uint8_t dst = x64_operand(o, fn, c == 0 ? ins->b : ins->args[c], X64_RAX);
        if (channels > 1) {
            uint8_t mask = x64_simd_reg(fn, ins->args[channels], 0);
            if (avx2 && channels == 3) {
                if (c != 0) {
                    x64_vex_rr(o, X64_VEX_0F, packed, 0x73, 3, 0, 0); /* vpsrldq */
                    sc_codeobj_emit_u8(o, 1);
                }
                x64_vex_rr(o, X64_VEX_0F38, packed, 0x00, 1, 0, mask); /* vpshufb */
            } else if (avx2) {
                if (c != 0) {
                    x64_vex_rr(o, X64_VEX_0F, packed, 0x72, 2, 0, 0); /* vpsrld */
                    sc_codeobj_emit_u8(o, 8);
                }
                x64_vex_rr(o, X64_VEX_0F, packed, 0xdb, 1, 0, mask); /* vpand */
            } else {
                if (c != 0) x64_sse2_shift(o, 0x72, 2, 0, 8);
                x64_sse2_copy(o, 1, 0);
                x64_sse2_rr(o, 0xdb, 1, mask);
            }
        }
        if (avx2) {
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_256, 0x5b, 1, 0, 1);
            x64_vex_mem(o, X64_VEX_0F, X64_VEX_256, 0x11, 1, dst, pixel, 2, 0);
        } else {
            x64_simd_rr(o, 0, 0x5b, 1, 1);
            x64_mem(o, false, true, 0x11, 1, dst, pixel, 2, 0);
        }
    }
}

static void x64_pcm_pack(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx2) {
    bool bytes = ins->op == LIR_VBYTE_PACK;
    uint8_t src = x64_operand(o, fn, ins->a, X64_RAX);
    uint8_t dst = x64_operand(o, fn, ins->b, X64_RCX);
    uint8_t low = x64_simd_reg(fn, ins->args[0], 0);
    uint8_t high = x64_simd_reg(fn, ins->args[1], 0);
    for (uint8_t half = 0; half < 2; ++half) {
        if (avx2) {
            x64_vex_mem(o, X64_VEX_0F, X64_VEX_256, 0x10, half, src, UINT8_MAX, 0, 32 * half);
            /* The second operand supplies the result for unordered inputs. */
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_256, 0x5f, half, half, low);
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_256, 0x5d, half, half, high);
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_F3 | X64_VEX_256, 0x5b, half, 0, half); /* vcvttps2dq */
        } else {
            x64_mem(o, false, true, 0x10, half, src, UINT8_MAX, 0, 16 * half);
            x64_simd_rr(o, 0, 0x5f, half, low);
            x64_simd_rr(o, 0, 0x5d, half, high);
            x64_simd_rr(o, 0xf3, 0x5b, half, half); /* cvttps2dq */
        }
    }
    if (avx2) {
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | X64_VEX_256, 0x6b, 0, 0, 1); /* vpackssdw */
        x64_vex_rr(o, X64_VEX_0F3A, X64_VEX_66 | X64_VEX_256 | X64_VEX_W, 0x00, 0, 0, 0);
        sc_codeobj_emit_u8(o, 0xd8); /* vpermq restores the order across the two 128-bit halves. */
        if (bytes) {
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_66 | X64_VEX_256, 0x67, 0, 0, 0); /* vpackuswb */
            x64_vex_rr(o, X64_VEX_0F3A, X64_VEX_66 | X64_VEX_256 | X64_VEX_W, 0x00, 0, 0, 0);
            sc_codeobj_emit_u8(o, 0xd8); /* Join the two distinct qwords in the low lane. */
        }
        x64_vex_mem(o, X64_VEX_0F, X64_VEX_F3 | (bytes ? 0 : X64_VEX_256), 0x7f, 0, dst, UINT8_MAX, 0, 0);
    } else {
        x64_sse2_rr(o, 0x6b, 0, 1); /* packssdw */
        if (bytes) x64_sse2_rr(o, 0x67, 0, 0); /* packuswb */
        sc_codeobj_emit_u8(o, bytes ? 0x66 : 0xf3);
        x64_mem(o, false, true, bytes ? 0xd6 : 0x7f, 0, dst, UINT8_MAX, 0, 0);
    }
}

#include "enc_x86_64_pack.inc"

/* value and xmm1 are scratch. Select with XOR and the signed comparison mask. */
static void x64_sse2_peak_max(ScCodeObj *o, uint8_t acc, uint8_t value) {
    x64_sse2_copy(o, 1, value);
    x64_sse2_rr(o, 0x66, 1, acc); /* pcmpgtd */
    x64_sse2_rr(o, 0xef, value, acc);
    x64_sse2_rr(o, 0xdb, value, 1);
    x64_sse2_rr(o, 0xef, acc, value);
}

static void x64_pcm_peak(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx2) {
    uint8_t src = x64_operand(o, fn, ins->b, X64_RAX);
    uint8_t acc = x64_simd_reg(fn, ins->a, 0);
    if (avx2) {
        x64_vex_mem(o, X64_VEX_0F38, X64_VEX_66 | X64_VEX_256, 0x23, 0, src, UINT8_MAX, 0, 0);
        x64_vex_rr(o, X64_VEX_0F38, X64_VEX_66 | X64_VEX_256, 0x1e, 0, 0, 0); /* vpabsd */
        x64_vex_rr(o, X64_VEX_0F38, X64_VEX_66 | X64_VEX_256, 0x3d, acc, acc, 0); /* vpmaxsd */
    } else {
        sc_codeobj_emit_u8(o, 0xf3);
        x64_mem(o, false, true, 0x7e, 0, src, UINT8_MAX, 0, 0); /* movq, four packed words */
        x64_pcm_extend(o, 0, false);
        x64_sse2_copy(o, 1, 0);
        x64_sse2_shift(o, 0x72, 4, 1, 31);
        x64_sse2_rr(o, 0xef, 0, 1);
        x64_sse2_rr(o, 0xfa, 0, 1); /* abs(x) = (x xor sign) - sign */
        x64_sse2_peak_max(o, acc, 0);
    }
}

static void x64_pcm_peak_finish(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx2) {
    uint8_t acc = x64_simd_reg(fn, ins->a, 0);
    if (avx2) {
        x64_vex_rr(o, X64_VEX_0F3A, X64_VEX_66 | X64_VEX_256, 0x39, acc, 0, 1);
        sc_codeobj_emit_u8(o, 1); /* vextracti128 */
        x64_vex_rr(o, X64_VEX_0F38, X64_VEX_66, 0x3d, 0, acc, 1);
        const uint8_t swaps[] = { 0x4e, 0xb1 };
        for (size_t i = 0; i < sizeof swaps; ++i) {
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, 0x70, 1, 0, 0);
            sc_codeobj_emit_u8(o, swaps[i]);
            x64_vex_rr(o, X64_VEX_0F38, X64_VEX_66, 0x3d, 0, 0, 1);
        }
        acc = 0;
    } else {
        x64_sse2_shuffle(o, 0, acc, 0x4e);
        x64_sse2_peak_max(o, acc, 0);
        x64_sse2_shuffle(o, 0, acc, 0xb1);
        x64_sse2_peak_max(o, acc, 0);
    }
    uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
    x64_mov_gpr_xmm(o, dst, acc, 4);
    x64_store_vreg(o, fn, ins->dst, dst);
}

/* SSE2 only multiplies the even dwords. The 32-bit case interleaves the
 * low halves. For 64-bit lanes only the two cross terms and low product
 * contribute to the result modulo 2^64. */
static void x64_sse2_multiply(ScCodeObj *o, uint8_t dst, uint8_t a, uint8_t b, bool wide) {
    if (dst == b) { uint8_t swap = a; a = b; b = swap; }
    x64_sse2_copy(o, 0, a);
    x64_sse2_copy(o, 1, b);
    x64_sse2_shift(o, 0x73, 2, 0, 32); /* psrlq */
    x64_sse2_shift(o, 0x73, 2, 1, 32);
    if (wide) {
        x64_sse2_rr(o, 0xf4, 0, b); /* pmuludq */
        x64_sse2_rr(o, 0xf4, 1, a);
        x64_sse2_rr(o, 0xd4, 0, 1); /* paddq */
        x64_sse2_shift(o, 0x73, 6, 0, 32); /* psllq */
        x64_sse2_copy(o, dst, a);
        x64_sse2_rr(o, 0xf4, dst, b);
        x64_sse2_rr(o, 0xd4, dst, 0);
    } else {
        x64_sse2_rr(o, 0xf4, 0, 1);
        x64_sse2_copy(o, dst, a);
        x64_sse2_rr(o, 0xf4, dst, b);
        x64_sse2_shuffle(o, dst, dst, 0x88);
        x64_sse2_shuffle(o, 0, 0, 0x88);
        x64_sse2_rr(o, 0x62, dst, 0);
    }
}

static uint8_t x64_vector_binary_opcode(ScLirOp op, bool wide) {
    switch (op) {
        case LIR_ADD: return wide ? 0xd4 : 0xfe; /* paddq/paddd */
        case LIR_SUB: return wide ? 0xfb : 0xfa; /* psubq/psubd */
        case LIR_AND: return 0xdb;
        case LIR_OR:  return 0xeb;
        case LIR_XOR: return 0xef;
        default: abort();
    }
}

static void x64_avx2_binary(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    bool wide = ins->lane_bytes == 8;
    if (ins->vector_float) {
        uint8_t dst = x64_simd_reg(fn, ins->dst, 0);
        uint8_t a = x64_simd_reg(fn, ins->a, 0), b = x64_simd_reg(fn, ins->b, 0);
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_256 | (wide ? X64_VEX_66 : 0),
                   x64_fp_binary_opcode((ScLirOp)ins->imm), dst, a, b);
        return;
    }
    for (uint8_t half = 0; half < fn->ra.simd_width[ins->dst]; ++half) {
        uint8_t dst = x64_simd_reg(fn, ins->dst, half);
        uint8_t a = x64_simd_reg(fn, ins->a, half), b = x64_simd_reg(fn, ins->b, half);
        if (ins->imm == LIR_MUL && wide) {
            x64_avx2_multiply_qwords(o, dst, a, b);
        } else {
            bool mul = ins->imm == LIR_MUL;
            uint8_t op = mul ? 0x40 : x64_vector_binary_opcode((ScLirOp)ins->imm, wide); /* vpmulld */
            x64_vex_rr(o, mul ? X64_VEX_0F38 : X64_VEX_0F, X64_VEX_66 | X64_VEX_256, op, dst, a, b);
        }
    }
}

static void x64_sse2_binary(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    bool wide = ins->lane_bytes == 8;
    if (ins->vector_float) {
        uint8_t dst = x64_simd_reg(fn, ins->dst, 0);
        uint8_t a = x64_simd_reg(fn, ins->a, 0), b = x64_simd_reg(fn, ins->b, 0);
        /* Preserve operand order even for add and multiply, which can
         * select a different NaN payload when their operands are swapped. */
        uint8_t work = dst == b && dst != a ? 0 : dst;
        x64_sse2_copy(o, work, a);
        x64_simd_rr(o, wide ? 0x66 : 0, x64_fp_binary_opcode((ScLirOp)ins->imm), work, b);
        x64_sse2_copy(o, dst, work);
        return;
    }
    for (uint8_t half = 0; half < fn->ra.simd_width[ins->dst]; ++half) {
        uint8_t dst = x64_simd_reg(fn, ins->dst, half);
        uint8_t a = x64_simd_reg(fn, ins->a, half), b = x64_simd_reg(fn, ins->b, half);
        if (ins->imm == LIR_MUL) {
            x64_sse2_multiply(o, dst, a, b, wide);
            continue;
        }
        uint8_t op = x64_vector_binary_opcode((ScLirOp)ins->imm, wide);
        if (dst == b && dst != a) {
            if (ins->imm == LIR_SUB) {
                x64_sse2_copy(o, 0, a);
                x64_sse2_rr(o, op, 0, b);
                x64_sse2_copy(o, dst, 0);
                continue;
            }
            b = a;
            a = dst;
        }
        x64_sse2_copy(o, dst, a);
        x64_sse2_rr(o, op, dst, b);
    }
}

static void x64_sse2_dot_accum(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint8_t even = x64_simd_reg(fn, ins->dst, 0), odd = x64_simd_reg(fn, ins->dst, 1);
    uint8_t a = x64_simd_reg(fn, ins->b, 0), b = x64_simd_reg(fn, ins->args[0], 0);
    x64_sse2_copy(o, 0, a);
    x64_sse2_rr(o, 0xf4, 0, b); /* pmuludq: lanes 0 and 2 */
    x64_sse2_rr(o, 0xd4, even, 0); /* paddq */
    x64_sse2_copy(o, 0, a);
    x64_sse2_copy(o, 1, b);
    x64_sse2_shift(o, 0x73, 2, 0, 32); /* psrlq */
    x64_sse2_shift(o, 0x73, 2, 1, 32);
    x64_sse2_rr(o, 0xf4, 0, 1); /* pmuludq: lanes 1 and 3 */
    x64_sse2_rr(o, 0xd4, odd, 0);

    if (ins->is_unsigned) return;
    /* Treat each signed dword as unsigned, then subtract 2^32 times
     * the opposite operand for each set sign bit. The product of the
     * two sign corrections vanishes modulo 2^64. */
    x64_sse2_copy(o, 0, a);
    x64_sse2_copy(o, 1, b);
    x64_sse2_shift(o, 0x72, 4, 0, 31); /* psrad */
    x64_sse2_shift(o, 0x72, 4, 1, 31);
    x64_sse2_rr(o, 0xdb, 0, b); /* pand */
    x64_sse2_rr(o, 0xdb, 1, a);
    x64_sse2_rr(o, 0xfe, 0, 1); /* paddd */
    x64_sse2_shuffle(o, 1, 0, 0xf5);
    x64_sse2_shift(o, 0x73, 6, 0, 32); /* psllq */
    x64_sse2_shift(o, 0x73, 6, 1, 32);
    x64_sse2_rr(o, 0xfb, even, 0); /* psubq */
    x64_sse2_rr(o, 0xfb, odd, 1);
}

static void x64_sse2_sum(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    bool wide = ins->lane_bytes == 8;
    uint8_t a = x64_simd_reg(fn, ins->a, 0);
    if (fn->ra.simd_width[ins->a] == 2) {
        x64_sse2_copy(o, 0, a);
        x64_sse2_rr(o, 0xd4, 0, x64_simd_reg(fn, ins->a, 1));
        a = 0;
    }
    x64_sse2_shuffle(o, 1, a, 0x4e);
    x64_sse2_rr(o, wide ? 0xd4 : 0xfe, 1, a);
    if (!wide) {
        x64_sse2_shuffle(o, 0, 1, 0xb1);
        x64_sse2_rr(o, 0xfe, 1, 0);
    }
    uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
    x64_mov_gpr_xmm(o, dst, 1, ins->lane_bytes);
    x64_store_vreg(o, fn, ins->dst, dst);
}

static size_t x64_next_inst(const ScLirBlock *block, size_t i) {
    do { ++i; } while (i < block->inst_count && block->insts[i].is_dead);
    return i;
}

static bool x64_single_use(const X64Value *values, uint32_t v) {
    return v != SC_VREG_NONE && values[v].uses == 1 && values[v].defs == 1;
}

/* Fold an adjacent scale, address and integer load or vector store. No memory operation is
 * moved and the index/base registers are both live at the original address. */
static bool x64_fold_index_memory(ScCodeObj *o, const ScLirFunc *fn, const ScLirBlock *block,
                                   const X64Value *values, size_t *at, bool avx2) {
    const ScLirInst *shift = &block->insts[*at];
    int32_t scale;
    if (shift->trap_ovf || !x64_single_use(values, shift->dst) || !x64_imm32(values, shift->b, &scale) ||
        scale < 0 || scale > 3) return false;
    size_t add_at = x64_next_inst(block, *at);
    if (add_at == block->inst_count) return false;
    const ScLirInst *add = &block->insts[add_at];
    if (add->op != LIR_ADD || add->trap_ovf || !x64_single_use(values, add->dst) ||
        (add->a != shift->dst && add->b != shift->dst)) return false;
    size_t load_at = x64_next_inst(block, add_at);
    if (load_at == block->inst_count) return false;
    const ScLirInst *mem = &block->insts[load_at];
    if ((mem->op != LIR_LOAD && mem->op != LIR_VLOAD && mem->op != LIR_VSTORE) ||
        mem->is_f32 || mem->a != add->dst) return false;
    uint32_t base_v = add->a == shift->dst ? add->b : add->a;
    uint8_t base = x64_operand(o, fn, base_v, X64_RCX);
    uint8_t index = x64_operand(o, fn, shift->a, X64_RAX);
    if (mem->op == LIR_VSTORE) x64_vector_store(o, fn, mem, base, index, (uint8_t)scale, avx2);
    else if (mem->op == LIR_VLOAD) x64_vector_load(o, fn, mem, base, index, (uint8_t)scale, avx2);
    else x64_load_integer(o, fn, mem, base, index, (uint8_t)scale);
    *at = load_at;
    return true;
}

static bool x64_fold_multiply_add(ScCodeObj *o, const ScLirFunc *fn, const ScLirBlock *block,
                                  const X64Value *values, size_t *at) {
    const ScLirInst *mul = &block->insts[*at];
    int32_t factor, displacement;
    uint32_t x = mul->a;
    if (mul->trap_ovf || !x64_single_use(values, mul->dst)) return false;
    if (!x64_imm32(values, mul->b, &factor)) {
        if (!x64_imm32(values, mul->a, &factor)) return false;
        x = mul->b;
    }
    if (factor != 3 && factor != 5 && factor != 9) return false;
    size_t next = x64_next_inst(block, *at);
    if (next == block->inst_count) return false;
    const ScLirInst *add = &block->insts[next];
    if (add->op != LIR_ADD || add->trap_ovf || (add->a != mul->dst && add->b != mul->dst) ||
        !x64_imm32(values, add->a == mul->dst ? add->b : add->a, &displacement)) return false;
    uint8_t value = x64_operand(o, fn, x, X64_RCX);
    uint8_t dst = x64_phys(fn, add->dst, X64_RAX);
    uint8_t scale = factor == 3 ? 1 : (factor == 5 ? 2 : 3);
    x64_mem(o, true, false, 0x8D, dst, value, value, scale, displacement);
    x64_store_vreg(o, fn, add->dst, dst);
    *at = next;
    return true;
}

static void x64_integer_alu(ScCodeObj *o, const ScLirFunc *fn, const X64Value *values, const ScLirInst *ins) {
    uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
    uint8_t a = x64_operand(o, fn, ins->a, X64_RAX);
    uint8_t group, opcode;
    switch (ins->op) {
        case LIR_ADD: group = 0; opcode = 0x01; break;
        case LIR_SUB: group = 5; opcode = 0x29; break;
        case LIR_AND: group = 4; opcode = 0x21; break;
        case LIR_OR:  group = 1; opcode = 0x09; break;
        default:      group = 6; opcode = 0x31; break;
    }
    int32_t imm;
    if (x64_imm32(values, ins->b, &imm)) {
        x64_mov_rr(o, dst, a);
        x64_alu_imm(o, group, dst, imm);
    } else {
        uint8_t b = x64_operand(o, fn, ins->b, X64_RCX);
        if (dst == b && dst != a) {
            if (ins->op == LIR_SUB) dst = X64_RAX;
            else { b = a; a = dst; }
        }
        x64_mov_rr(o, dst, a);
        x64_rr(o, opcode, dst, b);
    }
    if (ins->trap_ovf) x64_overflow_trap(o);
    x64_store_vreg(o, fn, ins->dst, dst);
}

static void x64_integer_mul(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
    uint32_t lhs = ins->a, rhs = ins->b;
    if (x64_phys(fn, rhs, X64_RCX) == dst) {
        lhs = ins->b;
        rhs = ins->a;
    }
    x64_load_vreg(o, fn, dst, lhs);
    if (fn->ra.vreg_to_reg[rhs] < 0 && !fn->ra.remat[rhs].active) {
        x64_mem(o, true, true, 0xAF, dst, X64_RBP, UINT8_MAX, 0, fn->ra.vreg_to_slot[rhs]);
    } else {
        uint8_t src = x64_operand(o, fn, rhs, X64_RCX);
        sc_codeobj_emit_u8(o, x64_rex(true, dst, src));
        sc_codeobj_emit_u8(o, 0x0F);
        sc_codeobj_emit_u8(o, 0xAF);
        sc_codeobj_emit_u8(o, (uint8_t)(0xC0 | ((dst & 7) << 3) | (src & 7)));
    }
    if (ins->trap_ovf) x64_overflow_trap(o);
    x64_store_vreg(o, fn, ins->dst, dst);
}

bool sc_encode_x86_64(ScInterner *intern,
                      const ScTargetInfo *target,
                      const ScLirProgram *prog,
                      ScCodeObj *out_obj) {
    bool is_win = (target->call_conv == SC_CC_WIN64);

    /* Bind the CRT relocation by name even when main comes from a
     * foreign object merged after encoding. */
    out_obj->entry_sym = sc_intern(intern, "main");
    out_obj->direct_entry = target->os == SC_OS_MACOS;

    sc_codeobj_set_rodata(out_obj, prog->rodata, prog->rodata_len);
    sc_codeobj_set_data(out_obj, prog->data, prog->data_len);
    uint32_t win_fd_table = UINT32_MAX;
    out_obj->entry_offset = 0;
    if (target->os == SC_OS_LINUX) {
        sc_cfi_begin(out_obj, SC_ARCH_X86_64);
        sc_cfi_rule(out_obj, SC_CFI_CFA, X64_DWARF_RSP, 0);
        sc_cfi_rule(out_obj, SC_CFI_UNDEFINED, X64_DWARF_RIP, 0);
        /* _start: mov rdi, [rsp]; lea rsi, [rsp+8]; and rsp, -16; call main; mov edi, eax; mov eax, 231; syscall; ud2 */
        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x8B);
        sc_codeobj_emit_u8(out_obj, 0x3C); sc_codeobj_emit_u8(out_obj, 0x24); /* mov rdi, [rsp] (argc) */
        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x8D);
        sc_codeobj_emit_u8(out_obj, 0x74); sc_codeobj_emit_u8(out_obj, 0x24);
        sc_codeobj_emit_u8(out_obj, 0x08);                                     /* lea rsi, [rsp+8] (argv) */
        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x83);
        sc_codeobj_emit_u8(out_obj, 0xE4); sc_codeobj_emit_u8(out_obj, 0xF0); /* and rsp, -16 */
        sc_codeobj_emit_u8(out_obj, 0xE8);
        sc_codeobj_add_reloc(out_obj, SC_RELOC_X64_CALL_REL32, (uint32_t)out_obj->code_len, out_obj->entry_sym);
        sc_codeobj_emit_u32(out_obj, 0);
        sc_codeobj_emit_u8(out_obj, 0x89); sc_codeobj_emit_u8(out_obj, 0xC7); /* mov edi, eax */
        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 231); /* mov eax, 231 */
        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x0B); /* ud2 */
        sc_cfi_end(out_obj);
    } else if (target->os == SC_OS_WINDOWS) {
        /* mainCRTStartup: sub rsp, 40; _configure_narrow_argv(1);
         * ecx = *__p___argc(); rdx = *__p___argv(); call main;
         * mov ecx, eax; call [rip+ExitProcess]; ud2.
         * M5d: before v5.3.0 main received whatever rcx/rdx held. */
        uint32_t start_off = (uint32_t)out_obj->code_len;
        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x83);
        sc_codeobj_emit_u8(out_obj, 0xEC); sc_codeobj_emit_u8(out_obj, 40);
        sc_codeobj_emit_u8(out_obj, 0xB9); sc_codeobj_emit_u32(out_obj, 1);     /* mov ecx, 1 (unexpanded) */
        x64_call_win_import(out_obj, SC_WIN_UCRT_CONFIGURE_NARROW_ARGV);
        x64_call_win_import(out_obj, SC_WIN_UCRT_P_ARGC);
        static const uint8_t SAVE_ARGC[] = { 0x8B, 0x00, 0x89, 0x44, 0x24, 0x20 }; /* mov eax,[rax]; mov [rsp+32],eax */
        x64_emit_bytes(out_obj, SAVE_ARGC, sizeof SAVE_ARGC);
        x64_call_win_import(out_obj, SC_WIN_UCRT_P_ARGV);
        static const uint8_t LOAD_ARGS[] = { 0x48, 0x8B, 0x10, 0x8B, 0x4C, 0x24, 0x20 }; /* mov rdx,[rax]; mov ecx,[rsp+32] */
        x64_emit_bytes(out_obj, LOAD_ARGS, sizeof LOAD_ARGS);
        sc_codeobj_emit_u8(out_obj, 0xE8);
        sc_codeobj_add_reloc(out_obj, SC_RELOC_X64_CALL_REL32, (uint32_t)out_obj->code_len, out_obj->entry_sym);
        sc_codeobj_emit_u32(out_obj, 0);
        sc_codeobj_emit_u8(out_obj, 0x89); sc_codeobj_emit_u8(out_obj, 0xC1); /* mov ecx, eax */
        x64_call_win_import(out_obj, SC_WIN_EXITPROCESS);
        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x0B); /* ud2 */
        sc_codeobj_add_func(out_obj, SC_SYM_NONE, start_off, (uint32_t)out_obj->code_len, 40);
    }

    for (size_t fi = 0; fi < prog->func_count; ++fi) {
        const ScLirFunc *fn = &prog->funcs[fi];
        bool uses_ymm = target->x86_avx2 && fn->has_vectors;
        /* 16-byte align function start */
        while ((out_obj->code_len & 15) != 0) {
            sc_codeobj_emit_u8(out_obj, 0x90);
        }
        uint32_t fn_start = (uint32_t)out_obj->code_len;
        if (target->os == SC_OS_LINUX || (target->os == SC_OS_MACOS && prog->debug_info))
            sc_cfi_begin(out_obj, SC_ARCH_X86_64);

        /* Prologue: push rbp; mov rbp, rsp; sub rsp, frame_size */
        sc_codeobj_emit_u8(out_obj, 0x55);
        sc_cfi_rule(out_obj, SC_CFI_CFA, X64_DWARF_RSP, 16);
        sc_cfi_rule(out_obj, SC_CFI_SAVE, X64_DWARF_RBP, 16);
        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x89); sc_codeobj_emit_u8(out_obj, 0xE5);
        sc_cfi_rule(out_obj, SC_CFI_CFA, X64_DWARF_RBP, 16);
        if (fn->ra.frame_size > 0) {
            if (is_win && fn->ra.frame_size > target->stack_probe_size) {
                x64_emit_win64_chkstk(out_obj, fn->ra.frame_size);
            } else {
                sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x81); sc_codeobj_emit_u8(out_obj, 0xEC);
                sc_codeobj_emit_u32(out_obj, fn->ra.frame_size);
            }
        }

        /* Save used callee-saved registers at top of frame [rbp - 8, -16, ...] */
        int32_t save_off = 0;
        for (int r = 0; r < 5; ++r) {
            if (fn->ra.used_callee_regs & (1U << r)) {
                save_off -= 8;
                x64_store_slot(out_obj, save_off, X64_ALLOC_REGS[r]);
                sc_cfi_rule(out_obj, SC_CFI_SAVE, X64_ALLOC_REGS[r], (uint32_t)(16 - save_off));
            }
        }
        out_obj->debug_pending = nullptr;
        out_obj->record_debug_moves = prog->debug_info;
        out_obj->debug_unmaterialized = nullptr;
        if (prog->debug_info) {
            out_obj->debug_unmaterialized = sc_arena_alloc(intern->arena, ScBitSet);
            *out_obj->debug_unmaterialized = sc_bitset_new(intern->arena, fn->vreg_count);
        }
        sc_codeobj_add_location(out_obj, intern->arena, fn_start, (ScLirLocation){ .span = fn->span }, (ScLirDebugLive){});

        X64Value *values = x64_select_values(fn);
        uint32_t *bb_offs = calloc(fn->block_count, sizeof(uint32_t));
        X64JumpFixup *fixups = nullptr;
        size_t fix_count = 0, fix_cap = 0;
        if (bb_offs == nullptr) abort();

        for (uint32_t b = 0; b < fn->block_count; ++b) {
            out_obj->debug_pending = nullptr;
            bb_offs[b] = (uint32_t)out_obj->code_len;
            const ScLirBlock *bb = &fn->blocks[b];
            uint8_t branch_cc = UINT8_MAX;
            for (size_t i = 0; i < bb->inst_count; ++i) {
                const ScLirInst *ins = &bb->insts[i];
                if (ins->is_dead) continue;
                uint32_t ins_start = (uint32_t)out_obj->code_len;
                if (uses_ymm && (ins->op == LIR_CALL || ins->op == LIR_CALL_INDIRECT ||
                    (is_win && ins->op >= LIR_SYSCALL_WRITE && ins->op <= LIR_SYSCALL_RENAMEAT2))) {
                    x64_vzeroupper(out_obj);
                }
                switch (ins->op) {
                    case LIR_CONST:
                        if (fn->ra.remat != nullptr && fn->ra.remat[ins->dst].active) break;
                        x64_mov_imm64(out_obj, X64_RAX, (uint64_t)ins->imm);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    case LIR_ARG: {
                        /* M5a: incoming C-ABI location (rax is never an incoming argument register) */
                        const ScLirAbiLoc *l = &ins->loc;
                        if (l->file == SC_ABI_GPR) {
                            x64_store_vreg(out_obj, fn, ins->dst, l->reg);
                        } else if (l->file == SC_ABI_FPR) {
                            uint32_t pc = (uint32_t)out_obj->code_len;
                            x64_mov_gpr_xmm(out_obj, X64_RAX, l->reg, l->width);
                            sc_codeobj_debug_move(out_obj, pc, (uint32_t)out_obj->code_len, ins->dst,
                                                  (uint8_t)(17 + l->reg), true);
                            x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        } else {
                            int32_t disp = 16 + (int32_t)target->shadow_space + (int32_t)l->stack_off;
                            x64_load_slot(out_obj, X64_RAX, disp);
                            x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        }
                        break;
                    }
                    case LIR_F64_TO_F32:
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_mov_xmm_gpr(out_obj, 0, X64_RAX, 8);
                        x64_cvtsd2ss_xmm0(out_obj);
                        x64_mov_gpr_xmm(out_obj, X64_RAX, 0, 4);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    case LIR_F32_TO_F64:
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_mov_xmm_gpr(out_obj, 0, X64_RAX, 4);
                        x64_cvtss2sd_xmm0(out_obj);
                        x64_mov_gpr_xmm(out_obj, X64_RAX, 0, 8);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    case LIR_COPY:
                        if (ins->a != ins->dst) {
                            uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
                            x64_load_vreg(out_obj, fn, dst, ins->a);
                            x64_store_vreg(out_obj, fn, ins->dst, dst);
                        }
                        break;
                    case LIR_EXTEND: {
                        uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
                        uint8_t src = x64_operand(out_obj, fn, ins->a, X64_RAX);
                        bool dword = ins->size_bytes == 4;
                        sc_codeobj_emit_u8(out_obj, x64_rex(!ins->is_unsigned, dst, src));
                        if (dword) {
                            sc_codeobj_emit_u8(out_obj, ins->is_unsigned ? 0x8B : 0x63);
                        } else {
                            sc_codeobj_emit_u8(out_obj, 0x0F);
                            uint8_t opcode = ins->is_unsigned ? 0xB6 : 0xBE;
                            sc_codeobj_emit_u8(out_obj, (uint8_t)(opcode + (ins->size_bytes == 2)));
                        }
                        sc_codeobj_emit_u8(out_obj, (uint8_t)(0xC0 | ((dst & 7) << 3) | (src & 7)));
                        x64_store_vreg(out_obj, fn, ins->dst, dst);
                        break;
                    }
                    case LIR_ALLOCA:
                        x64_lea_slot(out_obj, X64_RAX, fn->ra.alloca_slot[ins->dst]);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    case LIR_VSPLAT: {
                        if (uses_ymm) {
                            x64_avx2_splat(out_obj, fn, values, ins);
                            break;
                        }
                        uint8_t dst = x64_simd_reg(fn, ins->dst, 0);
                        int32_t value;
                        if (x64_imm32(values, ins->a, &value) && value == 0) {
                            x64_sse2_rr(out_obj, 0xef, dst, dst); /* pxor */
                        } else {
                            uint8_t src = x64_operand(out_obj, fn, ins->a, X64_RAX);
                            x64_mov_xmm_gpr(out_obj, dst, src, ins->lane_bytes);
                            x64_sse2_shuffle(out_obj, dst, dst, ins->lane_bytes == 8 ? 0x44 : 0);
                        }
                        if (fn->ra.simd_width[ins->dst] == 2) x64_sse2_copy(out_obj, (uint8_t)(dst + 1), dst);
                        break;
                    }
                    case LIR_VLOAD:
                        x64_vector_load(out_obj, fn, ins, x64_operand(out_obj, fn, ins->a, X64_RCX),
                                        UINT8_MAX, 0, uses_ymm);
                        break;
                    case LIR_VINSERT_LOW:
                        x64_fp_insert_low(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VSTORE:
                        x64_vector_store(out_obj, fn, ins, x64_operand(out_obj, fn, ins->a, X64_RCX),
                                         UINT8_MAX, 0, uses_ymm);
                        break;
                    case LIR_VBINARY:
                        if (uses_ymm) x64_avx2_binary(out_obj, fn, ins);
                        else x64_sse2_binary(out_obj, fn, ins);
                        break;
                    case LIR_VDOT_ACCUM:
                        if (uses_ymm) x64_avx2_dot_accum(out_obj, fn, ins);
                        else x64_sse2_dot_accum(out_obj, fn, ins);
                        break;
                    case LIR_VSUM:
                        if (ins->vector_float) x64_fp_sum(out_obj, fn, ins, uses_ymm);
                        else if (uses_ymm) x64_avx2_sum(out_obj, fn, ins);
                        else x64_sse2_sum(out_obj, fn, ins);
                        break;
                    case LIR_VZEROUPPER:
                        if (uses_ymm) x64_vzeroupper(out_obj);
                        break;
                    case LIR_LOAD:
                        if (ins->is_f32) {
                            x64_load_vreg(out_obj, fn, X64_RCX, ins->a);
                            /* movd xmm0, [rcx]; cvtss2sd xmm0, xmm0; movq rax, xmm0 */
                            sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x0F);
                            sc_codeobj_emit_u8(out_obj, 0x6E); sc_codeobj_emit_u8(out_obj, 0x01);
                            x64_cvtss2sd_xmm0(out_obj);
                            x64_mov_gpr_xmm(out_obj, X64_RAX, 0, 8);
                            x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        } else {
                            uint8_t base = x64_operand(out_obj, fn, ins->a, X64_RCX);
                            x64_load_integer(out_obj, fn, ins, base, UINT8_MAX, 0);
                        }
                        break;
                    case LIR_STORE:
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->b);
                        if (ins->is_f32) {
                            /* movq xmm0, rax; cvtsd2ss xmm0, xmm0; movd [rcx], xmm0 */
                            x64_mov_xmm_gpr(out_obj, 0, X64_RAX, 8);
                            x64_cvtsd2ss_xmm0(out_obj);
                            sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x0F);
                            sc_codeobj_emit_u8(out_obj, 0x7E); sc_codeobj_emit_u8(out_obj, 0x01);
                        } else if (ins->size_bytes == 1) {
                            sc_codeobj_emit_u8(out_obj, 0x88); sc_codeobj_emit_u8(out_obj, 0x01);
                        } else if (ins->size_bytes == 2) {
                            sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x89); sc_codeobj_emit_u8(out_obj, 0x01);
                        } else if (ins->size_bytes == 4) {
                            sc_codeobj_emit_u8(out_obj, 0x89); sc_codeobj_emit_u8(out_obj, 0x01);
                        } else {
                            sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x89); sc_codeobj_emit_u8(out_obj, 0x01);
                        }
                        break;
                    case LIR_ADD: case LIR_SUB: case LIR_AND: case LIR_OR: case LIR_XOR:
                        x64_integer_alu(out_obj, fn, values, ins);
                        break;
                    case LIR_MUL:
                        if (!x64_fold_multiply_add(out_obj, fn, bb, values, &i)) x64_integer_mul(out_obj, fn, ins);
                        break;
                    case LIR_SDIV:
                    case LIR_SREM:
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x99);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xF7); sc_codeobj_emit_u8(out_obj, 0xF9);
                        x64_store_vreg(out_obj, fn, ins->dst, ins->op == LIR_SDIV ? X64_RAX : X64_RDX);
                        break;
                    case LIR_UDIV:
                    case LIR_UREM:
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xD2); /* xor edx, edx */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xF7); sc_codeobj_emit_u8(out_obj, 0xF1); /* div rcx */
                        x64_store_vreg(out_obj, fn, ins->dst, ins->op == LIR_UDIV ? X64_RAX : X64_RDX);
                        break;
                    case LIR_SHL:
                    case LIR_SAR:
                    case LIR_SHR:
                        if (ins->op == LIR_SHL && x64_fold_index_memory(out_obj, fn, bb, values, &i, uses_ymm)) break;
                        int32_t shift;
                        if (fn->ra.narrow_integer && x64_imm32(values, ins->b, &shift) && shift >= 0 && shift < 64) {
                            uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
                            x64_load_vreg(out_obj, fn, dst, ins->a);
                            uint8_t group = ins->op == LIR_SHL ? 4 : (ins->op == LIR_SHR ? 5 : 7);
                            sc_codeobj_emit_u8(out_obj, x64_rex(true, 0, dst));
                            sc_codeobj_emit_u8(out_obj, 0xC1);
                            sc_codeobj_emit_u8(out_obj, (uint8_t)(0xC0 | (group << 3) | (dst & 7)));
                            sc_codeobj_emit_u8(out_obj, (uint8_t)shift);
                            x64_store_vreg(out_obj, fn, ins->dst, dst);
                            break;
                        }
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xD3);
                        sc_codeobj_emit_u8(out_obj, ins->op == LIR_SHL ? 0xE0 : (ins->op == LIR_SHR ? 0xE8 : 0xF8));
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    case LIR_NEG:
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xF7); sc_codeobj_emit_u8(out_obj, 0xD8);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    case LIR_NOT:
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x85); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x94); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0xB6); sc_codeobj_emit_u8(out_obj, 0xC0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    case LIR_CMP_EQ: case LIR_CMP_NE: case LIR_CMP_LT:
                    case LIR_CMP_LE: case LIR_CMP_GT: case LIR_CMP_GE:
                    case LIR_UCMP_LT: case LIR_UCMP_LE: case LIR_UCMP_GT: case LIR_UCMP_GE: {
                        x64_compare(out_obj, fn, values, ins);
                        uint8_t cc = x64_compare_cc(ins->op);
                        if (bb->term.kind == LIR_TERM_JNZ && bb->term.cond == ins->dst &&
                            x64_single_use(values, ins->dst) && x64_next_inst(bb, i) == bb->inst_count) {
                            branch_cc = cc;
                            if (out_obj->debug_unmaterialized != nullptr)
                                sc_bitset_set(out_obj->debug_unmaterialized, ins->dst);
                            break;
                        }
                        sc_codeobj_emit_u8(out_obj, 0x0F);
                        sc_codeobj_emit_u8(out_obj, (uint8_t)(0x90 | cc)); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F);
                        sc_codeobj_emit_u8(out_obj, 0xB6); sc_codeobj_emit_u8(out_obj, 0xC0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_FADD: case LIR_FSUB: case LIR_FMUL: case LIR_FDIV: {
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        uint8_t width = ins->size_bytes == 4 ? 4 : 8;
                        x64_mov_xmm_gpr(out_obj, 0, X64_RAX, width);
                        x64_mov_xmm_gpr(out_obj, 1, X64_RCX, width);
                        x64_simd_rr(out_obj, width == 4 ? 0xf3 : 0xf2, x64_fp_binary_opcode(ins->op), 0, 1);
                        x64_mov_gpr_xmm(out_obj, X64_RAX, 0, width);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_FNEG: {
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        /* mov rcx, 0x8000000000000000; xor rax, rcx */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xB9);
                        sc_codeobj_emit_u64(out_obj, 0x8000000000000000ULL);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xC8);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_FABS: {
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        /* mov rcx, 0x7FFFFFFFFFFFFFFF; and rax, rcx */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xB9);
                        sc_codeobj_emit_u64(out_obj, 0x7FFFFFFFFFFFFFFFULL);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x21); sc_codeobj_emit_u8(out_obj, 0xC8);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_FSQRT: {
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        /* movq xmm0, rax; sqrtsd xmm0, xmm0; movq rax, xmm0 */
                        sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x48);
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x6E); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0xF2); sc_codeobj_emit_u8(out_obj, 0x0F);
                        sc_codeobj_emit_u8(out_obj, 0x51); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x48);
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x7E); sc_codeobj_emit_u8(out_obj, 0xC0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_I2F: {
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        /* cvtsi2sd xmm0, rax; movq rax, xmm0 */
                        sc_codeobj_emit_u8(out_obj, 0xF2); sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x2A); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x7E); sc_codeobj_emit_u8(out_obj, 0xC0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_F2I: {
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        /* movq xmm0, rax; cvttsd2si rax, xmm0 */
                        sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x6E); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0xF2); sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x2C); sc_codeobj_emit_u8(out_obj, 0xC0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_FCMP_EQ: case LIR_FCMP_NE: case LIR_FCMP_LT:
                    case LIR_FCMP_LE: case LIR_FCMP_GT: case LIR_FCMP_GE: {
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x6E); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x6E); sc_codeobj_emit_u8(out_obj, 0xC9);
                        /* ucomisd xmm0, xmm1 */
                        sc_codeobj_emit_u8(out_obj, 0x66); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x2E); sc_codeobj_emit_u8(out_obj, 0xC1);
                        if (ins->op == LIR_FCMP_NE) {
                            sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x95); sc_codeobj_emit_u8(out_obj, 0xC0); /* setne al */
                            sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x9A); sc_codeobj_emit_u8(out_obj, 0xC1); /* setp cl */
                            sc_codeobj_emit_u8(out_obj, 0x08); sc_codeobj_emit_u8(out_obj, 0xC8); /* or al, cl */
                        } else if (ins->op == LIR_FCMP_GT || ins->op == LIR_FCMP_GE) {
                            uint8_t cc = ins->op == LIR_FCMP_GT ? 0x97 : 0x93; /* seta / setae */
                            sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, cc); sc_codeobj_emit_u8(out_obj, 0xC0);
                        } else {
                            uint8_t cc = 0x94; /* sete */
                            if (ins->op == LIR_FCMP_LT)      cc = 0x92; /* setb */
                            else if (ins->op == LIR_FCMP_LE) cc = 0x96; /* setbe */
                            sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, cc); sc_codeobj_emit_u8(out_obj, 0xC0);
                            sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x9B); sc_codeobj_emit_u8(out_obj, 0xC1); /* setnp cl */
                            sc_codeobj_emit_u8(out_obj, 0x20); sc_codeobj_emit_u8(out_obj, 0xC8); /* and al, cl */
                        }
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0xB6); sc_codeobj_emit_u8(out_obj, 0xC0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_CALL:
                        x64_emit_abi_call(out_obj, target, fn, ins, false);
                        break;
                    case LIR_CALL_INDIRECT:
                        x64_emit_abi_call(out_obj, target, fn, ins, true);
                        break;
                    case LIR_FUNC_ADDR: {
                        /* lea rax, [rip + rel32] */
                        sc_codeobj_emit_u8(out_obj, 0x48);
                        sc_codeobj_emit_u8(out_obj, 0x8D);
                        sc_codeobj_emit_u8(out_obj, 0x05);
                        sc_codeobj_add_reloc(out_obj, SC_RELOC_X64_CALL_REL32, (uint32_t)out_obj->code_len, ins->callee);
                        sc_codeobj_emit_u32(out_obj, 0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_STR_ADDR: {
                        /* lea rax, [rip + disp32] */
                        sc_codeobj_emit_u8(out_obj, 0x48);
                        sc_codeobj_emit_u8(out_obj, 0x8D);
                        sc_codeobj_emit_u8(out_obj, 0x05);
                        sc_codeobj_add_reloc_addend(out_obj, SC_RELOC_X64_RODATA_RIP32,
                                                    (uint32_t)out_obj->code_len, SC_SYM_NONE, (uint32_t)ins->imm);
                        sc_codeobj_emit_u32(out_obj, 0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_DATA_ADDR: {
                        /* lea rax, [rip + disp32] */
                        sc_codeobj_emit_u8(out_obj, 0x48);
                        sc_codeobj_emit_u8(out_obj, 0x8D);
                        sc_codeobj_emit_u8(out_obj, 0x05);
                        sc_codeobj_add_reloc_addend(out_obj, SC_RELOC_X64_DATA_RIP32,
                                                    (uint32_t)out_obj->code_len, SC_SYM_NONE, (uint32_t)ins->imm);
                        sc_codeobj_emit_u32(out_obj, 0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_WRITE: {
                        if (is_win) { x64_win_write(out_obj, fn, ins); break; }
                        /* Linux x86-64 SYS_write(fd=imm, buf, len) */
                        uint32_t fd = ins->imm > 0 ? (uint32_t)ins->imm : 1U;
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RDX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0xBF); sc_codeobj_emit_u32(out_obj, fd); /* mov edi, fd */
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 1);  /* mov eax, 1 */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_READ: {
                        /* Linux x86-64 SYS_read(0, buf, len) */
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RDX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xFF); /* xor edi, edi */
                        sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xC0); /* xor eax, eax (SYS_read=0) */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_MMAP: {
                        if (is_win) { x64_win_mmap(out_obj, fn, ins); break; }
                        /* Linux x86-64 SYS_mmap(0, len, PROT_RW=3, MAP_PRIV|ANON=0x22, -1, 0) */
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xFF); /* xor edi, edi */
                        sc_codeobj_emit_u8(out_obj, 0xBA); sc_codeobj_emit_u32(out_obj, 3);  /* mov edx, 3 */
                        sc_codeobj_emit_u8(out_obj, 0x41); sc_codeobj_emit_u8(out_obj, 0xBA); sc_codeobj_emit_u32(out_obj, 0x22); /* mov r10d, 0x22 */
                        sc_codeobj_emit_u8(out_obj, 0x49); sc_codeobj_emit_u8(out_obj, 0xC7); sc_codeobj_emit_u8(out_obj, 0xC0); sc_codeobj_emit_u32(out_obj, 0xFFFFFFFFU); /* mov r8, -1 */
                        sc_codeobj_emit_u8(out_obj, 0x45); sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xC9); /* xor r9d, r9d */
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 9);  /* mov eax, 9 */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_MUNMAP: {
                        if (is_win) { x64_win_munmap(out_obj, fn, ins); break; }
                        /* Linux x86-64 SYS_munmap(ptr, len) */
                        x64_load_vreg(out_obj, fn, X64_RDI, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 11); /* mov eax, 11 */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_EXIT: {
                        if (is_win) { x64_win_exit(out_obj, fn, ins); break; }
                        /* Linux x86-64 SYS_exit_group(code) */
                        x64_load_vreg(out_obj, fn, X64_RDI, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 231); /* mov eax, 231 */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        break;
                    }
                    case LIR_SYSCALL_CLOCK_NS: {
                        /* Linux x86-64 SYS_clock_gettime(CLOCK_MONOTONIC=1, rsp) -> sec*1e9 + nsec */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x83); sc_codeobj_emit_u8(out_obj, 0xEC); sc_codeobj_emit_u8(out_obj, 0x10); /* sub rsp, 16 */
                        sc_codeobj_emit_u8(out_obj, 0xBF); sc_codeobj_emit_u32(out_obj, 1);   /* mov edi, 1 */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x89); sc_codeobj_emit_u8(out_obj, 0xE6); /* mov rsi, rsp */
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 228); /* mov eax, 228 */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x8B); sc_codeobj_emit_u8(out_obj, 0x04); sc_codeobj_emit_u8(out_obj, 0x24); /* mov rax, [rsp] */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xB9); sc_codeobj_emit_u64(out_obj, 1000000000ULL); /* mov rcx, 1e9 */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0xAF); sc_codeobj_emit_u8(out_obj, 0xC1); /* imul rax, rcx */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x03); sc_codeobj_emit_u8(out_obj, 0x44); sc_codeobj_emit_u8(out_obj, 0x24); sc_codeobj_emit_u8(out_obj, 0x08); /* add rax, [rsp+8] */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x83); sc_codeobj_emit_u8(out_obj, 0xC4); sc_codeobj_emit_u8(out_obj, 0x10); /* add rsp, 16 */
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_OPENAT: {
                        if (is_win) { x64_win_open(out_obj, fn, ins, &win_fd_table); break; }
                        /* Linux x86-64 SYS_openat(257): rdi=-100 (AT_FDCWD), rsi=path, rdx=flags, r10=0644 */
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xC7);
                        sc_codeobj_emit_u8(out_obj, 0xC7); sc_codeobj_emit_u32(out_obj, (uint32_t)-100); /* mov rdi, -100 */
                        sc_codeobj_emit_u8(out_obj, 0xBA); sc_codeobj_emit_u32(out_obj, (uint32_t)ins->imm); /* mov edx, flags */
                        sc_codeobj_emit_u8(out_obj, 0x41); sc_codeobj_emit_u8(out_obj, 0xBA);
                        sc_codeobj_emit_u32(out_obj, 0x1A4U); /* mov r10d, 0644 */
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 257); /* mov eax, 257 */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_READ_FD: {
                        if (is_win) { x64_win_fd_op(out_obj, fn, ins, &win_fd_table); break; }
                        /* Linux x86-64 SYS_read(0): rdi=fd, rsi=buf, rdx=len */
                        x64_load_vreg(out_obj, fn, X64_RDI, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->b);
                        x64_load_vreg(out_obj, fn, X64_RDX, ins->args[0]);
                        sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xC0); /* xor eax, eax */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_WRITE_FD: {
                        if (is_win) { x64_win_fd_op(out_obj, fn, ins, &win_fd_table); break; }
                        /* Linux x86-64 SYS_write(1): rdi=fd, rsi=buf, rdx=len */
                        x64_load_vreg(out_obj, fn, X64_RDI, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->b);
                        x64_load_vreg(out_obj, fn, X64_RDX, ins->args[0]);
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 1); /* mov eax, 1 */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_CLOSE: {
                        if (is_win) { x64_win_fd_op(out_obj, fn, ins, &win_fd_table); break; }
                        /* Linux x86-64 SYS_close(3): rdi=fd */
                        x64_load_vreg(out_obj, fn, X64_RDI, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 3); /* mov eax, 3 */
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05); /* syscall */
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_GETPID: {
                        /* Linux x86-64 SYS_getpid(39) */
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 39);
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_GETRANDOM: {
                        /* Linux x86-64 SYS_getrandom(318): rdi=buf, rsi=len, rdx=0 */
                        x64_load_vreg(out_obj, fn, X64_RDI, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xD2); /* xor edx, edx */
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 318);
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_NANOSLEEP: {
                        /* Linux x86-64 SYS_nanosleep(35): rdi=&ts, rsi=NULL */
                        x64_load_vreg(out_obj, fn, X64_RDI, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xF6); /* xor esi, esi */
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 35);
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_UNLINKAT: {
                        /* Linux x86-64 SYS_unlinkat(263): rdi=-100 (AT_FDCWD), rsi=path, rdx=0 */
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xC7);
                        sc_codeobj_emit_u8(out_obj, 0xC7); sc_codeobj_emit_u32(out_obj, (uint32_t)-100);
                        sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xD2); /* xor edx, edx */
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 263);
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_SYSCALL_RENAMEAT2: {
                        /* Linux x86-64 SYS_renameat2(316): rdi=-100, rsi=old, rdx=-100, r10=new, r8=0 */
                        x64_load_vreg(out_obj, fn, X64_RSI, ins->a);
                        x64_load_vreg(out_obj, fn, X64_R10, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xC7);
                        sc_codeobj_emit_u8(out_obj, 0xC7); sc_codeobj_emit_u32(out_obj, (uint32_t)-100); /* mov rdi, -100 */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xC7);
                        sc_codeobj_emit_u8(out_obj, 0xC2); sc_codeobj_emit_u32(out_obj, (uint32_t)-100); /* mov rdx, -100 */
                        sc_codeobj_emit_u8(out_obj, 0x45); sc_codeobj_emit_u8(out_obj, 0x31); sc_codeobj_emit_u8(out_obj, 0xC0); /* xor r8d, r8d */
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 316);
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x05);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_CKD_ADD:
                    case LIR_CKD_SUB:
                    case LIR_CKD_MUL: {
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        if (ins->op == LIR_CKD_ADD) {
                            sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x01); sc_codeobj_emit_u8(out_obj, 0xC8);
                        } else if (ins->op == LIR_CKD_SUB) {
                            sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x29); sc_codeobj_emit_u8(out_obj, 0xC8);
                        } else {
                            sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F);
                            sc_codeobj_emit_u8(out_obj, 0xAF); sc_codeobj_emit_u8(out_obj, 0xC1);
                        }
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x90); sc_codeobj_emit_u8(out_obj, 0xC2); /* seto dl */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0xB6); sc_codeobj_emit_u8(out_obj, 0xD2); /* movzx rdx, dl */
                        x64_store_vreg(out_obj, fn, ins->dst2, X64_RAX);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RDX);
                        break;
                    }
                    case LIR_CLZ64: {
                        /* Baseline x86-64: test rax,rax; jnz +7; mov eax,64; jmp +8; bsr rax,rax; xor rax,63 */
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x85); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0x75); sc_codeobj_emit_u8(out_obj, 0x07);
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 64);
                        sc_codeobj_emit_u8(out_obj, 0xEB); sc_codeobj_emit_u8(out_obj, 0x08);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0xBD); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x83); sc_codeobj_emit_u8(out_obj, 0xF0); sc_codeobj_emit_u8(out_obj, 0x3F);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_CTZ64: {
                        /* Baseline x86-64: test rax,rax; jnz +7; mov eax,64; jmp +4; bsf rax,rax */
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x85); sc_codeobj_emit_u8(out_obj, 0xC0);
                        sc_codeobj_emit_u8(out_obj, 0x75); sc_codeobj_emit_u8(out_obj, 0x07);
                        sc_codeobj_emit_u8(out_obj, 0xB8); sc_codeobj_emit_u32(out_obj, 64);
                        sc_codeobj_emit_u8(out_obj, 0xEB); sc_codeobj_emit_u8(out_obj, 0x04);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0xBC); sc_codeobj_emit_u8(out_obj, 0xC0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_BSWAP64: {
                        /* bswap rax (48 0F C8) */
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0xC8);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_ROTL64: {
                        /* rol rax, cl (48 D3 C0) */
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xD3); sc_codeobj_emit_u8(out_obj, 0xC0);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_ROTR64: {
                        /* ror rax, cl (48 D3 C8) */
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xD3); sc_codeobj_emit_u8(out_obj, 0xC8);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_MIN_I64: {
                        /* cmp rax, rcx; cmovg rax, rcx */
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x39); sc_codeobj_emit_u8(out_obj, 0xC8);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, ins->is_unsigned ? 0x47 : 0x4F); sc_codeobj_emit_u8(out_obj, 0xC1);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_MAX_I64: {
                        /* cmp rax, rcx; cmovl rax, rcx */
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x39); sc_codeobj_emit_u8(out_obj, 0xC8);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, ins->is_unsigned ? 0x42 : 0x4C); sc_codeobj_emit_u8(out_obj, 0xC1);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_ABS_I64: {
                        /* mov rcx, rax; neg rcx; cmovns rax, rcx */
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x89); sc_codeobj_emit_u8(out_obj, 0xC1);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0xF7); sc_codeobj_emit_u8(out_obj, 0xD9);
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x49); sc_codeobj_emit_u8(out_obj, 0xC1);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    }
                    case LIR_VPCM_DECODE:
                        x64_pcm_decode(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VPCM_STEREO:
                        x64_pcm_stereo(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VPCM_INTERLEAVE:
                        x64_pcm_interleave(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VBYTE_WIDEN:
                        x64_byte_widen(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VPCM_PACK: case LIR_VBYTE_PACK:
                        x64_pcm_pack(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VF32_OUTSIDE_I32:
                        x64_f32_outside_i32(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VF32_INDEX_LOAD:
                        x64_vector_load(out_obj, fn, ins, x64_operand(out_obj, fn, ins->a, X64_RCX),
                                        x64_operand(out_obj, fn, ins->b, X64_RDX), 2, uses_ymm);
                        break;
                    case LIR_VTRUNC_BYTE:
                        x64_trunc_byte(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VPIXEL_STORE:
                        x64_pixel_store(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VBYTE_WEIGHTED:
                        x64_byte_weighted(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VBYTE_SUM_ACC: case LIR_VBYTE_EXTREME:
                        x64_byte_accumulate(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VBYTE_EXTREME_FINISH:
                        x64_byte_finish(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VPEAK_ACCUM:
                        x64_pcm_peak(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_VPEAK_MAX:
                        x64_pcm_peak_finish(out_obj, fn, ins, uses_ymm);
                        break;
                    case LIR_FMIN_SELECT: case LIR_FMAX_SELECT:
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_load_vreg(out_obj, fn, X64_RCX, ins->b);
                        x64_mov_xmm_gpr(out_obj, 0, X64_RAX, 4);
                        x64_mov_xmm_gpr(out_obj, 1, X64_RCX, 4);
                        /* minss/maxss xmm0, xmm1 select xmm1 on ties and unordered input. */
                        sc_codeobj_emit_u8(out_obj, 0xF3); sc_codeobj_emit_u8(out_obj, 0x0F);
                        sc_codeobj_emit_u8(out_obj, ins->op == LIR_FMIN_SELECT ? 0x5D : 0x5F);
                        sc_codeobj_emit_u8(out_obj, 0xC1);
                        x64_mov_gpr_xmm(out_obj, X64_RAX, 0, 4);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    case LIR_FABS_IF_NEG:
                        x64_load_vreg(out_obj, fn, X64_RAX, ins->a);
                        x64_mov_rr(out_obj, X64_RCX, X64_RAX);
                        /* btc rcx, 63; pxor xmm0, xmm0; ucomisd xmm0, xmm1; cmova rax, rcx */
                        sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x0F);
                        sc_codeobj_emit_u8(out_obj, 0xBA); sc_codeobj_emit_u8(out_obj, 0xF9);
                        sc_codeobj_emit_u8(out_obj, 63);
                        x64_mov_xmm_gpr(out_obj, 1, X64_RAX, 8);
                        sc_codeobj_emit_u32(out_obj, 0xC0EF0F66U);
                        sc_codeobj_emit_u32(out_obj, 0xC12E0F66U);
                        sc_codeobj_emit_u32(out_obj, 0xC1470F48U);
                        x64_store_vreg(out_obj, fn, ins->dst, X64_RAX);
                        break;
                    case LIR_TRAP:
                        sc_codeobj_emit_u8(out_obj, 0x0F); sc_codeobj_emit_u8(out_obj, 0x0B); /* ud2 */
                        break;
                    default:
                        break;
                }
                ScLirDebugLive live = ins->debug_live;
                if (ins != &bb->insts[i] && out_obj->debug_unmaterialized != nullptr) {
                    /* No machine home was written for these folded intermediates. */
                    for (const ScLirInst *folded = ins; folded < &bb->insts[i]; ++folded) {
                        if (!folded->is_dead) sc_bitset_set(out_obj->debug_unmaterialized, folded->dst);
                    }
                    live.through = nullptr;
                    live.exit = bb->insts[i].debug_live.exit;
                }
                sc_codeobj_add_location(out_obj, intern->arena, ins_start, bb->insts[i].location, live);
            }

            /* Use the next physical block as fallthrough when possible. */
            uint32_t term_start = (uint32_t)out_obj->code_len;
            if (bb->term.kind == LIR_TERM_JMP) {
                if (bb->term.target != b + 1) {
                    sc_codeobj_emit_u8(out_obj, 0xE9);
                    x64_jump_fixup(out_obj, &fixups, &fix_count, &fix_cap, bb->term.target);
                }
            } else if (bb->term.kind == LIR_TERM_JNZ) {
                uint32_t taken = bb->term.target, other = bb->term.false_target;
                if (taken == other) {
                    if (taken != b + 1) {
                        sc_codeobj_emit_u8(out_obj, 0xE9);
                        x64_jump_fixup(out_obj, &fixups, &fix_count, &fix_cap, taken);
                    }
                    sc_codeobj_add_location(out_obj, intern->arena, term_start, bb->term.location, bb->term.debug_live);
                    continue;
                }
                if (branch_cc == UINT8_MAX) {
                    uint8_t cond = x64_operand(out_obj, fn, bb->term.cond, X64_RAX);
                    x64_rr(out_obj, 0x85, cond, cond);
                    branch_cc = 5; /* jne */
                }
                if (taken == b + 1) {
                    taken = other;
                    other = b + 1;
                    branch_cc ^= 1;
                }
                if (taken != b + 1) {
                    sc_codeobj_emit_u8(out_obj, 0x0F);
                    sc_codeobj_emit_u8(out_obj, (uint8_t)(0x80 | branch_cc));
                    x64_jump_fixup(out_obj, &fixups, &fix_count, &fix_cap, taken);
                }
                if (other != b + 1 && other != taken) {
                    sc_codeobj_emit_u8(out_obj, 0xE9);
                    x64_jump_fixup(out_obj, &fixups, &fix_count, &fix_cap, other);
                }
            } else if (bb->term.kind == LIR_TERM_RET) {
                const ScLirTerm *t = &bb->term;
                if (uses_ymm) x64_vzeroupper(out_obj);
                if (t->ret_val != SC_VREG_NONE && t->ret_loc_count > 0 && t->ret_locs[0].from_mem) {
                    /* M5a aggregate return: load each part from the value buffer */
                    x64_load_vreg(out_obj, fn, X64_R11, t->ret_val);
                    for (uint8_t p = 0; p < t->ret_loc_count; ++p) {
                        const ScLirAbiLoc *l = &t->ret_locs[p];
                        if (l->file == SC_ABI_FPR) x64_load_xmm_r11(out_obj, l->reg, l->mem_off, l->width);
                        else x64_load_r11(out_obj, l->reg, l->mem_off);
                    }
                } else if (t->ret_val != SC_VREG_NONE && t->ret_loc_count > 0 && t->ret_locs[0].file == SC_ABI_FPR) {
                    x64_load_vreg(out_obj, fn, X64_R11, t->ret_val);
                    x64_mov_xmm_gpr(out_obj, t->ret_locs[0].reg, X64_R11, t->ret_locs[0].width);
                } else if (t->ret_val != SC_VREG_NONE) {
                    uint8_t r = t->ret_loc_count > 0 ? t->ret_locs[0].reg : X64_RAX;
                    x64_load_vreg(out_obj, fn, r, t->ret_val);
                }
                /* Restore saved callee-saved registers */
                sc_cfi_rule(out_obj, SC_CFI_REMEMBER, 0, 0);
                int32_t rest_off = 0;
                for (int r = 0; r < 5; ++r) {
                    if (fn->ra.used_callee_regs & (1U << r)) {
                        rest_off -= 8;
                        x64_load_slot(out_obj, X64_ALLOC_REGS[r], rest_off);
                        sc_cfi_rule(out_obj, SC_CFI_RESTORE, X64_ALLOC_REGS[r], 0);
                    }
                }
                /* mov rsp, rbp; pop rbp; ret */
                sc_codeobj_emit_u8(out_obj, 0x48); sc_codeobj_emit_u8(out_obj, 0x89); sc_codeobj_emit_u8(out_obj, 0xEC);
                sc_cfi_rule(out_obj, SC_CFI_CFA, X64_DWARF_RSP, 16);
                sc_codeobj_emit_u8(out_obj, 0x5D);
                sc_cfi_rule(out_obj, SC_CFI_CFA, X64_DWARF_RSP, 8);
                sc_cfi_rule(out_obj, SC_CFI_RESTORE, X64_DWARF_RBP, 0);
                sc_codeobj_emit_u8(out_obj, 0xC3);
                sc_cfi_rule(out_obj, SC_CFI_RESTORE_STATE, 0, 0);
            }
            sc_codeobj_add_location(out_obj, intern->arena, term_start, bb->term.location, bb->term.debug_live);
        }

        for (size_t k = 0; k < fix_count; ++k) {
            x64_patch_rel32(out_obj, fixups[k].disp_off, bb_offs[fixups[k].target_bb]);
        }
        free(fixups);
        free(bb_offs);
        free(values);

        sc_cfi_end(out_obj);
        sc_codeobj_add_func(out_obj, fn->name, fn_start, (uint32_t)out_obj->code_len, fn->ra.frame_size);
        out_obj->funcs[out_obj->func_count - 1].source = fn->span;
        out_obj->funcs[out_obj->func_count - 1].debug_unmaterialized = out_obj->debug_unmaterialized;
    }

    /* Call and function-address relocations are patched by sc_codeobj_resolve_calls()
     * after any --link-obj objects are merged (M5a). */
    return !out_obj->bad_vreg; /* M5d: refuse to emit code with a missing operand */
}

/* ---------------------------------------------------------------------------
 * Register convention supplied to the allocator.
 * GPR bank: rbx r12-r15 callee-saved (0-4), then r8-r11 caller-saved (5-8).
 * ------------------------------------------------------------------------- */

/* Ops this encoder expands with rax/rcx/rdx, r8-r11 or a call sequence. */
static bool x64_uses_scratch_gprs(ScLirOp op) {
    if (sc_lir_op_is(op, SC_OP_CALL) || sc_lir_op_is(op, SC_OP_SYSCALL)) return true;
    switch (op) {
        case LIR_FUNC_ADDR: case LIR_STR_ADDR: case LIR_DATA_ADDR:
        case LIR_CKD_ADD: case LIR_CKD_SUB: case LIR_CKD_MUL:
        case LIR_CLZ64: case LIR_CTZ64: case LIR_BSWAP64: case LIR_ROTL64: case LIR_ROTR64:
        case LIR_MIN_I64: case LIR_MAX_I64: case LIR_ABS_I64:
            return true;
        default:
            return false;
    }
}

/* r8-r11 may hold values across an op only if its expansion leaves them intact.
 * The pattern functions use expansions that were audited to preserve them. */
static bool x64_leaf_safe(const ScLirFunc *fn, const ScLirInst *ins) {
    bool address = fn->has_planar_vectors &&
        (ins->op == LIR_STR_ADDR || ins->op == LIR_DATA_ADDR || ins->op == LIR_FUNC_ADDR);
    bool planar_call = sc_lir_op_is(ins->op, SC_OP_CALL) && fn->has_byte_metrics;
    bool select = (fn->has_byte_metrics || fn->has_byte_windows) &&
                  (ins->op == LIR_MIN_I64 || ins->op == LIR_MAX_I64);
    bool trap = fn->has_byte_windows && ins->op == LIR_TRAP;
    return address || planar_call || select || trap || !x64_uses_scratch_gprs(ins->op);
}

/* Call setup itself overwrites r8-r11 before all operands have been consumed. */
static bool x64_call_setup_clobbers_inputs(const ScLirFunc *fn) {
    return fn->has_byte_metrics;
}

/* Incoming r8/r9 may still be needed by later captures. r8-r11 sit at
 * bank indices callee_regs..callee_regs+3. */
static uint16_t x64_pending_arg_bit(const ScLirInst *arg, int callee_regs) {
    if (arg->loc.file == SC_ABI_GPR && arg->loc.reg >= 8 && arg->loc.reg <= 11)
        return (uint16_t)(1u << (arg->loc.reg - 8 + callee_regs));
    return 0;
}

void sc_x64_reg_convention(const ScTargetInfo *target, ScLirRegConvention *out) {
    *out = (ScLirRegConvention){
        .callee_regs = 5,
        .caller_regs = 4,
        .leaf_safe = x64_leaf_safe,
        .call_setup_clobbers_inputs = x64_call_setup_clobbers_inputs,
        .calls_clobber_caller_regs = false,
        .caller_regs_first = false,
        .fixed_arg_captures = true,
        .pending_arg_bit = x64_pending_arg_bit,
        .remat_min = INT32_MIN,
        .remat_max = INT32_MAX,
        .remat_mutable_defs = true,
        /* xmm0/xmm1 are encoder scratch. Win64 has six volatile XMM registers. */
        .simd_first = 2,
        .simd_limit = target->shadow_space == 0 ? 16 : 6,
    };
}
