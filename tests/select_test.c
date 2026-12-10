/* Instruction selection (src/backend/select.h), checked on hand-built LIR without encoding. */
#include <stdio.h>

#include "backend/select.h"

static unsigned failures;

static void expect(bool ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", what);
        ++failures;
    }
}

static ScLirInst inst(ScLirOp op, uint32_t dst, uint32_t a, uint32_t b) {
    return (ScLirInst){ .op = op, .dst = dst, .dst2 = SC_VREG_NONE, .a = a, .b = b };
}

static ScLirInst constant(uint32_t dst, int64_t value) {
    ScLirInst ins = inst(LIR_CONST, dst, SC_VREG_NONE, SC_VREG_NONE);
    ins.imm = value;
    return ins;
}

static ScLirInst load(uint32_t dst, uint32_t address) {
    ScLirInst ins = inst(LIR_LOAD, dst, address, SC_VREG_NONE);
    ins.size_bytes = 8;
    return ins;
}

/* Block 0 branches on its last comparison to block 1, which returns ret. */
static ScLirFunc branch_then_return(ScLirBlock blocks[2], ScLirInst *body, size_t count, uint32_t cond,
                                    ScLirInst *tail, uint32_t ret, uint32_t vregs) {
    const uint32_t none = SC_VREG_NONE;
    blocks[0] = (ScLirBlock){ .id = 0, .insts = body, .inst_count = count,
                              .term = { .kind = LIR_TERM_JNZ, .cond = cond, .target = 1, .false_target = 1,
                                        .ret_val = none, .ret_val2 = none } };
    blocks[1] = (ScLirBlock){ .id = 1, .insts = tail, .inst_count = 0,
                              .term = { .kind = LIR_TERM_RET, .cond = none, .ret_val = ret, .ret_val2 = none } };
    return (ScLirFunc){ .vreg_count = vregs, .blocks = blocks, .block_count = 2 };
}

static void check_x86_64(void) {
    /* load(4096 + (7 << 2)); 7 * 5 + 12; compare and branch. Fusion needs adjacent instructions. */
    ScLirInst body[] = {
        constant(0, 2), constant(1, 7), constant(3, 4096), inst(LIR_SHL, 2, 1, 0),
        inst(LIR_ADD, 4, 3, 2), load(5, 4), constant(6, 5), constant(8, 12), inst(LIR_MUL, 7, 1, 6),
        inst(LIR_ADD, 9, 7, 8), inst(LIR_CMP_LT, 10, 5, 1),
    };
    ScLirBlock blocks[2];
    ScLirFunc fn = branch_then_return(blocks, body, sizeof body / sizeof body[0], 10, nullptr, 9, 11);
    sc_x64_select(&fn);
    expect(body[3].sel.form == SC_X64_INDEX_MEMORY, "x86-64: shl; add; load fuses into one scaled load");
    expect(body[8].sel.form == SC_X64_MULTIPLY_ADD, "x86-64: mul by 5 then add of 12 fuses into one lea");
    expect(body[10].sel.flags_only, "x86-64: a comparison only the branch reads stays in the flags");
    expect(body[4].sel.form == SC_X64_DEFAULT && body[5].sel.form == SC_X64_DEFAULT,
           "x86-64: the fused add and load keep the default form");
    for (size_t i = 0; i < sizeof body / sizeof body[0]; ++i) {
        expect(!body[i].sel.reads_index && !body[i].is_dead, "x86-64: selection leaves operands and liveness alone");
    }
    expect(body[3].a == 1 && body[3].b == 0, "x86-64: the shl keeps its operands");

    /* The same multiply by 4 is a shift, not a lea. */
    body[6].imm = 4;
    body[8].sel = (typeof(body[8].sel)){};
    sc_x64_select(&fn);
    expect(body[8].sel.form == SC_X64_DEFAULT, "x86-64: mul by 4 does not fuse");
}

static void check_aarch64(void) {
    /* load(base() + (7 << 3)) < 3, then return the load. A constant base would take the add-immediate form. */
    ScLirInst body[] = {
        inst(LIR_CALL, 0, SC_VREG_NONE, SC_VREG_NONE), constant(1, 3), constant(2, 7), inst(LIR_SHL, 3, 2, 1),
        inst(LIR_ADD, 4, 0, 3), load(5, 4), inst(LIR_CMP_LT, 6, 5, 1),
    };
    ScLirBlock blocks[2];
    ScLirFunc fn = branch_then_return(blocks, body, sizeof body / sizeof body[0], 6, nullptr, 5, 7);
    sc_a64_select(&fn);
    const ScLirInst *access = &body[5];
    expect(access->sel.form == SC_A64_INDEXED && access->sel.reads_index, "AArch64: the load is indexed");
    expect(access->a == 0 && access->sel.index == 2 && access->imm == 3, "AArch64: base from the call, index 7, shift 3");
    expect(sc_lir_use_count(access) == 3 && sc_lir_use(access, 2) == 2,
           "AArch64: the operand iterator reports the index as a use");
    expect(body[3].is_dead && body[4].is_dead, "AArch64: the folded shift and add are dead");
    expect(body[6].sel.form == SC_A64_IMMEDIATE && body[6].imm == 3 && body[6].b == SC_VREG_NONE,
           "AArch64: the comparison takes 3 as an immediate");
    expect(body[1].is_dead, "AArch64: the constant 3 has no uses left");
    expect(body[6].sel.flags_only, "AArch64: the comparison only the branch reads stays in the flags");
}

int main(void) {
    check_x86_64();
    check_aarch64();
    if (failures != 0) return 1;
    puts("PASS instruction selection on x86-64 and AArch64");
    return 0;
}
