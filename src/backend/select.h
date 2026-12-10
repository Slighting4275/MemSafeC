#ifndef SC_BACKEND_SELECT_H
#define SC_BACKEND_SELECT_H

/*
 * Instruction selection: one pass per target, after optimization and before
 * register allocation. A pass records its choices in each instruction's sel
 * record; the target's encoder reads them. sel.form holds the target's own
 * form enum below. Register allocation sees only sel.reads_index.
 */

#include "backend/lir.h"

/* AArch64 operand forms. The AArch64 pass may rewrite an instruction's
 * operands to match (an immediate moves into imm, an index into sel.index). */
typedef enum ScA64Form : uint8_t {
    SC_A64_DEFAULT,
    SC_A64_IMMEDIATE, /* the second operand is imm */
    SC_A64_LSL,       /* b is shifted left by imm */
    SC_A64_INDEXED,   /* address a + (sel.index << imm) */
} ScA64Form;

/* x86-64 fusions. The x86-64 pass leaves operands alone, so allocation is the
 * same with or without them; the encoder emits the fused sequence. */
typedef enum ScX64Form : uint8_t {
    SC_X64_DEFAULT,
    SC_X64_INDEX_MEMORY, /* shl; add; load or vector store becomes one scaled access */
    SC_X64_MULTIPLY_ADD, /* mul by 3, 5 or 9; add of a constant becomes one lea */
} ScX64Form;

/* Runs the target's pass on every function. AArch64 selection is part of
 * optimization and runs only when optimized is true; x86-64 always runs. */
void sc_lir_select(const ScTargetInfo *target, ScLirProgram *prog, bool optimized);

void sc_a64_select(ScLirFunc *fn);
void sc_x64_select(ScLirFunc *fn);

#endif /* SC_BACKEND_SELECT_H */
