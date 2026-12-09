#include "backend/cfi.h"
#include "common/bitset.h"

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

static void a64_mov_imm64(ScCodeObj *o, uint32_t rd, uint64_t imm) {
    unsigned nonzero = 0, nonones = 0;
    for (unsigned h = 0; h < 4; ++h) {
        uint32_t part = (uint32_t)(imm >> (16 * h)) & 0xffffu;
        nonzero += part != 0;
        nonones += part != 0xffffu;
    }
    bool invert = nonones < nonzero;
    uint32_t fill = invert ? 0xffffu : 0;
    uint32_t first = invert ? 0x92800000u : 0xd2800000u;
    bool started = false;
    for (uint32_t h = 0; h < 4; ++h) {
        uint32_t part = (uint32_t)(imm >> (16 * h)) & 0xffffu;
        if (part == fill) continue;
        uint32_t field = started ? part : (part ^ fill);
        a64_emit(o, (started ? 0xf2800000u : first) | (h << 21) | (field << 5) | rd);
        started = true;
    }
    if (!started) a64_emit(o, first | rd);
}

/* Encode the twelve-bit field and optional shift of an arithmetic immediate. */
static uint32_t a64_imm12(uint32_t value) {
    return value <= 4095 ? value << 10 : (1u << 22) | ((value >> 12) << 10);
}

static void a64_addr_fp(ScCodeObj *o, uint32_t rd, int32_t disp) {
    uint32_t magnitude = (uint32_t)(disp < 0 ? -(int64_t)disp : (int64_t)disp);
    if (magnitude > 0xffffffu) {
        a64_mov_imm64(o, 17, (uint64_t)(int64_t)disp);
        a64_emit(o, 0x8B1103A0U | rd); /* add rd, x29, x17 */
        return;
    }
    uint32_t op = disp < 0 ? 0xd1000000u : 0x91000000u;
    uint32_t high = magnitude & ~4095u, low = magnitude & 4095u;
    if (high != 0) a64_emit(o, op | a64_imm12(high) | (29u << 5) | rd);
    if (low != 0 || high == 0) a64_emit(o, op | a64_imm12(low) | ((high == 0 ? 29u : rd) << 5) | rd);
}

static void a64_mem_offset(ScCodeObj *o, uint32_t op, uint32_t data, uint32_t base,
                           uint32_t width, int32_t offset) {
    if (offset >= 0 && (uint32_t)offset % width == 0 && (uint32_t)offset / width <= 4095) {
        a64_emit(o, op | (((uint32_t)offset / width) << 10) | (base << 5) | data);
    } else {
        /* The caller has checked the signed unscaled nine-bit displacement. */
        a64_emit(o, (op - 0x01000000u) | (((uint32_t)offset & 511u) << 12) | (base << 5) | data);
    }
}

static void a64_stack_slot(ScCodeObj *o, uint32_t op, uint32_t reg, int32_t disp) {
    if (disp >= -256 && disp <= 255) {
        a64_mem_offset(o, op, reg, 29, 8, disp);
    } else {
        a64_addr_fp(o, 16, disp);
        a64_mem_offset(o, op, reg, 16, 8, 0);
    }
}

static void a64_load_slot(ScCodeObj *o, uint32_t rd, int32_t disp) {
    a64_stack_slot(o, 0xf9400000u, rd, disp);
}

static void a64_store_slot(ScCodeObj *o, int32_t disp, uint32_t rs) {
    a64_stack_slot(o, 0xf9000000u, rs, disp);
}

static void a64_mov_reg(ScCodeObj *o, uint32_t rd, uint32_t rs) {
    if (rd == rs) return;
    a64_emit(o, 0xAA0003E0U | (rs << 16) | rd); /* mov rd, rs (orr rd, xzr, rs) */
}

static uint32_t a64_register(const ScLirFunc *fn, uint32_t vreg, uint32_t scratch) {
    if (vreg >= fn->vreg_count || fn->ra.vreg_to_reg == nullptr || fn->ra.vreg_to_reg[vreg] < 0) return scratch;
    int r = fn->ra.vreg_to_reg[vreg];
    return (uint32_t)(r < SC_A64_CALLEE_REGS ? 19 + r : 12 + r - SC_A64_CALLEE_REGS);
}

static void a64_load_vreg(ScCodeObj *o, const ScLirFunc *fn, uint32_t rd, uint32_t vreg) {
    if (vreg >= fn->vreg_count) { o->bad_vreg = true; return; }
    uint32_t reg = a64_register(fn, vreg, 31);
    if (reg != 31) {
        a64_mov_reg(o, rd, reg);
    } else if (fn->ra.remat != nullptr && fn->ra.remat[vreg].active) {
        a64_mov_imm64(o, rd, (uint64_t)(int64_t)fn->ra.remat[vreg].value);
    } else {
        a64_load_slot(o, rd, fn->ra.vreg_to_slot[vreg]);
        uint32_t pc = (uint32_t)o->code_len;
        sc_codeobj_debug_move(o, pc, pc + 1, vreg, (uint8_t)rd, false);
    }
}

static uint32_t a64_operand(ScCodeObj *o, const ScLirFunc *fn, uint32_t vreg, uint32_t scratch) {
    uint32_t reg = a64_register(fn, vreg, scratch);
    if (reg == scratch) a64_load_vreg(o, fn, scratch, vreg);
    return reg;
}

static void a64_store_vreg(ScCodeObj *o, const ScLirFunc *fn, uint32_t vreg, uint32_t rs) {
    if (vreg >= fn->vreg_count) { o->bad_vreg = true; return; }
    uint32_t reg = a64_register(fn, vreg, 31);
    if (reg != 31) {
        uint32_t pc = (uint32_t)o->code_len;
        a64_mov_reg(o, reg, rs);
        sc_codeobj_debug_move(o, pc, (uint32_t)o->code_len, vreg, (uint8_t)rs, true);
    } else {
        uint32_t pc = (uint32_t)o->code_len;
        a64_store_slot(o, fn->ra.vreg_to_slot[vreg], rs);
        sc_codeobj_debug_move(o, pc, (uint32_t)o->code_len, vreg, (uint8_t)rs, true);
    }
}

static void a64_memory(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    bool load = ins->op == LIR_LOAD;
    uint32_t base = a64_operand(o, fn, ins->a, 10);
    uint32_t data = load ? a64_register(fn, ins->dst, 9) : a64_operand(o, fn, ins->b, 9);
    uint32_t width = ins->size_bytes == 0 ? 8 : ins->size_bytes;
    uint32_t size = (uint32_t)__builtin_ctz(width);
    uint32_t op = 0x39000000u | (size << 30);
    if (ins->is_f32) {
        op = load ? 0xbd400000u : 0xbd000000u;
        if (!load) {
            a64_emit(o, 0x9e670000u | (data << 5)); /* fmov d0, Xdata */
            a64_emit(o, 0x1e624000u); /* fcvt s0, d0 */
        }
    } else if (load) {
        op |= width == 8 || ins->is_unsigned ? 0x00400000u : 0x00800000u;
    }
    uint32_t rt = ins->is_f32 ? 0 : data;
    if (ins->a64_form == SC_A64_INDEXED) {
        uint32_t index = a64_operand(o, fn, ins->a64_index, 11);
        uint32_t reg_op = (op - 0x01000000u) | 0x00206800u;
        a64_emit(o, reg_op | (index << 16) | (ins->imm != 0 ? 1u << 12 : 0) | (base << 5) | rt);
    } else {
        int32_t offset = ins->a64_form == SC_A64_IMMEDIATE ? (int32_t)ins->imm : 0;
        a64_mem_offset(o, op, rt, base, width, offset);
    }
    if (load) {
        if (ins->is_f32) {
            a64_emit(o, 0x1e22c000u); /* fcvt d0, s0 */
            a64_emit(o, 0x9e660000u | data); /* fmov Xdata, d0 */
        }
        a64_store_vreg(o, fn, ins->dst, data);
    }
}

static void a64_three_regs(ScCodeObj *o, uint32_t op, uint32_t rd, uint32_t rn, uint32_t rm) {
    a64_emit(o, op | (rm << 16) | (rn << 5) | rd);
}

static uint32_t a64_simd_reg(const ScLirFunc *fn, uint32_t v, uint8_t half) {
    return (uint32_t)fn->ra.vreg_to_simd[v] + (fn->ra.simd_width[v] == 2 ? half : 0);
}

static void a64_neon_memory(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    bool load = ins->op == LIR_VLOAD;
    uint32_t width = ins->size_bytes * ins->vector_lanes;
    uint32_t base = a64_operand(o, fn, ins->a, 10);
    uint32_t reg = a64_simd_reg(fn, load ? ins->dst : ins->b, 0);
    bool widen = load && ins->size_bytes != ins->lane_bytes;
    uint32_t data = widen && width == 16 ? reg + 1 : reg;
    uint32_t op = load ? (width == 16 ? 0x3dc00000u : 0xfd400000u) : 0x3d800000u;
    if (ins->a64_form == SC_A64_INDEXED) {
        uint32_t index = a64_operand(o, fn, ins->a64_index, 11);
        uint32_t reg_op = (op - 0x01000000u) | 0x00206800u;
        a64_emit(o, reg_op | (index << 16) | (ins->imm != 0 ? 1u << 12 : 0) | (base << 5) | data);
    } else {
        a64_mem_offset(o, op, data, base, width, ins->a64_form == SC_A64_IMMEDIATE ? (int32_t)ins->imm : 0);
    }
    if (widen) {
        uint32_t extend = ins->size_bytes == 2 ? 0x0f10a400u
                          : ins->is_unsigned ? 0x2f20a400u : 0x0f20a400u; /* uxtl/sxtl */
        a64_emit(o, extend | (data << 5) | reg);
        if (width == 16) a64_emit(o, (extend | 0x40000000u) | (data << 5) | data); /* uxtl2/sxtl2 */
    }
}

static void a64_pcm_decode(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t src = a64_operand(o, fn, ins->a, 10);
    uint32_t dst = a64_operand(o, fn, ins->b, 11);
    a64_mem_offset(o, 0x3dc00000u, 0, src, 16, 0);
    a64_emit(o, 0x0f10a401u); /* sxtl v1.4s, v0.4h */
    a64_emit(o, 0x4f10a400u); /* sxtl2 v0.4s, v0.8h */
    a64_emit(o, 0x4e21d821u); /* scvtf v1.4s, v1.4s */
    a64_emit(o, 0x4e21d800u); /* scvtf v0.4s, v0.4s */
    a64_mem_offset(o, 0x3d800000u, 1, dst, 16, 0);
    a64_mem_offset(o, 0x3d800000u, 0, dst, 16, 16);
}

static void a64_pcm_stereo(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t src = a64_operand(o, fn, ins->a, 10);
    uint32_t left = a64_operand(o, fn, ins->b, 11);
    uint32_t right = a64_operand(o, fn, ins->args[0], 9);
    a64_emit(o, 0x0c408400u | (src << 5)); /* ld2 {v0.4h, v1.4h}, [src] */
    for (uint32_t reg = 0; reg < 2; ++reg) {
        a64_emit(o, 0x0f10a400u | (reg << 5) | reg);
        a64_emit(o, 0x4e21d800u | (reg << 5) | reg);
        a64_mem_offset(o, 0x3d800000u, reg, reg == 0 ? left : right, 16, 0);
    }
}

static void a64_pcm_interleave(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t frame = a64_operand(o, fn, ins->args[1], 11);
    uint32_t left = a64_operand(o, fn, ins->a, 10);
    a64_three_regs(o, 0x8b000400u, 10, left, frame); /* input + frame * 2 */
    a64_mem_offset(o, 0x3dc00000u, 0, 10, 16, 0);
    uint32_t right = a64_operand(o, fn, ins->args[0], 10);
    a64_three_regs(o, 0x8b000400u, 10, right, frame);
    a64_mem_offset(o, 0x3dc00000u, 1, 10, 16, 0);
    uint32_t dst = a64_operand(o, fn, ins->b, 10);
    a64_three_regs(o, 0x8b000800u, 10, dst, frame); /* output + frame * 4 */
    a64_emit(o, 0x4c008540u); /* st2 {v0.8h, v1.8h}, [x10] */
}

static void a64_byte_widen(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t src = a64_operand(o, fn, ins->a, 9);
    uint32_t pixel = a64_operand(o, fn, ins->args[0], 11);
    uint8_t channels = (uint8_t)ins->imm;
    if (channels == 3) {
        a64_three_regs(o, 0x8b000400u, 10, pixel, pixel);
        a64_three_regs(o, 0x8b000000u, 10, src, 10);
    } else {
        a64_three_regs(o, channels == 4 ? 0x8b000800u : 0x8b000000u, 10, src, pixel);
    }
    if (channels == 1) {
        a64_mem_offset(o, 0xfd400000u, 0, 10, 8, 0);
    } else {
        a64_emit(o, channels == 3 ? 0x0c404140u : 0x0c400140u); /* ld3 / ld4 .8b */
    }
    for (uint32_t c = 0; c < channels; ++c) {
        uint32_t dst = a64_operand(o, fn, c == 0 ? ins->b : ins->args[c], 9);
        a64_three_regs(o, 0x8b000800u, 10, dst, pixel);
        a64_emit(o, 0x2f08a404u | (c << 5)); /* uxtl v4.8h, Vc.8b */
        a64_emit(o, 0x2f10a485u); /* uxtl v5.4s, v4.4h */
        a64_emit(o, 0x6f10a484u); /* uxtl2 v4.4s, v4.8h */
        a64_emit(o, 0x6e21d8a5u); /* ucvtf v5.4s, v5.4s */
        a64_emit(o, 0x6e21d884u); /* ucvtf v4.4s, v4.4s */
        a64_mem_offset(o, 0x3d800000u, 5, 10, 16, 0);
        a64_mem_offset(o, 0x3d800000u, 4, 10, 16, 16);
    }
}

static void a64_pcm_pack(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    bool bytes = ins->op == LIR_VBYTE_PACK;
    uint32_t src = a64_operand(o, fn, ins->a, 10);
    uint32_t dst = a64_operand(o, fn, ins->b, 11);
    uint32_t low = a64_simd_reg(fn, ins->args[0], 0);
    uint32_t high = a64_simd_reg(fn, ins->args[1], 0);
    for (uint32_t half = 0; half < 2; ++half) {
        a64_mem_offset(o, 0x3dc00000u, half, src, 16, (int32_t)(16 * half));
        /* Ordered comparison picks the finite lower bound for both kinds of NaN. */
        a64_three_regs(o, 0x6ea0e400u, 2, half, low); /* fcmgt */
        a64_three_regs(o, 0x6e601c00u, 2, half, low); /* bsl */
        a64_three_regs(o, 0x4ea0c400u, half, 2, high); /* fminnm */
        a64_emit(o, (bytes ? 0x6ea1b800u : 0x4ea1b800u) | (half << 5) | half); /* fcvtzu / fcvtzs */
    }
    a64_emit(o, bytes ? 0x2e614800u : 0x0e614800u); /* uqxtn / sqxtn */
    a64_emit(o, bytes ? 0x6e614820u : 0x4e614820u); /* uqxtn2 / sqxtn2 */
    if (bytes) a64_emit(o, 0x2e214800u); /* uqxtn v0.8b, v0.8h */
    a64_mem_offset(o, bytes ? 0xfd000000u : 0x3d800000u, 0, dst, bytes ? 8 : 16, 0);
}

#include "enc_aarch64_pack.inc"

static void a64_pcm_peak(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t src = a64_operand(o, fn, ins->b, 10);
    uint32_t acc = a64_simd_reg(fn, ins->a, 0);
    a64_mem_offset(o, 0xfd400000u, 0, src, 8, 0);
    a64_emit(o, 0x0f10a400u); /* sxtl v0.4s, v0.4h */
    a64_emit(o, 0x4ea0b800u); /* abs v0.4s, v0.4s */
    a64_three_regs(o, 0x6ea06400u, acc, acc, 0); /* umax */
}

static void a64_neon_multiply_qwords(ScCodeObj *o, uint32_t dst, uint32_t a, uint32_t b) {
    a64_three_regs(o, 0x4e801800u, 0, a, a); /* uzp1: low dwords of A */
    a64_three_regs(o, 0x4e805800u, 1, b, b); /* uzp2: high dwords of B */
    a64_three_regs(o, 0x0ea09c00u, 1, 0, 1); /* mul: first cross term */
    a64_three_regs(o, 0x4e805800u, 2, a, a);
    a64_three_regs(o, 0x4e801800u, 3, b, b);
    a64_three_regs(o, 0x0ea09400u, 1, 2, 3); /* mla: second cross term */
    a64_three_regs(o, 0x2ea0c000u, dst, 0, 3); /* umull: product of low dwords */
    a64_emit(o, 0x2ea13821u); /* shll v1.2d, v1.2s, #32 */
    a64_three_regs(o, 0x4ee08400u, dst, dst, 1);
}

static void a64_neon_binary(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    bool wide = ins->lane_bytes == 8;
    uint32_t op;
    switch (ins->imm) {
        case LIR_ADD: op = wide ? 0x4ee08400u : 0x4ea08400u; break;
        case LIR_SUB: op = wide ? 0x6ee08400u : 0x6ea08400u; break;
        case LIR_AND: op = 0x4e201c00u; break;
        case LIR_OR:  op = 0x4ea01c00u; break;
        case LIR_XOR: op = 0x6e201c00u; break;
        case LIR_MUL: op = 0x4ea09c00u; break;
        case LIR_FADD: op = wide ? 0x4e60d400u : 0x4e20d400u; break;
        case LIR_FSUB: op = wide ? 0x4ee0d400u : 0x4ea0d400u; break;
        case LIR_FMUL: op = wide ? 0x6e60dc00u : 0x6e20dc00u; break;
        case LIR_FDIV: op = wide ? 0x6e60fc00u : 0x6e20fc00u; break;
        default: abort();
    }
    for (uint8_t half = 0; half < fn->ra.simd_width[ins->dst]; ++half) {
        uint32_t dst = a64_simd_reg(fn, ins->dst, half);
        uint32_t a = a64_simd_reg(fn, ins->a, half), b = a64_simd_reg(fn, ins->b, half);
        if (ins->imm == LIR_MUL && wide) a64_neon_multiply_qwords(o, dst, a, b);
        else a64_three_regs(o, op, dst, a, b);
    }
}

static void a64_neon_sum(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t a = a64_simd_reg(fn, ins->a, 0);
    uint32_t dst = a64_register(fn, ins->dst, 9);
    if (ins->vector_float) {
        if (ins->lane_bytes == 8) {
            a64_emit(o, 0x7e70d800u | (a << 5)); /* faddp d0, Va.2d */
            a64_emit(o, 0x9e660000u | dst);      /* fmov Xd, d0 */
        } else {
            a64_three_regs(o, 0x6e20d400u, 0, a, a); /* faddp v0.4s, Va.4s, Va.4s */
            a64_emit(o, 0x7e30d800u);                /* faddp s0, v0.2s */
            a64_emit(o, 0x1e260000u | dst);          /* fmov Wd, s0 */
        }
        a64_store_vreg(o, fn, ins->dst, dst);
        return;
    }
    if (ins->lane_bytes == 8) {
        if (fn->ra.simd_width[ins->a] == 2) {
            a64_three_regs(o, 0x4ee08400u, 0, a, a + 1);
            a = 0;
        }
        a64_emit(o, 0x5ef1b800u | (a << 5)); /* addp d0, Va.2d */
        a64_emit(o, 0x9e660000u | dst); /* fmov Xd, d0 */
    } else {
        a64_three_regs(o, 0x4ea0bc00u, 0, a, a); /* addp v0.4s, Va.4s, Va.4s */
        a64_three_regs(o, 0x4ea0bc00u, 0, 0, 0);
        a64_emit(o, 0x1e260000u | dst); /* fmov Wd, s0 */
    }
    a64_store_vreg(o, fn, ins->dst, dst);
}

static uint32_t a64_binary_imm(const ScLirInst *ins) {
    uint32_t imm = (uint32_t)ins->imm;
    uint32_t flags = ins->trap_ovf ? 0x20000000u : 0;
    switch (ins->op) {
        case LIR_ADD: return 0x91000000u | flags | a64_imm12(imm);
        case LIR_SUB: return 0xd1000000u | flags | a64_imm12(imm);
        case LIR_AND: return 0x92000000u | (imm << 10);
        case LIR_OR:  return 0xb2000000u | (imm << 10);
        case LIR_XOR: return 0xd2000000u | (imm << 10);
        case LIR_SHL: return 0xd3400000u | (((0u - imm) & 63u) << 16) | ((63u - imm) << 10);
        case LIR_SHR: return 0xd340fc00u | (imm << 16);
        case LIR_SAR: return 0x9340fc00u | (imm << 16);
        default:      return 0;
    }
}

static void a64_binary(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t rd = a64_register(fn, ins->dst, 9);
    uint32_t rn = a64_operand(o, fn, ins->a, 9);
    if (ins->a64_form == SC_A64_IMMEDIATE) {
        uint32_t opcode = a64_binary_imm(ins);
        if (opcode == 0) { o->bad_vreg = true; return; }
        a64_emit(o, opcode | (rn << 5) | rd);
    } else {
        uint32_t rm = ins->b == ins->a ? rn : a64_operand(o, fn, ins->b, 10);
        uint32_t opcode;
        switch (ins->op) {
            case LIR_ADD: opcode = ins->trap_ovf ? 0xab000000u : 0x8b000000u; break;
            case LIR_SUB: opcode = ins->trap_ovf ? 0xeb000000u : 0xcb000000u; break;
            case LIR_MUL: opcode = 0x9b007c00u; break;
            case LIR_AND: opcode = 0x8a000000u; break;
            case LIR_OR:  opcode = 0xaa000000u; break;
            case LIR_XOR: opcode = 0xca000000u; break;
            case LIR_SHL: opcode = 0x9ac02000u; break;
            case LIR_SAR: opcode = 0x9ac02800u; break;
            case LIR_SHR: opcode = 0x9ac02400u; break;
            case LIR_SDIV: case LIR_SREM: opcode = 0x9ac00c00u; break;
            case LIR_UDIV: case LIR_UREM: opcode = 0x9ac00800u; break;
            default: o->bad_vreg = true; return;
        }
        if (ins->a64_form == SC_A64_LSL) opcode |= (uint32_t)ins->imm << 10;
        if (ins->op == LIR_SREM || ins->op == LIR_UREM) {
            a64_three_regs(o, opcode, 11, rn, rm); /* quotient */
            a64_three_regs(o, 0x9b008000u | (rn << 10), rd, 11, rm); /* dividend - quotient * divisor */
        } else {
            if (ins->op == LIR_MUL && ins->trap_ovf) a64_three_regs(o, 0x9b407c00u, 11, rn, rm);
            a64_three_regs(o, opcode, rd, rn, rm);
        }
    }
    if (ins->trap_ovf) {
        if (ins->op == LIR_MUL) {
            a64_three_regs(o, 0xeb80fc00u, 31, 11, rd); /* cmp x11, Xd, asr #63 */
            a64_emit(o, 0x54000040u); /* b.eq +8 */
        } else {
            a64_emit(o, 0x54000047u); /* b.vc +8 */
        }
        a64_emit(o, 0xd4200000u); /* brk #0 */
    }
    a64_store_vreg(o, fn, ins->dst, rd);
}

static uint32_t a64_compare(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    static constexpr uint8_t conditions[] = { 0, 1, 11, 13, 12, 10, 3, 9, 8, 2 };
    uint32_t rn = a64_operand(o, fn, ins->a, 9);
    if (ins->a64_form == SC_A64_IMMEDIATE) {
        a64_emit(o, 0xf100001fu | a64_imm12((uint32_t)ins->imm) | (rn << 5));
    } else {
        uint32_t rm = ins->b == ins->a ? rn : a64_operand(o, fn, ins->b, 10);
        a64_three_regs(o, 0xeb000000u, 31, rn, rm);
    }
    return conditions[ins->op - LIR_CMP_EQ];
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
    bool conditional;
    uint32_t opcode;
} A64Fixup;

bool sc_encode_aarch64(ScInterner *intern,
                       const ScTargetInfo *target,
                       const ScLirProgram *prog,
                       ScCodeObj *out_obj) {
    /* Bind the CRT relocation by name even when main comes from a
     * foreign object merged after encoding. */
    out_obj->entry_sym = sc_intern(intern, "main");
    out_obj->direct_entry = target->os == SC_OS_MACOS;

    sc_codeobj_set_rodata(out_obj, prog->rodata, prog->rodata_len);
    sc_codeobj_set_data(out_obj, prog->data, prog->data_len);
    out_obj->entry_offset = 0;
    if (target->os == SC_OS_LINUX) {
        sc_cfi_begin(out_obj, SC_ARCH_AARCH64);
        sc_cfi_rule(out_obj, SC_CFI_UNDEFINED, 30, 0);
        /* _start: ldr x0, [sp]; add x1, sp, #8; bl main; mov x8, #94 (SYS_exit_group); svc #0; brk #0 */
        a64_emit(out_obj, 0xF94003E0U); /* ldr x0, [sp] (argc) */
        a64_emit(out_obj, 0x910023E1U); /* add x1, sp, #8 (argv) */
        sc_codeobj_add_reloc(out_obj, SC_RELOC_ARM64_BL26, (uint32_t)out_obj->code_len, out_obj->entry_sym);
        a64_emit(out_obj, 0x94000000U); /* bl 0 (patched) */
        a64_emit(out_obj, 0xD2800BC8U); /* movz x8, #94 */
        a64_emit(out_obj, 0xD4000001U); /* svc #0 */
        a64_emit(out_obj, 0xD4200000U); /* brk #0 */
        sc_cfi_end(out_obj);
    }

    for (size_t fi = 0; fi < prog->func_count; ++fi) {
        const ScLirFunc *fn = &prog->funcs[fi];
        uint32_t fn_start = (uint32_t)out_obj->code_len;
        if (target->os == SC_OS_LINUX || (target->os == SC_OS_MACOS && prog->debug_info))
            sc_cfi_begin(out_obj, SC_ARCH_AARCH64);

        /* Prologue: stp x29, x30, [sp, #-16]!; mov x29, sp; sub sp, sp, #frame */
        a64_emit(out_obj, 0xA9BF7BFDU); /* stp x29, x30, [sp, #-16]! */
        sc_cfi_rule(out_obj, SC_CFI_CFA, 31, 16);
        sc_cfi_rule(out_obj, SC_CFI_SAVE, 29, 16);
        sc_cfi_rule(out_obj, SC_CFI_SAVE, 30, 8);
        a64_emit(out_obj, 0x910003FDU); /* mov x29, sp */
        sc_cfi_rule(out_obj, SC_CFI_CFA, 29, 16);
        if (fn->ra.frame_size > 0) {
            if (fn->ra.frame_size < 4096) {
                a64_emit(out_obj, 0xD10003FFU | (fn->ra.frame_size << 10)); /* sub sp, sp, #frame */
            } else {
                a64_mov_imm64(out_obj, 16, fn->ra.frame_size);
                a64_emit(out_obj, 0xCB3063FFU); /* sub sp, sp, x16 */
            }
        }
        /* Save used callee-saved registers x19..x28 at [x29 - 8, -16, ...] */
        int32_t save_off = -8;
        for (int r = 0; r < SC_A64_CALLEE_REGS; ++r) {
            if (fn->ra.used_callee_regs & (1U << r)) {
                a64_store_slot(out_obj, save_off, (uint32_t)(19 + r));
                sc_cfi_rule(out_obj, SC_CFI_SAVE, (uint8_t)(19 + r), (uint32_t)(16 - save_off));
                save_off -= 8;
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

        uint32_t *bb_offs = calloc(fn->block_count, sizeof(uint32_t));
        A64Fixup *fixups = nullptr;
        size_t fix_count = 0, fix_cap = 0;
        if (bb_offs == nullptr) abort();

        for (uint32_t b = 0; b < fn->block_count; ++b) {
            out_obj->debug_pending = nullptr;
            bb_offs[b] = (uint32_t)out_obj->code_len;
            const ScLirBlock *bb = &fn->blocks[b];
            uint32_t branch_condition = 16; /* A condition code is in 0..15. */
            for (size_t i = 0; i < bb->inst_count; ++i) {
                const ScLirInst *ins = &bb->insts[i];
                if (ins->is_dead) continue;
                uint32_t ins_start = (uint32_t)out_obj->code_len;
                switch (ins->op) {
                    case LIR_CONST: {
                        if (ins->dst < fn->vreg_count && fn->ra.remat != nullptr && fn->ra.remat[ins->dst].active) break;
                        uint32_t rd = a64_register(fn, ins->dst, 9);
                        a64_mov_imm64(out_obj, rd, (uint64_t)ins->imm);
                        a64_store_vreg(out_obj, fn, ins->dst, rd);
                        break;
                    }
                    case LIR_ARG: {
                        /* M5a: incoming C-ABI location; stack args start at [x29 + 16] */
                        const ScLirAbiLoc *l = &ins->loc;
                        if (l->file == SC_ABI_GPR) {
                            a64_store_vreg(out_obj, fn, ins->dst, l->reg);
                        } else if (l->file == SC_ABI_FPR) {
                            uint32_t pc = (uint32_t)out_obj->code_len;
                            a64_fmov_from_fpr(out_obj, 9, l->reg, l->width);
                            sc_codeobj_debug_move(out_obj, pc, (uint32_t)out_obj->code_len, ins->dst,
                                                  (uint8_t)(64 + l->reg), true);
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
                    case LIR_COPY: {
                        uint32_t rd = a64_register(fn, ins->dst, 31);
                        if (rd != 31) {
                            a64_load_vreg(out_obj, fn, rd, ins->a);
                        } else {
                            uint32_t rs = a64_operand(out_obj, fn, ins->a, 9);
                            a64_store_vreg(out_obj, fn, ins->dst, rs);
                        }
                        break;
                    }
                    case LIR_EXTEND: {
                        uint32_t dst = a64_register(fn, ins->dst, 9);
                        uint32_t src = a64_operand(out_obj, fn, ins->a, 9);
                        uint32_t mask = (uint32_t)ins->size_bytes * 8 - 1;
                        uint32_t op = ins->is_unsigned ? 0xd3400000u : 0x93400000u;
                        a64_emit(out_obj, op | (mask << 10) | (src << 5) | dst);
                        a64_store_vreg(out_obj, fn, ins->dst, dst);
                        break;
                    }
                    case LIR_ALLOCA: {
                        uint32_t rd = a64_register(fn, ins->dst, 9);
                        a64_addr_fp(out_obj, rd, fn->ra.alloca_slot[ins->dst]);
                        a64_store_vreg(out_obj, fn, ins->dst, rd);
                        break;
                    }
                    case LIR_LOAD: case LIR_STORE:
                        a64_memory(out_obj, fn, ins);
                        break;
                    case LIR_VSPLAT: {
                        uint32_t src = a64_operand(out_obj, fn, ins->a, 9);
                        uint32_t op = ins->lane_bytes == 8 ? 0x4e080c00u : 0x4e040c00u;
                        for (uint8_t half = 0; half < fn->ra.simd_width[ins->dst]; ++half) {
                            a64_emit(out_obj, op | (src << 5) | a64_simd_reg(fn, ins->dst, half));
                        }
                        break;
                    }
                    case LIR_VLOAD: case LIR_VSTORE:
                        a64_neon_memory(out_obj, fn, ins);
                        break;
                    case LIR_VINSERT_LOW: {
                        uint32_t src = a64_operand(out_obj, fn, ins->b, 9);
                        uint32_t op = ins->lane_bytes == 8 ? 0x4e081c00u : 0x4e041c00u;
                        a64_emit(out_obj, op | (src << 5) | a64_simd_reg(fn, ins->dst, 0));
                        break;
                    }
                    case LIR_VBINARY:
                        a64_neon_binary(out_obj, fn, ins);
                        break;
                    case LIR_VPAIR_ACCUM: {
                        uint32_t dst = a64_simd_reg(fn, ins->dst, 0);
                        uint32_t src = a64_simd_reg(fn, ins->b, 0);
                        uint32_t op = ins->is_unsigned ? 0x6ea06800u : 0x4ea06800u;
                        a64_emit(out_obj, op | (src << 5) | dst); /* uadalp/sadalp */
                        break;
                    }
                    case LIR_VDOT_ACCUM: {
                        uint32_t dst = a64_simd_reg(fn, ins->dst, 0);
                        uint32_t a = a64_simd_reg(fn, ins->b, 0);
                        uint32_t b = a64_simd_reg(fn, ins->args[0], 0);
                        uint32_t op = ins->is_unsigned ? 0x2ea08000u : 0x0ea08000u;
                        a64_three_regs(out_obj, op, dst, a, b); /* umlal/smlal */
                        a64_three_regs(out_obj, op | 0x40000000u, dst + 1, a, b); /* umlal2/smlal2 */
                        break;
                    }
                    case LIR_VSUM:
                        a64_neon_sum(out_obj, fn, ins);
                        break;
                    case LIR_ADD: case LIR_SUB: case LIR_MUL:
                    case LIR_SDIV: case LIR_SREM: case LIR_UDIV: case LIR_UREM:
                    case LIR_AND: case LIR_OR: case LIR_XOR:
                    case LIR_SHL: case LIR_SAR: case LIR_SHR:
                        a64_binary(out_obj, fn, ins);
                        break;
                    case LIR_NEG: case LIR_NOT: {
                        uint32_t rn = a64_operand(out_obj, fn, ins->a, 9);
                        uint32_t rd = a64_register(fn, ins->dst, 9);
                        if (ins->op == LIR_NEG) {
                            a64_three_regs(out_obj, 0xcb000000u, rd, 31, rn); /* neg */
                        } else {
                            a64_emit(out_obj, 0xf100001fu | (rn << 5)); /* cmp Xn, #0 */
                            a64_emit(out_obj, 0x9a9f17e0u | rd); /* cset Xd, eq */
                        }
                        a64_store_vreg(out_obj, fn, ins->dst, rd);
                        break;
                    }
                    case LIR_CMP_EQ: case LIR_CMP_NE: case LIR_CMP_LT:
                    case LIR_CMP_LE: case LIR_CMP_GT: case LIR_CMP_GE:
                    case LIR_UCMP_LT: case LIR_UCMP_LE: case LIR_UCMP_GT: case LIR_UCMP_GE: {
                        uint32_t cond = a64_compare(out_obj, fn, ins);
                        if (ins->a64_flags_only) {
                            branch_condition = cond;
                            if (out_obj->debug_unmaterialized != nullptr)
                                sc_bitset_set(out_obj->debug_unmaterialized, ins->dst);
                        } else {
                            uint32_t rd = a64_register(fn, ins->dst, 9);
                            a64_emit(out_obj, 0x9a9f07e0u | ((cond ^ 1u) << 12) | rd); /* cset Xd, cond */
                            a64_store_vreg(out_obj, fn, ins->dst, rd);
                        }
                        break;
                    }
                    case LIR_FADD: case LIR_FSUB: case LIR_FMUL: case LIR_FDIV: {
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        bool single = ins->size_bytes == 4;
                        a64_emit(out_obj, single ? 0x1e270120u : 0x9e670120u); /* fmov s0, w9 / d0, x9 */
                        a64_emit(out_obj, single ? 0x1e270141u : 0x9e670141u); /* fmov s1, w10 / d1, x10 */
                        uint32_t op = ins->op == LIR_FADD ? 0x1e212800u : ins->op == LIR_FSUB ? 0x1e213800u :
                                      ins->op == LIR_FMUL ? 0x1e210800u : 0x1e211800u;
                        a64_emit(out_obj, single ? op : op | 0x00400000u);
                        a64_emit(out_obj, single ? 0x1e260009u : 0x9e660009u); /* fmov w9, s0 / x9, d0 */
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
                        a64_emit(out_obj, ins->is_unsigned ? 0x9A8A3129U : 0x9A8AB129U); /* csel lo/lt */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_MAX_I64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0xEB0A013FU); /* cmp x9, x10 */
                        a64_emit(out_obj, ins->is_unsigned ? 0x9A8A8129U : 0x9A8AC129U); /* csel hi/gt */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_ABS_I64:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0xF100013FU); /* cmp x9, #0 */
                        a64_emit(out_obj, 0xDA89A529U); /* csneg x9, x9, x9, ge (cneg lt) */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_VPCM_DECODE:
                        a64_pcm_decode(out_obj, fn, ins);
                        break;
                    case LIR_VPCM_STEREO:
                        a64_pcm_stereo(out_obj, fn, ins);
                        break;
                    case LIR_VPCM_INTERLEAVE:
                        a64_pcm_interleave(out_obj, fn, ins);
                        break;
                    case LIR_VBYTE_WIDEN:
                        a64_byte_widen(out_obj, fn, ins);
                        break;
                    case LIR_VPCM_PACK: case LIR_VBYTE_PACK:
                        a64_pcm_pack(out_obj, fn, ins);
                        break;
                    case LIR_VF32_OUTSIDE_I32:
                        a64_f32_outside_i32(out_obj, fn, ins);
                        break;
                    case LIR_VF32_INDEX_LOAD: {
                        uint32_t base = a64_operand(out_obj, fn, ins->a, 9);
                        uint32_t iv = a64_operand(out_obj, fn, ins->b, 11);
                        a64_three_regs(out_obj, 0x8b000800u, 10, base, iv);
                        a64_mem_offset(out_obj, 0x3dc00000u, a64_simd_reg(fn, ins->dst, 0), 10, 16, 0);
                        break;
                    }
                    case LIR_VTRUNC_BYTE:
                        a64_trunc_byte(out_obj, fn, ins);
                        break;
                    case LIR_VPIXEL_STORE:
                        a64_pixel_store(out_obj, fn, ins);
                        break;
                    case LIR_VBYTE_WEIGHTED:
                        a64_byte_weighted(out_obj, fn, ins);
                        break;
                    case LIR_VBYTE_SUM_ACC: case LIR_VBYTE_EXTREME:
                        a64_byte_accumulate(out_obj, fn, ins);
                        break;
                    case LIR_VBYTE_EXTREME_FINISH:
                        a64_byte_finish(out_obj, fn, ins);
                        break;
                    case LIR_VPEAK_ACCUM:
                        a64_pcm_peak(out_obj, fn, ins);
                        break;
                    case LIR_VPEAK_MAX: {
                        uint32_t acc = a64_simd_reg(fn, ins->a, 0);
                        uint32_t dst = a64_register(fn, ins->dst, 9);
                        a64_emit(out_obj, 0x6eb0aa00u | (acc << 5)); /* umaxv s0, Vacc.4s */
                        a64_emit(out_obj, 0x1e260000u | dst); /* fmov Wd, s0 */
                        a64_store_vreg(out_obj, fn, ins->dst, dst);
                        break;
                    }
                    case LIR_FMIN_SELECT: case LIR_FMAX_SELECT:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_load_vreg(out_obj, fn, 10, ins->b);
                        a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                        a64_emit(out_obj, 0x9E670141U); /* fmov d1, x10 */
                        a64_emit(out_obj, 0x1E612000U); /* fcmp d0, d1 */
                        /* MI and GT both exclude unordered input and ties. */
                        a64_emit(out_obj, ins->op == LIR_FMIN_SELECT ? 0x1E614C00U : 0x1E61CC00U);
                        a64_emit(out_obj, 0x9E660009U); /* fmov x9, d0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_FABS_IF_NEG:
                        a64_load_vreg(out_obj, fn, 9, ins->a);
                        a64_emit(out_obj, 0x9E670120U); /* fmov d0, x9 */
                        a64_emit(out_obj, 0x1E614001U); /* fneg d1, d0 */
                        a64_emit(out_obj, 0x1E602008U); /* fcmp d0, #0.0 */
                        a64_emit(out_obj, 0x1E604C20U); /* fcsel d0, d1, d0, mi */
                        a64_emit(out_obj, 0x9E660009U); /* fmov x9, d0 */
                        a64_store_vreg(out_obj, fn, ins->dst, 9);
                        break;
                    case LIR_TRAP:
                        a64_emit(out_obj, 0xD4200000U); /* brk #0 */
                        break;
                    default:
                        break;
                }
                sc_codeobj_add_location(out_obj, intern->arena, ins_start, ins->location, ins->debug_live);
            }

            uint32_t term_start = (uint32_t)out_obj->code_len;
            if (bb->term.kind == LIR_TERM_JMP || bb->term.kind == LIR_TERM_JNZ) {
                if (fix_count + 2 >= fix_cap) {
                    fix_cap = fix_cap == 0 ? 16 : fix_cap * 2;
                    A64Fixup *grown = realloc(fixups, fix_cap * sizeof(A64Fixup));
                    if (grown == nullptr) abort();
                    fixups = grown;
                }
                uint32_t jump = bb->term.target;
                if (bb->term.kind == LIR_TERM_JNZ) {
                    uint32_t opcode;
                    if (branch_condition < 16) {
                        opcode = 0x54000000u | branch_condition; /* b.cond */
                    } else {
                        uint32_t reg = a64_operand(out_obj, fn, bb->term.cond, 9);
                        opcode = 0xb5000000u | reg; /* cbnz */
                    }
                    fixups[fix_count++] = (A64Fixup){
                        .off = (uint32_t)out_obj->code_len, .target_bb = jump,
                        .conditional = true, .opcode = opcode,
                    };
                    a64_emit(out_obj, opcode);
                    jump = bb->term.false_target;
                }
                if (jump != b + 1) {
                    fixups[fix_count++] = (A64Fixup){
                        .off = (uint32_t)out_obj->code_len, .target_bb = jump,
                        .opcode = 0x14000000u,
                    };
                    a64_emit(out_obj, 0x14000000u); /* b */
                }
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
                sc_cfi_rule(out_obj, SC_CFI_REMEMBER, 0, 0);
                int32_t rest_off = -8;
                for (int r = 0; r < SC_A64_CALLEE_REGS; ++r) {
                    if (fn->ra.used_callee_regs & (1U << r)) {
                        a64_load_slot(out_obj, (uint32_t)(19 + r), rest_off);
                        sc_cfi_rule(out_obj, SC_CFI_RESTORE, (uint8_t)(19 + r), 0);
                        rest_off -= 8;
                    }
                }
                a64_emit(out_obj, 0x910003BFU); /* mov sp, x29 */
                sc_cfi_rule(out_obj, SC_CFI_CFA, 31, 16);
                a64_emit(out_obj, 0xA8C17BFDU); /* ldp x29, x30, [sp], #16 */
                sc_cfi_rule(out_obj, SC_CFI_CFA, 31, 0);
                sc_cfi_rule(out_obj, SC_CFI_RESTORE, 29, 0);
                sc_cfi_rule(out_obj, SC_CFI_RESTORE, 30, 0);
                a64_emit(out_obj, 0xD65F03C0U); /* ret */
                sc_cfi_rule(out_obj, SC_CFI_RESTORE_STATE, 0, 0);
            }
            sc_codeobj_add_location(out_obj, intern->arena, term_start, bb->term.location, bb->term.debug_live);
        }

        for (size_t k = 0; k < fix_count; ++k) {
            int32_t delta = ((int32_t)bb_offs[fixups[k].target_bb] - (int32_t)fixups[k].off) / 4;
            if (fixups[k].conditional) {
                uint32_t imm19 = ((uint32_t)delta & 0x7FFFFU) << 5;
                a64_patch_u32(out_obj, fixups[k].off, fixups[k].opcode | imm19);
            } else {
                uint32_t imm26 = (uint32_t)delta & 0x3FFFFFFU;
                a64_patch_u32(out_obj, fixups[k].off, fixups[k].opcode | imm26);
            }
        }
        free(fixups);
        free(bb_offs);

        sc_cfi_end(out_obj);
        sc_codeobj_add_func(out_obj, fn->name, fn_start, (uint32_t)out_obj->code_len, fn->ra.frame_size);
        out_obj->funcs[out_obj->func_count - 1].source = fn->span;
        out_obj->funcs[out_obj->func_count - 1].debug_unmaterialized = out_obj->debug_unmaterialized;
    }

    /* BL and ADR function relocations are patched by sc_codeobj_resolve_calls()
     * after any --link-obj objects are merged (M5a). */
    return !out_obj->bad_vreg; /* M5d: refuse to emit code with a missing operand */
}

/* ---------------------------------------------------------------------------
 * Register convention supplied to the allocator.
 * GPR bank: x19-x28 callee-saved, then x12-x15 caller-saved, which are
 * disjoint from this encoder's scratch and ABI argument registers.
 * ------------------------------------------------------------------------- */
void sc_a64_reg_convention(const ScTargetInfo *target, ScLirRegConvention *out) {
    (void)target;
    *out = (ScLirRegConvention){
        .callee_regs = SC_A64_CALLEE_REGS,
        .caller_regs = SC_A64_CALLER_REGS,
        .leaf_safe = nullptr,
        .call_setup_clobbers_inputs = nullptr,
        .calls_clobber_caller_regs = true,
        .caller_regs_first = true,
        .fixed_arg_captures = false,
        .pending_arg_bit = nullptr,
        .remat_min = -65536,
        .remat_max = 65535,
        .remat_mutable_defs = false,
        /* v0-v15 are encoder scratch and argument registers. */
        .simd_first = 16,
        .simd_limit = 32,
    };
}
