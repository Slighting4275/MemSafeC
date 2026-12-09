#include "backend/lir.h"
#include "backend/cfg.h"
#include "backend/abi.h"
#include "sema/layout.h"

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
    const ScStmt *preceding_statement;
    const ScStmt *lookahead_body;
    const ScExpr *lookahead_guard;
    uint32_t cur_bb;
    uint32_t scope_depth;
    bool in_unsafe;
    bool in_guarded_pack;
    const ScExpr *const *guarded_indices;
    size_t guarded_index_count;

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
} ScLirLower;

static uint32_t lir_add_rodata(ScLirProgram *prog, const char *s, size_t len) {
    size_t need = len + 1;
    if (prog->rodata_len + need > prog->rodata_cap) {
        size_t nc = prog->rodata_cap == 0 ? 128 : prog->rodata_cap * 2;
        while (nc < prog->rodata_len + need) nc *= 2;
        uint8_t *nb = realloc(prog->rodata, nc);
        if (nb == nullptr) abort();
        prog->rodata = nb;
        prog->rodata_cap = nc;
    }
    uint32_t off = (uint32_t)prog->rodata_len;
    if (len > 0) {
        memcpy(prog->rodata + off, s, len);
    }
    prog->rodata[off + len] = '\0';
    prog->rodata_len += need;
    return off;
}

static uint32_t lir_alloc_data(ScLirProgram *prog, size_t size, size_t align) {
    if (align < 8) align = 8;
    size_t aligned = (prog->data_len + align - 1) & ~(align - 1);
    size_t need = aligned + size;
    if (need > prog->data_cap) {
        size_t nc = prog->data_cap == 0 ? 128 : prog->data_cap * 2;
        while (nc < need) nc *= 2;
        uint8_t *nb = realloc(prog->data, nc);
        if (nb == nullptr) abort();
        prog->data = nb;
        prog->data_cap = nc;
    }
    memset(prog->data + prog->data_len, 0, need - prog->data_len);
    prog->data_len = need;
    return (uint32_t)aligned;
}

static const ScLirGlobalVar *lir_lookup_global_var(const ScLirLower *lc, ScSymId name) {
    for (size_t i = 0; i < lc->gvar_count; ++i) {
        if (lc->gvars[i].name == name) return &lc->gvars[i];
    }
    return nullptr;
}

static bool lir_eval_const_scalar(const ScExpr *e, uint64_t *out_bits) {
    if (e == nullptr) return false;
    if (e->kind == SC_EXPR_INT) { *out_bits = e->int_lit.val; return true; }
    if (e->kind == SC_EXPR_BOOL) { *out_bits = e->bool_val ? 1ULL : 0ULL; return true; }
    if (e->kind == SC_EXPR_CHAR) { *out_bits = (uint64_t)(unsigned char)e->char_val; return true; }
    if (e->kind == SC_EXPR_FLOAT) { memcpy(out_bits, &e->float_val, sizeof(double)); return true; }
    if (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_MINUS && e->unary.operand != nullptr) {
        if (e->unary.operand->kind == SC_EXPR_INT) {
            *out_bits = (uint64_t)(-(int64_t)e->unary.operand->int_lit.val);
            return true;
        }
        if (e->unary.operand->kind == SC_EXPR_FLOAT) {
            double neg = -e->unary.operand->float_val;
            memcpy(out_bits, &neg, sizeof(double));
            return true;
        }
    }
    return false;
}

static bool lir_const_is_float_lit(const ScExpr *e) {
    if (e == nullptr) return false;
    if (e->kind == SC_EXPR_FLOAT) return true;
    return e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_MINUS &&
           e->unary.operand != nullptr && e->unary.operand->kind == SC_EXPR_FLOAT;
}

/* Constant initializer bits converted to the in-memory representation of `ty`
 * (float fields hold IEEE-754 single bits, double fields double bits). */
static bool lir_eval_const_for_type(const ScExpr *e, const ScType *ty, uint64_t *out_bits) {
    uint64_t bits = 0;
    if (!lir_eval_const_scalar(e, &bits)) return false;
    bool is_fp_lit = lir_const_is_float_lit(e);
    if (ty != nullptr && ty->kind == SC_TY_PRIM && (ty->prim == SC_PRIM_F32 || ty->prim == SC_PRIM_F64)) {
        double d = 0.0;
        if (is_fp_lit) memcpy(&d, &bits, sizeof d);
        else d = (double)(int64_t)bits;
        if (ty->prim == SC_PRIM_F32) {
            float f = (float)d;
            uint32_t fb = 0;
            memcpy(&fb, &f, sizeof fb);
            bits = fb;
        } else {
            memcpy(&bits, &d, sizeof bits);
        }
    } else if (is_fp_lit) {
        double d = 0.0;
        memcpy(&d, &bits, sizeof d);
        bits = (uint64_t)(int64_t)d;
    }
    *out_bits = bits;
    return true;
}

static void lir_write_le(uint8_t *dst, uint64_t val, uint8_t sz) {
    for (uint8_t i = 0; i < sz; ++i) {
        dst[i] = (uint8_t)((val >> (i * 8U)) & 0xFFU);
    }
}

static uint8_t lir_scalar_size(const ScTargetInfo *target, ScType *ty);

static void lir_write_bits_le(uint8_t *dst, uint32_t bit_off, uint32_t width, uint64_t val) {
    for (uint32_t i = 0; i < width; ++i) {
        uint32_t b = bit_off + i;
        uint8_t m = (uint8_t)(1U << (b % 8));
        if ((val >> i) & 1U) dst[b / 8] |= m;
        else dst[b / 8] &= (uint8_t)~m;
    }
}

static void lir_populate_static_init(const ScTargetInfo *target, uint8_t *dst, ScType *ty, const ScExpr *init) {
    if (init == nullptr || ty == nullptr) return;
    uint64_t bits = 0;
    if (ty->kind == SC_TY_ARRAY && init->kind == SC_EXPR_INIT_LIST) {
        uint64_t esz = sc_layout_of(target, ty->array.elem).size;
        for (size_t k = 0; k < init->init_list.count && k < ty->array.len; ++k) {
            lir_populate_static_init(target, dst + k * esz, ty->array.elem, init->init_list.items[k].value);
        }
    } else if (ty->kind == SC_TY_STRUCT && init->kind == SC_EXPR_INIT_LIST) {
        const ScStructInfo *si = ty->record;
        size_t next_field = 0;
        for (size_t k = 0; k < init->init_list.count; ++k) {
            const ScInitItem *it = &init->init_list.items[k];
            size_t fi2 = sc_init_field(si, it->field_name, &next_field);
            if (fi2 < si->field_count && si->fields[fi2].is_bitfield) {
                if (lir_eval_const_for_type(it->value, si->fields[fi2].type, &bits)) {
                    const ScType *bft = si->fields[fi2].type;
                    if (bft->kind == SC_TY_PRIM && bft->prim == SC_PRIM_BOOL) bits = bits != 0;
                    lir_write_bits_le(dst, si->fields[fi2].bit_offset, si->fields[fi2].bit_width, bits);
                }
            } else if (fi2 < si->field_count) {
                lir_populate_static_init(target, dst + si->fields[fi2].byte_offset, si->fields[fi2].type, it->value);
            }
        }
    } else if (init->kind == SC_EXPR_INIT_LIST && init->init_list.count == 1) {
        lir_populate_static_init(target, dst, ty, init->init_list.items[0].value);
    } else if (lir_eval_const_for_type(init, ty, &bits)) {
        lir_write_le(dst, bits, lir_scalar_size(target, ty));
    }
}

static uint32_t lir_add_bb(ScLirFunc *fn) {
    return sc_lir_add_block(fn);
}

static uint32_t lir_new_vreg(ScLirFunc *fn) {
    return fn->vreg_count++;
}

static uint32_t lir_get_label_bb(ScLirLower *lc, ScSymId name) {
    for (ScLirLabel *label = lc->labels; label != nullptr; label = label->next) {
        if (label->name == name) return label->block;
    }
    ScLirLabel *label = sc_arena_alloc(lc->arena, ScLirLabel);
    *label = (ScLirLabel){ .name = name, .block = lir_add_bb(lc->fn), .next = lc->labels };
    lc->labels = label;
    return label->block;
}

/* Zero-initialized instruction literals leave irrelevant operand fields
 * unset. Normalize them here so analyses only see real vreg uses and defs. */
static void lir_emit(ScLirLower *lc, ScLirInst ins) {
    ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb];
    if (bb->term.kind != LIR_TERM_NONE) return;
    if (ins.location.span.file_id == SC_FILE_NONE) ins.location.span = lc->span;
    switch (ins.op) {
        case LIR_NOP: case LIR_TRAP: case LIR_STORE: case LIR_VSTORE: case LIR_VZEROUPPER:
        case LIR_VPCM_DECODE: case LIR_VPCM_STEREO: case LIR_VPCM_INTERLEAVE: case LIR_VPCM_PACK:
        case LIR_VBYTE_WIDEN: case LIR_VBYTE_PACK:
        case LIR_VPIXEL_STORE:
            ins.dst = SC_VREG_NONE;
            break;
        default:
            break;
    }
    switch (ins.op) {
        case LIR_NOP: case LIR_CONST: case LIR_ARG: case LIR_ALLOCA: case LIR_CALL:
        case LIR_FUNC_ADDR: case LIR_STR_ADDR: case LIR_DATA_ADDR:
        case LIR_SYSCALL_CLOCK_NS: case LIR_SYSCALL_GETPID: case LIR_TRAP: case LIR_VZEROUPPER:
            ins.a = SC_VREG_NONE;
            break;
        default:
            break;
    }
    switch (ins.op) {
        case LIR_ADD: case LIR_SUB: case LIR_MUL: case LIR_SDIV: case LIR_SREM:
        case LIR_UDIV: case LIR_UREM: case LIR_SHL: case LIR_SAR: case LIR_SHR:
        case LIR_AND: case LIR_OR: case LIR_XOR:
        case LIR_CMP_EQ: case LIR_CMP_NE: case LIR_CMP_LT: case LIR_CMP_LE:
        case LIR_CMP_GT: case LIR_CMP_GE: case LIR_UCMP_LT: case LIR_UCMP_LE:
        case LIR_UCMP_GT: case LIR_UCMP_GE: case LIR_FADD: case LIR_FSUB:
        case LIR_FMUL: case LIR_FDIV: case LIR_FCMP_EQ: case LIR_FCMP_NE:
        case LIR_FCMP_LT: case LIR_FCMP_LE: case LIR_FCMP_GT: case LIR_FCMP_GE:
        case LIR_STORE: case LIR_SYSCALL_WRITE: case LIR_SYSCALL_READ:
        case LIR_SYSCALL_MUNMAP: case LIR_SYSCALL_READ_FD: case LIR_SYSCALL_WRITE_FD:
        case LIR_SYSCALL_GETRANDOM: case LIR_SYSCALL_RENAMEAT2:
        case LIR_CKD_ADD: case LIR_CKD_SUB: case LIR_CKD_MUL:
        case LIR_ROTL64: case LIR_ROTR64: case LIR_MIN_I64: case LIR_MAX_I64:
        case LIR_VBINARY: case LIR_VSTORE: case LIR_VDOT_ACCUM: case LIR_VINSERT_LOW:
        case LIR_FMIN_SELECT: case LIR_FMAX_SELECT:
        case LIR_VPCM_DECODE: case LIR_VPCM_STEREO: case LIR_VPCM_INTERLEAVE:
        case LIR_VPCM_PACK: case LIR_VPEAK_ACCUM:
        case LIR_VBYTE_WIDEN: case LIR_VBYTE_PACK:
        case LIR_VF32_OUTSIDE_I32: case LIR_VF32_INDEX_LOAD: case LIR_VTRUNC_BYTE: case LIR_VPIXEL_STORE:
        case LIR_VBYTE_WEIGHTED: case LIR_VBYTE_SUM_ACC: case LIR_VBYTE_EXTREME:
            break;
        default:
            ins.b = SC_VREG_NONE;
            break;
    }
    if (ins.op != LIR_CALL && ins.op != LIR_CALL_INDIRECT &&
        ins.op != LIR_CKD_ADD && ins.op != LIR_CKD_SUB && ins.op != LIR_CKD_MUL) {
        ins.dst2 = SC_VREG_NONE;
    }
    sc_lir_append(bb, ins);
}

static void lir_jmp(ScLirLower *lc, uint32_t target) {
    ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb];
    if (bb->term.kind == LIR_TERM_NONE) {
        bb->term = (ScLirTerm){ .kind = LIR_TERM_JMP, .target = target, .location.span = lc->span };
    }
}

static void lir_jnz(ScLirLower *lc, uint32_t cond, uint32_t t_bb, uint32_t f_bb) {
    ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb];
    if (bb->term.kind == LIR_TERM_NONE) {
        bb->term = (ScLirTerm){ .kind = LIR_TERM_JNZ, .cond = cond, .target = t_bb, .false_target = f_bb,
                                .location.span = lc->span };
    }
}

/* Scalar (or void) return through the C-ABI return register of this function. */
static void lir_ret(ScLirLower *lc, uint32_t val) {
    ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb];
    if (bb->term.kind != LIR_TERM_NONE) return;
    ScLirTerm t = { .kind = LIR_TERM_RET, .ret_val = val, .ret_val2 = SC_VREG_NONE, .location.span = lc->span };
    if (val != SC_VREG_NONE) {
        if (lc->sig.ret.pass == SC_PASS_DIRECT && !lc->sig.ret.is_aggregate && lc->sig.ret_loc_count == 1) {
            t.ret_locs[0] = lc->sig.ret_locs[0];
            t.ret_loc_count = 1;
        } else if (lc->sig.ret.pass == SC_PASS_VOID || lc->sig.ret.pass == SC_PASS_DIRECT) {
            /* void function (value ignored) or fall-off-the-end of an aggregate function */
            t.ret_val = SC_VREG_NONE;
        } else {
            t.ret_locs[0] = lc->sig.sret_ret_loc;
            t.ret_loc_count = 1;
        }
    }
    bb->term = t;
}

/* Aggregate return: `buf` is an 8-byte padded buffer holding the value. */
static void lir_ret_mem(ScLirLower *lc, uint32_t buf) {
    ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb];
    if (bb->term.kind != LIR_TERM_NONE) return;
    ScLirTerm t = { .kind = LIR_TERM_RET, .ret_val = buf, .ret_val2 = SC_VREG_NONE, .location.span = lc->span };
    t.ret_loc_count = lc->sig.ret_loc_count;
    for (uint8_t p = 0; p < lc->sig.ret_loc_count; ++p) t.ret_locs[p] = lc->sig.ret_locs[p];
    bb->term = t;
}

static void lir_push_var(ScLirLower *lc, ScSymId name, uint32_t slot, uint8_t sz) {
    if (lc->var_count >= lc->var_cap) {
        size_t nc = lc->var_cap == 0 ? 32 : lc->var_cap * 2;
        ScLirVar *nv = realloc(lc->vars, nc * sizeof(ScLirVar));
        if (nv == nullptr) abort();
        lc->vars = nv;
        lc->var_cap = nc;
    }
    lc->vars[lc->var_count++] = (ScLirVar){
        .name = name,
        .slot_vreg = slot,
        .size_bytes = sz,
        .scope_depth = lc->scope_depth,
    };
}

static void lir_debug_var(ScLirLower *lc, ScSymId name, ScType *type, ScSpan decl,
                          uint32_t slot, bool parameter, bool in_data, uint32_t data_offset, bool has_initializer) {
    if (lc->debug_scope == nullptr || name == SC_SYM_NONE) return;
    ScLirDebugVar *var = sc_arena_alloc(lc->arena, ScLirDebugVar);
    uint8_t count = sc_layout_of(lc->target, type).size == 16 ? 2 : 1;
    *var = (ScLirDebugVar){
        .name = name, .type = type, .decl = decl, .scope = lc->debug_scope, .slot = slot,
        .live_index = lc->fn->debug_value_count, .data_offset = data_offset, .value_count = count,
        .parameter = parameter, .in_data = in_data, .has_initializer = has_initializer,
        .values = { { .vreg = SC_VREG_NONE }, { .vreg = SC_VREG_NONE } },
    };
    lc->fn->debug_value_count += count;
    *lc->next_debug_var = var;
    lc->next_debug_var = &var->next;
}

static const ScLirVar *lir_lookup_var(const ScLirLower *lc, ScSymId name) {
    for (size_t i = lc->var_count; i > 0; --i) {
        if (lc->vars[i - 1].name == name) {
            return &lc->vars[i - 1];
        }
    }
    return nullptr;
}

static uint8_t lir_scalar_size(const ScTargetInfo *target, ScType *ty) {
    if (ty == nullptr) return 8;
    ScLayout l = sc_layout_of(target, ty);
    if (l.size == 1 || l.size == 2 || l.size == 4 || l.size == 8) {
        return (uint8_t)l.size;
    }
    return 8;
}

static bool lir_is_float(const ScType *ty) {
    return ty != nullptr && ty->kind == SC_TY_PRIM &&
           (ty->prim == SC_PRIM_F32 || ty->prim == SC_PRIM_F64);
}

static bool lir_is_f32(const ScType *ty) {
    return ty != nullptr && ty->kind == SC_TY_PRIM && ty->prim == SC_PRIM_F32;
}

/* M5c: plain char follows the target (unsigned on AArch64 Linux). */
static bool lir_is_unsigned(const ScTargetInfo *t, const ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->kind == SC_TY_PTR) return true;
    if (ty->kind != SC_TY_PRIM) return false;
    switch (ty->prim) {
        case SC_PRIM_BOOL:
        case SC_PRIM_U8:
        case SC_PRIM_U16:
        case SC_PRIM_U32:
        case SC_PRIM_ULONG:
        case SC_PRIM_ULLONG: /* M5c: was missing, so unsigned long long divided signed */
        case SC_PRIM_U64:
        case SC_PRIM_USIZE:
            return true;
        case SC_PRIM_CHAR:
            return t != nullptr && !t->char_is_signed;
        default:
            return false;
    }
}

static uint32_t lir_canon_bits(ScLirLower *lc, uint32_t v, uint32_t bits, bool is_u);
static uint32_t lir_k(ScLirLower *lc, int64_t v);
static const ScStructField *lir_bitfield_of(const ScExpr *e);

/* M5c: integer (or enum) scalar whose register form is canonicalized. */
static bool lir_is_int_like(const ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->kind == SC_TY_ENUM) return true;
    return ty->kind == SC_TY_PRIM && !lir_is_float(ty) && ty->prim != SC_PRIM_VOID;
}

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
} LirCTy;

static bool lir_cty_arith_int(LirCTy c) { return c.kind == LIR_C_INT || c.kind == LIR_C_BOOL; }

static LirCTy lir_cty_of_type(const ScTargetInfo *t, const ScType *ty) {
    if (ty == nullptr) return (LirCTy){ LIR_C_OTHER, 64, false };
    if (lir_is_float(ty)) return (LirCTy){ LIR_C_FLOAT, lir_is_f32(ty) ? 32 : 64, false };
    if (ty->kind == SC_TY_PRIM && ty->prim == SC_PRIM_BOOL) return (LirCTy){ LIR_C_BOOL, 8, true };
    if (lir_is_int_like(ty)) {
        return (LirCTy){ LIR_C_INT, (uint32_t)lir_scalar_size(t, (ScType *)ty) * 8u, lir_is_unsigned(t, ty) };
    }
    return (LirCTy){ LIR_C_OTHER, 64, lir_is_unsigned(t, ty) };
}

/* integer promotion: bool and every type narrower than int become int */
static LirCTy lir_cty_promote(LirCTy c) {
    if (c.kind == LIR_C_BOOL || (c.kind == LIR_C_INT && c.bits < 32)) return (LirCTy){ LIR_C_INT, 32, false };
    return c;
}

/* usual arithmetic conversions of two promoted integer types; a 64-bit signed
 * type represents every 32-bit value, so mixed widths keep the wider signedness */
static LirCTy lir_cty_common(LirCTy a, LirCTy b) {
    a = lir_cty_promote(a);
    b = lir_cty_promote(b);
    if (a.bits == b.bits) return (LirCTy){ LIR_C_INT, a.bits, a.is_u || b.is_u };
    return a.bits > b.bits ? a : b;
}

static LirCTy lir_cty_impl(ScLirLower *lc, const ScExpr *e);

static LirCTy lir_cty(ScLirLower *lc, const ScExpr *e) {
    if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) {
        return (LirCTy){ LIR_C_OTHER, 64, false };
    }
    LirCTy result = lir_cty_impl(lc, e);
    sc_recursion_leave(lc->diag);
    return result;
}

static ScLirOp lir_fp_binary_op(ScTokKind op) {
    switch (op) {
        case SC_TOK_PLUS:  return LIR_FADD;
        case SC_TOK_MINUS: return LIR_FSUB;
        case SC_TOK_STAR:  return LIR_FMUL;
        case SC_TOK_SLASH: return LIR_FDIV;
        default:           return LIR_NOP;
    }
}

static bool lir_both_f32(LirCTy a, LirCTy b) {
    return a.kind == LIR_C_FLOAT && a.bits == 32 && b.kind == LIR_C_FLOAT && b.bits == 32;
}

static LirCTy lir_cty_impl(ScLirLower *lc, const ScExpr *e) {
    const ScTargetInfo *t = lc->target;
    if (e->kind == SC_EXPR_BINARY) {
        ScTokKind op = e->binary.op;
        switch (op) {
            case SC_TOK_EQEQ: case SC_TOK_BANG_EQ: case SC_TOK_LT: case SC_TOK_LT_EQ:
            case SC_TOK_GT: case SC_TOK_GT_EQ: case SC_TOK_AMPAMP: case SC_TOK_PIPEPIPE:
                return (LirCTy){ LIR_C_INT, 32, false };
            case SC_TOK_PLUS: case SC_TOK_MINUS: case SC_TOK_STAR: case SC_TOK_SLASH:
            case SC_TOK_PERCENT: case SC_TOK_AMP: case SC_TOK_PIPE: case SC_TOK_CARET: {
                LirCTy a = lir_cty(lc, e->binary.lhs), b = lir_cty(lc, e->binary.rhs);
                if (lir_both_f32(a, b) && lir_fp_binary_op(op) != LIR_NOP) return a;
                if (a.kind == LIR_C_FLOAT || b.kind == LIR_C_FLOAT) return (LirCTy){ LIR_C_FLOAT, 64, false };
                if (lir_cty_arith_int(a) && lir_cty_arith_int(b)) return lir_cty_common(a, b);
                break;
            }
            case SC_TOK_LSHIFT: case SC_TOK_RSHIFT: {
                LirCTy a = lir_cty(lc, e->binary.lhs);
                if (lir_cty_arith_int(a)) return lir_cty_promote(a);
                break;
            }
            default:
                break; /* assignments have the left operand's type */
        }
        return lir_cty_of_type(t, e->ty);
    }
    if (e->kind == SC_EXPR_UNARY) {
        switch (e->unary.op) {
            case SC_TOK_BANG:
                return (LirCTy){ LIR_C_INT, 32, false };
            case SC_TOK_MINUS: case SC_TOK_PLUS: case SC_TOK_TILDE: {
                LirCTy a = lir_cty(lc, e->unary.operand);
                if (lir_cty_arith_int(a)) return lir_cty_promote(a);
                if (a.kind == LIR_C_FLOAT) return a;
                break;
            }
            default:
                break;
        }
        return lir_cty_of_type(t, e->ty);
    }
    if (e->kind == SC_EXPR_TERNARY) {
        LirCTy a = lir_cty(lc, e->ternary.then_expr), b = lir_cty(lc, e->ternary.else_expr);
        if ((a.kind == LIR_C_FLOAT && (b.kind == LIR_C_FLOAT || lir_cty_arith_int(b))) ||
            (b.kind == LIR_C_FLOAT && lir_cty_arith_int(a))) {
            return (LirCTy){ LIR_C_FLOAT, 64, false };
        }
        if (lir_cty_arith_int(a) && lir_cty_arith_int(b)) return lir_cty_common(a, b);
        return lir_cty_of_type(t, e->ty);
    }
    const ScStructField *bf = lir_bitfield_of(e);
    if (bf != nullptr) {
        /* M5c: a bitfield declared with a type of at most 32 bits is an N-bit
         * value, so integer promotion turns `unsigned x : 5` into int (C23
         * 6.3.1.1). Wider declared types keep the declared type (as Clang does;
         * Backend A casts such reads so GCC's width-typed arithmetic matches). */
        LirCTy d = lir_cty_of_type(t, e->ty);
        if (d.kind == LIR_C_INT && d.bits <= 32 && bf->bit_width < d.bits) {
            return (LirCTy){ LIR_C_INT, bf->bit_width, d.is_u };
        }
        return d;
    }
    return lir_cty_of_type(t, e->ty);
}

/* every value of `from` is representable in `to` (so the register is unchanged) */
static bool lir_cty_fits(LirCTy from, LirCTy to) {
    if (from.kind == LIR_C_BOOL) return true;
    if (from.kind != LIR_C_INT) return false;
    if (from.bits < to.bits) return from.is_u || !to.is_u;
    return from.bits == to.bits && from.is_u == to.is_u;
}

static uint32_t lir_op2(ScLirLower *lc, ScLirOp op, uint32_t a, uint32_t b);

/* M5d: (double)u64. LIR_I2F is signed (cvtsi2sd / scvtf), so values >= 2^63
 * are halved with the low bit kept as a sticky bit, converted, and doubled:
 * one rounding, the same result as C's correctly rounded conversion. */
static uint32_t lir_u64_to_f64(ScLirLower *lc, uint32_t v) {
    uint32_t slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = slot, .imm = 8 });
    uint32_t big_bb = lir_add_bb(lc->fn), small_bb = lir_add_bb(lc->fn), join_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_op2(lc, LIR_CMP_LT, v, lir_k(lc, 0)), big_bb, small_bb);

    lc->cur_bb = small_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = lir_op2(lc, LIR_I2F, v, SC_VREG_NONE), .size_bytes = 8 });
    lir_jmp(lc, join_bb);

    lc->cur_bb = big_bb;
    uint32_t half = lir_op2(lc, LIR_OR, lir_op2(lc, LIR_SHR, v, lir_k(lc, 1)), lir_op2(lc, LIR_AND, v, lir_k(lc, 1)));
    uint32_t hf = lir_op2(lc, LIR_I2F, half, SC_VREG_NONE);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = lir_op2(lc, LIR_FADD, hf, hf), .size_bytes = 8 });
    lir_jmp(lc, join_bb);

    lc->cur_bb = join_bb;
    uint32_t r = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = r, .a = slot, .size_bytes = 8 });
    return r;
}

/* M5d: (uint64_t)double. LIR_F2I is signed, which gives INT64_MIN (x86-64) or
 * INT64_MAX (AArch64) at and above 2^63; those values convert from v - 2^63
 * with the top bit set back. */
static uint32_t lir_f64_to_u64(ScLirLower *lc, uint32_t v) {
    uint32_t two63 = lir_k(lc, 0x43E0000000000000LL); /* bits of 9223372036854775808.0 */
    uint32_t slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = slot, .imm = 8 });
    uint32_t big_bb = lir_add_bb(lc->fn), small_bb = lir_add_bb(lc->fn), join_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_op2(lc, LIR_FCMP_GE, v, two63), big_bb, small_bb);

    lc->cur_bb = small_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = lir_op2(lc, LIR_F2I, v, SC_VREG_NONE), .size_bytes = 8 });
    lir_jmp(lc, join_bb);

    lc->cur_bb = big_bb;
    uint32_t low = lir_op2(lc, LIR_F2I, lir_op2(lc, LIR_FSUB, v, two63), SC_VREG_NONE);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = lir_op2(lc, LIR_XOR, low, lir_k(lc, INT64_MIN)), .size_bytes = 8 });
    lir_jmp(lc, join_bb);

    lc->cur_bb = join_bb;
    uint32_t r = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = r, .a = slot, .size_bytes = 8 });
    return r;
}

/*
 * C conversion of a register value between C types. Before v5.2.0 integer
 * conversions were register no-ops, so `(uint8_t)x` kept the high bits.
 */
static uint32_t lir_convert(ScLirLower *lc, uint32_t v, LirCTy from, LirCTy to) {
    if (to.kind == LIR_C_FLOAT) {
        if (from.kind == LIR_C_FLOAT) return v;
        if (from.kind == LIR_C_INT && from.bits >= 64 && from.is_u) return lir_u64_to_f64(lc, v);
        uint32_t r = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_I2F, .dst = r, .a = v });
        return r;
    }
    if (to.kind == LIR_C_BOOL) {
        if (from.kind == LIR_C_BOOL) return v;
        uint32_t r = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = from.kind == LIR_C_FLOAT ? LIR_FCMP_NE : LIR_CMP_NE,
                                  .dst = r, .a = v, .b = lir_k(lc, 0) });
        return r;
    }
    if (from.kind == LIR_C_FLOAT) {
        if (to.kind == LIR_C_INT && to.bits >= 64 && to.is_u) return lir_f64_to_u64(lc, v);
        uint32_t r = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_F2I, .dst = r, .a = v });
        v = r;
        from = (LirCTy){ LIR_C_INT, 64, false };
    }
    if (to.kind != LIR_C_INT || to.bits >= 64) return v;
    if (lir_cty_fits(from, to)) return v;
    return lir_canon_bits(lc, v, to.bits, to.is_u);
}

/* Converts the value of expression `src` (nullptr: of unknown type) to `to`. */
static uint32_t lir_coerce(ScLirLower *lc, uint32_t v, const ScExpr *src, const ScType *to) {
    LirCTy from = src != nullptr ? lir_cty(lc, src) : (LirCTy){ LIR_C_OTHER, 64, false };
    return lir_convert(lc, v, from, lir_cty_of_type(lc->target, to));
}

static void lir_emit_zero_bytes(ScLirLower *lc, uint32_t dst_addr, uint64_t byte_len) {
    if (byte_len == 0) return;
    uint32_t zero = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = zero, .imm = 0 });
    if (byte_len <= 128) {
        uint64_t off = 0;
        while (off < byte_len) {
            uint8_t chunk = (byte_len - off >= 8) ? 8 : ((byte_len - off >= 4) ? 4 : ((byte_len - off >= 2) ? 2 : 1));
            uint32_t dp = dst_addr;
            if (off > 0) {
                uint32_t ov = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = ov, .imm = (int64_t)off });
                dp = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = dst_addr, .b = ov });
            }
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = zero, .size_bytes = chunk });
            off += chunk;
        }
        return;
    }
    /* Compact byte-zeroing loop for large arrays/structs */
    uint32_t idx_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = idx_slot, .imm = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = idx_slot, .b = zero, .size_bytes = 8 });
    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t i_v = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = i_v, .a = idx_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t len_v = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = len_v, .imm = (int64_t)byte_len });
    uint32_t cond = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = i_v, .b = len_v });
    lir_jnz(lc, cond, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t p_v = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = p_v, .a = dst_addr, .b = i_v });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = p_v, .b = zero, .size_bytes = 1 });
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = i_v, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = idx_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
}

static void lir_emit_copy_bytes(ScLirLower *lc, uint32_t dst_addr, uint32_t src_addr, uint64_t byte_len) {
    uint64_t off = 0;
    while (off < byte_len) {
        uint8_t chunk = (byte_len - off >= 8) ? 8 : ((byte_len - off >= 4) ? 4 : ((byte_len - off >= 2) ? 2 : 1));
        uint32_t sp = src_addr;
        uint32_t dp = dst_addr;
        if (off > 0) {
            uint32_t ov = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = ov, .imm = (int64_t)off });
            sp = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = sp, .a = src_addr, .b = ov });
            dp = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = dst_addr, .b = ov });
        }
        uint32_t v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = v, .a = sp, .size_bytes = chunk, .is_unsigned = true });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = v, .size_bytes = chunk });
        off += chunk;
    }
}

/* ---------------------------------------------------------------------------
 * M5b: C23 bitfield access.
 *
 * A bitfield is read and written through exactly the bytes its bits occupy
 * ([bit_offset / 8, (bit_offset + width - 1) / 8]), assembled little-endian from
 * 4/2/1-byte pieces. Neighbouring non-bitfield members never share those bytes,
 * so a read-modify-write can never touch them.
 * ------------------------------------------------------------------------- */

static uint32_t lir_addr_off(ScLirLower *lc, uint32_t base, uint64_t off);

static const ScStructField *lir_bitfield_of(const ScExpr *e) {
    if (e == nullptr || e->kind != SC_EXPR_MEMBER) return nullptr;
    const ScType *bt = e->member.base->ty;
    if (bt == nullptr) return nullptr;
    if (e->member.is_arrow && bt->kind == SC_TY_PTR) bt = bt->ptr.inner;
    if (bt == nullptr || bt->kind != SC_TY_STRUCT) return nullptr;
    for (size_t i = 0; i < bt->record->field_count; ++i) {
        if (bt->record->fields[i].name == e->member.field) {
            return bt->record->fields[i].is_bitfield ? &bt->record->fields[i] : nullptr;
        }
    }
    return nullptr;
}

static bool lir_bf_is_signed(const ScTargetInfo *t, const ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->kind == SC_TY_BITINT) return !ty->bitint.is_unsigned;
    if (ty->kind != SC_TY_PRIM) return false;
    switch (ty->prim) {
        case SC_PRIM_CHAR:  return t->char_is_signed;
        case SC_PRIM_I8:    case SC_PRIM_I16: case SC_PRIM_I32: case SC_PRIM_I64:
        case SC_PRIM_LONG:  case SC_PRIM_LLONG: case SC_PRIM_ISIZE:
            return true;
        default:
            return false;
    }
}

static uint32_t lir_k(ScLirLower *lc, int64_t v) {
    uint32_t r = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = v });
    return r;
}

static uint32_t lir_op2(ScLirLower *lc, ScLirOp op, uint32_t a, uint32_t b) {
    uint32_t r = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = op, .dst = r, .a = a, .b = b });
    return r;
}

/* M5c: branch to a trap block unless `ok` is non-zero. */
static void lir_trap_unless(ScLirLower *lc, uint32_t ok) {
    uint32_t ok_bb = lir_add_bb(lc->fn);
    uint32_t trap_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, ok, ok_bb, trap_bb);
    lc->cur_bb = trap_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_TRAP });
    lir_jmp(lc, ok_bb);
    lc->cur_bb = ok_bb;
}

/* M5d: maps `len` bytes for an arena chunk and traps if the mapping failed
 * (a raw Linux syscall returns -errno; the PE/Mach-O shims return 0). */
static uint32_t lir_arena_map(ScLirLower *lc, uint32_t len) {
    uint32_t base = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_MMAP, .dst = base, .a = len });
    uint32_t biased = lir_op2(lc, LIR_ADD, base, lir_k(lc, 4095));
    lir_trap_unless(lc, lir_op2(lc, LIR_UCMP_GE, biased, lir_k(lc, 4096)));
    return base;
}

/* Width in bits of an integer operand after C integer promotion (int is 32 bits). */
static uint32_t lir_promoted_bits(const ScTargetInfo *t, const ScType *ty) {
    uint32_t sz = lir_scalar_size(t, (ScType *)ty);
    return sz <= 4 ? 32 : sz * 8;
}

/* M5c: signedness after integer promotion (bool, u8 and u16 promote to int). */
static bool lir_promoted_unsigned(const ScTargetInfo *t, const ScType *ty) {
    return lir_is_unsigned(t, ty) && lir_scalar_size(t, (ScType *)ty) >= 4;
}

/* M5c: canonical register form of an N-bit value (sign- or zero-extended to 64). */
static uint32_t lir_canon_bits(ScLirLower *lc, uint32_t v, uint32_t bits, bool is_u) {
    if (bits == 0 || bits >= 64) return v;
    uint32_t sh = lir_op2(lc, LIR_SHL, v, lir_k(lc, (int64_t)(64 - bits)));
    return lir_op2(lc, is_u ? LIR_SHR : LIR_SAR, sh, lir_k(lc, (int64_t)(64 - bits)));
}

/* M5c: converts a canonical operand of C type `from` to the common type `c`.
 * Only (promoted) signed int -> unsigned int changes the register; every other
 * integer conversion to the common type keeps the canonical 64-bit form. */
static uint32_t lir_to_common(ScLirLower *lc, uint32_t v, LirCTy from, LirCTy c) {
    if (c.bits != 32 || !c.is_u || lir_cty_promote(from).is_u) return v;
    return lir_canon_bits(lc, v, 32, true);
}

/* M5c (Q13): `a / b` and `a % b` trap on b == 0 and, for signed operands, on
 * MIN / -1 at the promoted width. Same rule as Backend A. */
static void lir_check_divisor(ScLirLower *lc, uint32_t a, uint32_t b, bool is_unsigned, uint32_t bits) {
    lir_trap_unless(lc, lir_op2(lc, LIR_CMP_NE, b, lir_k(lc, 0)));
    if (is_unsigned) return;
    int64_t min = bits >= 64 ? INT64_MIN : -(INT64_C(1) << (bits - 1));
    uint32_t b_neg1 = lir_op2(lc, LIR_CMP_EQ, b, lir_k(lc, -1));
    uint32_t a_min = lir_op2(lc, LIR_CMP_EQ, a, lir_k(lc, min));
    uint32_t bad = lir_op2(lc, LIR_AND, b_neg1, a_min);
    lir_trap_unless(lc, lir_op2(lc, LIR_CMP_EQ, bad, lir_k(lc, 0)));
}

/* M5c: --trap-overflow for arithmetic evaluated in 32-bit `int` (C promotion).
 * The LIR op runs in 64 bits, so overflow means the result no longer equals
 * its own sign-extended low half. 64-bit operations use the op's trap_ovf flag. */
static void lir_trap_ovf_narrow(ScLirLower *lc, uint32_t r, uint32_t bits) {
    if (!lc->prog->trap_overflow || bits != 32) return;
    uint32_t ext = lir_op2(lc, LIR_SAR, lir_op2(lc, LIR_SHL, r, lir_k(lc, 32)), lir_k(lc, 32));
    lir_trap_unless(lc, lir_op2(lc, LIR_CMP_EQ, r, ext));
}

/* M5c (Q13): shift counts must be in [0, promoted width). */
static void lir_check_shift(ScLirLower *lc, uint32_t b, uint32_t bits) {
    /* unsigned compare folds the negative case into the upper bound */
    lir_trap_unless(lc, lir_op2(lc, LIR_UCMP_LT, b, lir_k(lc, bits)));
}

static uint8_t lir_bf_piece(uint32_t remaining) {
    return remaining >= 8 ? 8 : (remaining >= 4 ? 4 : (remaining >= 2 ? 2 : 1));
}

static void lir_bf_span(const ScStructField *sf, uint64_t *byte_lo, uint32_t *span, uint32_t *shift) {
    *byte_lo = sf->bit_offset / 8;
    *shift = sf->bit_offset % 8;
    *span = (uint32_t)((sf->bit_offset + sf->bit_width - 1) / 8 - *byte_lo + 1);
}

static uint32_t lir_bf_load_word(ScLirLower *lc, uint32_t base, uint64_t byte_lo, uint32_t span) {
    uint32_t acc = SC_VREG_NONE;
    for (uint32_t pos = 0; pos < span;) {
        uint8_t piece = lir_bf_piece(span - pos);
        uint32_t addr = lir_addr_off(lc, base, byte_lo + pos);
        uint32_t v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = v, .a = addr, .size_bytes = piece, .is_unsigned = true });
        if (pos > 0) v = lir_op2(lc, LIR_SHL, v, lir_k(lc, (int64_t)pos * 8));
        acc = (acc == SC_VREG_NONE) ? v : lir_op2(lc, LIR_OR, acc, v);
        pos += piece;
    }
    return acc;
}

static void lir_bf_store_word(ScLirLower *lc, uint32_t base, uint64_t byte_lo, uint32_t span, uint32_t word) {
    for (uint32_t pos = 0; pos < span;) {
        uint8_t piece = lir_bf_piece(span - pos);
        uint32_t addr = lir_addr_off(lc, base, byte_lo + pos);
        uint32_t v = pos > 0 ? lir_op2(lc, LIR_SHR, word, lir_k(lc, (int64_t)pos * 8)) : word;
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = addr, .b = v, .size_bytes = piece });
        pos += piece;
    }
}

/* Sign- or zero-extend the low `width` bits of v (after shifting right by `shift`). */
static uint32_t lir_bf_extract(ScLirLower *lc, uint32_t v, uint32_t shift, uint32_t width, bool is_signed) {
    if (is_signed) {
        uint32_t up = 64 - shift - width;
        if (up > 0) v = lir_op2(lc, LIR_SHL, v, lir_k(lc, up));
        if (width < 64) v = lir_op2(lc, LIR_SAR, v, lir_k(lc, 64 - width));
        return v;
    }
    if (shift > 0) v = lir_op2(lc, LIR_SHR, v, lir_k(lc, shift));
    if (width < 64) v = lir_op2(lc, LIR_AND, v, lir_k(lc, (int64_t)((UINT64_C(1) << width) - 1)));
    return v;
}

static uint32_t lir_bf_read(ScLirLower *lc, uint32_t base, const ScStructField *sf) {
    uint64_t byte_lo = 0;
    uint32_t span = 0, shift = 0;
    lir_bf_span(sf, &byte_lo, &span, &shift);
    uint32_t word = lir_bf_load_word(lc, base, byte_lo, span);
    return lir_bf_extract(lc, word, shift, sf->bit_width, lir_bf_is_signed(lc->target, sf->type));
}

/* Store `val` into the bitfield; returns the value the bitfield now holds. */
static uint32_t lir_bf_write(ScLirLower *lc, uint32_t base, const ScStructField *sf, uint32_t val) {
    if (sf->type != nullptr && sf->type->kind == SC_TY_PRIM && sf->type->prim == SC_PRIM_BOOL) {
        val = lir_op2(lc, LIR_CMP_NE, val, lir_k(lc, 0));
    }
    uint64_t byte_lo = 0;
    uint32_t span = 0, shift = 0;
    lir_bf_span(sf, &byte_lo, &span, &shift);
    uint32_t w = sf->bit_width;
    uint64_t mask = w >= 64 ? ~UINT64_C(0) : ((UINT64_C(1) << w) - 1);
    uint32_t word = lir_bf_load_word(lc, base, byte_lo, span);
    uint32_t kept = lir_op2(lc, LIR_AND, word, lir_k(lc, (int64_t)~(mask << shift)));
    uint32_t bits = lir_op2(lc, LIR_AND, val, lir_k(lc, (int64_t)mask));
    if (shift > 0) bits = lir_op2(lc, LIR_SHL, bits, lir_k(lc, shift));
    lir_bf_store_word(lc, base, byte_lo, span, lir_op2(lc, LIR_OR, kept, bits));
    return lir_bf_extract(lc, val, 0, w, lir_bf_is_signed(lc->target, sf->type));
}

/* Address of the struct a bitfield member expression lives in. */
static uint32_t lir_lower_lvalue_addr(ScLirLower *lc, const ScExpr *e);
static uint32_t lir_bf_base(ScLirLower *lc, const ScExpr *member);

static uint32_t lir_lower_expr(ScLirLower *lc, const ScExpr *e);
static uint32_t lir_emit_strlen(ScLirLower *lc, uint32_t s_ptr);
static bool lir_is_aggregate_ty(const ScType *ty);
static uint32_t lir_lower_call(ScLirLower *lc, const ScExpr *e, uint32_t *out_dst2);
static void lir_lower_slice_pair(ScLirLower *lc, const ScExpr *e, uint32_t *out_ptr, uint32_t *out_len);
static void lir_init_into(ScLirLower *lc, uint32_t dst, const ScType *ty, const ScExpr *init);

static uint32_t lir_ptr_add(ScLirLower *lc, uint32_t base, uint64_t off) {
    return off == 0 ? base : lir_op2(lc, LIR_ADD, base, lir_k(lc, (int64_t)off));
}

/* Stores `value` (of declared type `ty`) at address `dst`: aggregates are
 * initialized in place or copied from their source, scalars converted. */
static void lir_store_value(ScLirLower *lc, uint32_t dst, const ScType *ty, const ScExpr *value) {
    if (ty == nullptr || value == nullptr) return; /* rejected by typeck (SC0228); never lowered */
    if (ty->kind == SC_TY_STRUCT || ty->kind == SC_TY_ARRAY) {
        if (value->kind == SC_EXPR_INIT_LIST) {
            lir_init_into(lc, dst, ty, value);
            return;
        }
        uint64_t sz = sc_layout_of(lc->target, (ScType *)ty).size;
        uint32_t src = value->kind == SC_EXPR_CALL ? lir_lower_call(lc, value, nullptr)
                                                   : lir_lower_lvalue_addr(lc, value);
        if (src != SC_VREG_NONE) lir_emit_copy_bytes(lc, dst, src, sz);
        return;
    }
    if (ty->kind == SC_TY_SLICE) {
        uint32_t p = SC_VREG_NONE, n = SC_VREG_NONE;
        lir_lower_slice_pair(lc, value, &p, &n);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dst, .b = p, .size_bytes = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_ptr_add(lc, dst, 8), .b = n, .size_bytes = 8 });
        return;
    }
    uint32_t v = lir_coerce(lc, lir_lower_expr(lc, value), value, ty);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dst, .b = v, .size_bytes = lir_scalar_size(lc->target, (ScType *)ty),
                              .is_f32 = lir_is_f32(ty) });
}

/* M5d: initializes the aggregate at `dst` from a brace list. Shared by
 * declarations and compound literals in rvalue position; before v5.3.0 a
 * compound literal assigned, passed or returned lowered to a constant 0, so
 * `v = (struct S){ ... }` stored zeros. */
static void lir_init_into_impl(ScLirLower *lc, uint32_t dst, const ScType *ty, const ScExpr *init);

static void lir_init_into(ScLirLower *lc, uint32_t dst, const ScType *ty, const ScExpr *init) {
    if (init == nullptr || !sc_recursion_enter(lc->diag, init->span)) return;
    lir_init_into_impl(lc, dst, ty, init);
    sc_recursion_leave(lc->diag);
}

static void lir_init_into_impl(ScLirLower *lc, uint32_t dst, const ScType *ty, const ScExpr *init) {
    uint64_t sz = sc_layout_of(lc->target, (ScType *)ty).size;
    if (ty->kind == SC_TY_ARRAY) {
        if (init->init_list.count < ty->array.len) lir_emit_zero_bytes(lc, dst, sz);
        uint64_t elem_sz = sc_layout_of(lc->target, ty->array.elem).size;
        for (size_t i = 0; i < init->init_list.count && i < ty->array.len; ++i) {
            lir_store_value(lc, lir_ptr_add(lc, dst, i * elem_sz), ty->array.elem, init->init_list.items[i].value);
        }
        return;
    }
    const ScStructInfo *si = ty->record;
    bool has_bf = false;
    for (size_t k = 0; k < si->field_count; ++k) has_bf = has_bf || si->fields[k].is_bitfield;
    if (has_bf || init->init_list.count < si->field_count) lir_emit_zero_bytes(lc, dst, sz);
    size_t next_field = 0;
    for (size_t i = 0; i < init->init_list.count; ++i) {
        const ScInitItem *it = &init->init_list.items[i];
        size_t fi = sc_init_field(si, it->field_name, &next_field);
        if (fi >= si->field_count) continue;
        const ScStructField *sf = &si->fields[fi];
        if (sf->is_bitfield) {
            uint32_t v = lir_coerce(lc, lir_lower_expr(lc, it->value), it->value, sf->type);
            (void)lir_bf_write(lc, dst, sf, v);
            continue;
        }
        lir_store_value(lc, lir_ptr_add(lc, dst, sf->byte_offset), sf->type, it->value);
    }
}

static uint32_t lir_bf_base(ScLirLower *lc, const ScExpr *member) {
    return member->member.is_arrow ? lir_lower_expr(lc, member->member.base)
                                   : lir_lower_lvalue_addr(lc, member->member.base);
}

static uint32_t lir_scale_index(ScLirLower *lc, uint32_t idx, uint64_t elem_sz) {
    if (elem_sz == 1) return idx;
    if (elem_sz > 1 && (elem_sz & (elem_sz - 1)) == 0) {
        int64_t sh = 0;
        uint64_t t = elem_sz;
        while (t > 1) { t >>= 1; sh++; }
        uint32_t sh_v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = sh_v, .imm = sh });
        uint32_t off_v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_SHL, .dst = off_v, .a = idx, .b = sh_v });
        return off_v;
    }
    uint32_t sz_v = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = sz_v, .imm = (int64_t)elem_sz });
    uint32_t off_v = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = off_v, .a = idx, .b = sz_v });
    return off_v;
}

/* M6a provides the bounds_elided fact on the typed index. Both array
 * and slice lowering call this only when the proof is absent. */
static void lir_emit_index_check(ScLirLower *lc, uint32_t idx, uint32_t len) {
    uint32_t ok = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = ok, .a = idx, .b = len });
    uint32_t success = lir_add_bb(lc->fn);
    uint32_t trap = lir_add_bb(lc->fn);
    lir_jnz(lc, ok, success, trap);
    lc->cur_bb = trap;
    lir_emit(lc, (ScLirInst){ .op = LIR_TRAP });
    lir_jmp(lc, success);
    lc->cur_bb = success;
}

static uint32_t lir_lower_lvalue_addr_impl(ScLirLower *lc, const ScExpr *e);

static void lir_note_volatile(ScLirFunc *fn, const ScExpr *e) {
    if (e->ty != nullptr && e->ty->is_volatile) fn->has_volatile_access = true;
    if (e->kind == SC_EXPR_MEMBER) {
        const ScType *base = e->member.base->ty;
        if (e->member.is_arrow && base != nullptr && base->kind == SC_TY_PTR) base = base->ptr.inner;
        if (base != nullptr && base->is_volatile) fn->has_volatile_access = true;
    }
}

static bool lir_slice_index_proven(const ScLirLower *lc, const ScExpr *e) {
    if (e->index.bounds_elided) return true;
    for (size_t i = 0; i < lc->guarded_index_count; ++i) {
        if (lc->guarded_indices[i] == e) return true;
    }
    return false;
}

static uint32_t lir_lower_lvalue_addr(ScLirLower *lc, const ScExpr *e) {
    if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) return SC_VREG_NONE;
    ScSpan saved = lc->span;
    if (e->span.file_id != SC_FILE_NONE) lc->span = e->span;
    lir_note_volatile(lc->fn, e);
    uint32_t result = lir_lower_lvalue_addr_impl(lc, e);
    lc->span = saved;
    sc_recursion_leave(lc->diag);
    return result;
}

static uint32_t lir_lower_lvalue_addr_impl(ScLirLower *lc, const ScExpr *e) {
    if (e->kind == SC_EXPR_IDENT) {
        const ScLirVar *v = lir_lookup_var(lc, e->ident);
        if (v != nullptr) return v->slot_vreg;
        const ScLirGlobalVar *gv = lir_lookup_global_var(lc, e->ident);
        if (gv != nullptr) {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_DATA_ADDR, .dst = r, .imm = (int64_t)gv->data_off });
            return r;
        }
        return SC_VREG_NONE;
    }
    if (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_STAR) {
        return lir_lower_expr(lc, e->unary.operand);
    }
    if (e->kind == SC_EXPR_INIT_LIST && e->ty != nullptr) {
        ScLayout lay = sc_layout_of(lc->target, e->ty);
        uint32_t tmp = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = tmp, .imm = (int64_t)(lay.size > 0 ? lay.size : 8) });
        if (e->ty->kind == SC_TY_STRUCT || e->ty->kind == SC_TY_ARRAY) {
            lir_init_into(lc, tmp, e->ty, e);
        } else if (e->init_list.count == 0) {
            lir_emit_zero_bytes(lc, tmp, lay.size);
        } else {
            lir_store_value(lc, tmp, e->ty, e->init_list.items[0].value);
        }
        return tmp;
    }
    if (e->kind == SC_EXPR_CALL && e->ty != nullptr &&
        (e->ty->kind == SC_TY_STRUCT || e->ty->kind == SC_TY_SLICE)) {
        return lir_lower_call(lc, e, nullptr); /* address of the call's result buffer */
    }
    if (e->kind == SC_EXPR_MEMBER) {
        uint32_t base_addr = e->member.is_arrow
                                 ? lir_lower_expr(lc, e->member.base)
                                 : lir_lower_lvalue_addr(lc, e->member.base);
        const ScType *bt = e->member.base->ty;
        if (bt != nullptr && bt->kind == SC_TY_PTR) bt = bt->ptr.inner;
        if (bt != nullptr && bt->kind == SC_TY_SLICE) {
            /* Slice `.len` lives at offset +8, `.ptr` at offset +0 */
            const char *fn = sc_intern_str(lc->intern, e->member.field);
            if (strcmp(fn, "len") == 0) {
                uint32_t eight = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = eight, .imm = 8 });
                uint32_t ptr_v = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ptr_v, .a = base_addr, .b = eight });
                return ptr_v;
            }
            return base_addr;
        }
        if (bt != nullptr && bt->kind == SC_TY_STRUCT) {
            for (size_t i = 0; i < bt->record->field_count; ++i) {
                if (bt->record->fields[i].name == e->member.field) {
                    uint64_t off = bt->record->fields[i].byte_offset;
                    if (off == 0) return base_addr;
                    uint32_t off_v = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = off_v, .imm = (int64_t)off });
                    uint32_t ptr_v = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ptr_v, .a = base_addr, .b = off_v });
                    return ptr_v;
                }
            }
        }
        return base_addr;
    }
    if (e->kind == SC_EXPR_INDEX) {
        uint32_t idx = lir_lower_expr(lc, e->index.index);
        if (e->index.base->ty != nullptr && e->index.base->ty->kind == SC_TY_SLICE) {
            uint32_t sl_addr = lir_lower_lvalue_addr(lc, e->index.base);
            uint32_t ptr_v = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ptr_v, .a = sl_addr, .size_bytes = 8, .is_unsigned = true });
            if (!lir_slice_index_proven(lc, e)) {
                uint32_t eight = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = eight, .imm = 8 });
                uint32_t len_addr = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = len_addr, .a = sl_addr, .b = eight });
                uint32_t len_v = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = len_v, .a = len_addr, .size_bytes = 8, .is_unsigned = true });
                lir_emit_index_check(lc, idx, len_v);
            }
            uint64_t elem_sz = sc_layout_of(lc->target, e->index.base->ty->slice.elem).size;
            uint32_t off_v = lir_scale_index(lc, idx, elem_sz);
            uint32_t elem_ptr = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = elem_ptr, .a = ptr_v, .b = off_v });
            return elem_ptr;
        }
        if (e->index.base->ty != nullptr && e->index.base->ty->kind == SC_TY_ARRAY) {
            uint32_t base_addr = lir_lower_lvalue_addr(lc, e->index.base);
            if (!e->index.bounds_elided) {
                /* Emit runtime unsigned bounds trap: if ((uint64_t)idx >= len) trap */
                uint32_t len_v = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = len_v, .imm = (int64_t)e->index.base->ty->array.len });
                lir_emit_index_check(lc, idx, len_v);
            }
            uint64_t elem_sz = sc_layout_of(lc->target, e->index.base->ty->array.elem).size;
            uint32_t off_v = lir_scale_index(lc, idx, elem_sz);
            uint32_t ptr_v = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ptr_v, .a = base_addr, .b = off_v });
            return ptr_v;
        }
        if (e->index.base->ty != nullptr && e->index.base->ty->kind == SC_TY_PTR) {
            if (e->index.crt_argc != nullptr && !e->index.bounds_elided) {
                lir_emit_index_check(lc, idx, lir_lower_expr(lc, e->index.crt_argc));
            }
            uint32_t ptr_v = lir_lower_expr(lc, e->index.base);
            if (e->index.cstr_bytes) lir_emit_index_check(lc, idx, lir_emit_strlen(lc, ptr_v));
            uint64_t elem_sz = sc_layout_of(lc->target, e->index.base->ty->ptr.inner).size;
            uint32_t off_v = lir_scale_index(lc, idx, elem_sz > 0 ? elem_sz : 1);
            uint32_t elem_ptr = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = elem_ptr, .a = ptr_v, .b = off_v });
            return elem_ptr;
        }
    }
    return SC_VREG_NONE;
}

static uint32_t lir_lower_expr_impl(ScLirLower *lc, const ScExpr *e);
static uint32_t lir_f64_to_f32(ScLirLower *lc, uint32_t v);
static uint32_t lir_f32_to_f64(ScLirLower *lc, uint32_t v);

static ScLirOp lir_f32_binary_op(ScLirLower *lc, const ScExpr *e) {
    if (e->kind != SC_EXPR_BINARY) return LIR_NOP;
    ScLirOp op = lir_fp_binary_op(e->binary.op);
    return op != LIR_NOP && lir_both_f32(lir_cty(lc, e->binary.lhs), lir_cty(lc, e->binary.rhs))
           ? op : LIR_NOP;
}

/* Keep homogeneous arithmetic in binary32 between the load and store.
 * Widening a signaling NaN at the load would quiet it before arithmetic. */
static uint32_t lir_lower_f32_operand(ScLirLower *lc, const ScExpr *e) {
    if (e->kind == SC_EXPR_INDEX) {
        uint32_t addr = lir_lower_lvalue_addr(lc, e);
        uint32_t bits = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = bits, .a = addr, .size_bytes = 4,
                                  .is_unsigned = true, .location.span = e->span });
        return bits;
    }
    ScLirOp op = lir_f32_binary_op(lc, e);
    if (op != LIR_NOP) {
        if (!sc_recursion_enter(lc->diag, e->span)) return SC_VREG_NONE;
        uint32_t a = lir_lower_f32_operand(lc, e->binary.lhs);
        uint32_t b = lir_lower_f32_operand(lc, e->binary.rhs);
        sc_recursion_leave(lc->diag);
        if (lc->diag->recursion_limit_exceeded) return SC_VREG_NONE;
        uint32_t r = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = op, .dst = r, .a = a, .b = b, .size_bytes = 4, .location.span = e->span });
        return r;
    }
    return lir_f64_to_f32(lc, lir_lower_expr(lc, e));
}

static uint32_t lir_lower_expr(ScLirLower *lc, const ScExpr *e) {
    if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) return SC_VREG_NONE;
    ScSpan saved = lc->span;
    if (e->span.file_id != SC_FILE_NONE) lc->span = e->span;
    lir_note_volatile(lc->fn, e);
    uint32_t result = lir_lower_expr_impl(lc, e);
    lc->span = saved;
    sc_recursion_leave(lc->diag);
    return result;
}

/* Exact small integer casts provide binary32 constants without a runtime
 * conversion, regardless of the active rounding mode. */
static bool lir_f32_select_literal(const ScExpr *e, int32_t *value) {
    if (e->kind != SC_EXPR_CAST || !lir_is_f32(e->ty)) return false;
    const ScExpr *operand = e->cast.expr;
    bool negative = operand->kind == SC_EXPR_UNARY && operand->unary.op == SC_TOK_MINUS;
    if (negative) operand = operand->unary.operand;
    if (operand->kind != SC_EXPR_INT || operand->int_lit.val > (UINT64_C(1) << 24) ||
        (negative && operand->int_lit.is_unsigned)) return false;
    *value = negative ? -(int32_t)operand->int_lit.val : (int32_t)operand->int_lit.val;
    return true;
}

static bool lir_same_select_operand(const ScExpr *a, const ScExpr *b) {
    if (a->kind != b->kind || a->ty == nullptr || b->ty == nullptr ||
        a->ty->is_volatile || b->ty->is_volatile) return false;
    switch (a->kind) {
        case SC_EXPR_IDENT:
            return a->vrp_binding != nullptr && a->vrp_binding == b->vrp_binding;
        case SC_EXPR_INT:
            return a->int_lit.val == b->int_lit.val && a->ty->kind == SC_TY_PRIM &&
                   b->ty->kind == SC_TY_PRIM && a->ty->prim == b->ty->prim;
        case SC_EXPR_FLOAT:
            return a->ty->kind == SC_TY_PRIM && b->ty->kind == SC_TY_PRIM &&
                   a->ty->prim == b->ty->prim && memcmp(&a->float_val, &b->float_val, sizeof(a->float_val)) == 0;
        case SC_EXPR_CAST: {
            int32_t x, y;
            return lir_f32_select_literal(a, &x) && lir_f32_select_literal(b, &y) && x == y;
        }
        default:
            return false;
    }
}

static uint32_t lir_select_fp_operand(ScLirLower *lc, const ScExpr *e, bool narrow) {
    int32_t literal;
    if (lir_f32_select_literal(e, &literal)) {
        if (narrow) {
            float value = (float)literal;
            uint32_t bits;
            memcpy(&bits, &value, sizeof(bits));
            return lir_k(lc, bits);
        }
        double value = (double)literal;
        uint64_t bits;
        memcpy(&bits, &value, sizeof(bits));
        return lir_k(lc, (int64_t)bits);
    }
    if (!narrow) return lir_lower_expr(lc, e);
    if (e->kind == SC_EXPR_IDENT) {
        const ScLirVar *var = lir_lookup_var(lc, e->ident);
        if (var != nullptr && var->is_f32) {
            uint32_t out = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = var->slot_vreg, .size_bytes = 4,
                                      .is_unsigned = true, .location.span = e->span });
            return out;
        }
    }
    return lir_lower_f32_operand(lc, e);
}

static uint32_t lir_lower_scalar_select(ScLirLower *lc, const ScExpr *e) {
    const ScExpr *cond = e->ternary.cond;
    const ScExpr *yes = e->ternary.then_expr, *no = e->ternary.else_expr;
    if (cond->kind != SC_EXPR_BINARY) return SC_VREG_NONE;
    ScTokKind compare = cond->binary.op;
    if (compare != SC_TOK_LT && compare != SC_TOK_GT) return SC_VREG_NONE;

    const ScExpr *left = cond->binary.lhs, *right = cond->binary.rhs;
    if (lir_same_select_operand(left, no) && lir_same_select_operand(right, yes)) {
        const ScExpr *tmp = left;
        left = right;
        right = tmp;
        compare = compare == SC_TOK_LT ? SC_TOK_GT : SC_TOK_LT;
    }
    LirCTy a = lir_cty(lc, left), b = lir_cty(lc, right);
    if (lir_same_select_operand(left, yes) && lir_same_select_operand(right, no)) {
        if (lir_both_f32(a, b)) {
            /* x86 needs binary32 bits for minss/maxss. On AArch64 the
             * comparison and selection can use the widened register values. */
            bool narrow = lc->target->arch == SC_ARCH_X86_64;
            uint32_t x = lir_select_fp_operand(lc, left, narrow);
            uint32_t y = lir_select_fp_operand(lc, right, narrow);
            uint32_t out = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = compare == SC_TOK_LT ? LIR_FMIN_SELECT : LIR_FMAX_SELECT,
                                      .dst = out, .a = x, .b = y, .size_bytes = narrow ? 4 : 8 });
            return narrow ? lir_f32_to_f64(lc, out) : out;
        }
        if (lir_cty_arith_int(a) && lir_cty_arith_int(b)) {
            LirCTy common = lir_cty_common(a, b);
            uint32_t x = lir_to_common(lc, lir_lower_expr(lc, left), a, common);
            uint32_t y = lir_to_common(lc, lir_lower_expr(lc, right), b, common);
            uint32_t out = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = compare == SC_TOK_LT ? LIR_MIN_I64 : LIR_MAX_I64,
                                      .dst = out, .a = x, .b = y, .is_unsigned = common.is_u });
            return out;
        }
    }

    bool zero = (right->kind == SC_EXPR_INT && right->int_lit.val == 0) ||
                (right->kind == SC_EXPR_FLOAT && right->float_val == 0.0);
    if (compare != SC_TOK_LT || !zero || yes->kind != SC_EXPR_UNARY || yes->unary.op != SC_TOK_MINUS ||
        !lir_same_select_operand(left, no) || !lir_same_select_operand(left, yes->unary.operand)) {
        return SC_VREG_NONE;
    }
    if (a.kind == LIR_C_FLOAT && a.bits == 32) {
        return lir_op2(lc, LIR_FABS_IF_NEG, lir_lower_expr(lc, left), SC_VREG_NONE);
    }
    if (!lir_cty_arith_int(a) || !lir_cty_arith_int(b) || lc->prog->trap_overflow) return SC_VREG_NONE;
    LirCTy result = lir_cty_promote(a);
    if (lir_cty_common(a, b).is_u || result.is_u) return SC_VREG_NONE;
    uint32_t out = lir_op2(lc, LIR_ABS_I64, lir_lower_expr(lc, left), SC_VREG_NONE);
    return lir_canon_bits(lc, out, result.bits, false);
}

static uint32_t lir_lower_expr_impl(ScLirLower *lc, const ScExpr *e) {
    /* M5d: C 6.3.2.1p3 array-to-pointer decay. An array lvalue in rvalue
     * position is its address; loading from it read the first 8 elements as a
     * pointer (sc_memcmp(a, b, n) on arrays crashed natively). */
    if (e->ty != nullptr && e->ty->kind == SC_TY_ARRAY &&
        (e->kind == SC_EXPR_IDENT || e->kind == SC_EXPR_MEMBER || e->kind == SC_EXPR_INDEX)) {
        return lir_lower_lvalue_addr(lc, e);
    }
    switch (e->kind) {
        case SC_EXPR_INT: {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = (int64_t)e->int_lit.val });
            return r;
        }
        case SC_EXPR_FLOAT: {
            uint64_t bits = 0;
            memcpy(&bits, &e->float_val, sizeof(bits));
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = (int64_t)bits });
            return r;
        }
        case SC_EXPR_BOOL: {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = e->bool_val ? 1 : 0 });
            return r;
        }
        case SC_EXPR_CHAR: {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = (int64_t)e->char_val });
            return r;
        }
        case SC_EXPR_STR: {
            const char *s = sc_intern_str(lc->intern, e->str_sym);
            uint32_t off = lir_add_rodata(lc->prog, s, strlen(s));
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_STR_ADDR, .dst = r, .imm = (int64_t)off });
            return r;
        }
        case SC_EXPR_NULLPTR: {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
            return r;
        }
        case SC_EXPR_IDENT: {
            const ScLirVar *v = lir_lookup_var(lc, e->ident);
            if (v == nullptr) {
                const ScLirGlobalVar *gv = lir_lookup_global_var(lc, e->ident);
                if (gv != nullptr) {
                    uint32_t addr = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_DATA_ADDR, .dst = addr, .imm = (int64_t)gv->data_off });
                    uint32_t r = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){
                        .op = LIR_LOAD, .dst = r, .a = addr,
                        .size_bytes = gv->scalar_size, .is_unsigned = lir_is_unsigned(lc->target, e->ty), .is_f32 = gv->is_f32,
                    });
                    return r;
                }
                if (e->ty != nullptr && e->ty->kind == SC_TY_FUNC) {
                    uint32_t r = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_FUNC_ADDR, .dst = r, .callee = e->ident });
                    return r;
                }
                int64_t cval = 0;
                for (size_t gi = 0; gi < lc->global_count; ++gi) {
                    if (lc->globals[gi].name == e->ident) {
                        cval = lc->globals[gi].val;
                        break;
                    }
                }
                uint32_t r = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = cval });
                return r;
            }
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){
                .op = LIR_LOAD, .dst = r, .a = v->slot_vreg,
                .size_bytes = v->size_bytes, .is_unsigned = lir_is_unsigned(lc->target, e->ty), .is_f32 = v->is_f32,
            });
            return r;
        }
        case SC_EXPR_UNARY: {
            if (e->unary.op == SC_TOK_AMP) {
                if (e->unary.operand->kind == SC_EXPR_IDENT &&
                    e->unary.operand->ty != nullptr && e->unary.operand->ty->kind == SC_TY_FUNC) {
                    uint32_t r = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_FUNC_ADDR, .dst = r, .callee = e->unary.operand->ident });
                    return r;
                }
                return lir_lower_lvalue_addr(lc, e->unary.operand);
            }
            if (e->unary.op == SC_TOK_STAR) {
                uint32_t ptr = lir_lower_expr(lc, e->unary.operand);
                uint32_t r = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){
                    .op = LIR_LOAD, .dst = r, .a = ptr,
                    .size_bytes = lir_scalar_size(lc->target, e->ty),
                    .is_unsigned = lir_is_unsigned(lc->target, e->ty), .is_f32 = lir_is_f32(e->ty),
                });
                return r;
            }
            if (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) {
                const ScStructField *bf = lir_bitfield_of(e->unary.operand);
                if (bf != nullptr) {
                    uint32_t base = lir_bf_base(lc, e->unary.operand);
                    uint32_t old_v = lir_bf_read(lc, base, bf);
                    uint32_t nw = lir_op2(lc, e->unary.op == SC_TOK_PLUSPLUS ? LIR_ADD : LIR_SUB, old_v, lir_k(lc, 1));
                    nw = lir_bf_write(lc, base, bf, nw);
                    return e->unary.is_postfix ? old_v : nw;
                }
                uint32_t addr = lir_lower_lvalue_addr(lc, e->unary.operand);
                uint8_t sz = lir_scalar_size(lc->target, e->ty);
                uint32_t old_v = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = old_v, .a = addr, .size_bytes = sz,
                                          .is_unsigned = lir_is_unsigned(lc->target, e->ty) });
                uint32_t one = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
                uint32_t nw = lir_new_vreg(lc->fn);
                bool int_ty = lir_is_int_like(e->ty);
                bool ovf = int_ty && !lir_promoted_unsigned(lc->target, e->ty);
                lir_emit(lc, (ScLirInst){
                    .op = e->unary.op == SC_TOK_PLUSPLUS ? LIR_ADD : LIR_SUB,
                    .dst = nw, .a = old_v, .b = one,
                    .trap_ovf = lc->prog->trap_overflow && ovf,
                });
                if (ovf) {
                    lir_trap_ovf_narrow(lc, nw, lir_promoted_bits(lc->target, e->ty));
                }
                /* M5c: the result is the new value of the operand's type */
                if (int_ty) nw = lir_coerce(lc, nw, nullptr, e->ty);
                lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = addr, .b = nw, .size_bytes = sz });
                return e->unary.is_postfix ? old_v : nw;
            }
            uint32_t v = lir_lower_expr(lc, e->unary.operand);
            uint32_t r = lir_new_vreg(lc->fn);
            LirCTy oc = lir_cty(lc, e->unary.operand);
            bool o_int = lir_cty_arith_int(oc);
            LirCTy op_c = lir_cty_promote(oc);
            uint32_t o_bits = o_int ? op_c.bits : 64;
            bool o_u = o_int && op_c.is_u;
            if (e->unary.op == SC_TOK_MINUS) {
                if (lc->prog->trap_overflow && o_int && !o_u) {
                    /* M5c: -x traps on overflow under --trap-overflow, as with -ftrapv */
                    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = r, .a = lir_k(lc, 0), .b = v, .trap_ovf = true });
                    lir_trap_ovf_narrow(lc, r, o_bits);
                    return lir_canon_bits(lc, r, o_bits, o_u);
                }
                lir_emit(lc, (ScLirInst){
                    .op = oc.kind == LIR_C_FLOAT ? LIR_FNEG : LIR_NEG,
                    .dst = r, .a = v,
                });
                /* M5c: -INT_MIN wraps at 32 bits; -(unsigned)x is reduced mod 2^32 */
                return o_int ? lir_canon_bits(lc, r, o_bits, o_u) : r;
            }
            if (e->unary.op == SC_TOK_BANG) {
                if (oc.kind == LIR_C_FLOAT) {
                    /* M5c: !x compares with 0.0, so !-0.0 is 1 */
                    lir_emit(lc, (ScLirInst){ .op = LIR_FCMP_EQ, .dst = r, .a = v, .b = lir_k(lc, 0) });
                    return r;
                }
                lir_emit(lc, (ScLirInst){ .op = LIR_NOT, .dst = r, .a = v });
                return r;
            }
            if (e->unary.op == SC_TOK_TILDE) {
                uint32_t neg1 = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = neg1, .imm = -1 });
                lir_emit(lc, (ScLirInst){ .op = LIR_XOR, .dst = r, .a = v, .b = neg1 });
                /* M5c: ~ of a 32-bit unsigned value stays within 32 bits */
                return o_int ? lir_canon_bits(lc, r, o_bits, o_u) : r;
            }
            return v;
        }
        case SC_EXPR_BINARY: {
            if (e->binary.op == SC_TOK_EQ) {
                if (e->binary.lhs->ty != nullptr && e->binary.lhs->ty->kind == SC_TY_STRUCT) {
                    uint32_t dst_addr = lir_lower_lvalue_addr(lc, e->binary.lhs);
                    uint64_t sz = sc_layout_of(lc->target, e->binary.lhs->ty).size;
                    if (e->binary.rhs->kind == SC_EXPR_CALL) {
                        uint32_t buf = lir_lower_call(lc, e->binary.rhs, nullptr);
                        if (dst_addr != SC_VREG_NONE) {
                            lir_emit_copy_bytes(lc, dst_addr, buf, sz);
                        }
                    } else {
                        uint32_t src_addr = lir_lower_lvalue_addr(lc, e->binary.rhs);
                        if (dst_addr != SC_VREG_NONE && src_addr != SC_VREG_NONE) {
                            lir_emit_copy_bytes(lc, dst_addr, src_addr, sz);
                        }
                    }
                    return dst_addr;
                }
                if (e->binary.lhs->ty != nullptr && e->binary.lhs->ty->kind == SC_TY_SLICE) {
                    uint32_t dst_addr = lir_lower_lvalue_addr(lc, e->binary.lhs);
                    uint32_t p_v = SC_VREG_NONE, l_v = SC_VREG_NONE;
                    lir_lower_slice_pair(lc, e->binary.rhs, &p_v, &l_v);
                    if (dst_addr != SC_VREG_NONE) {
                        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dst_addr, .b = p_v, .size_bytes = 8 });
                        uint32_t eight = lir_new_vreg(lc->fn);
                        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = eight, .imm = 8 });
                        uint32_t len_slot = lir_new_vreg(lc->fn);
                        lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = len_slot, .a = dst_addr, .b = eight });
                        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = len_slot, .b = l_v, .size_bytes = 8 });
                    }
                    return p_v;
                }
                bool raw_f32 = lir_is_f32(e->binary.lhs->ty) && lir_f32_binary_op(lc, e->binary.rhs) != LIR_NOP;
                uint32_t val = raw_f32 ? lir_lower_f32_operand(lc, e->binary.rhs) : lir_lower_expr(lc, e->binary.rhs);
                if (!raw_f32) val = lir_coerce(lc, val, e->binary.rhs, e->binary.lhs->ty);
                const ScStructField *bf = lir_bitfield_of(e->binary.lhs);
                if (bf != nullptr) {
                    return lir_bf_write(lc, lir_bf_base(lc, e->binary.lhs), bf, val);
                }
                uint32_t addr = lir_lower_lvalue_addr(lc, e->binary.lhs);
                if (addr != SC_VREG_NONE) {
                    lir_emit(lc, (ScLirInst){
                        .op = LIR_STORE, .a = addr, .b = val,
                        .size_bytes = lir_scalar_size(lc->target, e->binary.lhs->ty),
                        .is_f32 = !raw_f32 && lir_is_f32(e->binary.lhs->ty),
                    });
                }
                return raw_f32 ? lir_f32_to_f64(lc, val) : val;
            }
            if (e->binary.op == SC_TOK_PLUS_EQ || e->binary.op == SC_TOK_MINUS_EQ ||
                e->binary.op == SC_TOK_STAR_EQ || e->binary.op == SC_TOK_SLASH_EQ ||
                e->binary.op == SC_TOK_PERCENT_EQ || e->binary.op == SC_TOK_AMP_EQ ||
                e->binary.op == SC_TOK_PIPE_EQ || e->binary.op == SC_TOK_CARET_EQ ||
                e->binary.op == SC_TOK_LSHIFT_EQ || e->binary.op == SC_TOK_RSHIFT_EQ) {
                const ScStructField *bf = lir_bitfield_of(e->binary.lhs);
                uint32_t addr = bf != nullptr ? lir_bf_base(lc, e->binary.lhs)
                                              : lir_lower_lvalue_addr(lc, e->binary.lhs);
                uint32_t rhs = lir_lower_expr(lc, e->binary.rhs);
                uint8_t sz = lir_scalar_size(lc->target, e->binary.lhs->ty);
                uint32_t cur = SC_VREG_NONE;
                if (bf != nullptr) {
                    cur = lir_bf_read(lc, addr, bf);
                } else {
                    cur = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur, .a = addr, .size_bytes = sz,
                                              .is_unsigned = lir_is_unsigned(lc->target, e->binary.lhs->ty),
                                              .is_f32 = lir_is_f32(e->binary.lhs->ty) });
                }
                /* M5c: `x op= y` is `x = (T)(x op y)` with x op y evaluated in C's common
                 * type of x and y (shifts: promoted x). Before v5.2.0 y was first narrowed
                 * to T, which broke / % and >>, and the stored value was not narrowed. */
                LirCTy lc_t = lir_cty(lc, e->binary.lhs); /* bitfield-aware */
                LirCTy rc_t = lir_cty(lc, e->binary.rhs);
                bool is_f = lc_t.kind == LIR_C_FLOAT || rc_t.kind == LIR_C_FLOAT;
                bool is_cshift = (e->binary.op == SC_TOK_LSHIFT_EQ || e->binary.op == SC_TOK_RSHIFT_EQ);
                bool ints = lir_cty_arith_int(lc_t) && lir_cty_arith_int(rc_t);
                LirCTy cty = lc_t;
                if (is_f) {
                    cur = lir_convert(lc, cur, lc_t, (LirCTy){ LIR_C_FLOAT, 64, false });
                    rhs = lir_convert(lc, rhs, rc_t, (LirCTy){ LIR_C_FLOAT, 64, false });
                    cty = (LirCTy){ LIR_C_FLOAT, 64, false };
                } else if (ints && is_cshift) {
                    cty = lir_cty_promote(lc_t);
                } else if (ints) {
                    cty = lir_cty_common(lc_t, rc_t);
                    cur = lir_to_common(lc, cur, lc_t, cty);
                    rhs = lir_to_common(lc, rhs, rc_t, cty);
                }
                uint32_t cbits = ints ? cty.bits : 64;
                bool is_u = ints ? cty.is_u : (lir_is_unsigned(lc->target, e->binary.lhs->ty) || lir_is_unsigned(lc->target, e->binary.rhs->ty));
                if (!is_f && (e->binary.op == SC_TOK_SLASH_EQ || e->binary.op == SC_TOK_PERCENT_EQ)) {
                    lir_check_divisor(lc, cur, rhs, is_u, cbits);
                } else if (!is_f && is_cshift) {
                    lir_check_shift(lc, rhs, cbits);
                }
                uint32_t res = lir_new_vreg(lc->fn);
                ScLirOp aop = LIR_ADD;
                switch (e->binary.op) {
                    case SC_TOK_PLUS_EQ:    aop = is_f ? LIR_FADD : LIR_ADD; break;
                    case SC_TOK_MINUS_EQ:   aop = is_f ? LIR_FSUB : LIR_SUB; break;
                    case SC_TOK_STAR_EQ:    aop = is_f ? LIR_FMUL : LIR_MUL; break;
                    case SC_TOK_SLASH_EQ:   aop = is_f ? LIR_FDIV : (is_u ? LIR_UDIV : LIR_SDIV); break;
                    case SC_TOK_PERCENT_EQ: aop = is_u ? LIR_UREM : LIR_SREM; break;
                    case SC_TOK_AMP_EQ:     aop = LIR_AND; break;
                    case SC_TOK_PIPE_EQ:    aop = LIR_OR; break;
                    case SC_TOK_CARET_EQ:   aop = LIR_XOR; break;
                    case SC_TOK_LSHIFT_EQ:  aop = LIR_SHL; break;
                    case SC_TOK_RSHIFT_EQ:  aop = is_u ? LIR_SHR : LIR_SAR; break;
                    default: break;
                }
                bool c_trap = lc->prog->trap_overflow && ints && !is_u &&
                              (aop == LIR_ADD || aop == LIR_SUB || aop == LIR_MUL);
                lir_emit(lc, (ScLirInst){ .op = aop, .dst = res, .a = cur, .b = rhs, .trap_ovf = c_trap });
                if (c_trap) {
                    lir_trap_ovf_narrow(lc, res, cbits);
                }
                /* M5c: the stored value and the expression's value have the lhs type */
                res = lir_convert(lc, res, cty, lc_t);
                if (bf != nullptr) {
                    return lir_bf_write(lc, addr, bf, res);
                }
                lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = addr, .b = res, .size_bytes = sz, .is_f32 = lir_is_f32(e->binary.lhs->ty) });
                return res;
            }
            /* True short-circuit && and || (never evaluates RHS when LHS decides) */
            if (e->binary.op == SC_TOK_AMPAMP || e->binary.op == SC_TOK_PIPEPIPE) {
                uint32_t res_slot = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = res_slot, .imm = 8 });
                uint32_t lv = lir_lower_expr(lc, e->binary.lhs);
                uint32_t sc_bb = lir_add_bb(lc->fn);
                uint32_t rhs_bb = lir_add_bb(lc->fn);
                uint32_t join_bb = lir_add_bb(lc->fn);
                if (e->binary.op == SC_TOK_AMPAMP) {
                    lir_jnz(lc, lv, rhs_bb, sc_bb);
                } else {
                    lir_jnz(lc, lv, sc_bb, rhs_bb);
                }
                lc->cur_bb = sc_bb;
                uint32_t sc_val = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){
                    .op = LIR_CONST, .dst = sc_val,
                    .imm = (e->binary.op == SC_TOK_AMPAMP) ? 0 : 1,
                });
                lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = sc_val, .size_bytes = 8 });
                lir_jmp(lc, join_bb);

                lc->cur_bb = rhs_bb;
                uint32_t rv = lir_lower_expr(lc, e->binary.rhs);
                uint32_t zero = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = zero, .imm = 0 });
                uint32_t norm = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CMP_NE, .dst = norm, .a = rv, .b = zero });
                lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = norm, .size_bytes = 8 });
                lir_jmp(lc, join_bb);

                lc->cur_bb = join_bb;
                uint32_t out = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = res_slot, .size_bytes = 8 });
                return out;
            }
            /* M5c: operand C types (typeck records only the left operand's type for
             * arithmetic, so (i + 1.5) * 2 was lowered as integer arithmetic) */
            LirCTy at = lir_cty(lc, e->binary.lhs);
            LirCTy bt = lir_cty(lc, e->binary.rhs);
            ScLirOp fop = lir_fp_binary_op(e->binary.op);
            if (fop != LIR_NOP && lir_both_f32(at, bt)) {
                return lir_f32_to_f64(lc, lir_lower_f32_operand(lc, e));
            }
            uint32_t a = lir_lower_expr(lc, e->binary.lhs);
            uint32_t b = lir_lower_expr(lc, e->binary.rhs);
            if (lc->diag->recursion_limit_exceeded) return SC_VREG_NONE;
            bool is_f = at.kind == LIR_C_FLOAT || bt.kind == LIR_C_FLOAT;
            if (is_f) {
                LirCTy fty = { LIR_C_FLOAT, 64, false };
                a = lir_convert(lc, a, at, fty);
                b = lir_convert(lc, b, bt, fty);
                uint32_t r = lir_new_vreg(lc->fn);
                switch (e->binary.op) {
                    case SC_TOK_EQEQ:    fop = LIR_FCMP_EQ; break;
                    case SC_TOK_BANG_EQ: fop = LIR_FCMP_NE; break;
                    case SC_TOK_LT:      fop = LIR_FCMP_LT; break;
                    case SC_TOK_LT_EQ:   fop = LIR_FCMP_LE; break;
                    case SC_TOK_GT:      fop = LIR_FCMP_GT; break;
                    case SC_TOK_GT_EQ:   fop = LIR_FCMP_GE; break;
                    default: if (fop == LIR_NOP) fop = LIR_FADD; break;
                }
                lir_emit(lc, (ScLirInst){ .op = fop, .dst = r, .a = a, .b = b });
                return r;
            }
            /* M5c: operate in C's common type. Shifts take the promoted left operand's
             * type; every other operator applies the usual arithmetic conversions
             * (before v5.2.0 "either operand unsigned" chose unsigned, so u8 < -1 held). */
            bool is_shift = (e->binary.op == SC_TOK_LSHIFT || e->binary.op == SC_TOK_RSHIFT);
            bool ints = lir_cty_arith_int(at) && lir_cty_arith_int(bt);
            uint32_t cbits = 64;
            bool is_u = at.is_u || bt.is_u; /* pointers compare unsigned */
            if (ints && is_shift) {
                LirCTy p = lir_cty_promote(at);
                cbits = p.bits;
                is_u = p.is_u;
            } else if (ints) {
                LirCTy c = lir_cty_common(at, bt);
                cbits = c.bits;
                is_u = c.is_u;
                a = lir_to_common(lc, a, at, c);
                b = lir_to_common(lc, b, bt, c);
            }
            /* Q13: Runtime trap on division/modulo by zero and out-of-range shifts in native LIR */
            if (e->binary.op == SC_TOK_SLASH || e->binary.op == SC_TOK_PERCENT) {
                lir_check_divisor(lc, a, b, is_u, cbits);
            } else if (is_shift) {
                lir_check_shift(lc, b, cbits);
            }
            uint32_t r = lir_new_vreg(lc->fn);
            ScLirOp op = LIR_ADD;
            switch (e->binary.op) {
                case SC_TOK_PLUS:    op = LIR_ADD; break;
                case SC_TOK_MINUS:   op = LIR_SUB; break;
                case SC_TOK_STAR:    op = LIR_MUL; break;
                case SC_TOK_SLASH:   op = is_u ? LIR_UDIV : LIR_SDIV; break;
                case SC_TOK_PERCENT: op = is_u ? LIR_UREM : LIR_SREM; break;
                case SC_TOK_LSHIFT:  op = LIR_SHL; break;
                case SC_TOK_RSHIFT:  op = is_u ? LIR_SHR : LIR_SAR; break;
                case SC_TOK_AMP:     op = LIR_AND; break;
                case SC_TOK_PIPE:    op = LIR_OR; break;
                case SC_TOK_CARET:   op = LIR_XOR; break;
                case SC_TOK_EQEQ:    op = LIR_CMP_EQ; break;
                case SC_TOK_BANG_EQ: op = LIR_CMP_NE; break;
                case SC_TOK_LT:      op = is_u ? LIR_UCMP_LT : LIR_CMP_LT; break;
                case SC_TOK_LT_EQ:   op = is_u ? LIR_UCMP_LE : LIR_CMP_LE; break;
                case SC_TOK_GT:      op = is_u ? LIR_UCMP_GT : LIR_CMP_GT; break;
                case SC_TOK_GT_EQ:   op = is_u ? LIR_UCMP_GE : LIR_CMP_GE; break;
                case SC_TOK_AMPAMP:  op = LIR_AND; break;
                case SC_TOK_PIPEPIPE:op = LIR_OR; break;
                default: break;
            }
            bool trap_ovf = lc->prog->trap_overflow && ints && !is_u &&
                            (op == LIR_ADD || op == LIR_SUB || op == LIR_MUL);
            lir_emit(lc, (ScLirInst){ .op = op, .dst = r, .a = a, .b = b, .trap_ovf = trap_ovf });
            if (trap_ovf) {
                lir_trap_ovf_narrow(lc, r, cbits);
            }
            /* M5c: 32-bit results wrap (signed with -fwrapv semantics, unsigned mod 2^32) */
            if (ints && (op == LIR_ADD || op == LIR_SUB || op == LIR_MUL || op == LIR_SHL)) {
                r = lir_canon_bits(lc, r, cbits, is_u);
            }
            return r;
        }
        case SC_EXPR_INDEX:
        case SC_EXPR_MEMBER: {
            const ScStructField *bf = lir_bitfield_of(e);
            if (bf != nullptr) {
                return lir_bf_read(lc, lir_bf_base(lc, e), bf);
            }
            uint32_t addr = lir_lower_lvalue_addr(lc, e);
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){
                .op = LIR_LOAD, .dst = r, .a = addr,
                .size_bytes = lir_scalar_size(lc->target, e->ty),
                .is_unsigned = lir_is_unsigned(lc->target, e->ty), .is_f32 = lir_is_f32(e->ty),
            });
            return r;
        }
        case SC_EXPR_TERNARY: {
            uint32_t selected = lir_lower_scalar_select(lc, e);
            if (selected != SC_VREG_NONE) return selected;
            uint32_t res_slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = res_slot, .imm = 8 });
            uint32_t c = lir_lower_expr(lc, e->ternary.cond);
            uint32_t t_bb = lir_add_bb(lc->fn);
            uint32_t e_bb = lir_add_bb(lc->fn);
            uint32_t j_bb = lir_add_bb(lc->fn);
            lir_jnz(lc, c, t_bb, e_bb);

            lc->cur_bb = t_bb;
            uint32_t tv = lir_lower_expr(lc, e->ternary.then_expr);
            tv = lir_convert(lc, tv, lir_cty(lc, e->ternary.then_expr), lir_cty(lc, e));
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = tv, .size_bytes = 8 });
            lir_jmp(lc, j_bb);

            lc->cur_bb = e_bb;
            uint32_t ev = lir_lower_expr(lc, e->ternary.else_expr);
            ev = lir_convert(lc, ev, lir_cty(lc, e->ternary.else_expr), lir_cty(lc, e));
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = ev, .size_bytes = 8 });
            lir_jmp(lc, j_bb);

            lc->cur_bb = j_bb;
            uint32_t out = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){
                .op = LIR_LOAD, .dst = out, .a = res_slot, .size_bytes = 8,
                .is_unsigned = lir_is_unsigned(lc->target, e->ty),
            });
            return out;
        }
        case SC_EXPR_TAKE: {
            uint32_t addr = lir_lower_lvalue_addr(lc, e->take.place);
            uint32_t old_v = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = old_v, .a = addr, .size_bytes = 8, .is_unsigned = true });
            uint32_t zero = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = zero, .imm = 0 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = addr, .b = zero, .size_bytes = 8 });
            return old_v;
        }
        case SC_EXPR_CALL:
            return lir_lower_call(lc, e, nullptr);
        case SC_EXPR_INIT_LIST: {
            uint32_t addr = lir_lower_lvalue_addr(lc, e);
            if (e->ty == nullptr || lir_is_aggregate_ty(e->ty) || e->ty->kind == SC_TY_ARRAY) return addr;
            uint32_t value = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = value, .a = addr,
                                      .size_bytes = lir_scalar_size(lc->target, e->ty),
                                      .is_unsigned = lir_is_unsigned(lc->target, e->ty), .is_f32 = lir_is_f32(e->ty) });
            return value;
        }
        case SC_EXPR_CAST: {
            uint32_t v = lir_lower_expr(lc, e->cast.expr);
            return lir_coerce(lc, v, e->cast.expr, e->ty);
        }
        case SC_EXPR_BIT_CAST:
            return lir_lower_expr(lc, e->cast.expr);
        case SC_EXPR_SIZEOF_TYPE: {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = (int64_t)e->sizeof_type.resolved_size });
            return r;
        }
        case SC_EXPR_SIZEOF_EXPR: {
            uint64_t sz = e->sizeof_expr.expr != nullptr && e->sizeof_expr.expr->ty != nullptr
                              ? sc_layout_of(lc->target, e->sizeof_expr.expr->ty).size
                              : 0;
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = (int64_t)sz });
            return r;
        }
        case SC_EXPR_ARENA_ALLOC: {
            const ScLirArenaRegion *reg = lc->arena_region;
            while (reg != nullptr && reg->stmt != e->arena_alloc.region) {
                reg = reg->prev;
            }
            if (reg == nullptr) {
                uint32_t r = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
                return r;
            }
            uint64_t elem_sz = (e->ty != nullptr && e->ty->kind == SC_TY_PTR)
                                   ? sc_layout_of(lc->target, e->ty->ptr.inner).size
                                   : 8;
            if (elem_sz == 0) elem_sz = 8;
            uint64_t aligned_sz = (elem_sz + 7ULL) & ~7ULL;

            /* M5d: arenas grow by chained chunks, like Backend A's runtime
             * (stdlib/arena.h). Before v5.3.0 a native arena was one fixed
             * 64 KiB mapping and trapped when full, where Backend A grew. */
            uint32_t off0 = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = off0, .a = reg->off_slot, .size_bytes = 8 });
            uint32_t cap0 = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cap0, .a = reg->cap_slot, .size_bytes = 8 });
            uint32_t sz_v = lir_k(lc, (int64_t)aligned_sz);
            uint32_t full = lir_op2(lc, LIR_UCMP_GT, lir_op2(lc, LIR_ADD, off0, sz_v), cap0);
            uint32_t grow_bb = lir_add_bb(lc->fn);
            uint32_t ok_bb = lir_add_bb(lc->fn);
            lir_jnz(lc, full, grow_bb, ok_bb);

            lc->cur_bb = grow_bb;
            uint64_t need = (aligned_sz + LIR_ARENA_HDR + 4095ULL) & ~4095ULL;
            int64_t new_cap = need > (uint64_t)LIR_ARENA_CHUNK ? (int64_t)need : LIR_ARENA_CHUNK;
            uint32_t ncap_v = lir_k(lc, new_cap);
            uint32_t nbase = lir_arena_map(lc, ncap_v);
            uint32_t old_base = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = old_base, .a = reg->base_slot, .size_bytes = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = nbase, .b = old_base, .size_bytes = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_op2(lc, LIR_ADD, nbase, lir_k(lc, 8)), .b = ncap_v, .size_bytes = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = reg->base_slot, .b = nbase, .size_bytes = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = reg->cap_slot, .b = ncap_v, .size_bytes = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = reg->off_slot, .b = lir_k(lc, LIR_ARENA_HDR), .size_bytes = 8 });
            lir_jmp(lc, ok_bb);

            lc->cur_bb = ok_bb;
            uint32_t cur_off = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur_off, .a = reg->off_slot, .size_bytes = 8 });
            uint32_t base = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = base, .a = reg->base_slot, .size_bytes = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = reg->off_slot, .b = lir_op2(lc, LIR_ADD, cur_off, sz_v), .size_bytes = 8 });
            return lir_op2(lc, LIR_ADD, base, cur_off);
        }
        default: {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
            return r;
        }
    }
}

static void lir_lower_slice_pair_impl(ScLirLower *lc, const ScExpr *ae, uint32_t *out_ptr, uint32_t *out_len);

static void lir_lower_slice_pair(ScLirLower *lc, const ScExpr *ae, uint32_t *out_ptr, uint32_t *out_len) {
    if (ae == nullptr || !sc_recursion_enter(lc->diag, ae->span)) {
        *out_ptr = SC_VREG_NONE;
        *out_len = SC_VREG_NONE;
        return;
    }
    ScSpan saved = lc->span;
    if (ae->span.file_id != SC_FILE_NONE) lc->span = ae->span;
    lir_lower_slice_pair_impl(lc, ae, out_ptr, out_len);
    lc->span = saved;
    sc_recursion_leave(lc->diag);
}

static void lir_lower_slice_pair_impl(ScLirLower *lc, const ScExpr *ae, uint32_t *out_ptr, uint32_t *out_len) {
    if (ae->kind == SC_EXPR_SUBSLICE) {
        uint32_t lo = lir_lower_expr(lc, ae->subslice.lo);
        uint32_t hi = lir_lower_expr(lc, ae->subslice.hi);
        uint32_t base_ptr = SC_VREG_NONE;
        uint32_t base_len = SC_VREG_NONE;
        uint64_t elem_sz = sc_layout_of(lc->target, ae->ty->slice.elem).size;
        if (ae->subslice.base->ty->kind == SC_TY_ARRAY) {
            base_ptr = lir_lower_lvalue_addr(lc, ae->subslice.base);
            base_len = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = base_len, .imm = (int64_t)ae->subslice.base->ty->array.len });
        } else {
            lir_lower_slice_pair(lc, ae->subslice.base, &base_ptr, &base_len);
        }
        uint32_t bad1 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_GT, .dst = bad1, .a = lo, .b = hi });
        uint32_t bad2 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_GT, .dst = bad2, .a = hi, .b = base_len });
        uint32_t bad = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_OR, .dst = bad, .a = bad1, .b = bad2 });
        uint32_t trap_bb = lir_add_bb(lc->fn);
        uint32_t ok_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, bad, trap_bb, ok_bb);
        lc->cur_bb = trap_bb;
        lir_emit(lc, (ScLirInst){ .op = LIR_TRAP });
        lir_jmp(lc, ok_bb);
        lc->cur_bb = ok_bb;

        uint32_t esz_v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = esz_v, .imm = (int64_t)elem_sz });
        uint32_t byte_off = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = byte_off, .a = lo, .b = esz_v });
        uint32_t new_ptr = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = new_ptr, .a = base_ptr, .b = byte_off });
        uint32_t new_len = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = new_len, .a = hi, .b = lo });
        *out_ptr = new_ptr;
        *out_len = new_len;
        return;
    }
    if (ae->kind == SC_EXPR_CALL) {
        /* Slice-returning calls deliver {ptr, len} into a buffer (C-ABI aggregate return). */
        uint32_t buf = lir_lower_call(lc, ae, nullptr);
        uint32_t ptr_v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ptr_v, .a = buf, .size_bytes = 8, .is_unsigned = true });
        uint32_t c8 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c8, .imm = 8 });
        uint32_t lp = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = lp, .a = buf, .b = c8 });
        uint32_t len_v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = len_v, .a = lp, .size_bytes = 8, .is_unsigned = true });
        *out_ptr = ptr_v;
        *out_len = len_v;
        return;
    }
    uint32_t sl_slot = lir_lower_lvalue_addr(lc, ae);
    uint32_t ptr_v = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ptr_v, .a = sl_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t eight = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = eight, .imm = 8 });
    uint32_t len_addr = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = len_addr, .a = sl_slot, .b = eight });
    uint32_t len_v = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = len_v, .a = len_addr, .size_bytes = 8, .is_unsigned = true });
    *out_ptr = ptr_v;
    *out_len = len_v;
}

static uint32_t lir_emit_strlen(ScLirLower *lc, uint32_t s_ptr) {
    uint32_t len_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = len_slot, .imm = 8 });
    uint32_t zero = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = zero, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = len_slot, .b = zero, .size_bytes = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t cur = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur, .a = len_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = cp, .a = s_ptr, .b = cur });
    uint32_t ch = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ch, .a = cp, .size_bytes = 1, .is_unsigned = true });
    lir_jnz(lc, ch, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = cur, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = len_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = len_slot, .size_bytes = 8, .is_unsigned = true });
    return out;
}

static uint32_t lir_emit_print_int(ScLirLower *lc, uint32_t val, bool is_signed) {
    uint32_t buf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = buf, .imm = 32 });
    uint32_t pos_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = pos_slot, .imm = 8 });
    uint32_t num_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = num_slot, .imm = 8 });
    uint32_t neg_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = neg_slot, .imm = 8 });

    uint32_t c32 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c32, .imm = 32 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = pos_slot, .b = c32, .size_bytes = 8 });
    uint32_t c0 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c0, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = neg_slot, .b = c0, .size_bytes = 8 });

    uint32_t loop_bb = lir_add_bb(lc->fn);
    if (is_signed) {
        uint32_t is_neg = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CMP_LT, .dst = is_neg, .a = val, .b = c0 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = neg_slot, .b = is_neg, .size_bytes = 8 });
        uint32_t neg_bb = lir_add_bb(lc->fn);
        uint32_t pos_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, is_neg, neg_bb, pos_bb);

        lc->cur_bb = neg_bb;
        uint32_t abs_v = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_NEG, .dst = abs_v, .a = val });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = num_slot, .b = abs_v, .size_bytes = 8 });
        lir_jmp(lc, loop_bb);

        lc->cur_bb = pos_bb;
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = num_slot, .b = val, .size_bytes = 8 });
        lir_jmp(lc, loop_bb);
    } else {
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = num_slot, .b = val, .size_bytes = 8 });
        lir_jmp(lc, loop_bb);
    }

    uint32_t sign_bb = lir_add_bb(lc->fn);
    uint32_t write_bb = lir_add_bb(lc->fn);

    lc->cur_bb = loop_bb;
    uint32_t cur = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur, .a = num_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t c10 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c10, .imm = 10 });
    uint32_t rem = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UREM, .dst = rem, .a = cur, .b = c10 });
    uint32_t quo = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UDIV, .dst = quo, .a = cur, .b = c10 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = num_slot, .b = quo, .size_bytes = 8 });
    uint32_t c48 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c48, .imm = '0' });
    uint32_t ch = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ch, .a = rem, .b = c48 });
    uint32_t p = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = p, .a = pos_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t c1 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    uint32_t p1 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = p1, .a = p, .b = c1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = pos_slot, .b = p1, .size_bytes = 8 });
    uint32_t dp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = buf, .b = p1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = ch, .size_bytes = 1 });
    lir_jnz(lc, quo, loop_bb, sign_bb);

    lc->cur_bb = sign_bb;
    if (is_signed) {
        uint32_t was_neg = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = was_neg, .a = neg_slot, .size_bytes = 8 });
        uint32_t minus_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, was_neg, minus_bb, write_bb);

        lc->cur_bb = minus_bb;
        uint32_t mp = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = mp, .a = pos_slot, .size_bytes = 8, .is_unsigned = true });
        uint32_t m1 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = m1, .imm = 1 });
        uint32_t mp1 = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = mp1, .a = mp, .b = m1 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = pos_slot, .b = mp1, .size_bytes = 8 });
        uint32_t mdp = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = mdp, .a = buf, .b = mp1 });
        uint32_t dash = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = dash, .imm = '-' });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = mdp, .b = dash, .size_bytes = 1 });
        lir_jmp(lc, write_bb);
    } else {
        lir_jmp(lc, write_bb);
    }

    lc->cur_bb = write_bb;
    uint32_t sp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = sp, .a = pos_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t sptr = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = sptr, .a = buf, .b = sp });
    uint32_t c32b = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c32b, .imm = 32 });
    uint32_t wlen = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = wlen, .a = c32b, .b = sp });
    uint32_t ret = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = ret, .a = sptr, .b = wlen, .imm = 1 });
    return ret;
}

static uint32_t lir_emit_print_hex64(ScLirLower *lc, uint32_t val) {
    uint32_t buf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = buf, .imm = 24 });
    uint32_t c0 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c0, .imm = '0' });
    uint32_t cx = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cx, .imm = 'x' });
    uint32_t c1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = buf, .b = c0, .size_bytes = 1 });
    uint32_t p1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = p1, .a = buf, .b = c1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = p1, .b = cx, .size_bytes = 1 });

    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });

    uint32_t ch_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = ch_slot, .imm = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t dig_bb = lir_add_bb(lc->fn);
    uint32_t hex_bb = lir_add_bb(lc->fn);
    uint32_t st_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t c16 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c16, .imm = 16 });
    uint32_t cond = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = c16 });
    lir_jnz(lc, cond, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t c15 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c15, .imm = 15 });
    uint32_t rev = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = rev, .a = c15, .b = iv });
    uint32_t c2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c2, .imm = 2 });
    uint32_t sh = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHL, .dst = sh, .a = rev, .b = c2 });
    uint32_t sr = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = sr, .a = val, .b = sh });
    uint32_t nib = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = nib, .a = sr, .b = c15 });
    uint32_t c10 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c10, .imm = 10 });
    uint32_t is_d = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = is_d, .a = nib, .b = c10 });
    lir_jnz(lc, is_d, dig_bb, hex_bb);

    lc->cur_bb = dig_bb;
    uint32_t dc = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dc, .a = nib, .b = c0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ch_slot, .b = dc, .size_bytes = 8 });
    lir_jmp(lc, st_bb);

    lc->cur_bb = hex_bb;
    uint32_t ca = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = ca, .imm = 'a' - 10 });
    uint32_t hc = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = hc, .a = nib, .b = ca });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ch_slot, .b = hc, .size_bytes = 8 });
    lir_jmp(lc, st_bb);

    lc->cur_bb = st_bb;
    uint32_t cv = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cv, .a = ch_slot, .size_bytes = 8 });
    uint32_t off = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = off, .a = iv, .b = c2 });
    uint32_t dp = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = buf, .b = off });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = cv, .size_bytes = 1 });
    uint32_t ni = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ni, .a = iv, .b = c1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = ni, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
    uint32_t c18 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c18, .imm = 18 });
    uint32_t ret = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = ret, .a = buf, .b = c18, .imm = 1 });
    return ret;
}

/* M5c: write a short constant string to stdout; returns the byte count written. */
static uint32_t lir_write_const_str(ScLirLower *lc, const char *s) {
    uint32_t len = (uint32_t)strlen(s);
    uint32_t buf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = buf, .imm = 16 });
    for (uint32_t i = 0; i < len; ++i) {
        uint32_t ch = lir_k(lc, (unsigned char)s[i]);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(lc, buf, i), .b = ch, .size_bytes = 1 });
    }
    uint32_t w = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = w, .a = buf, .b = lir_k(lc, len), .imm = 1 });
    return w;
}

static uint32_t lir_emit_print_f64(ScLirLower *lc, uint32_t val) {
    /* Format double with 6 fixed decimal places: [-]int.ffffff
     * M5c: this algorithm is the specification (include/safec23.h mirrors it):
     * NaN prints "nan"; when |v| * 1e6 + 0.5 >= 2^63, infinities print "[-]inf"
     * and finite values outside the fixed-point range print "[-]ovf". */
    uint32_t res_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = res_slot, .imm = 8 });
    uint32_t done_bb = lir_add_bb(lc->fn);
    uint32_t num_bb = lir_add_bb(lc->fn);
    uint32_t nan_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_op2(lc, LIR_FCMP_EQ, val, val), num_bb, nan_bb);
    lc->cur_bb = nan_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = lir_write_const_str(lc, "nan"), .size_bytes = 8 });
    lir_jmp(lc, done_bb);
    lc->cur_bb = num_bb;

    uint32_t fzero = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = fzero, .imm = 0 });
    uint32_t is_neg = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_FCMP_LT, .dst = is_neg, .a = val, .b = fzero });

    uint32_t neg_bb = lir_add_bb(lc->fn);
    uint32_t cont_bb = lir_add_bb(lc->fn);
    uint32_t tot_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = tot_slot, .imm = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = tot_slot, .b = fzero, .size_bytes = 8 });
    lir_jnz(lc, is_neg, neg_bb, cont_bb);

    lc->cur_bb = neg_bb;
    uint32_t mbuf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = mbuf, .imm = 8 });
    uint32_t mdash = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = mdash, .imm = '-' });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = mbuf, .b = mdash, .size_bytes = 1 });
    uint32_t c1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    uint32_t mw = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = mw, .a = mbuf, .b = c1, .imm = 1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = tot_slot, .b = mw, .size_bytes = 8 });
    lir_jmp(lc, cont_bb);

    lc->cur_bb = cont_bb;
    uint32_t absv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_FABS, .dst = absv, .a = val });
    /* Scale by 1000000.0 + 0.5 and round to nearest integer micro-units */
    double d_scale = 1000000.0;
    double d_half = 0.5;
    int64_t b_scale = 0, b_half = 0;
    memcpy(&b_scale, &d_scale, sizeof(b_scale));
    memcpy(&b_half, &d_half, sizeof(b_half));
    uint32_t v_scale = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = v_scale, .imm = b_scale });
    uint32_t v_half = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = v_half, .imm = b_half });
    uint32_t scaled = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_FMUL, .dst = scaled, .a = absv, .b = v_scale });
    uint32_t rnded = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_FADD, .dst = rnded, .a = scaled, .b = v_half });
    {
        double d_lim = 9223372036854775808.0, d_inf = __builtin_inf();
        int64_t b_lim = 0, b_inf = 0;
        memcpy(&b_lim, &d_lim, sizeof b_lim);
        memcpy(&b_inf, &d_inf, sizeof b_inf);
        uint32_t in_range_bb = lir_add_bb(lc->fn);
        uint32_t big_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, lir_op2(lc, LIR_FCMP_GE, rnded, lir_k(lc, b_lim)), big_bb, in_range_bb);
        lc->cur_bb = big_bb;
        uint32_t inf_bb = lir_add_bb(lc->fn);
        uint32_t ovf_bb = lir_add_bb(lc->fn);
        lir_jnz(lc, lir_op2(lc, LIR_FCMP_EQ, absv, lir_k(lc, b_inf)), inf_bb, ovf_bb);
        lc->cur_bb = inf_bb;
        uint32_t wi = lir_write_const_str(lc, "inf");
        uint32_t pi = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = pi, .a = tot_slot, .size_bytes = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = lir_op2(lc, LIR_ADD, pi, wi), .size_bytes = 8 });
        lir_jmp(lc, done_bb);
        lc->cur_bb = ovf_bb;
        uint32_t wo = lir_write_const_str(lc, "ovf");
        uint32_t po = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = po, .a = tot_slot, .size_bytes = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = lir_op2(lc, LIR_ADD, po, wo), .size_bytes = 8 });
        lir_jmp(lc, done_bb);
        lc->cur_bb = in_range_bb;
    }
    uint32_t total_u = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_F2I, .dst = total_u, .a = rnded });

    uint32_t c1m = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1m, .imm = 1000000 });
    uint32_t ipart = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UDIV, .dst = ipart, .a = total_u, .b = c1m });
    uint32_t fpart = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UREM, .dst = fpart, .a = total_u, .b = c1m });

    uint32_t w_int = lir_emit_print_int(lc, ipart, false);

    /* Format ".ffffff" (7 bytes) on stack */
    uint32_t fbuf = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = fbuf, .imm = 16 });
    uint32_t cdot = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cdot, .imm = '.' });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = fbuf, .b = cdot, .size_bytes = 1 });

    uint32_t fslot = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = fslot, .imm = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = fslot, .b = fpart, .size_bytes = 8 });
    uint32_t c10 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c10, .imm = 10 });
    uint32_t c48 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c48, .imm = '0' });
    for (int d = 6; d >= 1; --d) {
        uint32_t cur = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur, .a = fslot, .size_bytes = 8, .is_unsigned = true });
        uint32_t rem = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UREM, .dst = rem, .a = cur, .b = c10 });
        uint32_t quo = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_UDIV, .dst = quo, .a = cur, .b = c10 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = fslot, .b = quo, .size_bytes = 8 });
        uint32_t ch = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ch, .a = rem, .b = c48 });
        uint32_t cd = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cd, .imm = d });
        uint32_t dp = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = fbuf, .b = cd });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = ch, .size_bytes = 1 });
    }
    uint32_t c7 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c7, .imm = 7 });
    uint32_t w_frac = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = w_frac, .a = fbuf, .b = c7, .imm = 1 });

    uint32_t prev = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = prev, .a = tot_slot, .size_bytes = 8 });
    uint32_t sum1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = sum1, .a = prev, .b = w_int });
    uint32_t sum2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = sum2, .a = sum1, .b = w_frac });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = sum2, .size_bytes = 8 });
    lir_jmp(lc, done_bb);
    lc->cur_bb = done_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = res_slot, .size_bytes = 8 });
    return out;
}

static void lir_emit_dyn_memcpy(ScLirLower *lc, uint32_t dst_ptr, uint32_t src_ptr, uint32_t n) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cond = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = n });
    lir_jnz(lc, cond, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t sp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = sp, .a = src_ptr, .b = iv });
    uint32_t byte_v = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = byte_v, .a = sp, .size_bytes = 1, .is_unsigned = true });
    uint32_t dp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = dst_ptr, .b = iv });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = byte_v, .size_bytes = 1 });
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = iv, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
}

static void lir_emit_dyn_memset(ScLirLower *lc, uint32_t dst_ptr, uint32_t val, uint32_t n) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cond = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = n });
    lir_jnz(lc, cond, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t dp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = dp, .a = dst_ptr, .b = iv });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dp, .b = val, .size_bytes = 1 });
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = iv, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
}

static uint32_t lir_emit_dyn_memcmp(ScLirLower *lc, uint32_t a_ptr, uint32_t b_ptr, uint32_t n) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t res_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = res_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = z, .size_bytes = 8 });

    uint32_t c_bb = lir_add_bb(lc->fn);
    uint32_t b_bb = lir_add_bb(lc->fn);
    uint32_t diff_bb = lir_add_bb(lc->fn);
    uint32_t step_bb = lir_add_bb(lc->fn);
    uint32_t x_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, c_bb);

    lc->cur_bb = c_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cond = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = n });
    lir_jnz(lc, cond, b_bb, x_bb);

    lc->cur_bb = b_bb;
    uint32_t ap = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ap, .a = a_ptr, .b = iv });
    uint32_t av = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = av, .a = ap, .size_bytes = 1, .is_unsigned = true });
    uint32_t bp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = bp, .a = b_ptr, .b = iv });
    uint32_t bv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = bv, .a = bp, .size_bytes = 1, .is_unsigned = true });
    uint32_t diff = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = diff, .a = av, .b = bv });
    lir_jnz(lc, diff, diff_bb, step_bb);

    lc->cur_bb = diff_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = diff, .size_bytes = 8 });
    lir_jmp(lc, x_bb);

    lc->cur_bb = step_bb;
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = iv, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, c_bb);

    lc->cur_bb = x_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = res_slot, .size_bytes = 8 });
    return out;
}

static uint32_t lir_emit_str_eq(ScLirLower *lc, uint32_t a_ptr, uint32_t b_ptr) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t res_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = res_slot, .imm = 8 });
    uint32_t z = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = z, .size_bytes = 8 });

    uint32_t loop_bb = lir_add_bb(lc->fn);
    uint32_t eq_bb = lir_add_bb(lc->fn);
    uint32_t step_bb = lir_add_bb(lc->fn);
    uint32_t hit_bb = lir_add_bb(lc->fn);
    uint32_t exit_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, loop_bb);

    lc->cur_bb = loop_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t ap = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ap, .a = a_ptr, .b = iv });
    uint32_t av = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = av, .a = ap, .size_bytes = 1, .is_unsigned = true });
    uint32_t bp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = bp, .a = b_ptr, .b = iv });
    uint32_t bv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = bv, .a = bp, .size_bytes = 1, .is_unsigned = true });
    uint32_t same = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CMP_EQ, .dst = same, .a = av, .b = bv });
    lir_jnz(lc, same, eq_bb, exit_bb);

    lc->cur_bb = eq_bb;
    lir_jnz(lc, av, step_bb, hit_bb);

    lc->cur_bb = hit_bb;
    uint32_t c1 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = c1, .size_bytes = 8 });
    lir_jmp(lc, exit_bb);

    lc->cur_bb = step_bb;
    uint32_t one = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = one, .imm = 1 });
    uint32_t nxt = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nxt, .a = iv, .b = one });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = nxt, .size_bytes = 8 });
    lir_jmp(lc, loop_bb);

    lc->cur_bb = exit_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = res_slot, .size_bytes = 8 });
    return out;
}

static uint32_t lir_emit_parse_i64(ScLirLower *lc, uint32_t s_ptr) {
    uint32_t i_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
    uint32_t neg_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = neg_slot, .imm = 8 });
    uint32_t acc_slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = acc_slot, .imm = 8 });

    uint32_t c0 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c0, .imm = 0 });
    uint32_t c1 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = c0, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = neg_slot, .b = c0, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = acc_slot, .b = c0, .size_bytes = 8 });

    /* Check leading '-' or '+' */
    uint32_t ch0 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ch0, .a = s_ptr, .size_bytes = 1, .is_unsigned = true });
    uint32_t cminus = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cminus, .imm = '-' });
    uint32_t is_m = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CMP_EQ, .dst = is_m, .a = ch0, .b = cminus });

    uint32_t m_bb = lir_add_bb(lc->fn);
    uint32_t chk_p_bb = lir_add_bb(lc->fn);
    uint32_t p_bb = lir_add_bb(lc->fn);
    uint32_t loop_bb = lir_add_bb(lc->fn);
    uint32_t body_bb = lir_add_bb(lc->fn);
    uint32_t done_bb = lir_add_bb(lc->fn);
    uint32_t neg_bb = lir_add_bb(lc->fn);
    uint32_t exit_bb = lir_add_bb(lc->fn);

    lir_jnz(lc, is_m, m_bb, chk_p_bb);

    lc->cur_bb = m_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = neg_slot, .b = c1, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = c1, .size_bytes = 8 });
    lir_jmp(lc, loop_bb);

    lc->cur_bb = chk_p_bb;
    uint32_t cplus = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = cplus, .imm = '+' });
    uint32_t is_p = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CMP_EQ, .dst = is_p, .a = ch0, .b = cplus });
    lir_jnz(lc, is_p, p_bb, loop_bb);

    lc->cur_bb = p_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = c1, .size_bytes = 8 });
    lir_jmp(lc, loop_bb);

    lc->cur_bb = loop_bb;
    uint32_t iv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t cp = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = cp, .a = s_ptr, .b = iv });
    uint32_t ch = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ch, .a = cp, .size_bytes = 1, .is_unsigned = true });
    uint32_t czero = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = czero, .imm = '0' });
    uint32_t dig = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = dig, .a = ch, .b = czero });
    uint32_t c10 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c10, .imm = 10 });
    uint32_t is_d = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = is_d, .a = dig, .b = c10 });
    lir_jnz(lc, is_d, body_bb, done_bb);

    lc->cur_bb = body_bb;
    uint32_t acc = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = acc, .a = acc_slot, .size_bytes = 8, .is_unsigned = true });
    uint32_t mul10 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = mul10, .a = acc, .b = c10 });
    uint32_t nacc = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = nacc, .a = mul10, .b = dig });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = acc_slot, .b = nacc, .size_bytes = 8 });
    uint32_t ni = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ni, .a = iv, .b = c1 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = ni, .size_bytes = 8 });
    lir_jmp(lc, loop_bb);

    lc->cur_bb = done_bb;
    uint32_t was_neg = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = was_neg, .a = neg_slot, .size_bytes = 8 });
    lir_jnz(lc, was_neg, neg_bb, exit_bb);

    lc->cur_bb = neg_bb;
    uint32_t fv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = fv, .a = acc_slot, .size_bytes = 8 });
    uint32_t nfv = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_NEG, .dst = nfv, .a = fv });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = acc_slot, .b = nfv, .size_bytes = 8 });
    lir_jmp(lc, exit_bb);

    lc->cur_bb = exit_bb;
    uint32_t out = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = out, .a = acc_slot, .size_bytes = 8 });
    return out;
}

static uint32_t lir_round8(uint64_t v) {
    return (uint32_t)((v + 7ULL) & ~7ULL);
}

static bool lir_is_aggregate_ty(const ScType *ty) {
    return ty != nullptr && (ty->kind == SC_TY_STRUCT || ty->kind == SC_TY_SLICE);
}

static uint32_t lir_alloca(ScLirLower *lc, uint64_t bytes) {
    uint32_t slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = slot, .imm = (int64_t)lir_round8(bytes > 0 ? bytes : 8) });
    return slot;
}

static uint32_t lir_addr_off(ScLirLower *lc, uint32_t base, uint64_t off) {
    if (off == 0) return base;
    uint32_t ov = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = ov, .imm = (int64_t)off });
    uint32_t p = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = p, .a = base, .b = ov });
    return p;
}

/* Materialize an aggregate (struct or slice) value into a fresh temp padded to
 * a multiple of 8 bytes, so ABI moves can always transfer whole 8-byte words. */
static uint32_t lir_aggregate_temp(ScLirLower *lc, const ScExpr *ae, const ScType *ty) {
    uint64_t sz = sc_layout_of(lc->target, (ScType *)ty).size;
    uint32_t tmp = lir_alloca(lc, sz);
    if (ty->kind == SC_TY_SLICE) {
        uint32_t p = SC_VREG_NONE, l = SC_VREG_NONE;
        lir_lower_slice_pair(lc, ae, &p, &l);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = tmp, .b = p, .size_bytes = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(lc, tmp, 8), .b = l, .size_bytes = 8 });
    } else {
        uint32_t src = lir_lower_lvalue_addr(lc, ae);
        if (src != SC_VREG_NONE) lir_emit_copy_bytes(lc, tmp, src, sz);
    }
    return tmp;
}

static uint32_t lir_f64_to_f32(ScLirLower *lc, uint32_t v) {
    uint32_t r = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_F64_TO_F32, .dst = r, .a = v });
    return r;
}

static uint32_t lir_f32_to_f64(ScLirLower *lc, uint32_t v) {
    uint32_t r = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_F32_TO_F64, .dst = r, .a = v });
    return r;
}

static const char *const SC_LIR_INTRINSICS[] = {
    "ckd_add", "ckd_mul", "ckd_sub", "sc_abs_i64", "sc_alloc_pages", "sc_bswap64", "sc_clamp_i64",
    "sc_clock_ns", "sc_close_fd", "sc_clz64", "sc_ctz64", "sc_exit", "sc_fabs", "sc_fnv1a64",
    "sc_free_pages", "sc_getpid", "sc_getrandom", "sc_max_i64", "sc_memcmp", "sc_memcpy", "sc_memset",
    "sc_min_i64", "sc_open_read", "sc_open_write", "sc_parse_i64", "sc_popcount64", "sc_print",
    "sc_print_f64", "sc_print_hex64", "sc_print_i64", "sc_print_u64", "sc_read_fd", "sc_read_stdin",
    "sc_rename", "sc_rotl64", "sc_rotr64", "sc_sleep_ms", "sc_sqrt", "sc_str_eq", "sc_strlen",
    "sc_unlink", "sc_write_fd", "sc_write_stderr", "sc_write_stdout",
};

static bool lir_is_intrinsic_name(const char *cs) {
    for (size_t i = 0; i < sizeof SC_LIR_INTRINSICS / sizeof SC_LIR_INTRINSICS[0]; ++i) {
        if (strcmp(cs, SC_LIR_INTRINSICS[i]) == 0) return true;
    }
    return false;
}

/*
 * M5a: lower a real function call (direct, extern/FFI, or through a function
 * pointer) with full C-ABI argument and return classification. Returns the
 * scalar result vreg, or for aggregate returns the address of a buffer that
 * holds the returned value.
 */
static uint32_t lir_lower_abi_call(ScLirLower *lc, const ScExpr *e) {
    const ScType *cty = e->call.callee->ty;
    bool indirect = cty != nullptr && cty->kind == SC_TY_PTR;
    const ScType *fty = indirect ? cty->ptr.inner : cty;
    bool has_fty = fty != nullptr && fty->kind == SC_TY_FUNC;
    size_t n = e->call.arg_count;

    ScType **ptys = sc_arena_alloc_array(lc->arena, ScType *, n > 0 ? n : 1);
    for (size_t i = 0; i < n; ++i) {
        ptys[i] = (has_fty && i < fty->func.param_count) ? fty->func.params[i] : e->call.args[i]->ty;
    }
    const ScType *rty = has_fty ? fty->func.ret : e->ty;

    ScAbiSig sig;
    sc_abi_compute_sig(lc->arena, lc->target, rty, ptys, n, &sig);

    /* Q6: strict left-to-right argument evaluation. */
    uint32_t *vals = sc_arena_alloc_array(lc->arena, uint32_t, n > 0 ? n : 1);
    for (size_t i = 0; i < n; ++i) {
        const ScExpr *ae = e->call.args[i];
        if (sig.args[i].cls.is_aggregate) {
            vals[i] = lir_aggregate_temp(lc, ae, ptys[i]);
        } else {
            uint32_t v = lir_lower_expr(lc, ae);
            v = lir_coerce(lc, v, ae, ptys[i]);
            if (sig.args[i].cls.is_f32) v = lir_f64_to_f32(lc, v);
            vals[i] = v;
        }
    }

    uint32_t fn_ptr = indirect ? lir_lower_expr(lc, e->call.callee) : SC_VREG_NONE;

    bool agg_ret = sig.ret.is_aggregate && sig.ret.pass != SC_PASS_VOID;
    uint32_t ret_buf = SC_VREG_NONE;
    if (agg_ret || sig.has_sret) ret_buf = lir_alloca(lc, sig.ret.size);

    size_t cnt = (sig.has_sret ? 1U : 0U) + ((agg_ret && !sig.has_sret) ? 1U : 0U);
    for (size_t i = 0; i < n; ++i) cnt += sig.args[i].loc_count;
    uint32_t *args = sc_arena_alloc_array(lc->arena, uint32_t, cnt > 0 ? cnt : 1);
    ScLirAbiLoc *abi = sc_arena_alloc_array(lc->arena, ScLirAbiLoc, cnt > 0 ? cnt : 1);
    size_t k = 0;
    if (sig.has_sret) {
        args[k] = ret_buf;
        abi[k++] = sig.sret_loc;
    }
    for (size_t i = 0; i < n; ++i) {
        for (uint32_t j = 0; j < sig.args[i].loc_count; ++j) {
            args[k] = vals[i];
            abi[k++] = sig.args[i].locs[j];
        }
    }
    if (agg_ret && !sig.has_sret) {
        args[k] = ret_buf;
        abi[k++] = (ScLirAbiLoc){ .file = SC_ABI_RETBUF };
    }

    uint32_t r = lir_new_vreg(lc->fn);
    ScLirInst ins = {
        .op = indirect ? LIR_CALL_INDIRECT : LIR_CALL,
        .dst = r,
        .dst2 = SC_VREG_NONE,
        .a = fn_ptr,
        .callee = indirect ? SC_SYM_NONE : e->call.callee->ident,
        .args = args,
        .arg_count = k,
        .abi = abi,
        .imm = (int64_t)sig.stack_bytes,
        .fpr_used = sig.fpr_used,
    };
    if (sig.ret.pass == SC_PASS_DIRECT) {
        ins.ret_count = sig.ret_loc_count;
        for (uint8_t p = 0; p < sig.ret_loc_count; ++p) ins.rets[p] = sig.ret_locs[p];
    }
    lir_emit(lc, ins);

    if (agg_ret) return ret_buf;
    if (sig.ret.pass == SC_PASS_DIRECT && sig.ret.is_f32) return lir_f32_to_f64(lc, r);
    /* M5c: SysV and AAPCS64 leave the bits of a narrow integer return above its
     * width unspecified (Clang returns int32 -5 as 0x00000000fffffffb), so make
     * it canonical before native code compares or widens it. */
    LirCTy rt = lir_cty_of_type(lc->target, e->ty);
    if (rt.kind == LIR_C_INT || rt.kind == LIR_C_BOOL) {
        return lir_canon_bits(lc, r, rt.bits, rt.is_u);
    }
    return r;
}

static uint32_t lir_lower_call_impl(ScLirLower *lc, const ScExpr *e, uint32_t *out_dst2);

static uint32_t lir_lower_call(ScLirLower *lc, const ScExpr *e, uint32_t *out_dst2) {
    if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) {
        if (out_dst2 != nullptr) *out_dst2 = SC_VREG_NONE;
        return SC_VREG_NONE;
    }
    ScSpan saved = lc->span;
    if (e->span.file_id != SC_FILE_NONE) lc->span = e->span;
    uint32_t result = lir_lower_call_impl(lc, e, out_dst2);
    lc->span = saved;
    sc_recursion_leave(lc->diag);
    return result;
}

static uint32_t lir_lower_call_impl(ScLirLower *lc, const ScExpr *e, uint32_t *out_dst2) {
    if (out_dst2 != nullptr) *out_dst2 = SC_VREG_NONE;
    {
        ScSymId cn = e->call.callee->kind == SC_EXPR_IDENT ? e->call.callee->ident : SC_SYM_NONE;
        bool indirect = e->call.callee->ty != nullptr && e->call.callee->ty->kind == SC_TY_PTR;
        if (indirect || cn == SC_SYM_NONE || !lir_is_intrinsic_name(sc_intern_str(lc->intern, cn))) {
            return lir_lower_abi_call(lc, e);
        }
    }
    /* Built-in intrinsics: scalar arguments (slices expand to {ptr, len}). */
    size_t abi_cap = 0;
    for (size_t i = 0; i < e->call.arg_count; ++i) {
        ScType *at = e->call.args[i]->ty;
        abi_cap += (at != nullptr && at->kind == SC_TY_SLICE) ? 2 : 1;
    }
    uint32_t *args = abi_cap > 0 ? sc_arena_alloc_array(lc->arena, uint32_t, abi_cap) : nullptr;
    size_t ai = 0;
    for (size_t i = 0; i < e->call.arg_count; ++i) {
        const ScExpr *ae = e->call.args[i];
        if (ae->ty != nullptr && ae->ty->kind == SC_TY_SLICE) {
            uint32_t ptr_v = SC_VREG_NONE, len_v = SC_VREG_NONE;
            lir_lower_slice_pair(lc, ae, &ptr_v, &len_v);
            args[ai++] = ptr_v;
            args[ai++] = len_v;
        } else {
            args[ai++] = lir_lower_expr(lc, ae);
        }
    }
    (void)ai;
    uint32_t r = lir_new_vreg(lc->fn);
    ScSymId cname = e->call.callee->kind == SC_EXPR_IDENT ? e->call.callee->ident : SC_SYM_NONE;
    if (cname != SC_SYM_NONE) {
        const char *cs = sc_intern_str(lc->intern, cname);
        if (e->call.arg_count == 2 && strcmp(cs, "sc_write_stdout") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = r, .a = args[0], .b = args[1], .imm = 1 });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_write_stderr") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = r, .a = args[0], .b = args[1], .imm = 2 });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_read_stdin") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_READ, .dst = r, .a = args[0], .b = args[1] });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_alloc_pages") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_MMAP, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_free_pages") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_MUNMAP, .dst = r, .a = args[0], .b = args[1] });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_exit") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_EXIT, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 0 && strcmp(cs, "sc_clock_ns") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_CLOCK_NS, .dst = r });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_strlen") == 0) {
            return lir_emit_strlen(lc, args[0]);
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_print") == 0) {
            uint32_t slen = lir_emit_strlen(lc, args[0]);
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_WRITE, .dst = r, .a = args[0], .b = slen, .imm = 1 });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_print_i64") == 0) {
            return lir_emit_print_int(lc, args[0], true);
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_print_u64") == 0) {
            return lir_emit_print_int(lc, args[0], false);
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_print_hex64") == 0) {
            return lir_emit_print_hex64(lc, args[0]);
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_print_f64") == 0) {
            return lir_emit_print_f64(lc, args[0]);
        }
        if (e->call.arg_count == 3 && strcmp(cs, "sc_memcpy") == 0) {
            lir_emit_dyn_memcpy(lc, args[0], args[1], args[2]);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
            return r;
        }
        if (e->call.arg_count == 3 && strcmp(cs, "sc_memset") == 0) {
            lir_emit_dyn_memset(lc, args[0], args[1], args[2]);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
            return r;
        }
        if (e->call.arg_count == 3 && strcmp(cs, "sc_memcmp") == 0) {
            return lir_emit_dyn_memcmp(lc, args[0], args[1], args[2]);
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_open_read") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_OPENAT, .dst = r, .a = args[0], .imm = 0 });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_open_write") == 0) {
            /* Linux O_WRONLY|O_CREAT|O_TRUNC = 0x241 on both x86-64 and AArch64 */
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_OPENAT, .dst = r, .a = args[0], .imm = 0x241 });
            return r;
        }
        if (e->call.arg_count == 3 && strcmp(cs, "sc_read_fd") == 0) {
            uint32_t *len_arg = sc_arena_alloc_array(lc->arena, uint32_t, 1);
            len_arg[0] = args[2];
            lir_emit(lc, (ScLirInst){
                .op = LIR_SYSCALL_READ_FD, .dst = r, .a = args[0], .b = args[1],
                .args = len_arg, .arg_count = 1,
            });
            return r;
        }
        if (e->call.arg_count == 3 && strcmp(cs, "sc_write_fd") == 0) {
            uint32_t *len_arg = sc_arena_alloc_array(lc->arena, uint32_t, 1);
            len_arg[0] = args[2];
            lir_emit(lc, (ScLirInst){
                .op = LIR_SYSCALL_WRITE_FD, .dst = r, .a = args[0], .b = args[1],
                .args = len_arg, .arg_count = 1,
            });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_close_fd") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_CLOSE, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_unlink") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_UNLINKAT, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_rename") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_RENAMEAT2, .dst = r, .a = args[0], .b = args[1] });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_clz64") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_CLZ64, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_ctz64") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_CTZ64, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_bswap64") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_BSWAP64, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_rotl64") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_ROTL64, .dst = r, .a = args[0], .b = args[1] });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_rotr64") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_ROTR64, .dst = r, .a = args[0], .b = args[1] });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_abs_i64") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_ABS_I64, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_min_i64") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_MIN_I64, .dst = r, .a = args[0], .b = args[1] });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_max_i64") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_MAX_I64, .dst = r, .a = args[0], .b = args[1] });
            return r;
        }
        if (e->call.arg_count == 3 && strcmp(cs, "sc_clamp_i64") == 0) {
            uint32_t hi_v = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_MAX_I64, .dst = hi_v, .a = args[0], .b = args[1] });
            lir_emit(lc, (ScLirInst){ .op = LIR_MIN_I64, .dst = r, .a = hi_v, .b = args[2] });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_fnv1a64") == 0) {
            uint32_t i_slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = i_slot, .imm = 8 });
            uint32_t h_slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = h_slot, .imm = 8 });
            uint32_t z = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = z, .imm = 0 });
            uint32_t init_h = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = init_h, .imm = (int64_t)0xcbf29ce484222325ULL });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = z, .size_bytes = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = h_slot, .b = init_h, .size_bytes = 8 });

            uint32_t c_bb = lir_add_bb(lc->fn);
            uint32_t b_bb = lir_add_bb(lc->fn);
            uint32_t x_bb = lir_add_bb(lc->fn);
            lir_jmp(lc, c_bb);

            lc->cur_bb = c_bb;
            uint32_t iv = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = iv, .a = i_slot, .size_bytes = 8, .is_unsigned = true });
            uint32_t cond = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_UCMP_LT, .dst = cond, .a = iv, .b = args[1] });
            lir_jnz(lc, cond, b_bb, x_bb);

            lc->cur_bb = b_bb;
            uint32_t bp = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = bp, .a = args[0], .b = iv });
            uint32_t bv = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = bv, .a = bp, .size_bytes = 1, .is_unsigned = true });
            uint32_t hv = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = hv, .a = h_slot, .size_bytes = 8, .is_unsigned = true });
            uint32_t xh = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_XOR, .dst = xh, .a = hv, .b = bv });
            uint32_t prime = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = prime, .imm = (int64_t)0x00000100000001b3ULL });
            uint32_t nh = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = nh, .a = xh, .b = prime });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = h_slot, .b = nh, .size_bytes = 8 });
            uint32_t c1 = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
            uint32_t ni = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ni, .a = iv, .b = c1 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = i_slot, .b = ni, .size_bytes = 8 });
            lir_jmp(lc, c_bb);

            lc->cur_bb = x_bb;
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = r, .a = h_slot, .size_bytes = 8, .is_unsigned = true });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_sqrt") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_FSQRT, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_fabs") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_FABS, .dst = r, .a = args[0] });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_str_eq") == 0) {
            return lir_emit_str_eq(lc, args[0], args[1]);
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_parse_i64") == 0) {
            return lir_emit_parse_i64(lc, args[0]);
        }
        if (e->call.arg_count == 0 && strcmp(cs, "sc_getpid") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_GETPID, .dst = r });
            return r;
        }
        if (e->call.arg_count == 2 && strcmp(cs, "sc_getrandom") == 0) {
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_GETRANDOM, .dst = r, .a = args[0], .b = args[1] });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_sleep_ms") == 0) {
            uint32_t c1000 = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1000, .imm = 1000 });
            uint32_t c1m = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1m, .imm = 1000000 });
            uint32_t sec = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_UDIV, .dst = sec, .a = args[0], .b = c1000 });
            uint32_t rem = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_UREM, .dst = rem, .a = args[0], .b = c1000 });
            uint32_t nsec = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = nsec, .a = rem, .b = c1m });
            uint32_t ts = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = ts, .imm = 16 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ts, .b = sec, .size_bytes = 8 });
            uint32_t c8 = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c8, .imm = 8 });
            uint32_t ts8 = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = ts8, .a = ts, .b = c8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = ts8, .b = nsec, .size_bytes = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_NANOSLEEP, .dst = r, .a = ts });
            return r;
        }
        if (e->call.arg_count == 1 && strcmp(cs, "sc_popcount64") == 0) {
            /* Branchless O(1) SWAR 64-bit popcount */
            uint32_t x = args[0];
            uint32_t c1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c1, .imm = 1 });
            uint32_t c2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c2, .imm = 2 });
            uint32_t c4 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c4, .imm = 4 });
            uint32_t c56 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = c56, .imm = 56 });
            uint32_t m1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = m1, .imm = (int64_t)0x5555555555555555ULL });
            uint32_t m2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = m2, .imm = (int64_t)0x3333333333333333ULL });
            uint32_t m4 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = m4, .imm = (int64_t)0x0F0F0F0F0F0F0F0FULL });
            uint32_t h01 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = h01, .imm = (int64_t)0x0101010101010101ULL });
            uint32_t t1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = t1, .a = x, .b = c1 });
            uint32_t t2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = t2, .a = t1, .b = m1 });
            uint32_t x1 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = x1, .a = x, .b = t2 });
            uint32_t t3 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = t3, .a = x1, .b = m2 });
            uint32_t t4 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = t4, .a = x1, .b = c2 });
            uint32_t t5 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = t5, .a = t4, .b = m2 });
            uint32_t x2 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = x2, .a = t3, .b = t5 });
            uint32_t t6 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = t6, .a = x2, .b = c4 });
            uint32_t t7 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = t7, .a = x2, .b = t6 });
            uint32_t x3 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_AND, .dst = x3, .a = t7, .b = m4 });
            uint32_t x4 = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){ .op = LIR_MUL, .dst = x4, .a = x3, .b = h01 });
            lir_emit(lc, (ScLirInst){ .op = LIR_SHR, .dst = r, .a = x4, .b = c56 });
            return r;
        }
        if (e->call.arg_count == 3 &&
            (strcmp(cs, "ckd_add") == 0 || strcmp(cs, "ckd_sub") == 0 || strcmp(cs, "ckd_mul") == 0)) {
            ScLirOp cop = strcmp(cs, "ckd_add") == 0 ? LIR_CKD_ADD
                          : (strcmp(cs, "ckd_sub") == 0 ? LIR_CKD_SUB : LIR_CKD_MUL);
            uint32_t res_v = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = cop, .dst = r, .dst2 = res_v, .a = args[1], .b = args[2] });
            const ScType *pt = e->call.args[0]->ty;
            uint8_t sz = (pt != nullptr && pt->kind == SC_TY_PTR)
                             ? lir_scalar_size(lc->target, pt->ptr.inner)
                             : 8;
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = args[0], .b = res_v, .size_bytes = sz });
            return r;
        }
    }
    /* An intrinsic name with an arity the type checker should have rejected. */
    lir_emit(lc, (ScLirInst){ .op = LIR_TRAP });
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
    return r;
}

static void lir_lower_stmt_impl(ScLirLower *lc, const ScStmt *s);

static void lir_debug_child_scope(ScLirLower *lc, ScSpan span) {
    ScLirDebugScope *parent = lc->debug_scope;
    ScLirDebugScope *child = sc_arena_alloc(lc->arena, ScLirDebugScope);
    *child = (ScLirDebugScope){ .span = span, .next = parent->children };
    parent->children = child;
    lc->debug_scope = child;
}

static void lir_debug_after_declaration(ScLirLower *lc, const ScStmt *stmt) {
    if (lc->debug_scope == nullptr || stmt->kind != SC_STMT_VAR) return;
    ScSpan scope = lc->debug_scope->span;
    ScSpan decl = stmt->span;
    uint64_t begin = (uint64_t)decl.offset + decl.len;
    uint64_t end = (uint64_t)scope.offset + scope.len;
    if (scope.file_id == decl.file_id && begin > scope.offset && begin < end && begin <= UINT32_MAX) {
        /* A named local only enters the debugger's scope once its declaration ends. */
        lir_debug_child_scope(lc, sc_span_make(scope.file_id, (uint32_t)begin, (uint32_t)(end - begin)));
    }
}

static void lir_lower_stmt(ScLirLower *lc, const ScStmt *s) {
    if (s == nullptr || !sc_recursion_enter(lc->diag, s->span)) return;
    ScSpan saved = lc->span;
    if (s->span.file_id != SC_FILE_NONE) lc->span = s->span;
    ScLirDebugScope *scope = lc->debug_scope;
    if (scope != nullptr && s != lc->function_body && (s->kind == SC_STMT_BLOCK || s->kind == SC_STMT_FOR)) {
        lir_debug_child_scope(lc, s->span);
    }
    lir_lower_stmt_impl(lc, s);
    lc->debug_scope = scope;
    lc->span = saved;
    sc_recursion_leave(lc->diag);
}

static void lir_free_arena_chain(ScLirLower *lc, const ScLirArenaRegion *region) {
    if (lc->fn->blocks[lc->cur_bb].term.kind != LIR_TERM_NONE) return;
    /* Unmap the whole chain: while (c) { n = c[0]; munmap(c, c[8]); c = n; } */
    uint32_t head_bb = lir_add_bb(lc->fn);
    uint32_t body_bb = lir_add_bb(lc->fn);
    uint32_t done_bb = lir_add_bb(lc->fn);
    lir_jmp(lc, head_bb);
    lc->cur_bb = head_bb;
    uint32_t c = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = c, .a = region->base_slot, .size_bytes = 8 });
    lir_jnz(lc, lir_op2(lc, LIR_CMP_NE, c, lir_k(lc, 0)), body_bb, done_bb);
    lc->cur_bb = body_bb;
    uint32_t c2 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = c2, .a = region->base_slot, .size_bytes = 8 });
    uint32_t next = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = next, .a = c2, .size_bytes = 8 });
    uint32_t csz = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = csz, .a = lir_op2(lc, LIR_ADD, c2, lir_k(lc, 8)), .size_bytes = 8 });
    uint32_t rc = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_SYSCALL_MUNMAP, .dst = rc, .a = c2, .b = csz });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = region->base_slot, .b = next, .size_bytes = 8 });
    lir_jmp(lc, head_bb);
    lc->cur_bb = done_bb;
}

static void lir_reset_arena(ScLirLower *lc, const ScLirArenaRegion *region) {
    lir_free_arena_chain(lc, region);
    /* The next allocation grows the empty chain and maps zeroed storage. */
    uint32_t zero = lir_k(lc, 0);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = region->off_slot, .b = zero, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = region->cap_slot, .b = zero, .size_bytes = 8 });
}

static void lir_lower_defer(ScLirLower *lc) {
    const ScLirDefer *defer = lc->defers;
    lc->defers = defer->prev;
    lir_lower_stmt(lc, defer->body);
}

/* Emit cleanup on this edge without changing the lexical state used to
 * lower alternative paths. Run each arena's defers while it is still live. */
static void lir_exit_arenas(ScLirLower *lc, const ScLirArenaRegion *keep, bool returning) {
    const ScLirArenaRegion *saved_region = lc->arena_region;
    const ScLirDefer *saved_defers = lc->defers;
    while (lc->arena_region != keep) {
        const ScLirArenaRegion *region = lc->arena_region;
        while (lc->defers != region->outer_defers) lir_lower_defer(lc);
        lir_free_arena_chain(lc, region);
        lc->arena_region = region->prev;
    }
    if (returning) {
        while (lc->defers != nullptr) lir_lower_defer(lc);
    }
    lc->arena_region = saved_region;
    lc->defers = saved_defers;
}

typedef struct ScVectorSlice {
    const ScExpr *expr;
    struct ScVectorSlice *next;
    uint32_t base;
    uint32_t fp_load;
    uint8_t bytes;
    bool indexed_by_bytes;
} ScVectorSlice;

typedef struct ScVectorExpr {
    ScLirOp op;
    LirCTy type;
    const ScExpr *expr;
    ScVectorSlice *slice;
    const struct ScVectorExpr *lhs;
    const struct ScVectorExpr *rhs;
} ScVectorExpr;

typedef struct ScVectorLoop {
    ScSpan body_span;
    const ScVrpBinding *index;
    ScVectorSlice *slices;
    ScVectorSlice *destination; /* Null for a reduction. */
    const ScExpr *accumulator;
    uint8_t lane_bytes;
    uint8_t element_bytes;
    bool floating;
} ScVectorLoop;

static bool lir_uses_binding(const ScExpr *expr, const ScVrpBinding *binding) {
    return binding != nullptr && expr != nullptr && expr->kind == SC_EXPR_IDENT &&
           expr->vrp_binding == binding;
}

static bool lir_vector_slice(const ScExpr *expr) {
    return expr->kind == SC_EXPR_IDENT && expr->vrp_binding != nullptr &&
           !expr->vrp_binding->address_taken && expr->ty->kind == SC_TY_SLICE &&
           !expr->ty->is_volatile && !expr->ty->slice.elem->is_volatile;
}

static bool lir_vector_index(const ScExpr *expr, const ScVrpBinding *index) {
    return expr->kind == SC_EXPR_INDEX && expr->index.bounds_elided &&
           lir_vector_slice(expr->index.base) && lir_uses_binding(expr->index.index, index) &&
           expr->ty->kind == SC_TY_PRIM && (sc_type_is_integer(expr->ty) || lir_is_float(expr->ty));
}

static ScVectorSlice *lir_vector_slice_plan(ScLirLower *lc, ScVectorLoop *loop,
                                           const ScExpr *index, uint8_t bytes) {
    const ScExpr *expr = index->index.base;
    for (ScVectorSlice *slice = loop->slices; slice != nullptr; slice = slice->next) {
        if (slice->expr->vrp_binding == expr->vrp_binding) return slice;
    }
    ScVectorSlice *slice = sc_arena_alloc(lc->arena, ScVectorSlice);
    *slice = (ScVectorSlice){ .expr = expr, .next = loop->slices, .base = SC_VREG_NONE,
                              .fp_load = SC_VREG_NONE, .bytes = bytes };
    loop->slices = slice;
    if (bytes > loop->element_bytes) loop->element_bytes = bytes;
    return slice;
}

static ScLirOp lir_vector_binary_op(ScTokKind op) {
    switch (op) {
        case SC_TOK_PLUS: return LIR_ADD;
        case SC_TOK_MINUS: return LIR_SUB;
        case SC_TOK_STAR: return LIR_MUL;
        case SC_TOK_AMP: return LIR_AND;
        case SC_TOK_PIPE: return LIR_OR;
        case SC_TOK_CARET: return LIR_XOR;
        default: return LIR_NOP;
    }
}

static bool lir_vector_may_trap(const ScLirLower *lc, LirCTy type, ScLirOp op) {
    return lc->prog->trap_overflow && !type.is_u &&
           (op == LIR_ADD || op == LIR_SUB || op == LIR_MUL);
}

static const ScVectorExpr *lir_analyze_vector_expr(ScLirLower *lc, ScVectorLoop *loop,
                                                 const ScExpr *expr);

static ScVectorExpr lir_vector_expr_plan(ScLirLower *lc, ScVectorLoop *loop, const ScExpr *expr) {
    const uint32_t lane_bits = loop->lane_bytes * 8u;
    switch (expr->kind) {
        case SC_EXPR_INT: {
            if (loop->floating) break;
            LirCTy type = lir_cty(lc, expr);
            if (type.kind == LIR_C_INT && type.bits <= lane_bits) {
                return (ScVectorExpr){ .op = LIR_VSPLAT, .type = type };
            }
            break;
        }
        case SC_EXPR_FLOAT:
            if (loop->floating && lane_bits == 64) {
                return (ScVectorExpr){ .op = LIR_VSPLAT, .type = lir_cty(lc, expr) };
            }
            break;
        case SC_EXPR_INDEX: {
            if (!lir_vector_index(expr, loop->index)) break;
            LirCTy type = lir_cty(lc, expr);
            if (type.kind != (loop->floating ? LIR_C_FLOAT : LIR_C_INT) ||
                (loop->floating && type.bits != lane_bits)) break;
            bool narrow_dot = !loop->floating && loop->accumulator != nullptr && lane_bits == 64 &&
                              type.bits == 16 && !type.is_u;
            if ((!narrow_dot && type.bits != 32 && type.bits != 64) || type.bits > lane_bits) break;
            ScVectorSlice *slice = lir_vector_slice_plan(lc, loop, expr, (uint8_t)(type.bits / 8));
            if (narrow_dot && loop->element_bytes < 4) loop->element_bytes = 4;
            return (ScVectorExpr){ .op = LIR_VLOAD, .type = type, .slice = slice };
        }
        case SC_EXPR_CAST: {
            if (loop->floating) {
                LirCTy type = lir_cty_of_type(lc->target, expr->ty);
                if (type.kind == LIR_C_FLOAT && type.bits == lane_bits && expr->cast.expr->kind == SC_EXPR_FLOAT) {
                    return (ScVectorExpr){ .op = LIR_VSPLAT, .type = type };
                }
                break;
            }
            if (!sc_type_is_integer(expr->ty) || expr->ty->kind != SC_TY_PRIM) break;
            LirCTy type = lir_cty_of_type(lc->target, expr->ty);
            if (type.bits != lane_bits) break;
            const ScVectorExpr *source = lir_analyze_vector_expr(lc, loop, expr->cast.expr);
            if (source == nullptr) break;
            /* All lanes already carry the load's or literal's extension. A
             * cast to the lane width changes only the C type of these bits. */
            return (ScVectorExpr){ .op = LIR_COPY, .type = type, .lhs = source };
        }
        case SC_EXPR_BINARY: {
            ScLirOp op = loop->floating ? lir_fp_binary_op(expr->binary.op) : lir_vector_binary_op(expr->binary.op);
            if (op == LIR_NOP) break;
            const ScVectorExpr *lhs = lir_analyze_vector_expr(lc, loop, expr->binary.lhs);
            const ScVectorExpr *rhs = lir_analyze_vector_expr(lc, loop, expr->binary.rhs);
            if (lhs == nullptr || rhs == nullptr) break;
            if (loop->floating) return (ScVectorExpr){ .op = op, .type = lhs->type, .lhs = lhs, .rhs = rhs };
            LirCTy type = lir_cty_common(lhs->type, rhs->type);
            /* A narrower intermediate may wrap before being widened. */
            if (type.bits != lane_bits || lir_vector_may_trap(lc, type, op)) break;
            return (ScVectorExpr){ .op = op, .type = type, .lhs = lhs, .rhs = rhs };
        }
        default:
            break;
    }
    return (ScVectorExpr){};
}

static const ScVectorExpr *lir_analyze_vector_expr(ScLirLower *lc, ScVectorLoop *loop, const ScExpr *expr) {
    if (!sc_recursion_enter(lc->diag, expr->span)) return nullptr;
    ScVectorExpr plan = lir_vector_expr_plan(lc, loop, expr);
    sc_recursion_leave(lc->diag);
    if (plan.op == LIR_NOP) return nullptr;
    plan.expr = expr;
    ScVectorExpr *result = sc_arena_alloc(lc->arena, ScVectorExpr);
    *result = plan;
    return result;
}

static const ScVrpBinding *lir_vector_induction(ScLirLower *lc, const ScStmt *stmt) {
    const ScStmt *init = stmt->for_s.init;
    const ScExpr *cond = stmt->for_s.cond;
    const ScExpr *step = stmt->for_s.step;
    if (lc->in_unsafe || init == nullptr || init->kind != SC_STMT_VAR || init->var.init == nullptr ||
        init->var.init->kind != SC_EXPR_INT || init->var.init->int_lit.val != 0 ||
        init->var.vrp_binding == nullptr || init->var.vrp_binding->address_taken ||
        init->var.resolved_type->is_volatile) return nullptr;
    LirCTy index_type = lir_cty_of_type(lc->target, init->var.resolved_type);
    if (index_type.kind != LIR_C_INT || index_type.bits != 64 || !index_type.is_u) return nullptr;
    const ScVrpBinding *index = init->var.vrp_binding;

    if (cond == nullptr || cond->kind != SC_EXPR_BINARY || cond->binary.op != SC_TOK_LT ||
        !lir_uses_binding(cond->binary.lhs, index) || step == nullptr ||
        step->kind != SC_EXPR_UNARY || step->unary.op != SC_TOK_PLUSPLUS ||
        !lir_uses_binding(step->unary.operand, index)) return nullptr;
    const ScExpr *bound = cond->binary.rhs;
    if (bound->kind != SC_EXPR_MEMBER || bound->member.is_arrow || !lir_vector_slice(bound->member.base) ||
        strcmp(sc_intern_str(lc->intern, bound->member.field), "len") != 0) return nullptr;
    return index;
}

static const ScVectorExpr *lir_analyze_vector_loop(ScLirLower *lc, const ScStmt *stmt, ScVectorLoop *loop) {
    loop->index = lir_vector_induction(lc, stmt);
    if (loop->index == nullptr) return nullptr;
    const ScStmt *body = stmt->for_s.body;

    /* A single straight-line write makes the loop innermost. It may only
     * update an unaliased local accumulator or the current slice element. */
    if (body->kind == SC_STMT_BLOCK && !body->block.is_unsafe && body->block.count == 1) body = body->block.stmts[0];
    if (body->kind != SC_STMT_EXPR || body->expr.expr->kind != SC_EXPR_BINARY) return nullptr;
    const ScExpr *assign = body->expr.expr;
    loop->body_span = assign->span;
    const ScExpr *dst = assign->binary.lhs;
    const ScExpr *value = assign->binary.rhs;
    if (dst->ty->kind != SC_TY_PRIM || dst->ty->is_volatile) return nullptr;
    LirCTy type = lir_cty_of_type(lc->target, dst->ty);
    loop->floating = type.kind == LIR_C_FLOAT;
    if (!loop->floating && !sc_type_is_integer(dst->ty)) return nullptr;
    if (type.bits != 32 && type.bits != 64) return nullptr;
    loop->lane_bytes = (uint8_t)(type.bits / 8);
    if (assign->binary.op == SC_TOK_EQ && lir_vector_index(dst, loop->index)) {
        loop->destination = lir_vector_slice_plan(lc, loop, dst, loop->lane_bytes);
    } else {
        if (loop->floating && !lc->prog->fp_reassociate) return nullptr;
        const ScVrpBinding *acc = dst->vrp_binding;
        if (!lir_uses_binding(dst, acc) || acc == loop->index || acc->address_taken) return nullptr;
        if (assign->binary.op == SC_TOK_EQ && value->kind == SC_EXPR_BINARY && value->binary.op == SC_TOK_PLUS &&
            lir_uses_binding(value->binary.lhs, acc)) {
            value = value->binary.rhs;
        } else if (assign->binary.op != SC_TOK_PLUS_EQ) {
            return nullptr;
        }
        loop->accumulator = dst;
    }

    const ScVectorExpr *plan = lir_analyze_vector_expr(lc, loop, value);
    if (plan == nullptr || loop->element_bytes == 0 ||
        (loop->floating && loop->destination != nullptr && plan->lhs == nullptr)) return nullptr;
    for (const ScVectorSlice *src = loop->slices; src != nullptr; src = src->next) {
        if (src->bytes != 2) continue;
        const ScVectorExpr *lhs = plan->lhs, *rhs = plan->rhs;
        if (plan->op != LIR_MUL || lhs == nullptr || rhs == nullptr) return nullptr;
        while (lhs->op == LIR_COPY) lhs = lhs->lhs;
        while (rhs->op == LIR_COPY) rhs = rhs->lhs;
        if (lhs->op != LIR_VLOAD || rhs->op != LIR_VLOAD || lhs->type.bits != 16 || rhs->type.bits != 16) {
            return nullptr;
        }
    }
    if (loop->accumulator != nullptr && !loop->floating &&
        lir_vector_may_trap(lc, lir_cty_common(type, plan->type), LIR_ADD)) {
        return nullptr;
    }
    return plan;
}

static uint32_t lir_vector_base(ScLirLower *lc, const ScVectorSlice *slice) {
    uint32_t slot = lir_lower_lvalue_addr(lc, slice->expr);
    uint32_t base = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = base, .a = slot, .size_bytes = 8, .is_unsigned = true });
    return base;
}

static uint32_t lir_vector_address(ScLirLower *lc, const ScVectorSlice *slice, uint32_t iv) {
    uint32_t base = slice->base != SC_VREG_NONE ? slice->base : lir_vector_base(lc, slice);
    uint32_t offset = slice->indexed_by_bytes ? iv : lir_scale_index(lc, iv, slice->bytes);
    return lir_op2(lc, LIR_ADD, base, offset);
}

typedef struct ScNarrowLoop {
    ScLirOp op;
    const ScExpr *source;
    const ScExpr *destination;
    const ScExpr *peak;
    ScSpan span;
    const ScExpr *right;
} ScNarrowLoop;

static bool lir_narrow_type(ScLirLower *lc, const ScType *ty, LirCKind kind, uint8_t bits, bool is_u) {
    if (ty == nullptr || ty->is_volatile) return false;
    LirCTy type = lir_cty_of_type(lc->target, ty);
    return type.kind == kind && type.bits == bits && type.is_u == is_u;
}

static const ScExpr *lir_narrow_cast(ScLirLower *lc, const ScExpr *e, LirCKind kind, uint8_t bits, bool is_u) {
    return e != nullptr && e->kind == SC_EXPR_CAST && lir_narrow_type(lc, e->ty, kind, bits, is_u)
        ? e->cast.expr : nullptr;
}

static bool lir_narrow_int(const ScExpr *e, uint64_t value) {
    return e->kind == SC_EXPR_INT && e->int_lit.val == value;
}

static const ScExpr *lir_narrow_binary(const ScExpr *e, ScTokKind op) {
    return e != nullptr && e->kind == SC_EXPR_BINARY && e->binary.op == op ? e : nullptr;
}

static const ScExpr *lir_narrow_assignment(const ScStmt *s) {
    return s->kind == SC_STMT_EXPR ? lir_narrow_binary(s->expr.expr, SC_TOK_EQ) : nullptr;
}

static const ScExpr *lir_narrow_initializer(ScLirLower *lc, const ScStmt *s, LirCKind kind, uint8_t bits, bool is_u) {
    if (s->kind != SC_STMT_VAR || s->var.is_static || s->var.vrp_binding == nullptr ||
        s->var.vrp_binding->address_taken || !lir_narrow_type(lc, s->var.resolved_type, kind, bits, is_u)) return nullptr;
    return s->var.init;
}

static const ScExpr *lir_pcm_index(const ScExpr *index, const ScVrpBinding *iv,
                                   unsigned stride_bytes, unsigned offset) {
    if (index->kind != SC_EXPR_INDEX || !index->index.bounds_elided ||
        !lir_vector_slice(index->index.base)) return nullptr;
    const ScExpr *pos = index->index.index;
    if (offset != 0) {
        pos = lir_narrow_binary(pos, SC_TOK_PLUS);
        if (pos == nullptr || !lir_narrow_int(pos->binary.rhs, offset)) return nullptr;
        pos = pos->binary.lhs;
    }
    const ScExpr *stride = lir_narrow_binary(pos, SC_TOK_STAR);
    if (stride == nullptr ||
        !((lir_uses_binding(stride->binary.lhs, iv) && lir_narrow_int(stride->binary.rhs, stride_bytes)) ||
          (lir_uses_binding(stride->binary.rhs, iv) && lir_narrow_int(stride->binary.lhs, stride_bytes)))) return nullptr;
    return index->index.base;
}

static const ScExpr *lir_pcm_byte(ScLirLower *lc, const ScExpr *e, const ScVrpBinding *iv,
                                  unsigned stride_bytes, unsigned offset) {
    const ScExpr *byte = lir_narrow_cast(lc, e, LIR_C_INT, 32, true);
    if (byte == nullptr) byte = lir_narrow_cast(lc, e, LIR_C_INT, 32, false);
    if (byte == nullptr) byte = e;
    if (!lir_narrow_type(lc, byte->ty, LIR_C_INT, 8, true)) return nullptr;
    return lir_pcm_index(byte, iv, stride_bytes, offset);
}

static ScNarrowLoop lir_analyze_pcm_decode(ScLirLower *lc, const ScStmt *statement, const ScVrpBinding *iv,
                                          unsigned stride, unsigned channel_offset) {
    const ScExpr *assign = lir_narrow_assignment(statement);
    if (assign == nullptr || !lir_vector_index(assign->binary.lhs, iv) || !lir_is_f32(assign->binary.lhs->ty)) {
        return (ScNarrowLoop){};
    }
    const ScExpr *narrow = lir_narrow_cast(lc, assign->binary.rhs, LIR_C_FLOAT, 32, false);
    const ScExpr *word = lir_narrow_binary(lir_narrow_cast(lc, narrow, LIR_C_INT, 16, false), SC_TOK_PIPE);
    if (word == nullptr) return (ScNarrowLoop){};
    const ScExpr *shift = lir_narrow_binary(word->binary.rhs, SC_TOK_LSHIFT);
    if (shift == nullptr || !lir_narrow_int(shift->binary.rhs, 8)) return (ScNarrowLoop){};
    const ScExpr *lo = lir_pcm_byte(lc, word->binary.lhs, iv, stride, channel_offset);
    const ScExpr *hi = lir_pcm_byte(lc, shift->binary.lhs, iv, stride, channel_offset + 1);
    if (lo == nullptr || hi == nullptr || lo->vrp_binding != hi->vrp_binding) return (ScNarrowLoop){};
    return (ScNarrowLoop){ .op = LIR_VPCM_DECODE, .source = lo,
                           .destination = assign->binary.lhs->index.base, .span = assign->span };
}

static bool lir_narrow_clamp(const ScExpr *e, const ScVrpBinding *value, bool lower) {
    if (e == nullptr || e->kind != SC_EXPR_TERNARY) return false;
    const ScExpr *cond = lir_narrow_binary(e->ternary.cond, lower ? SC_TOK_GT : SC_TOK_LT);
    int32_t compare, fallback;
    /* The ordered lower comparison selects the finite lower limit for NaNs. */
    return cond != nullptr && lir_uses_binding(cond->binary.lhs, value) &&
           lir_uses_binding(e->ternary.then_expr, value) && lir_f32_select_literal(cond->binary.rhs, &compare) &&
           lir_f32_select_literal(e->ternary.else_expr, &fallback) && compare == fallback &&
           compare == (lower ? -32768 : 32767);
}

static ScNarrowLoop lir_analyze_pcm_pack(ScLirLower *lc, ScStmt *const *s, const ScVrpBinding *iv) {
    const ScExpr *input = lir_narrow_initializer(lc, s[0], LIR_C_FLOAT, 32, false);
    if (input == nullptr || !lir_vector_index(input, iv) || !lir_is_f32(input->ty)) return (ScNarrowLoop){};
    if (!lir_narrow_clamp(lir_narrow_initializer(lc, s[1], LIR_C_FLOAT, 32, false), s[0]->var.vrp_binding, true) ||
        !lir_narrow_clamp(lir_narrow_initializer(lc, s[2], LIR_C_FLOAT, 32, false), s[1]->var.vrp_binding, false)) {
        return (ScNarrowLoop){};
    }
    const ScExpr *assign = lir_narrow_assignment(s[3]);
    if (assign == nullptr || !lir_vector_index(assign->binary.lhs, iv) ||
        !lir_narrow_type(lc, assign->binary.lhs->ty, LIR_C_INT, 16, false)) return (ScNarrowLoop){};
    const ScExpr *sample = lir_narrow_cast(lc, assign->binary.rhs, LIR_C_INT, 16, false);
    sample = lir_narrow_cast(lc, sample, LIR_C_INT, 32, false);
    if (!lir_uses_binding(sample, s[2]->var.vrp_binding)) return (ScNarrowLoop){};
    return (ScNarrowLoop){ .op = LIR_VPCM_PACK, .source = input->index.base,
                           .destination = assign->binary.lhs->index.base, .span = assign->span };
}

static ScNarrowLoop lir_analyze_pcm_peak(ScLirLower *lc, ScStmt *const *s, const ScVrpBinding *iv) {
    const ScExpr *input = lir_narrow_cast(lc, lir_narrow_initializer(lc, s[0], LIR_C_INT, 32, false),
                                         LIR_C_INT, 32, false);
    if (input == nullptr || !lir_vector_index(input, iv) || !lir_narrow_type(lc, input->ty, LIR_C_INT, 16, false)) {
        return (ScNarrowLoop){};
    }
    const ScExpr *mag = lir_narrow_cast(lc, lir_narrow_initializer(lc, s[1], LIR_C_INT, 32, true),
                                       LIR_C_INT, 32, true);
    if (mag == nullptr || mag->kind != SC_EXPR_TERNARY) return (ScNarrowLoop){};
    const ScVrpBinding *sample = s[0]->var.vrp_binding;
    const ScExpr *negative = lir_narrow_binary(mag->ternary.cond, SC_TOK_LT);
    const ScExpr *neg = mag->ternary.then_expr;
    if (negative == nullptr || !lir_uses_binding(negative->binary.lhs, sample) ||
        !lir_narrow_int(negative->binary.rhs, 0) || !lir_uses_binding(mag->ternary.else_expr, sample) ||
        neg->kind != SC_EXPR_UNARY || neg->unary.op != SC_TOK_MINUS || !lir_uses_binding(neg->unary.operand, sample)) {
        return (ScNarrowLoop){};
    }
    const ScExpr *assign = lir_narrow_assignment(s[2]);
    if (assign == nullptr) return (ScNarrowLoop){};
    const ScExpr *peak = assign->binary.lhs, *max = assign->binary.rhs;
    const ScVrpBinding *acc = peak->vrp_binding, *magnitude = s[1]->var.vrp_binding;
    if (!lir_uses_binding(peak, acc) || acc->address_taken || acc == iv ||
        !lir_narrow_type(lc, peak->ty, LIR_C_INT, 32, true) || max->kind != SC_EXPR_TERNARY) return (ScNarrowLoop){};
    const ScExpr *cmp = lir_narrow_binary(max->ternary.cond, SC_TOK_GT);
    if (cmp == nullptr || !lir_uses_binding(cmp->binary.lhs, magnitude) || !lir_uses_binding(cmp->binary.rhs, acc) ||
        !lir_uses_binding(max->ternary.then_expr, magnitude) || !lir_uses_binding(max->ternary.else_expr, acc)) {
        return (ScNarrowLoop){};
    }
    return (ScNarrowLoop){ .op = LIR_VPEAK_ACCUM, .source = input->index.base, .peak = peak, .span = assign->span };
}

static const ScExpr *lir_pcm_store_byte(ScLirLower *lc, const ScStmt *stmt, const ScVrpBinding *iv,
                                        const ScVrpBinding *sample, unsigned stride, unsigned offset) {
    const ScExpr *assign = lir_narrow_assignment(stmt);
    if (assign == nullptr) return nullptr;
    const ScExpr *lhs = assign->binary.lhs;
    const ScExpr *byte = assign->binary.rhs;
    if (lhs->ty->kind != SC_TY_PRIM) return nullptr;
    if (lhs->ty->prim == SC_PRIM_CHAR) {
        if (byte->kind != SC_EXPR_CAST || byte->ty->kind != SC_TY_PRIM ||
            byte->ty->prim != SC_PRIM_CHAR) return nullptr;
        byte = byte->cast.expr;
    } else if (!lir_narrow_type(lc, lhs->ty, LIR_C_INT, 8, true)) {
        return nullptr;
    }
    const ScExpr *value = lir_narrow_cast(lc, byte, LIR_C_INT, 8, true);
    if ((offset & 1u) != 0) {
        value = lir_narrow_binary(value, SC_TOK_RSHIFT);
        if (value == nullptr || !lir_narrow_int(value->binary.rhs, 8)) return nullptr;
        value = value->binary.lhs;
    }
    if (!lir_uses_binding(value, sample)) return nullptr;
    return lir_pcm_index(lhs, iv, stride, offset);
}

static const ScExpr *lir_pcm_serialized_word(ScLirLower *lc, const ScStmt *s, const ScVrpBinding *iv) {
    const ScExpr *word = lir_narrow_initializer(lc, s, LIR_C_INT, 16, true);
    const ScExpr *input = lir_narrow_cast(lc, word, LIR_C_INT, 16, true);
    if (input == nullptr || !lir_vector_index(input, iv) ||
        !lir_narrow_type(lc, input->ty, LIR_C_INT, 16, false)) return nullptr;
    return input->index.base;
}

static ScNarrowLoop lir_analyze_pcm_serialize(ScLirLower *lc, ScStmt *const *s, const ScVrpBinding *iv,
                                             bool stereo) {
    const ScExpr *left = lir_pcm_serialized_word(lc, s[0], iv);
    const ScExpr *right = stereo ? lir_pcm_serialized_word(lc, s[1], iv) : nullptr;
    if (left == nullptr || (stereo && right == nullptr)) return (ScNarrowLoop){};
    unsigned stride = stereo ? 4 : 2;
    unsigned first_store = stereo ? 2 : 1;
    const ScExpr *output = nullptr;
    for (unsigned byte = 0; byte < stride; ++byte) {
        const ScExpr *base = lir_pcm_store_byte(lc, s[first_store + byte], iv,
                                               s[byte / 2]->var.vrp_binding, stride, byte);
        if (base == nullptr || (output != nullptr && base->vrp_binding != output->vrp_binding))
            return (ScNarrowLoop){};
        output = base;
    }
    return (ScNarrowLoop){ .op = stereo ? LIR_VPCM_INTERLEAVE : LIR_VSTORE, .source = left,
                           .right = right, .destination = output, .span = s[first_store]->span };
}

static ScNarrowLoop lir_analyze_narrow_loop(ScLirLower *lc, const ScStmt *stmt) {
    const ScVrpBinding *iv = lir_vector_induction(lc, stmt);
    const ScStmt *body = stmt->for_s.body;
    if (iv == nullptr || body->kind != SC_STMT_BLOCK || body->block.is_unsafe) return (ScNarrowLoop){};
    switch (body->block.count) {
        case 1: return lir_analyze_pcm_decode(lc, body->block.stmts[0], iv, 2, 0);
        case 2: {
            ScNarrowLoop left = lir_analyze_pcm_decode(lc, body->block.stmts[0], iv, 4, 0);
            ScNarrowLoop right = lir_analyze_pcm_decode(lc, body->block.stmts[1], iv, 4, 2);
            if (left.op == LIR_NOP || right.op == LIR_NOP ||
                left.source->vrp_binding != right.source->vrp_binding) return (ScNarrowLoop){};
            left.op = LIR_VPCM_STEREO;
            left.right = right.destination;
            return left;
        }
        case 3: {
            ScNarrowLoop copy = lir_analyze_pcm_serialize(lc, body->block.stmts, iv, false);
            return copy.op == LIR_VSTORE ? copy : lir_analyze_pcm_peak(lc, body->block.stmts, iv);
        }
        case 4: return lir_analyze_pcm_pack(lc, body->block.stmts, iv);
        case 6: return lir_analyze_pcm_serialize(lc, body->block.stmts, iv, true);
        default: return (ScNarrowLoop){};
    }
}

static uint32_t lir_vector_nonoverlap(ScLirLower *lc, const ScVectorLoop *loop, uint32_t len) {
    const ScVectorSlice *dst = loop->destination;
    uint32_t bytes4 = lir_scale_index(lc, len, 4), bytes8 = SC_VREG_NONE;
    if (loop->element_bytes == 8) bytes8 = lir_scale_index(lc, len, 8);
    uint32_t max_len = lir_k(lc, (int64_t)(UINT64_MAX / loop->element_bytes));
    uint32_t ok = lir_op2(lc, LIR_UCMP_LE, len, max_len);
    uint32_t dst_end = lir_op2(lc, LIR_ADD, dst->base, dst->bytes == 4 ? bytes4 : bytes8);
    ok = lir_op2(lc, LIR_AND, ok, lir_op2(lc, LIR_UCMP_GE, dst_end, dst->base));
    for (const ScVectorSlice *src = loop->slices; src != nullptr; src = src->next) {
        if (src == dst) continue;
        uint32_t src_end = lir_op2(lc, LIR_ADD, src->base, src->bytes == 4 ? bytes4 : bytes8);
        uint32_t dst_first = lir_op2(lc, LIR_UCMP_LE, dst_end, src->base);
        uint32_t src_first = lir_op2(lc, LIR_UCMP_LE, src_end, dst->base);
        uint32_t apart = lir_op2(lc, LIR_OR, dst_first, src_first);
        ok = lir_op2(lc, LIR_AND, ok, lir_op2(lc, LIR_UCMP_GE, src_end, src->base));
        ok = lir_op2(lc, LIR_AND, ok, apart);
    }
    return ok;
}

typedef struct ScVectorAffine {
    const ScVectorExpr *load;
    uint64_t multiplier, constant;
    bool valid;
} ScVectorAffine;

/* Sum a*x+b by summing x in the vector body and applying the modular
 * arithmetic once to the full-vector count and sum. The legality pass
 * has already excluded narrower intermediates and trapping arithmetic. */
static ScVectorAffine lir_vector_affine(const ScVectorExpr *plan) {
    switch (plan->op) {
        case LIR_VLOAD: return (ScVectorAffine){ .load = plan, .multiplier = 1, .valid = true };
        case LIR_VSPLAT: return (ScVectorAffine){ .constant = plan->expr->int_lit.val, .valid = true };
        case LIR_COPY: return lir_vector_affine(plan->lhs);
        case LIR_ADD: case LIR_SUB: case LIR_MUL: break;
        default: return (ScVectorAffine){};
    }
    ScVectorAffine a = lir_vector_affine(plan->lhs), b = lir_vector_affine(plan->rhs);
    if (!a.valid || !b.valid || (a.load != nullptr && b.load != nullptr)) return (ScVectorAffine){};
    ScVectorAffine result = { .load = a.load != nullptr ? a.load : b.load, .valid = true };
    if (plan->op == LIR_ADD) {
        result.multiplier = a.multiplier + b.multiplier;
        result.constant = a.constant + b.constant;
    } else if (plan->op == LIR_SUB) {
        result.multiplier = a.multiplier - b.multiplier;
        result.constant = a.constant - b.constant;
    } else {
        result.multiplier = a.multiplier * b.constant + b.multiplier * a.constant;
        result.constant = a.constant * b.constant;
    }
    return result;
}

static uint32_t lir_emit_vector_expr(ScLirLower *lc, const ScVectorExpr *plan, uint32_t iv,
                                     uint32_t setup_bb, ScLirInst shape) {
    if (plan->op == LIR_COPY) return lir_emit_vector_expr(lc, plan->lhs, iv, setup_bb, shape);
    if (shape.vector_float && plan->op == LIR_VLOAD && plan->slice->fp_load != SC_VREG_NONE) {
        return plan->slice->fp_load;
    }
    shape.location.span = plan->expr->span;
    shape.dst = lir_new_vreg(lc->fn);
    if (plan->op == LIR_VLOAD) {
        shape.op = LIR_VLOAD;
        shape.size_bytes = (uint8_t)(plan->type.bits / 8);
        shape.is_unsigned = plan->type.is_u;
        shape.a = lir_vector_address(lc, plan->slice, iv);
        if (shape.vector_float) plan->slice->fp_load = shape.dst;
    } else if (plan->op == LIR_VSPLAT) {
        uint32_t body_bb = lc->cur_bb;
        lc->cur_bb = setup_bb;
        shape.op = LIR_VSPLAT;
        shape.a = shape.vector_float && shape.lane_bytes == 4
                    ? lir_lower_f32_operand(lc, plan->expr) : lir_lower_expr(lc, plan->expr);
        lir_emit(lc, shape);
        lc->cur_bb = body_bb;
        return shape.dst;
    } else {
        uint32_t lhs = lir_emit_vector_expr(lc, plan->lhs, iv, setup_bb, shape);
        uint32_t rhs = lir_emit_vector_expr(lc, plan->rhs, iv, setup_bb, shape);
        shape.op = LIR_VBINARY;
        shape.imm = plan->op;
        shape.a = lhs;
        shape.b = rhs;
    }
    lir_emit(lc, shape);
    return shape.dst;
}

static const ScVectorExpr *lir_vector_uncast(const ScVectorExpr *plan) {
    while (plan->op == LIR_COPY) plan = plan->lhs;
    return plan;
}

static bool lir_emit_widening_dot(ScLirLower *lc, const ScVectorExpr *plan, uint32_t iv,
                                 uint32_t setup_bb, ScLirInst shape, uint32_t acc) {
    plan = lir_vector_uncast(plan);
    if (shape.lane_bytes != 8 || shape.vector_lanes != sc_lir_vector_bytes(lc->target) / 4 ||
        plan->op != LIR_MUL) return false;
    const ScVectorExpr *lhs = lir_vector_uncast(plan->lhs);
    const ScVectorExpr *rhs = lir_vector_uncast(plan->rhs);
    if (lhs->op != LIR_VLOAD || rhs->op != LIR_VLOAD || (lhs->type.bits != 32 && lhs->type.bits != 16) ||
        lhs->type.bits != rhs->type.bits ||
        lhs->type.is_u != rhs->type.is_u) return false;
    ScLirInst load_shape = { .vector_lanes = shape.vector_lanes, .lane_bytes = 4 };
    uint32_t a = lir_emit_vector_expr(lc, lhs, iv, setup_bb, load_shape);
    /* Both loads use this iteration's index. A self-product of a
     * non-volatile slice needs just one copy of its samples. */
    uint32_t b = lhs->slice == rhs->slice ? a : lir_emit_vector_expr(lc, rhs, iv, setup_bb, load_shape);
    uint32_t *args = sc_arena_alloc_array(lc->arena, uint32_t, 1);
    args[0] = b;
    lir_emit(lc, (ScLirInst){ .op = LIR_VDOT_ACCUM, .dst = acc, .a = acc, .b = a, .args = args,
                              .arg_count = 1, .vector_lanes = shape.vector_lanes, .lane_bytes = 8,
                              .is_unsigned = lhs->type.is_u, .mutable_def = true,
                              .location.span = plan->expr->span });
    return true;
}

static uint32_t lir_narrow_end(ScLirLower *lc, uint32_t base, uint32_t count, uint8_t bytes) {
    return lir_op2(lc, LIR_ADD, base, lir_scale_index(lc, count, bytes));
}

static uint32_t lir_narrow_apart(ScLirLower *lc, uint32_t a, uint32_t a_end, uint32_t b, uint32_t b_end) {
    uint32_t before = lir_op2(lc, LIR_UCMP_LE, a_end, b);
    return lir_op2(lc, LIR_OR, before, lir_op2(lc, LIR_UCMP_LE, b_end, a));
}

static bool lir_lower_narrow_loop(ScLirLower *lc, const ScStmt *stmt, uint32_t tail) {
    ScNarrowLoop plan = lir_analyze_narrow_loop(lc, stmt);
    if (plan.op == LIR_NOP) return false;
    bool peak = plan.op == LIR_VPEAK_ACCUM;
    bool stereo = plan.op == LIR_VPCM_STEREO;
    bool interleave = plan.op == LIR_VPCM_INTERLEAVE;
    uint8_t lanes = sc_lir_vector_bytes(lc->target) / (peak || stereo ? 4 : 2);
    ScVectorSlice src = { .expr = plan.source, .bytes = stereo || plan.op == LIR_VPCM_PACK ? 4 : 2 };
    bool serialize = plan.op == LIR_VSTORE;
    ScVectorSlice dst = { .expr = plan.destination, .bytes = plan.op == LIR_VPCM_PACK || serialize ? 2 : 4 };
    ScVectorSlice right = { .expr = plan.right, .bytes = interleave ? 2 : 4 };
    const ScExpr *cond = stmt->for_s.cond;
    uint32_t count = lir_lower_expr(lc, cond->binary.rhs);
    uint32_t limit = lir_op2(lc, LIR_AND, count, lir_k(lc, -(int64_t)lanes));
    uint32_t guard = lir_add_bb(lc->fn), setup = lir_add_bb(lc->fn);
    uint32_t body = lir_add_bb(lc->fn), exit = lir_add_bb(lc->fn);
    lc->fn->has_vectors = true;
    lc->fn->blocks[lc->cur_bb].simd_tail_plus_one = tail + 1;
    lc->fn->blocks[body].simd_body = true;
    lir_jnz(lc, limit, guard, tail);
    lc->cur_bb = guard;
    src.base = lir_vector_base(lc, &src);
    uint32_t src_end = lir_narrow_end(lc, src.base, count, src.bytes);
    uint32_t max_count = lir_k(lc, (int64_t)(UINT64_MAX / (peak || serialize ? 2 : 4)));
    uint32_t no_wrap = lir_op2(lc, LIR_UCMP_LE, count, max_count);
    uint32_t ok = lir_op2(lc, LIR_AND, no_wrap, lir_op2(lc, LIR_UCMP_GE, src_end, src.base));
    if (!peak) {
        dst.base = lir_vector_base(lc, &dst);
        uint32_t dst_end = lir_narrow_end(lc, dst.base, count, dst.bytes);
        uint32_t apart = lir_narrow_apart(lc, src.base, src_end, dst.base, dst_end);
        ok = lir_op2(lc, LIR_AND, ok, lir_op2(lc, LIR_UCMP_GE, dst_end, dst.base));
        ok = lir_op2(lc, LIR_AND, ok, apart);
        if (stereo || interleave) {
            right.base = lir_vector_base(lc, &right);
            uint32_t right_end = lir_narrow_end(lc, right.base, count, right.bytes);
            ok = lir_op2(lc, LIR_AND, ok, lir_op2(lc, LIR_UCMP_GE, right_end, right.base));
            ok = lir_op2(lc, LIR_AND, ok, lir_narrow_apart(lc, src.base, src_end, right.base, right_end));
            ok = lir_op2(lc, LIR_AND, ok, lir_narrow_apart(lc, dst.base, dst_end, right.base, right_end));
        }
    }
    lir_jnz(lc, ok, setup, tail);
    lc->cur_bb = setup;
    if (interleave && lc->target->arch == SC_ARCH_X86_64) {
        /* The ABI pins incoming argument vregs outside the caller-saved bank
         * while they are received. Only their loop-local copies need to stay
         * in registers, and an incoming stack slot is read here at most once. */
        uint32_t *bases[] = { &src.base, &dst.base, &right.base };
        for (size_t i = 0; i < sizeof bases / sizeof *bases; ++i) {
            uint32_t copy = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_COPY, .dst = copy, .a = *bases[i], .keep_copy = true });
            *bases[i] = copy;
        }
    }
    uint32_t acc = SC_VREG_NONE;
    uint32_t *thresholds = nullptr;
    if (peak) {
        acc = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_VSPLAT, .dst = acc, .a = lir_k(lc, 0),
                                  .lane_bytes = 4, .vector_lanes = lanes });
    } else if (plan.op == LIR_VPCM_PACK) {
        thresholds = sc_arena_alloc_array(lc->arena, uint32_t, 2);
        const uint32_t bits[] = { UINT32_C(0xc7000000), UINT32_C(0x46fffe00) }; /* -32768, 32767 */
        for (size_t i = 0; i < 2; ++i) {
            thresholds[i] = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_VSPLAT, .dst = thresholds[i], .a = lir_k(lc, bits[i]),
                                      .lane_bytes = 4, .vector_lanes = lanes / 2 });
        }
    }
    lir_jmp(lc, body);
    lc->cur_bb = body;
    uint32_t iv = lir_lower_expr(lc, cond->binary.lhs);
    if (serialize) {
        /* All native targets are little-endian. The two ordered byte stores
         * reproduce the loaded representation when the full ranges are disjoint. */
        uint32_t words = lir_new_vreg(lc->fn);
        ScLirInst move = { .op = LIR_VLOAD, .dst = words, .a = lir_vector_address(lc, &src, iv), .size_bytes = 2,
                           .lane_bytes = 2, .vector_lanes = lanes, .location.span = plan.source->span };
        lir_emit(lc, move);
        move.op = LIR_VSTORE;
        move.a = lir_vector_address(lc, &dst, iv);
        move.b = words;
        move.location.span = plan.span;
        lir_emit(lc, move);
    } else if (interleave) {
        /* Keep the three bases and frame index in registers. The encoder can
         * use scaled addresses without three additional live pointers. */
        uint32_t *args = sc_arena_alloc_array(lc->arena, uint32_t, 2);
        args[0] = right.base;
        args[1] = iv;
        lir_emit(lc, (ScLirInst){ .op = LIR_VPCM_INTERLEAVE, .a = src.base, .b = dst.base,
                                  .args = args, .arg_count = 2, .lane_bytes = 2, .vector_lanes = lanes,
                                  .location.span = plan.span });
    } else {
        uint32_t input = lir_vector_address(lc, &src, iv);
        uint32_t output = peak ? SC_VREG_NONE : lir_vector_address(lc, &dst, iv);
        uint32_t *args = thresholds;
        if (stereo) {
            args = sc_arena_alloc_array(lc->arena, uint32_t, 1);
            args[0] = lir_vector_address(lc, &right, iv);
        }
        lir_emit(lc, (ScLirInst){ .op = plan.op, .dst = acc, .a = peak ? acc : input, .b = peak ? input : output,
                                  .args = args, .arg_count = stereo ? 1 : thresholds != nullptr ? 2 : 0,
                                  .lane_bytes = 4, .vector_lanes = lanes, .mutable_def = peak,
                                  .location.span = plan.span });
    }
    uint32_t next = lir_op2(lc, LIR_ADD, iv, lir_k(lc, lanes));
    uint32_t index_slot = lir_lower_lvalue_addr(lc, cond->binary.lhs);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = index_slot, .b = next, .size_bytes = 8 });
    lir_jnz(lc, lir_op2(lc, LIR_UCMP_LT, next, limit), body, exit);
    lc->cur_bb = exit;
    if (peak) {
        uint32_t mag = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_VPEAK_MAX, .dst = mag, .a = acc, .location.span = plan.span });
        uint32_t seed = lir_lower_expr(lc, plan.peak);
        uint32_t result = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_MAX_I64, .dst = result, .a = seed, .b = mag, .is_unsigned = true });
        uint32_t slot = lir_lower_lvalue_addr(lc, plan.peak);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = result, .size_bytes = 4 });
    }
    if (lc->target->x86_avx2) lir_emit(lc, (ScLirInst){ .op = LIR_VZEROUPPER });
    lir_jmp(lc, tail);
    return true;
}

#include "lir_planar.inc"
#include "lir_byte_metrics.inc"

static void lir_lower_vector_loop(ScLirLower *lc, const ScStmt *stmt, uint32_t tail_bb) {
    if (lir_lower_narrow_loop(lc, stmt, tail_bb)) return;
    if (lir_lower_byte_loop(lc, stmt, tail_bb)) return;
    if (lir_lower_byte_metrics(lc, stmt, tail_bb)) return;
    if (lir_lower_planar_transform(lc, stmt, tail_bb)) return;
    ScVectorLoop loop = {};
    const ScVectorExpr *plan = lir_analyze_vector_loop(lc, stmt, &loop);
    if (plan == nullptr) return;
    lc->fn->has_vectors = true;
    uint8_t vector_bytes = sc_lir_vector_bytes(lc->target);
    uint8_t lanes = vector_bytes / loop.element_bytes;
    ScLirInst shape = { .vector_lanes = lanes, .lane_bytes = loop.lane_bytes, .vector_float = loop.floating };
    bool multi_slice = loop.slices->next != nullptr;
    bool check_overlap = multi_slice && loop.destination != nullptr;
    bool hoist_bases = multi_slice || loop.floating;
    bool byte_offsets = hoist_bases && lc->target->arch == SC_ARCH_AARCH64;
    for (ScVectorSlice *slice = loop.slices; byte_offsets && slice != nullptr; slice = slice->next) {
        byte_offsets = slice->bytes == loop.element_bytes;
    }
    uint32_t overlap_bb = check_overlap ? lir_add_bb(lc->fn) : SC_VREG_NONE;
    uint32_t setup_bb = lir_add_bb(lc->fn);
    uint32_t body_bb = lir_add_bb(lc->fn);
    uint32_t join_bb = lir_add_bb(lc->fn);
    lc->fn->blocks[lc->cur_bb].simd_tail_plus_one = tail_bb + 1;
    lc->fn->blocks[body_bb].simd_body = true;

    ScVectorAffine affine = {};
    if (loop.accumulator != nullptr && !loop.floating) affine = lir_vector_affine(plan);
    if (affine.load != nullptr) plan = affine.load;

    const ScExpr *cond = stmt->for_s.cond;
    uint32_t len = lir_lower_expr(lc, cond->binary.rhs);
    /* Rounding down cannot overflow, even when len is SIZE_MAX. The guard
     * skips all vector loads and accumulator updates on zero full vectors. */
    uint32_t limit = lir_op2(lc, LIR_AND, len, lir_k(lc, -(int64_t)lanes));
    lir_jnz(lc, limit, check_overlap ? overlap_bb : setup_bb, tail_bb);

    if (hoist_bases) {
        lc->cur_bb = check_overlap ? overlap_bb : setup_bb;
        for (ScVectorSlice *slice = loop.slices; slice != nullptr; slice = slice->next) {
            slice->base = lir_vector_base(lc, slice);
            slice->indexed_by_bytes = byte_offsets;
        }
        if (check_overlap) {
            /* Test the complete accessed intervals, including the tail. A
             * wrapped byte count or endpoint also takes the scalar edge. */
            uint32_t no_overlap = lir_vector_nonoverlap(lc, &loop, len);
            lir_jnz(lc, no_overlap, setup_bb, tail_bb);
        }
    }

    lc->cur_bb = setup_bb;
    /* NEON can share one byte offset across loads and stores. Keep the
     * element counter for the loop bound and the scalar continuation. */
    uint32_t byte_iv = SC_VREG_NONE;
    if (byte_offsets) {
        byte_iv = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_COPY, .dst = byte_iv, .a = lir_k(lc, 0), .mutable_def = true });
    }
    uint32_t acc = SC_VREG_NONE;
    if (loop.accumulator != nullptr) {
        acc = lir_new_vreg(lc->fn);
        int64_t identity = loop.floating ? (loop.lane_bytes == 4 ? INT64_C(0x80000000) : INT64_MIN) : 0;
        lir_emit(lc, (ScLirInst){ .op = LIR_VSPLAT, .dst = acc, .a = lir_k(lc, identity),
                                  .vector_lanes = lanes, .lane_bytes = loop.lane_bytes });
        if (loop.floating) {
            /* The seed participates in lane zero. Negative zero in the
             * extra lanes preserves an all-negative-zero sum. */
            uint32_t addr = lir_lower_lvalue_addr(lc, loop.accumulator);
            uint32_t seed = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = seed, .a = addr,
                                      .size_bytes = loop.lane_bytes, .is_unsigned = true });
            lir_emit(lc, (ScLirInst){ .op = LIR_VINSERT_LOW, .dst = acc, .a = acc, .b = seed,
                                      .lane_bytes = loop.lane_bytes, .mutable_def = true });
        }
    }
    lc->cur_bb = body_bb;
    uint32_t iv = lir_lower_expr(lc, cond->binary.lhs);
    uint32_t address_iv = byte_offsets ? byte_iv : iv;
    if (loop.accumulator != nullptr) {
        if (loop.floating || !lir_emit_widening_dot(lc, plan, address_iv, setup_bb, shape, acc)) {
            uint32_t value = lir_emit_vector_expr(lc, plan, address_iv, setup_bb, shape);
            lir_emit(lc, (ScLirInst){ .op = LIR_VBINARY, .dst = acc, .a = acc, .b = value,
                                      .imm = loop.floating ? LIR_FADD : LIR_ADD, .vector_float = loop.floating,
                                      .vector_lanes = lanes, .lane_bytes = loop.lane_bytes, .mutable_def = true,
                                      .location.span = loop.body_span });
        }
    } else {
        uint32_t value = lir_emit_vector_expr(lc, plan, address_iv, setup_bb, shape);
        uint32_t addr = lir_vector_address(lc, loop.destination, address_iv);
        lir_emit(lc, (ScLirInst){ .op = LIR_VSTORE, .a = addr, .b = value, .size_bytes = loop.lane_bytes,
                                  .vector_lanes = lanes, .lane_bytes = loop.lane_bytes,
                                  .vector_float = loop.floating,
                                  .location.span = loop.body_span });
    }
    if (byte_offsets) {
        uint32_t next_byte = lir_op2(lc, LIR_ADD, byte_iv, lir_k(lc, vector_bytes));
        lir_emit(lc, (ScLirInst){ .op = LIR_COPY, .dst = byte_iv, .a = next_byte, .mutable_def = true });
    }
    uint32_t next = lir_op2(lc, LIR_ADD, iv, lir_k(lc, lanes));
    uint32_t index_slot = lir_lower_lvalue_addr(lc, cond->binary.lhs);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = index_slot, .b = next, .size_bytes = 8 });
    lir_jnz(lc, lir_op2(lc, LIR_UCMP_LT, next, limit), body_bb, join_bb);
    lc->cur_bb = setup_bb;
    lir_jmp(lc, body_bb);

    lc->cur_bb = join_bb;
    if (loop.accumulator != nullptr) {
        uint32_t sum = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_VSUM, .dst = sum, .a = acc,
                                  .vector_lanes = lanes, .lane_bytes = loop.lane_bytes,
                                  .vector_float = loop.floating,
                                  .location.span = loop.body_span });
        if (affine.load != nullptr && affine.multiplier != 1) {
            sum = lir_op2(lc, LIR_MUL, sum, lir_k(lc, (int64_t)affine.multiplier));
        }
        if (affine.constant != 0) {
            uint32_t bias = lir_op2(lc, LIR_MUL, limit, lir_k(lc, (int64_t)affine.constant));
            sum = lir_op2(lc, LIR_ADD, sum, bias);
        }
        uint32_t result = loop.floating ? sum : lir_op2(lc, LIR_ADD, lir_lower_expr(lc, loop.accumulator), sum);
        uint32_t addr = lir_lower_lvalue_addr(lc, loop.accumulator);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = addr, .b = result, .size_bytes = loop.lane_bytes });
    }
    if (lc->target->x86_avx2) lir_emit(lc, (ScLirInst){ .op = LIR_VZEROUPPER });
    lir_jmp(lc, tail_bb);
}

#include "lir_byte_window.inc"

static void lir_lower_stmt_impl(ScLirLower *lc, const ScStmt *s) {
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            bool was_unsafe = lc->in_unsafe;
            lc->in_unsafe |= s->block.is_unsafe;
            lc->scope_depth++;
            const ScStmt *preceding = lc->preceding_statement;
            for (size_t i = 0; i < s->block.count; ++i) {
                const ScStmt *stmt = s->block.stmts[i];
                lc->preceding_statement = stmt->kind == SC_STMT_WHILE && i > 0 ? s->block.stmts[i - 1] : nullptr;
                lir_debug_after_declaration(lc, stmt);
                if (i == 0 && lc->lookahead_body == s) {
                    lir_lower_lookahead(lc, stmt, lc->lookahead_guard, SC_TOK_GT_EQ);
                } else {
                    const ScExpr *guard = i == 0 ? nullptr : lir_lookahead_condition(lc, s->block.stmts[i - 1]);
                    lir_lower_lookahead(lc, stmt, guard, SC_TOK_LT);
                }
            }
            lc->preceding_statement = preceding;
            while (lc->defers != nullptr && lc->defers->scope_depth == lc->scope_depth) {
                lir_lower_defer(lc);
            }
            while (lc->var_count > 0 && lc->vars[lc->var_count - 1].scope_depth == lc->scope_depth) {
                lc->var_count--;
            }
            lc->scope_depth--;
            lc->in_unsafe = was_unsafe;
            break;
        }
        case SC_STMT_DEFER: {
            ScLirDefer *defer = sc_arena_alloc(lc->arena, ScLirDefer);
            *defer = (ScLirDefer){ .body = s->defer_s.body, .scope_depth = lc->scope_depth, .prev = lc->defers };
            lc->defers = defer;
            break;
        }
        case SC_STMT_ARENA: {
            uint32_t cap_v = lir_k(lc, LIR_ARENA_CHUNK);
            uint32_t base = lir_arena_map(lc, cap_v);
            /* Chunk header: [0] next chunk (0: mmap memory is zeroed), [8] size. */
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_op2(lc, LIR_ADD, base, lir_k(lc, 8)), .b = cap_v, .size_bytes = 8 });
            uint32_t base_slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = base_slot, .imm = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = base_slot, .b = base, .size_bytes = 8 });
            uint32_t off_slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = off_slot, .imm = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = off_slot, .b = lir_k(lc, LIR_ARENA_HDR), .size_bytes = 8 });
            uint32_t cap_slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = cap_slot, .imm = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = cap_slot, .b = cap_v, .size_bytes = 8 });
            ScLirArenaRegion region = {
                .stmt = s,
                .prev = lc->arena_region,
                .outer_defers = lc->defers,
                .base_slot = base_slot,
                .off_slot = off_slot,
                .cap_slot = cap_slot,
            };
            lc->arena_region = &region;
            lir_lower_stmt(lc, s->arena_s.body);
            lir_free_arena_chain(lc, &region);
            lc->arena_region = region.prev;
            break;
        }
        case SC_STMT_ARENA_RESET:
        case SC_STMT_ARENA_FREE: {
            const ScLirArenaRegion *region = lc->arena_region;
            while (region->stmt != s->arena_op.region) region = region->prev;
            if (s->kind == SC_STMT_ARENA_RESET) {
                lir_reset_arena(lc, region);
            } else {
                lir_free_arena_chain(lc, region);
            }
            break;
        }
        case SC_STMT_VAR: {
            if (s->var.resolved_type->is_volatile) lc->fn->has_volatile_access = true;
            ScLayout lay = sc_layout_of(lc->target, s->var.resolved_type);
            uint64_t sz = lay.size > 0 ? lay.size : 8;
            uint8_t scalar_sz = lir_scalar_size(lc->target, s->var.resolved_type);
            if (s->var.is_static) {
                size_t al = lay.align > 0 ? (size_t)lay.align : 8;
                uint32_t off = lir_alloc_data(lc->prog, (size_t)sz, al);
                lir_populate_static_init(lc->target, lc->prog->data + off, s->var.resolved_type, s->var.init);
                uint32_t slot = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_DATA_ADDR, .dst = slot, .imm = (int64_t)off });
                lir_push_var(lc, s->var.name, slot, scalar_sz);
                lir_debug_var(lc, s->var.name, s->var.resolved_type, s->span, slot, false, true, off, s->var.init != nullptr);
                lc->vars[lc->var_count - 1].is_f32 = lir_is_f32(s->var.resolved_type);
                break;
            }
            uint32_t slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = slot, .imm = (int64_t)sz,
                                      .size_bytes = scalar_sz,
                                      .narrow_slot = scalar_sz < 8 && !s->var.resolved_type->is_volatile &&
                                                     sc_type_is_integer(s->var.resolved_type),
                                      .is_unsigned = lir_is_unsigned(lc->target, s->var.resolved_type),
                                      .slice_descriptor = s->var.resolved_type->kind == SC_TY_SLICE });
            lir_push_var(lc, s->var.name, slot, scalar_sz);
            lir_debug_var(lc, s->var.name, s->var.resolved_type, s->span, slot, false, false, 0, s->var.init != nullptr);
            lc->vars[lc->var_count - 1].is_f32 = lir_is_f32(s->var.resolved_type);
            if (s->var.init != nullptr) {
                if (s->var.init->kind == SC_EXPR_INIT_LIST &&
                    (s->var.resolved_type->kind == SC_TY_ARRAY || s->var.resolved_type->kind == SC_TY_STRUCT)) {
                    lir_init_into(lc, slot, s->var.resolved_type, s->var.init);
                } else if (s->var.resolved_type->kind == SC_TY_STRUCT) {
                    if (s->var.init->kind == SC_EXPR_CALL) {
                        uint32_t buf = lir_lower_call(lc, s->var.init, nullptr);
                        lir_emit_copy_bytes(lc, slot, buf, sz);
                    } else {
                        uint32_t src_addr = lir_lower_lvalue_addr(lc, s->var.init);
                        if (src_addr != SC_VREG_NONE) {
                            lir_emit_copy_bytes(lc, slot, src_addr, sz);
                        }
                    }
                } else if (s->var.resolved_type->kind == SC_TY_SLICE) {
                    /* Lower any slice initializer (sub-slice, slice call, or slice copy) into {ptr, len} slot */
                    uint32_t new_ptr = SC_VREG_NONE, new_len = SC_VREG_NONE;
                    lir_lower_slice_pair(lc, s->var.init, &new_ptr, &new_len);
                    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = new_ptr, .size_bytes = 8 });
                    uint32_t eight = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = eight, .imm = 8 });
                    uint32_t len_slot = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = len_slot, .a = slot, .b = eight });
                    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = len_slot, .b = new_len, .size_bytes = 8 });
                } else {
                    uint32_t v = lir_lower_expr(lc, s->var.init);
                    v = lir_coerce(lc, v, s->var.init, s->var.resolved_type);
                    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = v, .size_bytes = scalar_sz,
                                              .is_f32 = lir_is_f32(s->var.resolved_type) });
                }
            }
            break;
        }
        case SC_STMT_EXPR:
            (void)lir_lower_expr(lc, s->expr.expr);
            break;
        case SC_STMT_IF: {
            uint32_t c = lir_lower_expr(lc, s->if_s.cond);
            uint32_t t_bb = lir_add_bb(lc->fn);
            uint32_t e_bb = lir_add_bb(lc->fn);
            uint32_t j_bb = lir_add_bb(lc->fn);
            lir_jnz(lc, c, t_bb, e_bb);

            lc->cur_bb = t_bb;
            lir_lower_stmt(lc, s->if_s.then_br);
            lir_jmp(lc, j_bb);

            lc->cur_bb = e_bb;
            if (s->if_s.else_br != nullptr) lir_lower_stmt(lc, s->if_s.else_br);
            lir_jmp(lc, j_bb);

            lc->cur_bb = j_bb;
            break;
        }
        case SC_STMT_DO_WHILE: {
            uint32_t b_bb = lir_add_bb(lc->fn);
            uint32_t c_bb = lir_add_bb(lc->fn);
            uint32_t x_bb = lir_add_bb(lc->fn);
            lir_jmp(lc, b_bb);

            ScLirJumpTarget outer_break = lc->break_target;
            ScLirJumpTarget outer_continue = lc->continue_target;
            lc->break_target = (ScLirJumpTarget){ .block = x_bb, .arena = lc->arena_region };
            lc->continue_target = (ScLirJumpTarget){ .block = c_bb, .arena = lc->arena_region };
            lc->cur_bb = b_bb;
            lir_lower_stmt(lc, s->while_s.body);
            lir_jmp(lc, c_bb);

            lc->cur_bb = c_bb;
            uint32_t c = lir_lower_expr(lc, s->while_s.cond);
            lir_jnz(lc, c, b_bb, x_bb);

            lc->break_target = outer_break;
            lc->continue_target = outer_continue;
            lc->cur_bb = x_bb;
            break;
        }
        case SC_STMT_WHILE: {
            if (lir_lower_byte_window(lc, s)) break;
            lc->preceding_statement = nullptr;
            uint32_t c_bb = lir_add_bb(lc->fn);
            uint32_t b_bb = lir_add_bb(lc->fn);
            uint32_t x_bb = lir_add_bb(lc->fn);
            lir_jmp(lc, c_bb);

            lc->cur_bb = c_bb;
            uint32_t c = lir_lower_expr(lc, s->while_s.cond);
            lir_jnz(lc, c, b_bb, x_bb);

            ScLirJumpTarget outer_break = lc->break_target;
            ScLirJumpTarget outer_continue = lc->continue_target;
            lc->break_target = (ScLirJumpTarget){ .block = x_bb, .arena = lc->arena_region };
            lc->continue_target = (ScLirJumpTarget){ .block = c_bb, .arena = lc->arena_region };
            lc->cur_bb = b_bb;
            const ScStmt *outer_body = lc->lookahead_body;
            const ScExpr *outer_guard = lc->lookahead_guard;
            lc->lookahead_body = s->while_s.body;
            lc->lookahead_guard = s->while_s.cond;
            lir_lower_stmt(lc, s->while_s.body);
            lc->lookahead_body = outer_body;
            lc->lookahead_guard = outer_guard;
            lir_jmp(lc, c_bb);
            lc->break_target = outer_break;
            lc->continue_target = outer_continue;
            lc->cur_bb = x_bb;
            break;
        }
        case SC_STMT_FOR: {
            if (lir_lower_byte_window(lc, s)) break;
            ScTruncLoop trunc = lir_analyze_trunc_loop(lc, s);
            if (trunc.colors == 0 && !lc->in_guarded_pack && lir_lower_guarded_pack(lc, s)) break;
            lc->scope_depth++;
            if (s->for_s.init != nullptr) lir_lower_stmt(lc, s->for_s.init);
            uint32_t c_bb = lir_add_bb(lc->fn);
            uint32_t b_bb = lir_add_bb(lc->fn);
            uint32_t s_bb = lir_add_bb(lc->fn);
            uint32_t x_bb = lir_add_bb(lc->fn);
            if (trunc.colors != 0) lir_lower_trunc_loop(lc, &trunc, s, c_bb);
            else if (lc->guarded_index_count == 0) lir_lower_vector_loop(lc, s, c_bb);
            lir_jmp(lc, c_bb);

            lc->cur_bb = c_bb;
            if (s->for_s.cond != nullptr) {
                uint32_t c = lir_lower_expr(lc, s->for_s.cond);
                lir_jnz(lc, c, b_bb, x_bb);
            } else {
                lir_jmp(lc, b_bb);
            }

            ScLirJumpTarget outer_break = lc->break_target;
            ScLirJumpTarget outer_continue = lc->continue_target;
            lc->break_target = (ScLirJumpTarget){ .block = x_bb, .arena = lc->arena_region };
            lc->continue_target = (ScLirJumpTarget){ .block = s_bb, .arena = lc->arena_region };
            lc->cur_bb = b_bb;
            lir_lower_stmt(lc, s->for_s.body);
            lir_jmp(lc, s_bb);

            lc->cur_bb = s_bb;
            if (s->for_s.step != nullptr) (void)lir_lower_expr(lc, s->for_s.step);
            lir_jmp(lc, c_bb);
            lc->break_target = outer_break;
            lc->continue_target = outer_continue;
            lc->cur_bb = x_bb;

            while (lc->var_count > 0 && lc->vars[lc->var_count - 1].scope_depth == lc->scope_depth) {
                lc->var_count--;
            }
            lc->scope_depth--;
            break;
        }
        case SC_STMT_RETURN: {
            if (s->ret.expr != nullptr && lir_is_aggregate_ty(s->ret.expr->ty)) {
                /* M5a: aggregate return (struct or slice) per the target C ABI. */
                uint64_t rsz = sc_layout_of(lc->target, s->ret.expr->ty).size;
                uint32_t tmp = lir_aggregate_temp(lc, s->ret.expr, s->ret.expr->ty);
                lir_exit_arenas(lc, nullptr, true);
                if (lc->sig.has_sret && lc->sret_slot != SC_VREG_NONE) {
                    uint32_t dst = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = dst, .a = lc->sret_slot, .size_bytes = 8,
                                              .is_unsigned = true });
                    lir_emit_copy_bytes(lc, dst, tmp, rsz);
                    lir_ret(lc, dst);
                } else {
                    lir_ret_mem(lc, tmp);
                }
                break;
            }
            uint32_t rv = SC_VREG_NONE;
            if (s->ret.expr != nullptr) {
                rv = lir_lower_expr(lc, s->ret.expr);
                if (lc->ret_ty != nullptr) rv = lir_coerce(lc, rv, s->ret.expr, lc->ret_ty);
                if (lc->sig.ret.pass == SC_PASS_DIRECT && lc->sig.ret.is_f32) rv = lir_f64_to_f32(lc, rv);
            }
            lir_exit_arenas(lc, nullptr, true);
            lir_ret(lc, rv);
            break;
        }
        case SC_STMT_BREAK:
        case SC_STMT_CONTINUE: {
            ScLirJumpTarget target = s->kind == SC_STMT_BREAK ? lc->break_target : lc->continue_target;
            lir_exit_arenas(lc, target.arena, false);
            lir_jmp(lc, target.block);
            break;
        }
        case SC_STMT_LABEL: {
            uint32_t lbb = lir_get_label_bb(lc, s->label_s.label);
            lir_jmp(lc, lbb);
            lc->cur_bb = lbb;
            lir_lower_stmt(lc, s->label_s.stmt);
            break;
        }
        case SC_STMT_GOTO: {
            uint32_t lbb = lir_get_label_bb(lc, s->goto_s.label);
            const ScLirArenaRegion *keep = lc->arena_region;
            while (keep != nullptr && keep->stmt != s->goto_s.target_arena) keep = keep->prev;
            lir_exit_arenas(lc, keep, false);
            lir_jmp(lc, lbb);
            lc->cur_bb = lir_add_bb(lc->fn);
            break;
        }
        case SC_STMT_SWITCH: {
            uint32_t cv = lir_lower_expr(lc, s->switch_s.cond);
            uint32_t join_bb = lir_add_bb(lc->fn);
            ScLirJumpTarget outer_break = lc->break_target;
            lc->break_target = (ScLirJumpTarget){ .block = join_bb, .arena = lc->arena_region };
            uint32_t disp_bb = lc->cur_bb;
            for (size_t ci = 0; ci < s->switch_s.case_count; ++ci) {
                const ScSwitchCase *c = &s->switch_s.cases[ci];
                uint32_t case_bb = lir_add_bb(lc->fn);
                uint32_t next_bb = (ci + 1 < s->switch_s.case_count) ? lir_add_bb(lc->fn) : join_bb;
                lc->cur_bb = disp_bb;
                if (c->is_default) {
                    lir_jmp(lc, case_bb);
                } else {
                    uint32_t kv = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = kv, .imm = c->value });
                    uint32_t eq = lir_new_vreg(lc->fn);
                    lir_emit(lc, (ScLirInst){ .op = LIR_CMP_EQ, .dst = eq, .a = cv, .b = kv });
                    lir_jnz(lc, eq, case_bb, next_bb);
                }
                lc->cur_bb = case_bb;
                for (size_t si = 0; si < c->stmt_count; ++si) {
                    lir_lower_stmt(lc, c->stmts[si]);
                }
                lir_jmp(lc, join_bb);
                disp_bb = next_bb;
            }
            lc->break_target = outer_break;
            lc->cur_bb = join_bb;
            break;
        }
        default:
            break;
    }
}

bool sc_lir_lower(ScArena *arena,
                  ScInterner *intern,
                  ScDiagEngine *diag,
                  const ScTargetInfo *target,
                  const ScSemaContext *sema,
                  const ScTranslationUnit *tu,
                  ScLirProgram *out_prog) {
    size_t fn_count = 0;
    for (size_t i = 0; i < tu->decl_count; ++i) {
        if (tu->decls[i]->kind == SC_DECL_FUNC && tu->decls[i]->func.body != nullptr) {
            fn_count++;
        }
    }
    out_prog->func_count = fn_count;
    out_prog->funcs = fn_count > 0 ? calloc(fn_count, sizeof(ScLirFunc)) : nullptr;

    /* Collect integer const/constexpr globals & enum enumerators, plus .data globals */
    ScLirGlobalConst *gconsts = nullptr;
    size_t gconst_count = 0;
    ScLirGlobalVar *gvars = nullptr;
    size_t gvar_count = 0;
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_GLOBAL) {
            if (d->global.is_const && d->global.init != nullptr && d->global.init->kind == SC_EXPR_INT) {
                gconst_count++;
            } else if (d->global.resolved_type != nullptr) {
                gvar_count++;
            }
        } else if (d->kind == SC_DECL_ENUM) {
            gconst_count += d->enum_d.variant_count;
        }
    }
    if (gconst_count > 0) {
        gconsts = sc_arena_alloc_array(arena, ScLirGlobalConst, gconst_count);
        size_t gi = 0;
        for (size_t i = 0; i < tu->decl_count; ++i) {
            const ScDecl *d = tu->decls[i];
            if (d->kind == SC_DECL_GLOBAL && d->global.is_const &&
                d->global.init != nullptr && d->global.init->kind == SC_EXPR_INT) {
                gconsts[gi++] = (ScLirGlobalConst){
                    .name = d->name,
                    .val = (int64_t)d->global.init->int_lit.val,
                };
            } else if (d->kind == SC_DECL_ENUM) {
                for (size_t ei = 0; ei < d->enum_d.variant_count; ++ei) {
                    gconsts[gi++] = (ScLirGlobalConst){
                        .name = d->enum_d.variants[ei].name,
                        .val = d->enum_d.variants[ei].value,
                    };
                }
            }
        }
    }
    if (gvar_count > 0) {
        gvars = sc_arena_alloc_array(arena, ScLirGlobalVar, gvar_count);
        size_t vi = 0;
        for (size_t i = 0; i < tu->decl_count; ++i) {
            const ScDecl *d = tu->decls[i];
            if (d->kind != SC_DECL_GLOBAL || d->global.resolved_type == nullptr) continue;
            if (d->global.is_const && d->global.init != nullptr && d->global.init->kind == SC_EXPR_INT) continue;
            ScType *gty = d->global.resolved_type;
            ScLayout lay = sc_layout_of(target, gty);
            size_t sz = lay.size > 0 ? (size_t)lay.size : 8;
            size_t al = lay.align > 0 ? (size_t)lay.align : 8;
            uint32_t off = lir_alloc_data(out_prog, sz, al);
            gvars[vi++] = (ScLirGlobalVar){
                .name = d->name,
                .data_off = off,
                .scalar_size = lir_scalar_size(target, gty),
                .is_f32 = lir_is_f32(gty),
            };
            lir_populate_static_init(target, out_prog->data + off, gty, d->global.init);
        }
    }

    size_t fi = 0;
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_FUNC || d->func.body == nullptr) continue;

        ScLirFunc *fn = &out_prog->funcs[fi++];
        fn->name = d->name;
        fn->span = d->span;
        fn->param_count = (uint32_t)d->func.param_count;
        if (out_prog->debug_info) {
            fn->debug_scope = sc_arena_alloc(arena, ScLirDebugScope);
            *fn->debug_scope = (ScLirDebugScope){ .span = d->func.body->span };
            fn->debug_return_type = d->func.resolved_ret_type;
        }

        ScLirLower lc = {
            .arena = arena,
            .diag = diag,
            .intern = intern,
            .target = target,
            .sema = sema,
            .tu = tu,
            .prog = out_prog,
            .fn = fn,
            .span = d->span,
            .debug_scope = fn->debug_scope,
            .next_debug_var = &fn->debug_vars,
            .function_body = d->func.body,
            .cur_bb = lir_add_bb(fn),
            .scope_depth = 1,
            .globals = gconsts,
            .global_count = gconst_count,
            .gvars = gvars,
            .gvar_count = gvar_count,
        };

        /* M5a: C-ABI parameter lowering. Phase 1 captures every incoming register
         * and stack location (LIR_ARG) before any other code can clobber them;
         * phase 2 builds the parameter storage. */
        size_t np = d->func.param_count;
        ScType **ptys = sc_arena_alloc_array(arena, ScType *, np > 0 ? np : 1);
        for (size_t p = 0; p < np; ++p) ptys[p] = d->func.params[p].resolved_type;
        lc.ret_ty = d->func.resolved_ret_type;
        lc.sret_slot = SC_VREG_NONE;
        sc_abi_compute_sig(arena, target, d->func.resolved_ret_type, ptys, np, &lc.sig);
        fn->inline_scalar_return = !d->func.is_variadic && !lc.sig.has_sret && !lc.sig.ret.is_aggregate;

        uint32_t sret_in = SC_VREG_NONE;
        if (lc.sig.has_sret) {
            sret_in = lir_new_vreg(fn);
            ScLirAbiLoc l = lc.sig.sret_loc;
            l.from_mem = false;
            lir_emit(&lc, (ScLirInst){ .op = LIR_ARG, .dst = sret_in, .loc = l });
        }
        uint32_t **pvals = sc_arena_alloc_array(arena, uint32_t *, np > 0 ? np : 1);
        for (size_t p = 0; p < np; ++p) {
            const ScAbiArgLocs *a = &lc.sig.args[p];
            pvals[p] = sc_arena_alloc_array(arena, uint32_t, a->loc_count > 0 ? a->loc_count : 1);
            for (uint32_t j = 0; j < a->loc_count; ++j) {
                ScLirAbiLoc l = a->locs[j];
                l.from_mem = false; /* LIR_ARG reads the raw register / stack word */
                pvals[p][j] = lir_new_vreg(fn);
                lir_emit(&lc, (ScLirInst){ .op = LIR_ARG, .dst = pvals[p][j], .loc = l });
            }
        }

        if (sret_in != SC_VREG_NONE) {
            lc.sret_slot = lir_alloca(&lc, 8);
            lir_emit(&lc, (ScLirInst){ .op = LIR_STORE, .a = lc.sret_slot, .b = sret_in, .size_bytes = 8 });
        }
        for (size_t p = 0; p < np; ++p) {
            ScType *pt = ptys[p];
            const ScAbiArgLocs *a = &lc.sig.args[p];
            ScSymId pname = d->func.params[p].name;
            if (a->cls.is_aggregate) {
                uint64_t ssz = a->cls.size;
                uint32_t slot = lir_alloca(&lc, ssz);
                if (a->cls.pass == SC_PASS_INDIRECT) {
                    lir_emit_copy_bytes(&lc, slot, pvals[p][0], ssz);
                } else {
                    for (uint32_t j = 0; j < a->loc_count; ++j) {
                        uint8_t w = (a->locs[j].file == SC_ABI_FPR && a->locs[j].width == 4) ? 4 : 8;
                        lir_emit(&lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(&lc, slot, a->locs[j].mem_off),
                                                   .b = pvals[p][j], .size_bytes = w });
                    }
                }
                if (pname != SC_SYM_NONE) lir_push_var(&lc, pname, slot, 8);
                lir_debug_var(&lc, pname, pt, d->func.params[p].span, slot, true, false, 0, true);
            } else {
                uint8_t sz = lir_scalar_size(target, pt);
                uint32_t slot = lir_new_vreg(fn);
                lir_emit(&lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = slot, .imm = 8, .size_bytes = sz,
                                           .narrow_slot = sz < 8 && !pt->is_volatile && sc_type_is_integer(pt),
                                           .is_unsigned = lir_is_unsigned(target, pt) });
                /* float params arrive as single bits: a raw 4-byte store is the in-memory float */
                lir_emit(&lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = pvals[p][0], .size_bytes = sz });
                if (pname != SC_SYM_NONE) {
                    lir_push_var(&lc, pname, slot, sz);
                    lc.vars[lc.var_count - 1].is_f32 = lir_is_f32(pt);
                }
                lir_debug_var(&lc, pname, pt, d->func.params[p].span, slot, true, false, 0, true);
            }
        }

        lir_lower_stmt(&lc, d->func.body);
        if (diag->recursion_limit_exceeded) {
            free(lc.vars);
            return false;
        }
        uint32_t zero = lir_new_vreg(fn);
        lir_emit(&lc, (ScLirInst){ .op = LIR_CONST, .dst = zero, .imm = 0 });
        lir_ret(&lc, zero);
        free(lc.vars);
    }

    return true;
}

void sc_lir_destroy(ScLirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        for (uint32_t b = 0; b < prog->funcs[i].block_count; ++b) {
            free(prog->funcs[i].blocks[b].insts);
        }
        free(prog->funcs[i].blocks);
    }
    free(prog->funcs);
    free(prog->rodata);
    free(prog->data);
    prog->funcs = nullptr;
    prog->func_count = 0;
    prog->rodata = nullptr;
    prog->rodata_len = 0;
    prog->rodata_cap = 0;
    prog->data = nullptr;
    prog->data_len = 0;
    prog->data_cap = 0;
}
