/* The packed byte operations use the low XMM lanes after conversion. Use
 * VEX.128 in an AVX2 function to avoid transitions with live upper lanes. */
static void x64_byte_binary(ScCodeObj *o, bool avx, uint8_t op, uint8_t d, uint8_t a, uint8_t b) {
    if (avx) x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, op, d, a, b);
    else {
        x64_sse2_copy(o, d, a);
        x64_sse2_rr(o, op, d, b);
    }
}

static void x64_byte_copy(ScCodeObj *o, bool avx, uint8_t dst, uint8_t src) {
    if (dst == src) return;
    if (avx) x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, 0x6f, dst, 0, src);
    else x64_sse2_copy(o, dst, src);
}

static void x64_byte_shift(ScCodeObj *o, bool avx, uint8_t op, uint8_t group, uint8_t reg, uint8_t count) {
    if (avx) {
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, op, group, reg, reg);
        sc_codeobj_emit_u8(o, count);
    } else x64_sse2_shift(o, op, group, reg, count);
}

static void x64_f32_outside_i32(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx) {
    uint8_t limit = x64_simd_reg(fn, ins->a, 0), mask = x64_simd_reg(fn, ins->b, 0);
    uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
    for (size_t i = 0; i < ins->arg_count; ++i) {
        uint8_t tmp = i == 0 ? 0 : 1;
        uint8_t src = x64_simd_reg(fn, ins->args[i], 0);
        if (avx) {
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_256 | X64_VEX_66, 0xdb, tmp, src, mask); /* vpand */
            x64_vex_rr(o, X64_VEX_0F, X64_VEX_256 | X64_VEX_66, 0x66, tmp, tmp, limit); /* vpcmpgtd */
            if (i != 0) x64_vex_rr(o, X64_VEX_0F, X64_VEX_256 | X64_VEX_66, 0xeb, 0, 0, 1);
        } else {
            x64_sse2_copy(o, tmp, src);
            x64_sse2_rr(o, 0xdb, tmp, mask);
            x64_sse2_rr(o, 0x66, tmp, limit);
            if (i != 0) x64_sse2_rr(o, 0xeb, 0, 1);
        }
    }
    if (avx) x64_vex_rr(o, X64_VEX_0F, X64_VEX_256, 0x50, dst, 0, 0);
    else x64_simd_rr(o, 0, 0x50, dst, 0);
    x64_store_vreg(o, fn, ins->dst, dst);
}

static void x64_trunc_byte(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx) {
    uint8_t dst = x64_simd_reg(fn, ins->dst, 0), src = x64_simd_reg(fn, ins->a, 0);
    uint8_t zero = x64_simd_reg(fn, ins->b, 0);
    if (avx) {
        uint8_t packed = X64_VEX_66 | X64_VEX_256;
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_F3 | X64_VEX_256, 0x5b, dst, 0, src);
        x64_vex_rr(o, X64_VEX_0F, packed, 0x6b, dst, dst, dst);
        x64_vex_rr(o, X64_VEX_0F3A, packed | X64_VEX_W, 0x00, dst, 0, dst);
        sc_codeobj_emit_u8(o, 0xd8); /* All eight words now occupy the low 128 bits. */
        x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, 0x67, dst, dst, zero);
    } else {
        x64_simd_rr(o, 0xf3, 0x5b, dst, src);
        x64_sse2_rr(o, 0x6b, dst, zero);
        x64_sse2_rr(o, 0x67, dst, zero);
    }
}

static void x64_pixel_write(ScCodeObj *o, bool avx, bool quadword, uint8_t v,
                             uint8_t base, uint8_t index, uint8_t scale, int32_t offset) {
    uint8_t op = quadword ? 0xd6 : 0x7e; /* movq / movd from XMM to memory */
    if (avx) x64_vex_mem(o, X64_VEX_0F, X64_VEX_66, op, v, base, index, scale, offset);
    else {
        sc_codeobj_emit_u8(o, 0x66);
        x64_mem(o, false, true, op, v, base, index, scale, offset);
    }
}

static void x64_rgb_pixels(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx,
                           uint8_t base, uint8_t pixel) {
    uint8_t r = x64_simd_reg(fn, ins->args[0], 0), g = x64_simd_reg(fn, ins->args[1], 0);
    uint8_t b = x64_simd_reg(fn, ins->args[2], 0);
    uint8_t mask = x64_simd_reg(fn, ins->args[3], 0);
    x64_mem(o, true, false, 0x8d, X64_RCX, pixel, pixel, 1, 0); /* 3 * pixel */
    if (avx) {
        for (uint8_t half = 0; half < 2; ++half) {
            x64_byte_binary(o, avx, 0x60, 0, r, g); /* RG byte pairs */
            x64_byte_binary(o, avx, 0x60, 1, b, b);
            x64_byte_binary(o, avx, half == 0 ? 0x61 : 0x69, 0, 0, 1); /* RGB padded dwords */
            x64_vex_rr(o, X64_VEX_0F38, X64_VEX_66, 0x00, 0, 0, mask);
            x64_pixel_write(o, avx, true, 0, base, X64_RCX, 0, (int32_t)(12 * half));
            x64_byte_shift(o, avx, 0x73, 3, 0, 8);
            x64_pixel_write(o, avx, false, 0, base, X64_RCX, 0, (int32_t)(12 * half + 8));
        }
    } else {
        uint8_t odd = x64_simd_reg(fn, ins->args[4], 0);
        x64_byte_binary(o, false, 0x60, 0, r, g);
        x64_byte_binary(o, false, 0x60, 1, b, b);
        x64_sse2_rr(o, 0x61, 0, 1);
        /* Within each qword join dword 0's low three bytes to dword 1's.
         * The two RGB pairs then occupy bytes 0..5 and 8..13. */
        x64_sse2_copy(o, 1, 0);
        x64_sse2_shift(o, 0x73, 2, 1, 8);
        x64_sse2_rr(o, 0xdb, 0, mask);
        x64_sse2_rr(o, 0xdb, 1, odd);
        x64_sse2_rr(o, 0xeb, 0, 1);
        x64_sse2_copy(o, 1, 0);
        x64_sse2_shift(o, 0x73, 3, 1, 8);
        x64_sse2_shift(o, 0x73, 7, 1, 6);
        x64_simd_rr(o, 0xf3, 0x7e, 0, 0); /* movq clears the high qword */
        x64_sse2_rr(o, 0xeb, 0, 1);
        x64_pixel_write(o, false, true, 0, base, X64_RCX, 0, 0);
        x64_sse2_shift(o, 0x73, 3, 0, 8);
        x64_pixel_write(o, false, false, 0, base, X64_RCX, 0, 8);
    }
}

static void x64_pixel_store(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx) {
    uint8_t base = x64_operand(o, fn, ins->a, X64_RAX);
    uint8_t pixel = x64_operand(o, fn, ins->b, X64_RDX);
    if (ins->imm == 1) {
        x64_pixel_write(o, avx, avx, x64_simd_reg(fn, ins->args[0], 0), base, pixel, 0, 0);
    } else if (ins->imm == 3) x64_rgb_pixels(o, fn, ins, avx, base, pixel);
    else {
        uint8_t b = x64_simd_reg(fn, ins->args[0], 0), g = x64_simd_reg(fn, ins->args[1], 0);
        uint8_t r = x64_simd_reg(fn, ins->args[2], 0);
        uint8_t other = x64_operand(o, fn, ins->args[3], X64_RCX);
        x64_byte_binary(o, avx, 0x60, 0, b, g);
        if (avx) {
            x64_vex_mem(o, X64_VEX_0F, X64_VEX_F3, 0x7f, 0, base, pixel, 1, 0);
            x64_byte_binary(o, avx, 0x74, 0, 0, 0); /* pcmpeqb: opaque alpha bytes */
            x64_byte_binary(o, avx, 0x60, 1, r, 0);
            x64_vex_mem(o, X64_VEX_0F, X64_VEX_F3, 0x7f, 1, other, pixel, 1, 0);
        } else {
            x64_pixel_write(o, false, true, 0, base, pixel, 1, 0);
            x64_sse2_rr(o, 0x74, 0, 0);
            x64_byte_binary(o, false, 0x60, 1, r, 0);
            x64_pixel_write(o, false, true, 1, other, pixel, 1, 0);
        }
    }
}

static void x64_byte_weighted(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx) {
    uint8_t zero = x64_simd_reg(fn, ins->b, 0);
    for (unsigned i = 0; i < 3; ++i) {
        uint8_t tmp = i == 0 ? 0 : 1;
        uint8_t pixels = x64_simd_reg(fn, ins->args[i], 0);
        uint8_t weight = x64_simd_reg(fn, ins->args[i + 3], 0);
        x64_byte_binary(o, avx, 0x60, tmp, pixels, zero);
        x64_byte_binary(o, avx, 0xd5, tmp, tmp, weight); /* pmullw */
        if (i != 0) x64_byte_binary(o, avx, 0xfd, 0, 0, 1); /* paddw */
    }
    x64_byte_binary(o, avx, 0xfd, 0, 0, x64_simd_reg(fn, ins->a, 0));
    x64_byte_shift(o, avx, 0x71, 2, 0, 8); /* psrlw */
    x64_byte_binary(o, avx, 0x67, x64_simd_reg(fn, ins->dst, 0), 0, zero);
}

static void x64_byte_accumulate(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx) {
    uint8_t acc = x64_simd_reg(fn, ins->a, 0), bytes = x64_simd_reg(fn, ins->b, 0);
    bool wide = ins->vector_lanes == 32;
    bool sum = ins->op == LIR_VBYTE_SUM_ACC;
    uint8_t op = sum ? 0xd4 : ins->imm == LIR_MIN_I64 ? 0xda : 0xde; /* paddq, pminub, pmaxub */
    if (sum) {
        uint8_t zero = x64_simd_reg(fn, ins->args[0], 0);
        if (wide) x64_vex_rr(o, X64_VEX_0F, X64_VEX_256 | X64_VEX_66, 0xf6, 0, bytes, zero);
        else x64_byte_binary(o, avx, 0xf6, 0, bytes, zero); /* psadbw */
        bytes = 0;
    }
    if (wide) x64_vex_rr(o, X64_VEX_0F, X64_VEX_256 | X64_VEX_66, op, acc, acc, bytes);
    else x64_byte_binary(o, avx, op, acc, acc, bytes);
}

static void x64_byte_finish(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins, bool avx) {
    uint8_t acc = x64_simd_reg(fn, ins->a, 0);
    uint8_t dst = x64_phys(fn, ins->dst, X64_RAX);
    uint8_t op = ins->imm == LIR_MIN_I64 ? 0xda : 0xde;
    if (ins->vector_lanes == 32) {
        x64_vex_rr(o, X64_VEX_0F3A, X64_VEX_256 | X64_VEX_66, 0x39, acc, 0, 1);
        sc_codeobj_emit_u8(o, 1); /* vextracti128 */
        x64_byte_binary(o, avx, op, 0, acc, 1);
    } else x64_byte_copy(o, avx, 0, acc);
    for (uint8_t offset = 8; offset != 0; offset /= 2) {
        x64_byte_copy(o, avx, 1, 0);
        x64_byte_shift(o, avx, 0x73, 3, 1, offset);
        x64_byte_binary(o, avx, op, 0, 0, 1);
    }
    if (avx) x64_vex_rr(o, X64_VEX_0F, X64_VEX_66, 0x7e, 0, 0, dst);
    else x64_mov_gpr_xmm(o, dst, 0, 4);
    x64_alu_imm(o, 4, dst, 255);
    x64_store_vreg(o, fn, ins->dst, dst);
}
