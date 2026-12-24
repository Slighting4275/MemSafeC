#include "backend/lir.h"

/*
 * Op descriptions: one row per ScLirOp. Every pass that needs to know what an
 * op reads, writes, or may do asks here instead of keeping its own op list.
 * Per-target encoding stays in the encoders.
 */

typedef struct ScLirOpRow {
    const char *name;
    uint16_t facts;
} ScLirOpRow;

static const ScLirOpRow sc_lir_op_rows[SC_LIR_OP_COUNT] = {
    [LIR_NOP] = { "NOP", SC_OP_NO_DST | SC_OP_NO_A },
    [LIR_CONST] = { "CONST", SC_OP_NO_A | SC_OP_SPECULATE },
    [LIR_ARG] = { "ARG", SC_OP_NO_A | SC_OP_EFFECT },
    [LIR_COPY] = { "COPY", SC_OP_SPECULATE },
    [LIR_EXTEND] = { "EXTEND", SC_OP_SPECULATE },
    [LIR_ADD] = { "ADD", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_SUB] = { "SUB", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_MUL] = { "MUL", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_SDIV] = { "SDIV", SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_SREM] = { "SREM", SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_UDIV] = { "UDIV", SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_UREM] = { "UREM", SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_SHL] = { "SHL", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_SAR] = { "SAR", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_SHR] = { "SHR", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_AND] = { "AND", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_OR] = { "OR", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_XOR] = { "XOR", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_NEG] = { "NEG", SC_OP_SPECULATE },
    [LIR_NOT] = { "NOT", SC_OP_SPECULATE },
    [LIR_CMP_EQ] = { "CMP_EQ", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_CMP_NE] = { "CMP_NE", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_CMP_LT] = { "CMP_LT", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_CMP_LE] = { "CMP_LE", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_CMP_GT] = { "CMP_GT", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_CMP_GE] = { "CMP_GE", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_UCMP_LT] = { "UCMP_LT", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_UCMP_LE] = { "UCMP_LE", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_UCMP_GT] = { "UCMP_GT", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_UCMP_GE] = { "UCMP_GE", SC_OP_READS_B | SC_OP_SPECULATE | SC_OP_INT_COMPARE },
    [LIR_FADD] = { "FADD", SC_OP_READS_B },
    [LIR_FSUB] = { "FSUB", SC_OP_READS_B },
    [LIR_FMUL] = { "FMUL", SC_OP_READS_B },
    [LIR_FDIV] = { "FDIV", SC_OP_READS_B },
    [LIR_FNEG] = { "FNEG", 0 },
    [LIR_FSQRT] = { "FSQRT", 0 },
    [LIR_FABS] = { "FABS", 0 },
    [LIR_FCMP_EQ] = { "FCMP_EQ", SC_OP_READS_B },
    [LIR_FCMP_NE] = { "FCMP_NE", SC_OP_READS_B },
    [LIR_FCMP_LT] = { "FCMP_LT", SC_OP_READS_B },
    [LIR_FCMP_LE] = { "FCMP_LE", SC_OP_READS_B },
    [LIR_FCMP_GT] = { "FCMP_GT", SC_OP_READS_B },
    [LIR_FCMP_GE] = { "FCMP_GE", SC_OP_READS_B },
    [LIR_I2F] = { "I2F", 0 },
    [LIR_F2I] = { "F2I", 0 },
    [LIR_ALLOCA] = { "ALLOCA", SC_OP_NO_A | SC_OP_EFFECT },
    [LIR_LOAD] = { "LOAD", SC_OP_EFFECT },
    [LIR_STORE] = { "STORE", SC_OP_NO_DST | SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_CALL] = { "CALL", SC_OP_NO_A | SC_OP_DST2 | SC_OP_EFFECT | SC_OP_CALL },
    [LIR_CALL_INDIRECT] = { "CALL_INDIRECT", SC_OP_DST2 | SC_OP_EFFECT | SC_OP_CALL },
    [LIR_FUNC_ADDR] = { "FUNC_ADDR", SC_OP_NO_A | SC_OP_SPECULATE },
    [LIR_STR_ADDR] = { "STR_ADDR", SC_OP_NO_A | SC_OP_SPECULATE },
    [LIR_DATA_ADDR] = { "DATA_ADDR", SC_OP_NO_A | SC_OP_SPECULATE },
    [LIR_SYSCALL_WRITE] = { "SYSCALL_WRITE", SC_OP_READS_B | SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_READ] = { "SYSCALL_READ", SC_OP_READS_B | SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_MMAP] = { "SYSCALL_MMAP", SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_MUNMAP] = { "SYSCALL_MUNMAP", SC_OP_READS_B | SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_EXIT] = { "SYSCALL_EXIT", SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_CLOCK_NS] = { "SYSCALL_CLOCK_NS", SC_OP_NO_A | SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_OPENAT] = { "SYSCALL_OPENAT", SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_READ_FD] = { "SYSCALL_READ_FD", SC_OP_READS_B | SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_WRITE_FD] = { "SYSCALL_WRITE_FD", SC_OP_READS_B | SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_CLOSE] = { "SYSCALL_CLOSE", SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_GETPID] = { "SYSCALL_GETPID", SC_OP_NO_A | SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_GETRANDOM] = { "SYSCALL_GETRANDOM", SC_OP_READS_B | SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_NANOSLEEP] = { "SYSCALL_NANOSLEEP", SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_UNLINKAT] = { "SYSCALL_UNLINKAT", SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_SYSCALL_RENAMEAT2] = { "SYSCALL_RENAMEAT2", SC_OP_READS_B | SC_OP_EFFECT | SC_OP_SYSCALL },
    [LIR_CKD_ADD] = { "CKD_ADD", SC_OP_READS_B | SC_OP_DST2 | SC_OP_EFFECT },
    [LIR_CKD_SUB] = { "CKD_SUB", SC_OP_READS_B | SC_OP_DST2 | SC_OP_EFFECT },
    [LIR_CKD_MUL] = { "CKD_MUL", SC_OP_READS_B | SC_OP_DST2 | SC_OP_EFFECT },
    [LIR_CLZ64] = { "CLZ64", SC_OP_SPECULATE },
    [LIR_CTZ64] = { "CTZ64", SC_OP_SPECULATE },
    [LIR_BSWAP64] = { "BSWAP64", SC_OP_SPECULATE },
    [LIR_ROTL64] = { "ROTL64", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_ROTR64] = { "ROTR64", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_MIN_I64] = { "MIN_I64", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_MAX_I64] = { "MAX_I64", SC_OP_READS_B | SC_OP_SPECULATE },
    [LIR_ABS_I64] = { "ABS_I64", SC_OP_SPECULATE },
    [LIR_F64_TO_F32] = { "F64_TO_F32", 0 },
    [LIR_F32_TO_F64] = { "F32_TO_F64", 0 },
    [LIR_TRAP] = { "TRAP", SC_OP_NO_DST | SC_OP_NO_A | SC_OP_EFFECT },
    [LIR_VSPLAT] = { "VSPLAT", SC_OP_SIMD_ONE },
    [LIR_VINSERT_LOW] = { "VINSERT_LOW", SC_OP_READS_B | SC_OP_SIMD_ONE },
    [LIR_VLOAD] = { "VLOAD", SC_OP_EFFECT | SC_OP_SIMD_LANES },
    [LIR_VSTORE] = { "VSTORE", SC_OP_NO_DST | SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_VBINARY] = { "VBINARY", SC_OP_READS_B | SC_OP_SIMD_LANES },
    [LIR_VSUM] = { "VSUM", 0 },
    [LIR_VPAIR_ACCUM] = { "VPAIR_ACCUM", SC_OP_SIMD_ONE },
    [LIR_VDOT_ACCUM] = { "VDOT_ACCUM", SC_OP_READS_B | SC_OP_SIMD_LANES },
    [LIR_VZEROUPPER] = { "VZEROUPPER", SC_OP_NO_DST | SC_OP_NO_A },
    [LIR_FMIN_SELECT] = { "FMIN_SELECT", SC_OP_READS_B },
    [LIR_FMAX_SELECT] = { "FMAX_SELECT", SC_OP_READS_B },
    [LIR_FABS_IF_NEG] = { "FABS_IF_NEG", 0 },
    [LIR_VPCM_DECODE] = { "VPCM_DECODE", SC_OP_NO_DST | SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_VPCM_STEREO] = { "VPCM_STEREO", SC_OP_NO_DST | SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_VPCM_INTERLEAVE] = { "VPCM_INTERLEAVE", SC_OP_NO_DST | SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_VPCM_PACK] = { "VPCM_PACK", SC_OP_NO_DST | SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_VPEAK_ACCUM] = { "VPEAK_ACCUM", SC_OP_READS_B | SC_OP_SIMD_ONE },
    [LIR_VPEAK_MAX] = { "VPEAK_MAX", 0 },
    [LIR_VBYTE_WIDEN] = { "VBYTE_WIDEN", SC_OP_NO_DST | SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_VBYTE_PACK] = { "VBYTE_PACK", SC_OP_NO_DST | SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_VF32_OUTSIDE_I32] = { "VF32_OUTSIDE_I32", SC_OP_READS_B },
    [LIR_VF32_INDEX_LOAD] = { "VF32_INDEX_LOAD", SC_OP_READS_B | SC_OP_SIMD_ONE | SC_OP_EFFECT },
    [LIR_VTRUNC_BYTE] = { "VTRUNC_BYTE", SC_OP_READS_B | SC_OP_SIMD_ONE },
    [LIR_VPIXEL_STORE] = { "VPIXEL_STORE", SC_OP_NO_DST | SC_OP_READS_B | SC_OP_EFFECT },
    [LIR_VBYTE_WEIGHTED] = { "VBYTE_WEIGHTED", SC_OP_READS_B | SC_OP_SIMD_ONE },
    [LIR_VBYTE_SUM_ACC] = { "VBYTE_SUM_ACC", SC_OP_READS_B | SC_OP_SIMD_ONE },
    [LIR_VBYTE_EXTREME] = { "VBYTE_EXTREME", SC_OP_READS_B | SC_OP_SIMD_ONE },
    [LIR_VBYTE_EXTREME_FINISH] = { "VBYTE_EXTREME_FINISH", 0 },
};

bool sc_lir_op_is(ScLirOp op, ScLirOpFact fact) {
    return (size_t)op < SC_LIR_OP_COUNT && (sc_lir_op_rows[op].facts & fact) != 0;
}

const char *sc_lir_op_name(ScLirOp op) {
    return (size_t)op < SC_LIR_OP_COUNT ? sc_lir_op_rows[op].name : nullptr;
}

size_t sc_lir_use_count(const ScLirInst *ins) {
    return 2 + ins->sel.reads_index + ins->arg_count;
}

uint32_t sc_lir_use(const ScLirInst *ins, size_t k) {
    if (k == 0) return ins->a;
    if (k == 1) return ins->b;
    size_t indexed = ins->sel.reads_index;
    if (indexed && k == 2) return ins->sel.index;
    return ins->args[k - 2 - indexed];
}

uint8_t sc_lir_simd_width(const ScLirInst *ins, uint8_t vector_bytes) {
    if (sc_lir_op_is(ins->op, SC_OP_SIMD_ONE)) return 1;
    if (!sc_lir_op_is(ins->op, SC_OP_SIMD_LANES)) return 0;
    return ins->vector_lanes * ins->lane_bytes > vector_bytes ? 2 : 1;
}
