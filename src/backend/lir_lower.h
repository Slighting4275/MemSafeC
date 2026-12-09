#ifndef SC_BACKEND_LIR_LOWER_H
#define SC_BACKEND_LIR_LOWER_H

/*
 * Internal to native lowering (lir.c) and its loop-pattern module (lir_loops.c).
 * lir.c lowers statements and expressions. lir_loops.c recognizes loop shapes
 * with faster native forms and owns the context those recognizers read.
 */

#include "backend/lir.h"
#include "backend/cfg.h"
#include "backend/abi.h"
#include "sema/layout.h"
#include "sema/builtins.h"
#include "sema/checks.h"
#include "sema/ctype.h"

#include <stdlib.h>
#include <string.h>

typedef struct ScLirVar {
    ScSymId name;
    uint32_t slot_vreg; /* LIR_ALLOCA vreg holding the variable's address */
    uint8_t size_bytes;
    bool is_f32;
    uint32_t scope_depth;
} ScLirVar;

typedef struct ScLirGlobalConst {
    ScSymId name;
    int64_t val;
} ScLirGlobalConst;

typedef struct ScLirGlobalVar {
    ScSymId name;
    uint32_t data_off;
    uint8_t scalar_size;
    bool is_f32;
} ScLirGlobalVar;

/* M5d: a native arena is a chain of mapped chunks; each chunk starts with a
 * header holding the next chunk's address and the chunk's own size. */
static constexpr int64_t LIR_ARENA_CHUNK = 65536;
static constexpr int64_t LIR_ARENA_HDR = 16;

typedef struct ScLirDefer {
    const ScStmt *body;
    uint32_t scope_depth;
    const struct ScLirDefer *prev;
} ScLirDefer;

typedef struct ScLirArenaRegion {
    const ScStmt *stmt;
    const struct ScLirArenaRegion *prev;
    const ScLirDefer *outer_defers;
    uint32_t base_slot; /* current (newest) chunk */
    uint32_t off_slot;  /* next free offset in it */
    uint32_t cap_slot;  /* its size */
} ScLirArenaRegion;

typedef struct ScLirJumpTarget {
    uint32_t block;
    const ScLirArenaRegion *arena;
} ScLirJumpTarget;

typedef struct ScLirLabel {
    ScSymId name;
    uint32_t block;
    struct ScLirLabel *next;
} ScLirLabel;

/* Context the loop patterns read across statements. Only lir_loops.c reads
 * or writes these fields; statement lowering reaches them through the
 * loop-pattern interface below. */
typedef struct ScLirLoopContext {
    const ScStmt *preceding_statement; /* Statement before a while loop in the same block. */
    const ScStmt *lookahead_body;      /* Body of the enclosing while loop. */
    const ScExpr *lookahead_guard;     /* Its condition. */
    bool in_guarded_pack;
    const ScExpr *const *guarded_indices; /* Slice indices proven in bounds on this path. */
    size_t guarded_index_count;
} ScLirLoopContext;

typedef struct ScLirLower {
    ScArena *arena;
    ScDiagEngine *diag;
    ScInterner *intern;
    const ScTargetInfo *target;
    const ScSemaContext *sema;
    const ScTranslationUnit *tu;
    ScLirProgram *prog;
    ScLirFunc *fn;
    ScSpan span;
    ScLirDebugScope *debug_scope;
    ScLirDebugVar **next_debug_var;
    const ScStmt *function_body;
    uint32_t cur_bb;
    uint32_t scope_depth;
    bool in_unsafe;
    ScLirLoopContext loops;

    ScLirVar *vars;
    size_t var_count;
    size_t var_cap;

    const ScLirGlobalConst *globals;
    size_t global_count;

    const ScLirGlobalVar *gvars;
    size_t gvar_count;

    const ScLirDefer *defers;
    const ScLirArenaRegion *arena_region;
    ScLirLabel *labels;

    ScLirJumpTarget break_target;
    ScLirJumpTarget continue_target;

    /* M5a: C-ABI signature of the function being lowered */
    ScAbiSig sig;
    uint32_t sret_slot; /* ALLOCA holding the incoming hidden result pointer (SC_VREG_NONE if none) */
    const ScType *ret_ty;
    bool unsupported; /* SC0806 reported in this function; lowering fails */
} ScLirLower;

/*
 * M5c: the C type of a value, as native lowering needs it. Typeck records the
 * left operand's type for binary arithmetic and the operand's type for unary
 * - and ~, which is not the C type (u16 * u16 is int; i8 + u32 is unsigned
 * int), so lowering derives it structurally with the usual arithmetic
 * conversions. Integer registers are canonical: a value of an N-bit type,
 * N < 64, is held sign- or zero-extended to 64 bits per its signedness.
 */
typedef enum LirCKind { LIR_C_OTHER = 0, LIR_C_INT, LIR_C_BOOL, LIR_C_FLOAT } LirCKind;

typedef struct LirCTy {
    LirCKind kind;
    uint32_t bits; /* Width of the C type before promotion. */
    bool is_u;
    bool bit_precise; /* _BitInt(N): not promoted, and wraps at N bits. */
} LirCTy;

static inline bool lir_cty_arith_int(LirCTy c) { return c.kind == LIR_C_INT || c.kind == LIR_C_BOOL; }

/* ---------------------------------------------------------------------------
 * Lowering helpers lir.c provides to the loop patterns.
 * ------------------------------------------------------------------------- */
uint32_t lir_add_rodata(ScLirProgram *prog, const char *s, size_t len);
const ScLirGlobalVar *lir_lookup_global_var(const ScLirLower *lc, ScSymId name);
uint32_t lir_add_bb(ScLirFunc *fn);
uint32_t lir_new_vreg(ScLirFunc *fn);
void lir_emit(ScLirLower *lc, ScLirInst ins);
void lir_jmp(ScLirLower *lc, uint32_t target);
void lir_jnz(ScLirLower *lc, uint32_t cond, uint32_t t_bb, uint32_t f_bb);
const ScLirVar *lir_lookup_var(const ScLirLower *lc, ScSymId name);
uint8_t lir_scalar_size(const ScTargetInfo *target, ScType *ty);
bool lir_is_float(const ScType *ty);
bool lir_is_f32(const ScType *ty);
bool lir_is_unsigned(const ScTargetInfo *t, const ScType *ty);
LirCTy lir_cty_of_type(const ScTargetInfo *t, const ScType *ty);
LirCTy lir_cty_common(LirCTy a, LirCTy b);
LirCTy lir_cty(ScLirLower *lc, const ScExpr *e);
ScLirOp lir_fp_binary_op(ScTokKind op);
uint32_t lir_k(ScLirLower *lc, int64_t v);
uint32_t lir_op2(ScLirLower *lc, ScLirOp op, uint32_t a, uint32_t b);
void lir_trap_unless(ScLirLower *lc, uint32_t ok);
uint32_t lir_scale_index(ScLirLower *lc, uint32_t idx, uint64_t elem_sz);
uint32_t lir_lower_lvalue_addr(ScLirLower *lc, const ScExpr *e);
ScLirOp lir_f32_binary_op(ScLirLower *lc, const ScExpr *e);
uint32_t lir_lower_f32_operand(ScLirLower *lc, const ScExpr *e);
uint32_t lir_lower_expr(ScLirLower *lc, const ScExpr *e);
bool lir_f32_select_literal(const ScExpr *e, int32_t *value);
bool lir_same_select_operand(const ScExpr *a, const ScExpr *b);
void lir_lower_slice_pair(ScLirLower *lc, const ScExpr *ae, uint32_t *out_ptr, uint32_t *out_len);
void lir_debug_after_declaration(ScLirLower *lc, const ScStmt *stmt);
void lir_lower_stmt(ScLirLower *lc, const ScStmt *s);
void lir_lower_stmt_impl(ScLirLower *lc, const ScStmt *s);

/* ---------------------------------------------------------------------------
 * Loop-pattern interface (lir_loops.c).
 * ------------------------------------------------------------------------- */

/* Match signed truncation followed by integer saturation. The vector path
 * classifies the unconverted binary32 bits before it changes any output. */
typedef struct ScTruncLoop {
    const ScExpr *input[3];
    const ScExpr *packed, *words[2];
    const ScExpr *word_mode, *reverse;
    const ScExpr *sum, *peak;
    uint16_t weight[3], bias;
    ScSpan span;
    uint8_t colors;
} ScTruncLoop;

/* Pass-through state from lir_loop_lower_whole to lir_loop_lower_fast_path. */
typedef struct ScLirLoopPlan {
    ScTruncLoop trunc;
} ScLirLoopPlan;

/* Lowers the whole while or for loop when a pattern covers it, and returns
 * true. Otherwise fills plan for lir_loop_lower_fast_path and returns false. */
bool lir_loop_lower_whole(ScLirLower *lc, const ScStmt *loop, ScLirLoopPlan *plan);
/* For a for loop: emits any fast path ahead of the scalar loop at scalar_bb.
 * Called after the loop's init statement. */
void lir_loop_lower_fast_path(ScLirLower *lc, const ScStmt *loop, const ScLirLoopPlan *plan, uint32_t scalar_bb);
/* Lowers a while loop's body with the loop's lookahead context. */
void lir_loop_lower_while_body(ScLirLower *lc, const ScStmt *loop);
/* Lowers the statements of a block, applying lookahead proofs between them. */
void lir_loop_lower_statements(ScLirLower *lc, const ScStmt *block);
/* True if a pattern proved this slice index in bounds on the current path. */
bool lir_loop_index_proven(const ScLirLower *lc, const ScExpr *index);

#endif /* SC_BACKEND_LIR_LOWER_H */
