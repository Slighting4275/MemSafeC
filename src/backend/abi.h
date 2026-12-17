#ifndef SC_BACKEND_ABI_H
#define SC_BACKEND_ABI_H

/*
 * M5a: C-ABI classification and argument/return location assignment for the
 * native Backend B. One implementation is shared by the caller side (call
 * lowering) and the callee side (parameter lowering) so both always agree.
 *
 *   SysV AMD64      eightbyte INTEGER / SSE classification, MEMORY class on
 *                   the stack, sret hidden pointer in rdi (returned in rax).
 *   Win64           positional slots; aggregates of exactly 1, 2, 4 or 8 bytes
 *                   in a GPR, everything else by pointer to a caller copy;
 *                   sret hidden pointer in rcx (returned in rax).
 *   AAPCS64         HFA (1..4 float/double members) in v registers, composites
 *                   of 16 bytes or less in GPRs, larger composites by pointer
 *                   to a caller copy, sret in x8.
 *   Apple AAPCS64   compact named scalar and HFA stack arguments, with no
 *                   even-register requirement for 16-byte aligned arguments.
 */

#include "backend/lir.h"
#include "common/arena.h"
#include "common/target.h"
#include "sema/type.h"

#include <stddef.h>
#include <stdint.h>

typedef enum ScAbiPass : uint8_t {
    SC_PASS_VOID = 0,
    SC_PASS_DIRECT,     /* scalar or aggregate parts in registers */
    SC_PASS_STACK_COPY, /* aggregate bytes copied into the stack argument area */
    SC_PASS_INDIRECT,   /* argument: pointer to a caller copy; return: sret buffer */
} ScAbiPass;

typedef struct ScAbiPart {
    ScAbiFile file;  /* SC_ABI_GPR or SC_ABI_FPR */
    uint8_t width;   /* FPR: 4 or 8; GPR: 8 (aggregates) or scalar size */
    uint32_t offset; /* byte offset inside the aggregate */
} ScAbiPart;

typedef struct ScAbiClass {
    ScAbiPass pass;
    bool is_aggregate;   /* struct, union or slice: parts are read from memory */
    bool is_f32;         /* scalar float: travels as IEEE-754 single bits */
    uint8_t part_count;
    ScAbiPart parts[4];
    uint64_t size;
    uint32_t align;
    uint8_t scalar_size; /* scalar: natural size (Apple stack packing) */
} ScAbiClass;

/* Location of one argument after register assignment. */
typedef struct ScAbiArgLocs {
    ScAbiClass cls;
    /* DIRECT: one loc per part. STACK_COPY: one STACK loc per word or HFA element.
     * INDIRECT: one loc for the pointer. Scalars: one loc. */
    ScLirAbiLoc *locs;
    uint32_t loc_count;
} ScAbiArgLocs;

typedef struct ScAbiSig {
    ScAbiClass ret;
    bool has_sret;
    ScLirAbiLoc sret_loc;   /* where the hidden result pointer travels */
    ScLirAbiLoc ret_locs[4];/* DIRECT returns: register per part (mem_off = part offset) */
    uint8_t ret_loc_count;
    ScLirAbiLoc sret_ret_loc; /* register that returns the sret pointer (rax / x0) */
    ScAbiArgLocs *args;
    size_t arg_count;
    uint32_t stack_bytes;   /* outgoing stack argument bytes (excluding shadow space) */
    uint8_t fpr_used;
} ScAbiSig;

[[nodiscard]] ScAbiClass sc_abi_classify(const ScTargetInfo *target, const ScType *ty, bool is_return);

/* Compute the full signature: classifications plus register/stack assignment. */
[[nodiscard]] bool sc_abi_compute_sig(ScArena *arena, const ScTargetInfo *target,
                        const ScType *ret_ty, ScType *const *param_tys, size_t param_count,
                        ScAbiSig *out);

#endif /* SC_BACKEND_ABI_H */
