static void a64_f32_outside_i32(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t limit = a64_simd_reg(fn, ins->a, 0), mask = a64_simd_reg(fn, ins->b, 0);
    for (size_t i = 0; i < ins->arg_count; ++i) {
        uint32_t tmp = i == 0 ? 0 : 1;
        uint32_t src = a64_simd_reg(fn, ins->args[i], 0);
        a64_three_regs(o, 0x4e201c00u, tmp, src, mask); /* and: floating absolute-value bits */
        a64_three_regs(o, 0x6ea03400u, tmp, tmp, limit); /* cmhi */
        if (i != 0) a64_three_regs(o, 0x4ea01c00u, 0, 0, 1); /* orr */
    }
    uint32_t dst = a64_register(fn, ins->dst, 9);
    a64_emit(o, 0x6eb0a800u); /* umaxv s0, v0.4s */
    a64_emit(o, 0x1e260000u | dst); /* fmov Wd, s0 */
    a64_store_vreg(o, fn, ins->dst, dst);
}

static void a64_trunc_byte(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t dst = a64_simd_reg(fn, ins->dst, 0), src = a64_simd_reg(fn, ins->a, 0);
    a64_emit(o, 0x4ea1b800u | (src << 5)); /* fcvtzs v0.4s, Vsrc.4s */
    a64_emit(o, 0x0e614800u); /* sqxtn v0.4h, v0.4s */
    a64_emit(o, 0x2e212800u | dst); /* sqxtun Vdst.8b, v0.8h */
}

static void a64_pixel_store(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t dst = a64_operand(o, fn, ins->a, 9);
    uint32_t iv = a64_operand(o, fn, ins->b, 11);
    if (ins->imm == 1) {
        a64_three_regs(o, 0x8b000000u, 10, dst, iv);
        a64_mem_offset(o, 0xbd000000u, a64_simd_reg(fn, ins->args[0], 0), 10, 4, 0);
    } else if (ins->imm == 3) {
        a64_three_regs(o, 0x8b000400u, 10, iv, iv);
        a64_three_regs(o, 0x8b000000u, 10, dst, 10);
        for (uint32_t i = 0; i < 3; ++i) {
            uint32_t src = a64_simd_reg(fn, ins->args[i], 0);
            a64_three_regs(o, 0x0ea01c00u, i, src, src); /* mov Vi.8b, Vsrc.8b */
        }
        a64_emit(o, 0x0d9f2140u); /* st3 byte lane 0, post-increment */
        a64_emit(o, 0x0d9f2540u);
        a64_emit(o, 0x0d9f2940u);
        a64_emit(o, 0x0d002d40u); /* st3 byte lane 3 */
    } else {
        uint32_t b = a64_simd_reg(fn, ins->args[0], 0), g = a64_simd_reg(fn, ins->args[1], 0);
        uint32_t r = a64_simd_reg(fn, ins->args[2], 0);
        a64_three_regs(o, 0x8b000400u, 10, dst, iv);
        a64_three_regs(o, 0x0e003800u, 0, b, g); /* zip1 v0.8b */
        a64_mem_offset(o, 0xfd000000u, 0, 10, 8, 0);
        uint32_t other = a64_operand(o, fn, ins->args[3], 9);
        a64_three_regs(o, 0x8b000400u, 10, other, iv);
        a64_emit(o, 0x0f07e7e1u); /* movi v1.8b, #255 */
        a64_three_regs(o, 0x0e003800u, 0, r, 1);
        a64_mem_offset(o, 0xfd000000u, 0, 10, 8, 0);
    }
}

static void a64_byte_weighted(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t bias = a64_simd_reg(fn, ins->a, 0), dst = a64_simd_reg(fn, ins->dst, 0);
    for (uint32_t i = 0; i < 3; ++i) {
        uint32_t tmp = i == 0 ? 0 : 1;
        uint32_t source = a64_simd_reg(fn, ins->args[i], 0);
        uint32_t weight = a64_simd_reg(fn, ins->args[i + 3], 0);
        a64_emit(o, 0x2f08a400u | (source << 5) | tmp); /* uxtl .8h */
        if (i == 0) a64_three_regs(o, 0x4e609c00u, 0, 0, weight); /* mul .8h */
        else a64_three_regs(o, 0x4e609400u, 0, 1, weight); /* mla .8h */
    }
    a64_three_regs(o, 0x4e608400u, 0, 0, bias);
    a64_emit(o, 0x0f088400u | dst); /* shrn Vdst.8b, v0.8h, #8 */
}

static void a64_byte_accumulate(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t acc = a64_simd_reg(fn, ins->a, 0), bytes = a64_simd_reg(fn, ins->b, 0);
    if (ins->op == LIR_VBYTE_SUM_ACC) {
        a64_emit(o, 0x6e202800u | (bytes << 5)); /* uaddlp v0.8h, Vbytes.16b */
        a64_emit(o, 0x6e602800u); /* uaddlp v0.4s, v0.8h */
        a64_emit(o, 0x6ea06800u | acc); /* uadalp Vacc.2d, v0.4s */
    } else {
        uint32_t op = ins->imm == LIR_MIN_I64 ? 0x6e206c00u : 0x6e206400u;
        a64_three_regs(o, op, acc, acc, bytes);
    }
}

static void a64_byte_finish(ScCodeObj *o, const ScLirFunc *fn, const ScLirInst *ins) {
    uint32_t acc = a64_simd_reg(fn, ins->a, 0), dst = a64_register(fn, ins->dst, 9);
    a64_emit(o, (ins->imm == LIR_MIN_I64 ? 0x6e31a800u : 0x6e30a800u) | (acc << 5));
    a64_emit(o, 0x0e013c00u | dst); /* umov Wd, v0.b[0] */
    a64_store_vreg(o, fn, ins->dst, dst);
}
