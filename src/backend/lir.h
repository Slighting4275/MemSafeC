#ifndef SC_BACKEND_LIR_H
#define SC_BACKEND_LIR_H

#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "common/target.h"
#include "front/ast.h"
#include "sema/typeck.h"

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t SC_VREG_NONE = UINT32_MAX;

typedef enum ScLirOp : uint8_t {
    LIR_NOP = 0,
    LIR_CONST,      /* dst = imm */
    LIR_ARG,        /* dst = incoming arg[imm] */
    LIR_COPY,       /* dst = a */
    LIR_ADD,        /* dst = a + b */
    LIR_SUB,        /* dst = a - b */
    LIR_MUL,        /* dst = a * b */
    LIR_SDIV,       /* dst = a / b (signed) */
    LIR_SREM,       /* dst = a % b (signed) */
    LIR_UDIV,       /* dst = a / b (unsigned) */
    LIR_UREM,       /* dst = a % b (unsigned) */
    LIR_SHL,        /* dst = a << b */
    LIR_SAR,        /* dst = a >> b (arithmetic) */
    LIR_SHR,        /* dst = a >> b (logical) */
    LIR_AND,        /* dst = a & b */
    LIR_OR,         /* dst = a | b */
    LIR_XOR,        /* dst = a ^ b */
    LIR_NEG,        /* dst = -a */
    LIR_NOT,        /* dst = !a (0 or 1) */
    LIR_CMP_EQ,
    LIR_CMP_NE,
    LIR_CMP_LT,
    LIR_CMP_LE,
    LIR_CMP_GT,
    LIR_CMP_GE,
    LIR_UCMP_LT,
    LIR_UCMP_LE,
    LIR_UCMP_GT,
    LIR_UCMP_GE,
    LIR_FADD,       /* dst = (double)a + (double)b */
    LIR_FSUB,       /* dst = (double)a - (double)b */
    LIR_FMUL,       /* dst = (double)a * (double)b */
    LIR_FDIV,       /* dst = (double)a / (double)b */
    LIR_FNEG,       /* dst = -(double)a */
    LIR_FSQRT,      /* dst = sqrt((double)a) */
    LIR_FABS,       /* dst = fabs((double)a) */
    LIR_FCMP_EQ,
    LIR_FCMP_NE,
    LIR_FCMP_LT,
    LIR_FCMP_LE,
    LIR_FCMP_GT,
    LIR_FCMP_GE,
    LIR_I2F,        /* dst = (double)(int64_t)a */
    LIR_F2I,        /* dst = (int64_t)(double)a */
    LIR_ALLOCA,     /* dst = &stack_slot(size=imm) */
    LIR_LOAD,       /* dst = *(ptr=a) (width=size_bytes) */
    LIR_STORE,      /* *(ptr=a) = b (width=size_bytes) */
    LIR_CALL,       /* dst = callee(args...) */
    LIR_CALL_INDIRECT, /* dst = (*a)(args...) */
    LIR_FUNC_ADDR,  /* dst = &callee */
    LIR_STR_ADDR,   /* dst = &rodata[imm] */
    LIR_DATA_ADDR,  /* dst = &data[imm] */
    LIR_SYSCALL_WRITE, /* dst = write(imm=fd, a=buf, b=len) */
    LIR_SYSCALL_READ,  /* dst = read(0, a=buf, b=len) */
    LIR_SYSCALL_MMAP,  /* dst = mmap(NULL, a=len, RW, PRIVATE|ANON, -1, 0) */
    LIR_SYSCALL_MUNMAP,/* dst = munmap(a=ptr, b=len) */
    LIR_SYSCALL_EXIT,  /* exit_group(a=code) */
    LIR_SYSCALL_CLOCK_NS, /* dst = clock_gettime(CLOCK_MONOTONIC) in ns */
    LIR_SYSCALL_OPENAT,   /* dst = openat(AT_FDCWD, a=path, imm=flags, 0644) */
    LIR_SYSCALL_READ_FD,  /* dst = read(a=fd, b=buf, args[0]=len) */
    LIR_SYSCALL_WRITE_FD, /* dst = write(a=fd, b=buf, args[0]=len) */
    LIR_SYSCALL_CLOSE,    /* dst = close(a=fd) */
    LIR_SYSCALL_GETPID,   /* dst = getpid() */
    LIR_SYSCALL_GETRANDOM,/* dst = getrandom(a=buf, b=len, 0) */
    LIR_SYSCALL_NANOSLEEP,/* dst = nanosleep(a=&timespec, NULL) */
    LIR_SYSCALL_UNLINKAT, /* dst = unlinkat(AT_FDCWD, a=path, 0) */
    LIR_SYSCALL_RENAMEAT2,/* dst = renameat2(AT_FDCWD, a=old, AT_FDCWD, b=new, 0) */
    LIR_CKD_ADD,    /* dst = ovf, dst2 = a + b */
    LIR_CKD_SUB,    /* dst = ovf, dst2 = a - b */
    LIR_CKD_MUL,    /* dst = ovf, dst2 = a * b */
    LIR_CLZ64,      /* dst = leading zeros of 64-bit a (64 if a == 0) */
    LIR_CTZ64,      /* dst = trailing zeros of 64-bit a (64 if a == 0) */
    LIR_BSWAP64,    /* dst = byte-swapped 64-bit a */
    LIR_ROTL64,     /* dst = rotl64(a, b) */
    LIR_ROTR64,     /* dst = rotr64(a, b) */
    LIR_MIN_I64,    /* dst = min(a, b) (signed branchless) */
    LIR_MAX_I64,    /* dst = max(a, b) (signed branchless) */
    LIR_ABS_I64,    /* dst = abs(a) (signed branchless) */
    LIR_TRAP,       /* runtime safety trap (ud2 / brk #0) */
} ScLirOp;

typedef struct ScLirInst {
    ScLirOp op;
    uint32_t dst;
    uint32_t dst2;      /* Optional 2nd return register (rdx / x1) for LIR_CALL returning slice */
    uint32_t a;
    uint32_t b;
    int64_t imm;
    uint8_t size_bytes; /* 1, 2, 4, 8 for LOAD/STORE */
    bool is_unsigned;   /* Zero-extend on LOAD for unsigned types */
    bool trap_ovf;      /* Trap on signed 64-bit overflow (--trap-overflow) */
    bool is_dead;
    ScSymId callee;
    uint32_t *args;
    size_t arg_count;
} ScLirInst;

typedef enum ScLirTermKind : uint8_t {
    LIR_TERM_NONE = 0,
    LIR_TERM_JMP,
    LIR_TERM_JNZ,
    LIR_TERM_RET,
} ScLirTermKind;

typedef struct ScLirTerm {
    ScLirTermKind kind;
    uint32_t cond;
    uint32_t target;
    uint32_t false_target;
    uint32_t ret_val;  /* SC_VREG_NONE for void */
    uint32_t ret_val2; /* SC_VREG_NONE for scalar; 2nd reg (rdx / x1) for slice */
} ScLirTerm;

typedef struct ScLirBlock {
    uint32_t id;
    ScLirInst *insts;
    size_t inst_count;
    size_t inst_cap;
    ScLirTerm term;
} ScLirBlock;

typedef struct ScRegAllocResult {
    int32_t *vreg_to_slot;    /* Stack offset (negative from FP) for every vreg */
    int8_t *vreg_to_reg;      /* Physical callee-saved reg index (0..7) or -1 if spilled */
    int32_t *alloca_slot;     /* Stack offset for LIR_ALLOCA vregs */
    uint32_t frame_size;      /* 16-byte aligned frame size in bytes */
    uint16_t used_callee_regs;/* Bitmask of used callee-saved regs (x86-64: 0..4, AArch64: 0..7) */
} ScRegAllocResult;

typedef struct ScLirFunc {
    ScSymId name;
    uint32_t param_count;
    uint32_t vreg_count;

    ScLirBlock *blocks;
    uint32_t block_count;
    uint32_t block_cap;

    ScRegAllocResult ra;
} ScLirFunc;

typedef struct ScLirProgram {
    ScLirFunc *funcs;
    size_t func_count;
    uint8_t *rodata;
    size_t rodata_len;
    size_t rodata_cap;
    uint8_t *data;
    size_t data_len;
    size_t data_cap;
    bool trap_overflow;
} ScLirProgram;

[[nodiscard]] bool sc_lir_lower(ScArena *arena,
                                ScInterner *intern,
                                ScDiagEngine *diag,
                                const ScTargetInfo *target,
                                const ScSemaContext *sema,
                                const ScTranslationUnit *tu,
                                ScLirProgram *out_prog);

void sc_lir_optimize(ScLirProgram *prog);
void sc_lir_regalloc(ScArena *arena, const ScTargetInfo *target, ScLirProgram *prog);
void sc_lir_destroy(ScLirProgram *prog);

#endif /* SC_BACKEND_LIR_H */
