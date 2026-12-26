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
    LIR_EXTEND,     /* Canonicalize the low size_bytes of a as an integer. */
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
    LIR_FADD,       /* Binary64 arithmetic, or binary32 when size_bytes == 4. */
    LIR_FSUB,
    LIR_FMUL,
    LIR_FDIV,
    LIR_FNEG,       /* dst = -(double)a */
    LIR_FSQRT,      /* dst = sqrt((double)a) */
    LIR_FABS,       /* dst = fabs((double)a) */
    LIR_FCMP_EQ,
    LIR_FCMP_NE,
    LIR_FCMP_LT,
    LIR_FCMP_LE,
    LIR_FCMP_GT,
    LIR_FCMP_GE,
    LIR_I2F,        /* dst = (double)(int64_t)a; size_bytes == 4 yields raw float bits */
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
    LIR_F64_TO_F32, /* dst = IEEE-754 single bits (zero-extended) of (float)(double)a */
    LIR_F32_TO_F64, /* dst = double bits of (double)(single bits in low 32 of a) */
    LIR_TRAP,       /* runtime safety trap (ud2 / brk #0) */
    LIR_VSPLAT,     /* dst = a replicated across the lanes */
    LIR_VINSERT_LOW, /* dst = a with lane zero replaced by b (dst == a) */
    LIR_VLOAD,      /* dst = consecutive elements at a, extended to lane width (element alignment) */
    LIR_VSTORE,     /* store consecutive lanes of b at a (element alignment) */
    LIR_VBINARY,    /* dst = lane-wise operation (scalar opcode in imm) */
    LIR_VSUM,       /* scalar dst = horizontal lane-width sum of a */
    LIR_VPAIR_ACCUM, /* dst = a plus adjacent widened dword pairs from b (NEON) */
    LIR_VDOT_ACCUM, /* dst = a plus widening dword products from b and args[0] */
    LIR_VZEROUPPER, /* AVX2 vector region has ended. Upper halves are no longer live. */
    LIR_FMIN_SELECT, /* dst = a < b ? a : b, with the FP width in size_bytes */
    LIR_FMAX_SELECT, /* dst = a > b ? a : b, with the FP width in size_bytes */
    LIR_FABS_IF_NEG, /* dst = a < 0 ? -a : a, including negative zero and NaNs */
    LIR_VPCM_DECODE, /* Decode packed little-endian s16 at a to binary32 at b. */
    LIR_VPCM_STEREO, /* Decode and split interleaved s16 at a to b and args[0]. */
    LIR_VPCM_INTERLEAVE, /* Interleave s16 slices a and args[0] into byte slice b at frame args[1]. */
    LIR_VPCM_PACK,   /* Clamp binary32 at a with args[0..1], truncate and pack to s16 at b. */
    LIR_VPEAK_ACCUM, /* dst == a, max with widened abs of the s16 samples at b. */
    LIR_VPEAK_MAX,   /* Horizontal maximum of the nonnegative dwords in a. */
    LIR_VBYTE_WIDEN, /* Convert packed u8 at a to planar binary32 at b and args. */
    LIR_VBYTE_PACK,  /* Ordered clamp to [0, 255], truncate and pack binary32 at a to u8 at b. */
    LIR_VF32_OUTSIDE_I32, /* Nonzero if any input lane is outside (-2^31, 2^31) or unordered. */
    LIR_VF32_INDEX_LOAD, /* Load a binary32 packet from slice base a at element b. */
    LIR_VTRUNC_BYTE, /* Truncate proven binary32 lanes to signed dwords and saturate to packed bytes. */
    LIR_VPIXEL_STORE, /* Store packed bytes as one channel, interleaved RGB, or two BG and RA word planes. */
    LIR_VBYTE_WEIGHTED, /* Three unsigned byte planes and word coefficients produce rounded weighted bytes. */
    LIR_VBYTE_SUM_ACC, /* Add unsigned byte sums to qword lanes in a. */
    LIR_VBYTE_EXTREME, /* Lane-wise unsigned byte minimum or maximum in a. */
    LIR_VBYTE_EXTREME_FINISH, /* Horizontal unsigned byte minimum or maximum of a. */
} ScLirOp;

/* Add a row to sc_lir_op_rows in lir_op.c with every new op. */
#define SC_LIR_OP_COUNT ((size_t)LIR_VBYTE_EXTREME_FINISH + 1)

/* What passes ask about an op. lir_op.c holds the one row per op. */
typedef enum ScLirOpFact : uint16_t {
    SC_OP_NO_DST      = 1u << 0,  /* Never writes dst. */
    SC_OP_NO_A        = 1u << 1,  /* Never reads a. */
    SC_OP_READS_B     = 1u << 2,  /* Reads b. */
    SC_OP_DST2        = 1u << 3,  /* May write dst2. */
    SC_OP_EFFECT      = 1u << 4,  /* Kept even when its result is unused. */
    SC_OP_CALL        = 1u << 5,  /* Calls a function. */
    SC_OP_SYSCALL     = 1u << 6,  /* Enters the kernel. */
    SC_OP_SPECULATE   = 1u << 7,  /* Pure scalar operation that may execute speculatively. */
    SC_OP_INT_COMPARE = 1u << 8,  /* Integer comparison producing 0 or 1. */
    SC_OP_SIMD_ONE    = 1u << 9,  /* Result occupies one SIMD register. */
    SC_OP_SIMD_LANES  = 1u << 10, /* Result occupies one or two SIMD registers by lane count. */
} ScLirOpFact;

/*
 * C-ABI value locations (M5a). Produced by src/backend/abi.c and consumed
 * directly by the machine-code encoders.
 */
typedef enum ScAbiFile : uint8_t {
    SC_ABI_GPR = 0,    /* general-purpose register (reg = hardware encoding) */
    SC_ABI_FPR = 1,    /* xmm / v register (reg = vector register index) */
    SC_ABI_STACK = 2,  /* outgoing / incoming stack argument area */
    SC_ABI_RETBUF = 3, /* call only: args[k] is the buffer that receives an aggregate return */
} ScAbiFile;

typedef struct ScLirAbiLoc {
    ScAbiFile file;
    uint8_t width;      /* bytes moved: GPR/STACK 1..8, FPR 4 (single) or 8 (double) */
    uint8_t reg;        /* hardware register number for GPR/FPR */
    bool from_mem;      /* value is *(base + mem_off) where base is the paired vreg */
    uint32_t mem_off;
    uint32_t stack_off; /* STACK: byte offset from the start of the argument area (after shadow space) */
} ScLirAbiLoc;

typedef struct ScInlineSite {
    ScSpan call_site;
    ScSymId callee;
    const struct ScInlineSite *parent;
} ScInlineSite;

typedef struct ScLirLocation {
    ScSpan span;
    const ScInlineSite *inline_site; /* Innermost site, owned by the LIR arena. */
} ScLirLocation;

typedef struct ScLirDebugScope {
    ScSpan span;
    struct ScLirDebugScope *children, *next;
} ScLirDebugScope;

typedef struct ScLirDebugValue {
    uint32_t vreg;
    bool is_constant;
    int64_t constant;
} ScLirDebugValue;

typedef struct ScLirDebugVar {
    ScSymId name;
    ScType *type;
    ScSpan decl;
    const ScLirDebugScope *scope;
    uint32_t slot;
    uint32_t live_index;
    uint32_t data_offset;
    uint8_t value_count;
    bool parameter, in_data, has_initializer;
    ScLirDebugValue values[2];
    struct ScLirDebugVar *next;
} ScLirDebugVar;

typedef struct ScLirDebugLive {
    const struct ScBitSet *entry, *through, *exit;
    const struct ScBitSet *stack_scope;
} ScLirDebugLive;

typedef struct ScLirInst {
    ScLirOp op;
    uint32_t dst;
    uint32_t dst2;      /* Optional 2nd return register (rdx / x1) for LIR_CALL returning slice */
    uint32_t a;
    uint32_t b;
    int64_t imm;
    uint32_t stack_align; /* Required base alignment for LIR_ALLOCA, zero for an ordinary slot. */
    uint8_t size_bytes; /* Memory element width, or 4 for binary32 FP arithmetic. */
    uint8_t vector_lanes;
    uint8_t lane_bytes; /* Logical lanes can span multiple SIMD registers after widening. */
    bool vector_float; /* Packed FP LOAD/STORE/BINARY with the lane's storage precision. */
    bool is_unsigned;   /* Zero-extend on LOAD for unsigned types */
    bool trap_ovf;      /* Trap on signed 64-bit overflow (--trap-overflow) */
    bool is_dead;
    bool mutable_def;  /* A promoted store may define a new value on later loop entries. */
    bool keep_copy;    /* Preserve the live-range split until register allocation. */
    bool slice_descriptor; /* A local slice slot, or a promoted store to one of its words. */
    bool narrow_slot; /* Nonvolatile integer allocation with a 1-, 2-, or 4-byte value. */
    bool is_volatile; /* Volatile stack allocation: never promote out of memory. */
    bool is_f32;        /* Widen a float LOAD to double or narrow a double for a float STORE. */
    /* Instruction selection's choice for this instruction (backend/select.h),
     * zero until a target's pass runs. form is that target's own enum. A form
     * that reads a third register sets reads_index; the operand iterator then
     * reports index as a use, so register allocation sees it. */
    struct {
        uint8_t form;
        bool flags_only;  /* A comparison only the block's branch reads, fused into it. */
        bool reads_index;
        uint32_t index;
    } sel;
    ScSymId callee;
    uint32_t *args;
    size_t arg_count;
    /* M5a C-ABI call lowering (LIR_ARG uses `loc`; LIR_CALL / LIR_CALL_INDIRECT use the rest).
     * For calls, abi[k] describes args[k]; `imm` is the outgoing stack-argument byte count. */
    ScLirAbiLoc loc;
    ScLirAbiLoc *abi;
    ScLirAbiLoc rets[4];
    uint8_t ret_count;  /* rets[0] with !from_mem stores into dst; from_mem rets store into the RETBUF arg */
    uint8_t fpr_used;   /* SysV: vector registers used (loaded into al before the call) */
    ScLirLocation location;
    ScLirDebugLive debug_live; /* Named values at the boundaries of this operation. */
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
    uint32_t ret_val;  /* SC_VREG_NONE for void; scalar value, or base address when ret_locs are from_mem */
    uint32_t ret_val2; /* unused since M5a (kept SC_VREG_NONE) */
    ScLirAbiLoc ret_locs[4];
    uint8_t ret_loc_count;
    ScLirLocation location;
    ScLirDebugLive debug_live;
} ScLirTerm;

typedef struct ScLirBlock {
    uint32_t id;
    ScLirInst *insts;
    size_t inst_count;
    size_t inst_cap;
    ScLirTerm term;
    uint32_t simd_tail_plus_one; /* On a SIMD entry guard, the scalar alternative plus one. */
    bool simd_body;
} ScLirBlock;

typedef struct ScRegAllocResult {
    int32_t *vreg_to_slot;    /* Stack offset (negative from FP) for every vreg */
    int8_t *vreg_to_reg;      /* Physical register index, or -1 if spilled */
    int8_t *vreg_to_simd;     /* First SIMD register, or -1 for a scalar value */
    uint8_t *simd_width;     /* Number of physical registers (broadcasts may share one) */
    int32_t *alloca_slot;     /* Stack offset for LIR_ALLOCA vregs */
    struct ScRematConstant *remat; /* Small constants recreated at each use */
    uint32_t frame_size;      /* 16-byte aligned frame size in bytes */
    uint16_t used_callee_regs;/* Bitmask of used callee-saved regs */
    bool narrow_integer;      /* Function has explicit register width conversions. */
} ScRegAllocResult;

enum { SC_A64_CALLEE_REGS = 10, SC_A64_CALLER_REGS = 4 };

struct ScLirFunc;

/* The register facts an encoder supplies to the target-neutral allocator.
 * Allocatable GPR indices are [0, callee_regs) callee-saved, then caller_regs
 * caller-saved registers. Each encoder file defines its own convention. */
typedef struct ScLirRegConvention {
    int callee_regs;
    int caller_regs;
    /* Caller-saved GPRs are usable only when every op in the function passes leaf_safe. */
    bool (*leaf_safe)(const struct ScLirFunc *fn, const ScLirInst *ins);
    /* Inputs to a call whose setup overwrites caller-saved GPRs before reading them. */
    bool (*call_setup_clobbers_inputs)(const struct ScLirFunc *fn);
    /* Calls and syscalls clobber caller-saved GPRs; otherwise only in vector functions. */
    bool calls_clobber_caller_regs;
    /* Try caller-saved GPRs before saving a callee-saved register. */
    bool caller_regs_first;
    /* Incoming arguments stay in callee-saved homes unless the function narrows integers. */
    bool fixed_arg_captures;
    /* The allocatable-bank bit of an incoming argument register that later captures still need, or 0. */
    uint16_t (*pending_arg_bit)(const ScLirInst *arg, int callee_regs);
    int32_t remat_min, remat_max;
    bool remat_mutable_defs;    /* Rematerialize constants redefined on later loop entries. */
    int simd_first, simd_limit; /* Allocatable SIMD registers [simd_first, simd_limit). */
    /* DWARF numbers for debug locations: allocatable GPR reg (an index into the
     * callee-saved then caller-saved bank), and SIMD register 0. */
    uint8_t (*dwarf_gpr)(int reg);
    uint8_t dwarf_simd_base;
} ScLirRegConvention;

void sc_x64_reg_convention(const ScTargetInfo *target, ScLirRegConvention *out);
void sc_a64_reg_convention(const ScTargetInfo *target, ScLirRegConvention *out);
/* The target's convention, or false for a target with no register allocation. */
bool sc_lir_reg_convention(const ScTargetInfo *target, ScLirRegConvention *out);

typedef struct ScRematConstant {
    int32_t value;
    bool active;
} ScRematConstant;

/*
 * What lowering put in a function's body, beyond what its instructions say.
 * Each bit is set where the code is emitted and is read by later passes that
 * tune for it:
 *   VECTORS          a SIMD loop: register allocation sizes SIMD values,
 *                    optimize pairs them, inlining and slot narrowing skip it.
 *   BYTE_METRICS     a byte-metrics or truncation loop: weights its SIMD body
 *                    in allocation and changes x86-64 call setup.
 *   VOLATILE_ACCESS  a volatile load or store: the function is never inlined.
 * These are facts about how a pattern was lowered, not instruction
 * properties: deriving them from the instructions marks different functions
 * and so changes register allocation and the generated code.
 */
enum ScLirContent : uint8_t {
    SC_LIR_VECTORS = 1u << 0,
    SC_LIR_BYTE_METRICS = 1u << 1,
    SC_LIR_VOLATILE_ACCESS = 1u << 2,
};

/* The bits the SIMD loop patterns set; cleared together when the vector
 * pass drops a function's vector code. */
static constexpr uint8_t SC_LIR_VECTOR_PATTERNS = SC_LIR_VECTORS | SC_LIR_BYTE_METRICS;

typedef struct ScLirFunc {
    ScSymId name;
    ScSymId debug_name; /* As written in the source; name may be mangled. */
    ScSpan span;
    uint32_t param_count;
    uint32_t vreg_count;

    ScLirBlock *blocks;
    uint32_t block_count;
    uint32_t block_cap;
    uint8_t contents; /* ScLirContent bits: what lowering put in the body. */
    bool inline_scalar_return; /* Fixed signature returning a scalar or void. */

    ScLirDebugScope *debug_scope;
    ScLirDebugVar *debug_vars;
    ScType *debug_return_type;
    uint32_t debug_value_count;

    ScRegAllocResult ra;
} ScLirFunc;

static inline bool sc_lir_has(const ScLirFunc *fn, enum ScLirContent content) {
    return (fn->contents & content) != 0;
}

static inline void sc_lir_mark(ScLirFunc *fn, enum ScLirContent content) {
    fn->contents |= content;
}

/* A pointer in .data that the linker fills with the address of static storage. */
typedef struct ScLirDataPointer {
    uint32_t offset; /* of the 8-byte pointer in .data */
    uint32_t target; /* offset of what it points to in .rodata or .data */
    bool in_rodata;
} ScLirDataPointer;

typedef struct ScLirProgram {
    ScLirFunc *funcs;
    size_t func_count;
    uint8_t *rodata;
    size_t rodata_len;
    size_t rodata_cap;
    uint8_t *data;
    size_t data_len;
    size_t data_cap;
    ScLirDataPointer *data_pointers;
    size_t data_pointer_count, data_pointer_cap;
    bool trap_overflow;
    bool debug_info;
    bool fp_reassociate;
    bool retain_bounds_checks;
} ScLirProgram;

[[nodiscard]] bool sc_lir_lower(ScArena *arena,
                                ScInterner *intern,
                                ScDiagEngine *diag,
                                const ScTargetInfo *target,
                                const ScSemaContext *sema,
                                const ScTranslationUnit *tu,
                                ScLirProgram *out_prog);

void sc_lir_optimize(ScArena *arena, ScLirProgram *prog, const ScTargetInfo *target);
/* A read-only observation of the first function-local optimization, before
 * slot promotion or inlining. Only verification callers supply an observer. */
typedef void (*ScLirFoldObserver)(const ScLirFunc *fn, size_t index, bool after, void *context);
typedef enum ScLirPassKind {
    SC_LIR_FIRST_FOLD, SC_LIR_PROMOTE_STACK, SC_LIR_FOLD_PROMOTED, SC_LIR_INLINE_PASS,
    SC_LIR_FOLD_INLINED, SC_LIR_PROMOTE_INLINED, SC_LIR_FOLD_REPROMOTED,
    SC_LIR_HOIST, SC_LIR_FOLD_HOISTED, SC_LIR_ROTATE
} ScLirPassKind;
typedef void (*ScLirPassObserver)(const ScLirFunc *fn, size_t index, ScLirPassKind pass, void *context);
void sc_lir_optimize_observed(ScArena *arena, ScLirProgram *prog, const ScTargetInfo *target,
                              ScLirFoldObserver observer, ScLirPassObserver pass_observer, void *context);
uint8_t sc_lir_vector_bytes(const ScTargetInfo *target);

/* Op descriptions (lir_op.c). */
bool sc_lir_op_is(ScLirOp op, ScLirOpFact fact);
const char *sc_lir_op_name(ScLirOp op);
/* Vregs an instruction reads, in order: a, b, the AArch64 index operand when
 * indexed, then args. A slot may hold SC_VREG_NONE. */
size_t sc_lir_use_count(const ScLirInst *ins);
uint32_t sc_lir_use(const ScLirInst *ins, size_t k);
uint8_t sc_lir_simd_width(const ScLirInst *ins, uint8_t vector_bytes);
void sc_lir_disable_vectors(ScArena *arena, ScLirFunc *fn);
bool sc_lir_regalloc(ScArena *arena, const ScTargetInfo *target, ScLirProgram *prog, ScDiagEngine *diag);
void sc_lir_destroy(ScLirProgram *prog);

#endif /* SC_BACKEND_LIR_H */
