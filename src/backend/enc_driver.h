#ifndef SC_BACKEND_ENC_DRIVER_H
#define SC_BACKEND_ENC_DRIVER_H

/*
 * The walk both machine-code encoders share: for each LIR function, open its
 * unwind entry, emit its prologue, then each block's live instructions and
 * terminator, recording a source location and debug liveness for every
 * machine range; patch the block branches and register the function. The
 * encoder supplies the machine code through an adapter.
 */

#include "backend/enc.h"

typedef struct ScEncFunction {
    ScCodeObj *obj;
    ScInterner *intern;
    const ScTargetInfo *target;
    const ScLirProgram *prog;
    const ScLirFunc *fn;
    void *state; /* the adapter's own */
} ScEncFunction;

typedef struct ScEncAdapter {
    ScArch cfi_arch;
    uint8_t function_align; /* pad each function start to this many bytes (0 or 1: none) */
    uint8_t align_fill;     /* with this byte */
    /* Prologue, from the function's first byte. */
    void (*prologue)(const ScEncFunction *f);
    /* After the entry location is recorded and before the first block. */
    void (*begin_body)(const ScEncFunction *f);
    void (*begin_block)(const ScEncFunction *f, uint32_t block);
    /* Encodes the live instruction at index i; returns the index of the last
     * instruction it consumed (instructions folded into one sequence). */
    size_t (*instruction)(const ScEncFunction *f, const ScLirBlock *bb, size_t i);
    /* The block's terminator. Block block + 1 is laid out next. */
    void (*terminator)(const ScEncFunction *f, const ScLirBlock *bb, uint32_t block);
    /* Patches branches against each block's code offset and frees body state. */
    void (*end_body)(const ScEncFunction *f, const uint32_t *block_offsets);
} ScEncAdapter;

void sc_enc_functions(ScCodeObj *obj, ScInterner *intern, const ScTargetInfo *target, const ScLirProgram *prog,
                      const ScEncAdapter *adapter, void *state);

#endif /* SC_BACKEND_ENC_DRIVER_H */
