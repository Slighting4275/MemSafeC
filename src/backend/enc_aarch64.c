#include "backend/enc.h"

#include <stdlib.h>
#include <string.h>

/*
 * Direct AArch64 Machine-Code Encoder (AAPCS64 / Apple AAPCS64)
 */

static void a64_emit(ScCodeObj *o, uint32_t insn) {
    sc_codeobj_emit_u32(o, insn);
}

static void a64_patch_u32(ScCodeObj *o, uint32_t off, uint32_t insn) {
    o->code[off + 0] = (uint8_t)(insn & 0xFF);
    o->code[off + 1] = (uint8_t)((insn >> 8) & 0xFF);
    o->code[off + 2] = (uint8_t)((insn >> 16) & 0xFF);
    o->code[off + 3] = (uint8_t)((insn >> 24) & 0xFF);
}

/* movz/movk 64-bit immediate into Xd */
static void a64_mov_imm64(ScCodeObj *o, uint32_t rd, uint64_t imm) {
    a64_emit(o, 0xD2800000U | (((uint32_t)(imm & 0xFFFFU)) << 5) | rd);
    if ((imm >> 16) & 0xFFFFU) {
        a64_emit(o, 0xF2A00000U | (((uint32_t)((imm >> 16) & 0xFFFFU)) << 5) | rd);
    }
    if ((imm >> 32) & 0xFFFFU) {
        a64_emit(o, 0xF2C00000U | (((uint32_t)((imm >> 32) & 0xFFFFU)) << 5) | rd);
    }
    if ((imm >> 48) & 0xFFFFU) {
        a64_emit(o, 0xF2E00000U | (((uint32_t)((imm >> 48) & 0xFFFFU)) << 5) | rd);
    }
}

/* Compute x16 = x29 + disp (works for any signed 32-bit disp!) */
static void a64_addr_fp(ScCodeObj *o, uint32_t rd, int32_t disp) {
    if (disp < 0 && -disp < 4096) {
        uint32_t u = (uint32_t)(-disp);
        a64_emit(o, 0xD1000000U | (u << 10) | (29U << 5) | rd); /* sub rd, x29, #u */
    } else if (disp >= 0 && disp < 4096) {
        a64_emit(o, 0x91000000U | ((uint32_t)disp << 10) | (29U << 5) | rd); /* add rd, x29, #u */
    } else {
        a64_mov_imm64(o, 17, (uint64_t)(int64_t)disp);
        a64_emit(o, 0x8B1103A0U | rd); /* add rd, x29, x17 */
    }
}

static void a64_load_slot(ScCodeObj *o, uint32_t rd, int32_t disp) {
    a64_addr_fp(o, 16, disp);
    a64_emit(o, 0xF9400200U | rd); /* ldr rd, [x16] */
}

static void a64_store_slot(ScCodeObj *o, int32_t disp, uint32_t rs) {
    a64_addr_fp(o, 16, disp);
    a64_emit(o, 0xF9000200U | rs); /* str rs, [x16] */
}

static void a64_mov_reg(ScCodeObj *o, uint32_t rd, uint32_t rs) {
    if (rd == rs) return;
    a64_emit(o, 0xAA0003E0U | (rs << 16) | rd); /* mov rd, rs (orr rd, xzr, rs) */
}

static void a64_load_vreg(ScCodeObj *o, const ScLirFunc *fn, uint32_t rd, uint32_t vreg) {
    if (vreg >= fn->vreg_count) { o->bad_vreg = true; return; }
    if (fn->ra.vreg_to_reg != nullptr && fn->ra.vreg_to_reg[vreg] >= 0) {
        a64_mov_reg(o, rd, (uint32_t)(19 + fn->ra.vreg_to_reg[vreg]));
    } else {
        a64_load_slot(o, rd, fn->ra.vreg_to_slot[vreg]);
    }
}

static void a64_store_vreg(ScCodeObj *o, const ScLirFunc *fn, uint32_t vreg, uint32_t rs) {
    if (vreg >= fn->vreg_count) { o->bad_vreg = true; return; }
    if (fn->ra.vreg_to_reg != nullptr && fn->ra.vreg_to_reg[vreg] >= 0) {
        a64_mov_reg(o, (uint32_t)(19 + fn->ra.vreg_to_reg[vreg]), rs);
    } else {
        a64_store_slot(o, fn->ra.vreg_to_slot[vreg], rs);
    }
}

/* ---------------------------------------------------------------------------
 * M5a C-ABI move helpers. x9/x10 are scratch (never argument registers);
 * a64_load_vreg / a64_store_vreg only touch x16/x17 internally.
 * ------------------------------------------------------------------------- */

/* ldr/str with scaled unsigned 12-bit offset: kind 'x' (64-bit GPR), 'd' (double), 's' (single) */
static void a64_ldst_off(ScCodeObj *o, bool is_load, char kind, uint32_t rt, uint32_t rn, uint32_t off) {
    uint32_t base, scale;
    if (kind == 'd')      { base = is_load ? 0xFD400000U : 0xFD000000U; scale = 8; }
    else if (kind == 's') { base = is_load ? 0xBD400000U : 0xBD000000U; scale = 4; }
    else                  { base = is_load ? 0xF9400000U : 0xF9000000U; scale = 8; }
    a64_emit(o, base | (((off / scale) & 0xFFFU) << 10) | (rn << 5) | rt);
}

/* str w/x9 to [sp, #off] with the given width (Apple AAPCS64 packs small scalars) */
static void a64_store_sp_x9(ScCodeObj *o, uint32_t off, uint8_t width) {
    if (width == 1)      a64_emit(o, 0x390003E9U | ((off & 0xFFFU) << 10));
    else if (width == 2) a64_emit(o, 0x790003E9U | (((off / 2) & 0xFFFU) << 10));
    else if (width == 4) a64_emit(o, 0xB90003E9U | (((off / 4) & 0xFFFU) << 10));
    else                 a64_emit(o, 0xF90003E9U | (((off / 8) & 0xFFFU) << 10));
}

static void a64_fmov_to_fpr(ScCodeObj *o, uint32_t vreg_idx, uint32_t gpr, uint8_t width) {
    a64_emit(o, (width == 4 ? 0x1E270000U : 0x9E670000U) | (gpr << 5) | vreg_idx); /* fmov s/d, w/x */
}

static void a64_fmov_from_fpr(ScCodeObj *o, uint32_t gpr, uint32_t vreg_idx, uint8_t width) {
    a64_emit(o, (width == 4 ? 0x1E260000U : 0x9E660000U) | (vreg_idx << 5) | gpr); /* fmov w/x, s/d */
}

static void a64_sp_adjust(ScCodeObj *o, uint32_t bytes, bool sub) {
    if (bytes == 0) return;
    if (bytes < 4096) {
        a64_emit(o, (sub ? 0xD10003FFU : 0x910003FFU) | (bytes << 10));
    } else {
        a64_mov_imm64(o, 17, bytes);
        a64_emit(o, sub ? 0xCB3163FFU : 0x8B3163FFU); /* sub/add sp, sp, x17 */
    }
}

static void a64_emit_abi_call(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool indirect) {
    uint32_t stack_sz = ((uint32_t)ins->imm + 15U) & ~15U;
    a64_sp_adjust(o, stack_sz, true);
    /* 1. Stack arguments */
    for (size_t k = 0; k < ins->arg_count; ++k) {
        const ScLirAbiLoc *l = &ins->abi[k];
        if (l->file != SC_ABI_STACK) continue;
        if (l->from_mem) {
            a64_load_vreg(o, fn, 10, ins->args[k]);
            a64_ldst_off(o, true, 'x', 9, 10, l->mem_off);
        } else {
            a64_load_vreg(o, fn, 9, ins->args[k]);
        }
        a64_store_sp_x9(o, l->stack_off, l->width);
    }
    /* 2. Vector-register arguments */
    for (size_t k = 0; k < ins->arg_count; ++k) {
        const ScLirAbiLoc *l = &ins->abi[k];
        if (l->file != SC_ABI_FPR) continue;
        if (l->from_mem) {
            a64_load_vreg(o, fn, 10, ins->args[k]);
            a64_ldst_off(o, true, l->width == 4 ? 's' : 'd', l->reg, 10, l->mem_off);
        } else {
            a64_load_vreg(o, fn, 9, ins->args[k]);
            a64_fmov_to_fpr(o, l->reg, 9, l->width);
        }
    }
    /* 3. General-purpose register arguments (x0..x7, and x8 for sret) */
    for (size_t k = 0; k < ins->arg_count; ++k) {
        const ScLirAbiLoc *l = &ins->abi[k];
        if (l->file != SC_ABI_GPR) continue;
        if (l->from_mem) {
            a64_load_vreg(o, fn, 10, ins->args[k]);
            a64_ldst_off(o, true, 'x', l->reg, 10, l->mem_off);
        } else {
            a64_load_vreg(o, fn, l->reg, ins->args[k]);
        }
    }
    if (indirect) {
        a64_load_vreg(o, fn, 11, ins->a);
        a64_emit(o, 0xD63F0160U); /* blr x11 */
    } else {
        sc_codeobj_add_reloc(o, SC_RELOC_ARM64_BL26, (uint32_t)o->code_len, ins->callee);
        a64_emit(o, 0x94000000U); /* bl 0 (patched) */
    }
    a64_sp_adjust(o, stack_sz, false);
    /* 4. Results */
    if (ins->ret_count == 0) {
        if (ins->dst < fn->vreg_count) a64_store_vreg(o, fn, ins->dst, 0);
        return;
    }
    if (!ins->rets[0].from_mem) {
        const ScLirAbiLoc *l = &ins->rets[0];
        if (l->file == SC_ABI_FPR) {
            a64_fmov_from_fpr(o, 9, l->reg, l->width);
            a64_store_vreg(o, fn, ins->dst, 9);
        } else {
            a64_store_vreg(o, fn, ins->dst, l->reg);
        }
        return;
    }
    for (size_t k = 0; k < ins->arg_count; ++k) {
        if (ins->abi[k].file != SC_ABI_RETBUF) continue;
        a64_load_vreg(o, fn, 10, ins->args[k]);
        for (uint8_t p = 0; p < ins->ret_count; ++p) {
            const ScLirAbiLoc *l = &ins->rets[p];
            char kind = l->file == SC_ABI_FPR ? (l->width == 4 ? 's' : 'd') : 'x';
            a64_ldst_off(o, false, kind, l->reg, 10, l->mem_off);
        }
        break;
    }
}

typedef struct A64Fixup {
    uint32_t off;
    uint32_t target_bb;
    bool is_cbnz;
    uint32_t cond_reg;
} A64Fixup;

bool sc_encode_aarch64(const ScInterner *intern,
                       const ScTargetInfo *target,
                       const ScLirProgram *prog,
                       ScCodeObj *out_obj) {
    ScSymId main_sym = SC_SYM_NONE;
    for (size_t i = 0; i < prog->func_count; ++i) {
        if (strcmp(sc_intern_str(intern, prog->funcs[i].name), "main") == 0) {
            main_sym = prog->funcs[i].name;
            break;
        }
    }

    sc_codeobj_set_rodata(out_obj, prog->rodata, prog->rodata_len);
    sc_codeobj_set_data(out_obj, prog->data, prog->data_len);
    out_obj->entry_offset = 0;
    if (target->os == SC_OS_LINUX) {
        /* _start: ldr x0, [sp]; add x1, sp, #8; bl main; mov x8, #94 (SYS_exit_group); svc #0; brk #0 */
        a64_emit(out_obj, 0xF94003E0U); /* ldr x0, [sp] (argc) */
        a64_emit(out_obj, 0x910023E1U); /* add x1, sp, #8 (argv) */
        sc_codeobj_add_reloc(out_obj, SC_RELOC_ARM64_BL26, (uint32_t)out_obj->code_len, main_sym);
        a64_emit(out_obj, 0x94000000U); /* bl 0 (patched) */
        a64_emit(out_obj, 0xD2800BC8U); /* movz x8, #94 */
        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
        a64_emit(out_obj, 0xD4200000U); /* brk #0 */
    }

    for (size_t fi = 0; fi < prog->func_count; ++fi) {
        const ScLirFunc *fn = &prog->funcs[fi];
        uint32_t fn_start = (uint32_t)out_obj->code_len;
        if (target->os == SC_OS_MACOS && fn->name == main_sym) {
            out_obj->entry_offset = fn_start;
        }

        /* Prologue: stp x29, x30, [sp, #-16]!; mov x29, sp; sub sp, sp, #frame */
        a64_emit(out_obj, 0xA9BF7BFDU); /* stp x29, x30, [sp, #-16]! */
        a64_emit(out_obj, 0x910003FDU); /* mov x29, sp */
        if (fn->ra.frame_size > 0) {
            if (fn->ra.frame_size < 4096) {
                a64_emit(out_obj, 0xD10003FFU | (fn->ra.frame_size << 10)); /* sub sp, sp, #frame */
            } else {
                a64_mov_imm64(out_obj, 16, fn->ra.frame_size);
                a64_emit(out_obj, 0xCB3063FFU); /* sub sp, sp, x16 */
            }
        }
        /* Save used callee-saved registers x19..x26 at [x29 - 8, -16, ...] */
        int32_t save_off = -8;
        for (int r = 0; r < 8; ++r) {
            if (fn->ra.used_callee_regs & (1U << r)) {
                a64_store_slot(out_obj, save_off, (uint32_t)(19 + r));
                save_off -= 8;
            }
        }

        uint32_t *bb_offs = calloc(fn->block_count, sizeof(uint32_t));
        A64Fixup *fixups = nullptr;
        size_t fix_count = 0, fix_cap = 0;
        if (bb_offs == nullptr) abort();

        for (uint32_t b = 0; b < fn->block_count; ++b) {
            bb_offs[b] = (uint32_t)out_obj->code_len;
            const ScLirBlock *bb = &fn->blocks[b];
            for (size_t i = 0; i < bb->inst_count; ++i) {
                const ScLirInst *ins = &bb->insts[i];
                if (ins->is_dead) continue;
                switch (ins->op) {
                    case LIR_CONST:
                        a64_mov_imm64(out_obj, 9, (uint64_t)ins->imm);
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_ARG: {
                        /* M5a: incoming C-ABI location; stack args start at [x29 + 16] */
                        const ScLirAbiLoc *l = &ins->loc;
                        if (l->file == SC_ABI_GPR) {
                            a64_store_vreg(out_obj, fn, ins->dst, l->reg);
                        } else if (l->file == SC_ABI_FPR) {
                            a64_fmov_from_fpr(out_obj, 9, l->reg, l->width);
                            a64_store_vreg(out_obj, fn, ins->dst, 9);
                        } else {
                            a64_addr_fp(out_obj, 10, 16 + (int32_t)l->stack_off);
                            if (l->width == 1)      a64_emit(out_obj, 0x39400149U); /* ldrb w9, [x10] */
                            else if (l->width == 2) a64_emit(out_obj, 0x79400149U); /* ldrh w9, [x10] */
                            else if (l->width == 4) a64_emit(out_obj, 0xB9400149U); /* ldr w9, [x10] */
                            else                    a64_emit(out_obj, 0xF9400149U); /* ldr x9, [x10] */
                            a64_store_vreg(out_obj, fn, ins->dst, 9);
                        }
                        break;
                    }
                    case LIR_F64_TO_F32:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                        a64_emit(out_obj, 0x1E624000U); /* fcvt s0, d0 */
                        a64_emit(out_obj, 0x1E260009U); /* fmov w9, s0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_F32_TO_F64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0x1E270120U); /* fmov s0, w9 */
                        a64_emit(out_obj, 0x1E22C000U); /* fcvt d0, s0 */
                        a64_emit(out_obj, 0x9E660009U); /* fmov x9, d0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_COPY:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_ALLOCA:
                        a64_addr_fp(out_obj, 9, fn->ra.alloca_slot[ins->dst]);
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_LOAD:
                        a64_load_vreg(out_obj, fn, 10, ins->a);
                        if (ins->is_f32) {
                            a64_emit(out_obj, 0xBD400140U); /* ldr s0, [x10] */
                            a64_emit(out_obj, 0x1E22C000U); /* fcvt d0, s0 */
                            a64_emit(out_obj, 0x9E660009U); /* fmov x9, d0 */
                        }
                        else if (ins->size_bytes == 1) a64_emit(out_obj, ins->is_unsigned ? 0x39400149U : 0x39800149U); /* ldrb / ldrsb */
                        else if (ins->size_bytes == 2) a64_emit(out_obj, ins->is_unsigned ? 0x79400149U : 0x79800149U); /* ldrh / ldrsh */
                        else if (ins->size_bytes == 4) a64_emit(out_obj, ins->is_unsigned ? 0xB9400149U : 0xB9800149U); /* ldr w9 / ldrsw */
                        else                           a64_emit(out_obj, 0xF9400149U); /* ldr x9, [x10] */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_STORE:
                        a64_load_vreg(out_obj, fn, 10, ins->a);
                        a64_load_vreg(out_obj, fn, 9, ins->b);
                        if (ins->is_f32) {
                            a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                            a64_emit(out_obj, 0x1E624000U); /* fcvt s0, d0 */
                            a64_emit(out_obj, 0xBD000140U); /* str s0, [x10] */
                        }
                        else if (ins->size_bytes == 1) a64_emit(out_obj, 0x39000149U); /* strb w9, [x10] */
                        else if (ins->size_bytes == 2) a64_emit(out_obj, 0x79000149U); /* strh w9, [x10] */
                        else if (ins->size_bytes == 4) a64_emit(out_obj, 0xB9000149U); /* str w9, [x10] */
                        else                           a64_emit(out_obj, 0xF9000149U); /* str x9, [x10] */
                        break;
                    case LIR_ADD:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        if (ins->trap_ovf) {
                            a64_emit(out_obj, 0xAB0A0129U); /* adds x9, x9, x10 */
                            a64_emit(out_obj, 0x54000047U); /* b.vc +8 */
                            a64_emit(out_obj, 0xD4200000U); /* brk #0 */
                        } else {
                            a64_emit(out_obj, 0x8B0A0129U); /* add x9, x9, x10 */
                        }
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_SUB:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        if (ins->trap_ovf) {
                            a64_emit(out_obj, 0xEB0A0129U); /* subs x9, x9, x10 */
                            a64_emit(out_obj, 0x54000047U); /* b.vc +8 */
                            a64_emit(out_obj, 0xD4200000U); /* brk #0 */
                        } else {
                            a64_emit(out_obj, 0xCB0A0129U); /* sub x9, x9, x10 */
                        }
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_MUL:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        if (ins->trap_ovf) {
                            a64_emit(out_obj, 0x9B4A7D2BU); /* smulh x11, x9, x10 */
                            a64_emit(out_obj, 0x9B0A7D29U); /* mul x9, x9, x10 */
                            a64_emit(out_obj, 0xEB89FD7FU); /* cmp x11, x9, asr #63 */
                            a64_emit(out_obj, 0x54000040U); /* b.eq +8 */
                            a64_emit(out_obj, 0xD4200000U); /* brk #0 */
                        } else {
                            a64_emit(out_obj, 0x9B0A7D29U); /* mul x9, x9, x10 */
                        }
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_SDIV:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9ACA0D29U); /* sdiv x9, x9, x10 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_SREM:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9ACA0D2BU); /* sdiv x11, x9, x10 */
                        a64_emit(out_obj, 0x9B0AA569U); /* msub x9, x11, x10, x9 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_UDIV:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9ACA0929U); /* udiv x9, x9, x10 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_UREM:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9ACA092BU); /* udiv x11, x9, x10 */
                        a64_emit(out_obj, 0x9B0AA569U); /* msub x9, x11, x10, x9 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_AND:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x8A0A0129U);
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_OR:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0xAA0A0129U);
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_XOR:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0xCA0A0129U);
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_SHL:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9ACA2129U); /* lslv x9, x9, x10 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_SAR:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9ACA2929U); /* asrv x9, x9, x10 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_SHR:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9ACA2529U); /* lsrv x9, x9, x10 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_NEG:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0xCB0903E9U); /* neg x9, x9 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_NOT:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0xF100013FU); /* cmp x9, #0 */
                        a64_emit(out_obj, 0x9A9F17E9U); /* cset x9, eq (inv cond=ne=1) */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_CMP_EQ: case LIR_CMP_NE: case LIR_CMP_LT:
                    case LIR_CMP_LE: case LIR_CMP_GT: case LIR_CMP_GE:
                    case LIR_UCMP_LT: case LIR_UCMP_LE: case LIR_UCMP_GT: case LIR_UCMP_GE: {
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0xEB0A013FU); /* cmp x9, x10 */
                        /* cset x9, cond uses inverted condition bit 0 */
                        uint32_t inv_cond = 0x1; /* EQ -> inv NE */
                        if (ins->op == LIR_CMP_NE)       inv_cond = 0x0; /* EQ */
                        else if (ins->op == LIR_CMP_LT)  inv_cond = 0xA; /* GE */
                        else if (ins->op == LIR_CMP_LE)  inv_cond = 0xC; /* GT */
                        else if (ins->op == LIR_CMP_GT)  inv_cond = 0xD; /* LE */
                        else if (ins->op == LIR_CMP_GE)  inv_cond = 0xB; /* LT */
                        else if (ins->op == LIR_UCMP_LT) inv_cond = 0x2; /* HS (inv of LO) */
                        else if (ins->op == LIR_UCMP_LE) inv_cond = 0x8; /* HI (inv of LS) */
                        else if (ins->op == LIR_UCMP_GT) inv_cond = 0x9; /* LS (inv of HI) */
                        else if (ins->op == LIR_UCMP_GE) inv_cond = 0x3; /* LO (inv of HS) */
                        a64_emit(out_obj, 0x9A9F07E9U | (inv_cond << 12));
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    }
                    case LIR_FADD: case LIR_FSUB: case LIR_FMUL: case LIR_FDIV: {
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                        a64_emit(out_obj, 0x9E670141U); /* fmov d1, x10 */
                        if (ins->op == LIR_FADD)      a64_emit(out_obj, 0x1E612800U); /* fadd d0, d0, d1 */
                        else if (ins->op == LIR_FSUB) a64_emit(out_obj, 0x1E613800U); /* fsub d0, d0, d1 */
                        else if (ins->op == LIR_FMUL) a64_emit(out_obj, 0x1E610800U); /* fmul d0, d0, d1 */
                        else                          a64_emit(out_obj, 0x1E611800U); /* fdiv d0, d0, d1 */
                        a64_emit(out_obj, 0x9E660009U); /* fmov x9, d0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    }
                    case LIR_FNEG:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                        a64_emit(out_obj, 0x1E614000U); /* fneg d0, d0 */
                        a64_emit(out_obj, 0x9E660009U); /* fmov x9, d0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_FABS:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                        a64_emit(out_obj, 0x1E60C000U); /* fabs d0, d0 */
                        a64_emit(out_obj, 0x9E660009U); /* fmov x9, d0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_FSQRT:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                        a64_emit(out_obj, 0x1E61C000U); /* fsqrt d0, d0 */
                        a64_emit(out_obj, 0x9E660009U); /* fmov x9, d0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_I2F:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0x9E620120U); /* scvtf d0, x9 */
                        a64_emit(out_obj, 0x9E660009U); /* fmov x9, d0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_F2I:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                        a64_emit(out_obj, 0x9E780009U); /* fcvtzs x9, d0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_FCMP_EQ: case LIR_FCMP_NE: case LIR_FCMP_LT:
                    case LIR_FCMP_LE: case LIR_FCMP_GT: case LIR_FCMP_GE: {
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                        a64_emit(out_obj, 0x9E670141U); /* fmov d1, x10 */
                        a64_emit(out_obj, 0x1E612000U); /* fcmp d0, d1 */
                        uint32_t inv_cond = 0x1; /* EQ -> inv NE */
                        if (ins->op == LIR_FCMP_NE)      inv_cond = 0x0; /* EQ */
                        else if (ins->op == LIR_FCMP_LT) inv_cond = 0x5; /* PL (inv of MI) */
                        else if (ins->op == LIR_FCMP_LE) inv_cond = 0x8; /* HI (inv of LS) */
                        else if (ins->op == LIR_FCMP_GT) inv_cond = 0xD; /* LE */
                        else if (ins->op == LIR_FCMP_GE) inv_cond = 0xB; /* LT */
                        a64_emit(out_obj, 0x9A9F07E9U | (inv_cond << 12));
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    }
                    case LIR_CALL:
                        a64_emit_abi_call(out_obj, fn, ins, false);
                        break;
                    case LIR_CALL_INDIRECT:
                        a64_emit_abi_call(out_obj, fn, ins, true);
                        break;
                    case LIR_FUNC_ADDR:
                        sc_codeobj_add_reloc(out_obj, SC_RELOC_ARM64_FUNC_ADR,
                                             (uint32_t)out_obj->code_len, ins->callee);
                        a64_emit(out_obj, 0x10000009U); /* adr x9, #0 (patched) */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_STR_ADDR:
                        sc_codeobj_add_reloc_addend(out_obj, SC_RELOC_ARM64_RODATA_ADR,
                                                    (uint32_t)out_obj->code_len, SC_SYM_NONE, (uint32_t)ins->imm);
                        a64_emit(out_obj, 0x10000009U); /* adr x9, #0 (patched by linker) */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_DATA_ADDR:
                        sc_codeobj_add_reloc_addend(out_obj, SC_RELOC_ARM64_DATA_ADR,
                                                    (uint32_t)out_obj->code_len, SC_SYM_NONE, (uint32_t)ins->imm);
                        a64_emit(out_obj, 0x10000009U); /* adr x9, #0 (patched by linker) */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_SYSCALL_WRITE: {
                        /* Linux AArch64 SYS_write (64): x0=fd, x1=buf, x2=len, x8=64, svc #0 */
                        uint32_t fd = ins->imm > 0 ? (uint32_t)ins->imm : 1U;
                        a64_load_vreg(out_obj, fn, 1, ins->a);
                        a64_load_vreg(out_obj, fn, 2, ins->b);
                        a64_emit(out_obj, 0xD2800000U | ((fd & 0xFFFFU) << 5)); /* movz x0, #fd */
                        a64_emit(out_obj, 0xD2800808U); /* movz x8, #64 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    }
                    case LIR_SYSCALL_READ:
                        /* Linux AArch64 SYS_read (63): x0=0, x1=buf, x2=len, x8=63, svc #0 */
                        a64_load_vreg(out_obj, fn, 1, ins->a);
                        a64_load_vreg(out_obj, fn, 2, ins->b);
                        a64_emit(out_obj, 0xD2800000U); /* movz x0, #0 */
                        a64_emit(out_obj, 0xD2800008U | (63U << 5)); /* movz x8, #63 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_MMAP:
                        /* Linux AArch64 SYS_mmap (222): x0=0, x1=len, x2=3, x3=0x22, x4=-1, x5=0 */
                        a64_load_vreg(out_obj, fn, 1, ins->a);
                        a64_emit(out_obj, 0xD2800000U); /* movz x0, #0 */
                        a64_emit(out_obj, 0xD2800062U); /* movz x2, #3 */
                        a64_emit(out_obj, 0xD2800443U); /* movz x3, #0x22 */
                        a64_emit(out_obj, 0x92800004U); /* movn x4, #0 (-1) */
                        a64_emit(out_obj, 0xD2800005U); /* movz x5, #0 */
                        a64_emit(out_obj, 0xD2800008U | (222U << 5)); /* movz x8, #222 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_MUNMAP:
                        /* Linux AArch64 SYS_munmap (215): x0=ptr, x1=len, x8=215 */
                        a64_load_vreg(out_obj, fn, 0, ins->a);
                        a64_load_vreg(out_obj, fn, 1, ins->b);
                        a64_emit(out_obj, 0xD2800008U | (215U << 5)); /* movz x8, #215 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_EXIT:
                        /* Linux AArch64 SYS_exit_group (94): x0=code, x8=94 */
                        a64_load_vreg(out_obj, fn, 0, ins->a);
                        a64_emit(out_obj, 0xD2800BC8U); /* movz x8, #94 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        break;
                    case LIR_SYSCALL_CLOCK_NS:
                        /* Linux AArch64 SYS_clock_gettime (113): x0=1, x1=sp, x8=113 */
                        a64_emit(out_obj, 0xD10043FFU); /* sub sp, sp, #16 */
                        a64_emit(out_obj, 0xD2800020U); /* movz x0, #1 */
                        a64_emit(out_obj, 0x910003E1U); /* mov x1, sp */
                        a64_emit(out_obj, 0xD2800008U | (113U << 5)); /* movz x8, #113 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_emit(out_obj, 0xF94003E9U); /* ldr x9, [sp] */
                        a64_emit(out_obj, 0xF94007EAU); /* ldr x10, [sp, #8] */
                        a64_emit(out_obj, 0x910043FFU); /* add sp, sp, #16 */
                        a64_mov_imm64(out_obj, 11, 1000000000ULL);
                        a64_emit(out_obj, 0x9B0B7D29U); /* mul x9, x9, x11 */
                        a64_emit(out_obj, 0x8B0A0129U); /* add x9, x9, x10 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_SYSCALL_OPENAT:
                        /* Linux AArch64 SYS_openat(56): x0=-100 (AT_FDCWD), x1=path, x2=flags, x3=0644 */
                        a64_load_vreg(out_obj, fn, 1, ins->a);
                        a64_emit(out_obj, 0x92800000U | (99U << 5)); /* movn x0, #99 (-100) */
                        a64_emit(out_obj, 0xD2800002U | (((uint32_t)ins->imm & 0xFFFFU) << 5)); /* movz x2, #flags */
                        a64_emit(out_obj, 0xD2800003U | (0x1A4U << 5)); /* movz x3, #0644 */
                        a64_emit(out_obj, 0xD2800008U | (56U << 5)); /* movz x8, #56 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_READ_FD:
                        /* Linux AArch64 SYS_read(63): x0=fd, x1=buf, x2=len */
                        a64_load_vreg(out_obj, fn, 0, ins->a);
                        a64_load_vreg(out_obj, fn, 1, ins->b);
                        a64_load_vreg(out_obj, fn, 2, ins->args[0]);
                        a64_emit(out_obj, 0xD2800008U | (63U << 5)); /* movz x8, #63 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_WRITE_FD:
                        /* Linux AArch64 SYS_write(64): x0=fd, x1=buf, x2=len */
                        a64_load_vreg(out_obj, fn, 0, ins->a);
                        a64_load_vreg(out_obj, fn, 1, ins->b);
                        a64_load_vreg(out_obj, fn, 2, ins->args[0]);
                        a64_emit(out_obj, 0xD2800008U | (64U << 5)); /* movz x8, #64 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_CLOSE:
                        /* Linux AArch64 SYS_close(57): x0=fd */
                        a64_load_vreg(out_obj, fn, 0, ins->a);
                        a64_emit(out_obj, 0xD2800008U | (57U << 5)); /* movz x8, #57 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_GETPID:
                        /* Linux AArch64 SYS_getpid(172) */
                        a64_emit(out_obj, 0xD2800008U | (172U << 5)); /* movz x8, #172 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_GETRANDOM:
                        /* Linux AArch64 SYS_getrandom(278): x0=buf, x1=len, x2=0 */
                        a64_load_vreg(out_obj, fn, 0, ins->a);
                        a64_load_vreg(out_obj, fn, 1, ins->b);
                        a64_emit(out_obj, 0xD2800002U); /* movz x2, #0 */
                        a64_emit(out_obj, 0xD2800008U | (278U << 5)); /* movz x8, #278 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_NANOSLEEP:
                        /* Linux AArch64 SYS_nanosleep(101): x0=&ts, x1=0 */
                        a64_load_vreg(out_obj, fn, 0, ins->a);
                        a64_emit(out_obj, 0xD2800001U); /* movz x1, #0 */
                        a64_emit(out_obj, 0xD2800008U | (101U << 5)); /* movz x8, #101 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_UNLINKAT:
                        /* Linux AArch64 SYS_unlinkat(35): x0=-100 (AT_FDCWD), x1=path, x2=0 */
                        a64_load_vreg(out_obj, fn, 1, ins->a);
                        a64_emit(out_obj, 0x92800000U | (99U << 5)); /* movn x0, #99 (-100) */
                        a64_emit(out_obj, 0xD2800002U); /* movz x2, #0 */
                        a64_emit(out_obj, 0xD2800008U | (35U << 5)); /* movz x8, #35 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_SYSCALL_RENAMEAT2:
                        /* Linux AArch64 SYS_renameat2(276): x0=-100, x1=old, x2=-100, x3=new, x4=0 */
                        a64_load_vreg(out_obj, fn, 1, ins->a);
                        a64_load_vreg(out_obj, fn, 3, ins->b);
                        a64_emit(out_obj, 0x92800000U | (99U << 5)); /* movn x0, #99 (-100) */
                        a64_emit(out_obj, 0x92800002U | (99U << 5)); /* movn x2, #99 (-100) */
                        a64_emit(out_obj, 0xD2800004U); /* movz x4, #0 */
                        a64_emit(out_obj, 0xD2800008U | (276U << 5)); /* movz x8, #276 */
                        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 0);
                        break;
                    case LIR_CKD_ADD:
                    case LIR_CKD_SUB:
                    case LIR_CKD_MUL:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        if (ins->op == LIR_CKD_ADD) {
                            a64_emit(out_obj, 0xAB0A0129U); /* adds x9, x9, x10 */
                            a64_emit(out_obj, 0x9A9F77EBU); /* cset x11, vs */
                        } else if (ins->op == LIR_CKD_SUB) {
                            a64_emit(out_obj, 0xEB0A0129U); /* subs x9, x9, x10 */
                            a64_emit(out_obj, 0x9A9F77EBU); /* cset x11, vs */
                        } else {
                            a64_emit(out_obj, 0x9B4A7D2BU); /* smulh x11, x9, x10 */
                            a64_emit(out_obj, 0x9B0A7D29U); /* mul x9, x9, x10 */
                            a64_emit(out_obj, 0xEB89FD7FU); /* cmp x11, x9, asr #63 */
                            a64_emit(out_obj, 0x9A9F07EBU); /* cset x11, ne */
                        }
                        a64_store_vreg(out_obj, fn, ins->dst2, 9);
                        a64_store_vreg(out_obj, fn, ins->dst, 11);
                        break;
                    case LIR_CLZ64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0xDAC01129U); /* clz x9, x9 (returns 64 for 0) */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_CTZ64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0xDAC00129U); /* rbit x9, x9 */
                        a64_emit(out_obj, 0xDAC01129U); /* clz x9, x9 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_BSWAP64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0xDAC00D29U); /* rev x9, x9 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_ROTL64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0xCB0A03EAU); /* neg x10, x10 */
                        a64_emit(out_obj, 0x9ACA2D29U); /* rorv x9, x9, x10 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_ROTR64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9ACA2D29U); /* rorv x9, x9, x10 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_MIN_I64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0xEB0A013FU); /* cmp x9, x10 */
                        a64_emit(out_obj, 0x9A8AB129U); /* csel x9, x9, x10, lt */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_MAX_I64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0xEB0A013FU); /* cmp x9, x10 */
                        a64_emit(out_obj, 0x9A8AC129U); /* csel x9, x9, x10, gt */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_ABS_I64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0xF100013FU); /* cmp x9, #0 */
                        a64_emit(out_obj, 0xDA89A529U); /* csneg x9, x9, x9, ge (cneg lt) */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_TRAP:
                        a64_emit(out_obj, 0xD4200000U); /* brk #0 */
                        break;
                    default:
                        break;
                }
            }

            if (bb->term.kind == LIR_TERM_JMP) {
                if (fix_count >= fix_cap) {
                    fix_cap = fix_cap == 0 ? 16 : fix_cap * 2;
                    fixups = realloc(fixups, fix_cap * sizeof(A64Fixup));
                    if (fixups == nullptr) abort();
                }
                fixups[fix_count++] = (A64Fixup){ .off = (uint32_t)out_obj->code_len, .target_bb = bb->term.target };
                a64_emit(out_obj, 0x14000000U); /* b 0 */
            } else if (bb->term.kind == LIR_TERM_JNZ) {
                a64_load_vreg(out_obj, fn, 9, bb->term.cond);
                if (fix_count + 2 >= fix_cap) {
                    fix_cap = fix_cap == 0 ? 16 : fix_cap * 2;
                    fixups = realloc(fixups, fix_cap * sizeof(A64Fixup));
                    if (fixups == nullptr) abort();
                }
                fixups[fix_count++] = (A64Fixup){
                    .off = (uint32_t)out_obj->code_len, .target_bb = bb->term.target,
                    .is_cbnz = true, .cond_reg = 9,
                };
                a64_emit(out_obj, 0xB5000009U); /* cbnz x9, 0 */
                fixups[fix_count++] = (A64Fixup){
                    .off = (uint32_t)out_obj->code_len, .target_bb = bb->term.false_target,
                };
                a64_emit(out_obj, 0x14000000U); /* b 0 */
            } else if (bb->term.kind == LIR_TERM_RET) {
                const ScLirTerm *t = &bb->term;
                if (t->ret_val != SC_VREG_NONE && t->ret_loc_count > 0 && t->ret_locs[0].from_mem) {
                    /* M5a aggregate return: load each part from the value buffer */
                    a64_load_vreg(out_obj, fn, 10, t->ret_val);
                    for (uint8_t p = 0; p < t->ret_loc_count; ++p) {
                        const ScLirAbiLoc *l = &t->ret_locs[p];
                        char kind = l->file == SC_ABI_FPR ? (l->width == 4 ? 's' : 'd') : 'x';
                        a64_ldst_off(out_obj, true, kind, l->reg, 10, l->mem_off);
                    }
                } else if (t->ret_val != SC_VREG_NONE && t->ret_loc_count > 0 && t->ret_locs[0].file == SC_ABI_FPR) {
                    a64_load_vreg(out_obj, fn, 9, t->ret_val);
                    a64_fmov_to_fpr(out_obj, t->ret_locs[0].reg, 9, t->ret_locs[0].width);
                } else if (t->ret_val != SC_VREG_NONE) {
                    uint32_t r = t->ret_loc_count > 0 ? t->ret_locs[0].reg : 0;
                    a64_load_vreg(out_obj, fn, r, t->ret_val);
                }
                int32_t rest_off = -8;
                for (int r = 0; r < 8; ++r) {
                    if (fn->ra.used_callee_regs & (1U << r)) {
                        a64_load_slot(out_obj, (uint32_t)(19 + r), rest_off);
                        rest_off -= 8;
                    }
                }
                a64_emit(out_obj, 0x910003BFU); /* mov sp, x29 */
                a64_emit(out_obj, 0xA8C17BFDU); /* ldp x29, x30, [sp], #16 */
                a64_emit(out_obj, 0xD65F03C0U); /* ret */
            }
        }

        for (size_t k = 0; k < fix_count; ++k) {
            int32_t delta = ((int32_t)bb_offs[fixups[k].target_bb] - (int32_t)fixups[k].off) / 4;
            if (fixups[k].is_cbnz) {
                uint32_t imm19 = ((uint32_t)delta & 0x7FFFFU) << 5;
                a64_patch_u32(out_obj, fixups[k].off, 0xB5000000U | imm19 | fixups[k].cond_reg);
            } else {
                uint32_t imm26 = (uint32_t)delta & 0x3FFFFFFU;
                a64_patch_u32(out_obj, fixups[k].off, 0x14000000U | imm26);
            }
        }
        free(fixups);
        free(bb_offs);

        sc_codeobj_add_func(out_obj, fn->name, fn_start, (uint32_t)out_obj->code_len, fn->ra.frame_size);
    }

    /* BL and ADR function relocations are patched by sc_codeobj_resolve_calls()
     * after any --link-obj objects are merged (M5a). */
    return !out_obj->bad_vreg; /* M5d: refuse to emit code with a missing operand */
}
