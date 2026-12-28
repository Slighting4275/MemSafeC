#include "backend/lir_lower.h"
#include "backend/native_storage.h"
#include "sema/exits.h"

uint32_t lir_add_rodata(ScLirProgram *prog, const char *s, size_t len) {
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

static uint32_t lir_alloc_data(ScLirProgram *prog, ScDiagEngine *diag, ScSpan span, size_t size, size_t align) {
    if (align < 8) align = 8;
    size_t aligned = (prog->data_len + align - 1) & ~(align - 1);
    if (aligned > INT32_MAX || size > (size_t)INT32_MAX - aligned) {
        sc_diag_error(diag, "SC0807", span, "native static data exceeds the signed offset range");
        return UINT32_MAX;
    }
    size_t need = aligned + size;
    if (need > prog->data_cap) {
        size_t nc = prog->data_cap == 0 ? 128 : prog->data_cap * 2;
        while (nc < need) nc *= 2;
        uint8_t *nb = realloc(prog->data, nc);
        if (nb == nullptr) {
            sc_diag_error(diag, "SC0807", span, "could not allocate native static data");
            return UINT32_MAX;
        }
        prog->data = nb;
        prog->data_cap = nc;
    }
    memset(prog->data + prog->data_len, 0, need - prog->data_len);
    prog->data_len = need;
    return (uint32_t)aligned;
}

const ScLirGlobalVar *lir_lookup_global_var(const ScLirLower *lc, ScSymId name) {
    for (size_t i = 0; i < lc->gvar_count; ++i) {
        if (lc->gvars[i].name == name) return &lc->gvars[i];
    }
    return nullptr;
}

static void lir_write_le(uint8_t *dst, uint64_t val, uint8_t sz) {
    for (uint8_t i = 0; i < sz; ++i) {
        dst[i] = (uint8_t)((val >> (i * 8U)) & 0xFFU);
    }
}

uint8_t lir_scalar_size(const ScTargetInfo *target, ScType *ty);

static void lir_write_bits_le(uint8_t *dst, uint64_t bit_off, uint32_t width, uint64_t val) {
    for (uint32_t i = 0; i < width; ++i) {
        uint64_t b = bit_off + i;
        uint8_t m = (uint8_t)(1U << (b % 8));
        if ((val >> i) & 1U) dst[b / 8] |= m;
        else dst[b / 8] &= (uint8_t)~m;
    }
}

static ScLirGlobalConst *lir_lookup_global_const(const ScLirLower *lc, ScSymId name) {
    for (size_t i = 0; i < lc->global_count; ++i) {
        if (lc->globals[i].name == name) return &lc->globals[i];
    }
    return nullptr;
}

/* An integer constant is lowered to its value. It needs storage only once its
 * address is taken. */
static bool lir_global_const_data(ScLirLower *lc, ScSymId name, ScSpan span, uint32_t *off) {
    ScLirGlobalConst *constant = lir_lookup_global_const(lc, name);
    if (constant == nullptr || constant->type == nullptr) return false;
    if (constant->data_off == UINT32_MAX) {
        ScLayout layout = sc_layout_of(lc->target, constant->type);
        uint32_t data_off = lir_alloc_data(lc->prog, lc->diag, span, (size_t)layout.size, (size_t)layout.align);
        if (data_off == UINT32_MAX) return false;
        lir_write_le(lc->prog->data + data_off, (uint64_t)constant->val, lir_scalar_size(lc->target, constant->type));
        constant->data_off = data_off;
    }
    *off = constant->data_off;
    return true;
}

/* The .data offset of an object with static storage, or of a part of it that
 * is named by constant steps. */
static bool lir_static_address(ScLirLower *lc, const ScExpr *e, uint32_t *off) {
    if (e == nullptr || e->ty == nullptr) return false;
    if (e->kind == SC_EXPR_IDENT) {
        const ScLirVar *var = lir_lookup_var(lc, e->ident);
        if (var != nullptr) {
            *off = var->data_off;
            return var->in_data;
        }
        const ScLirGlobalVar *global = lir_lookup_global_var(lc, e->ident);
        if (global == nullptr) return lir_global_const_data(lc, e->ident, e->span, off);
        *off = global->data_off;
        return true;
    }
    if (e->kind == SC_EXPR_MEMBER) {
        const ScType *record = e->member.base->ty;
        if (e->member.is_arrow || record == nullptr || record->kind != SC_TY_STRUCT ||
            !lir_static_address(lc, e->member.base, off)) return false;
        for (size_t i = 0; i < record->record->field_count; ++i) {
            const ScStructField *field = &record->record->fields[i];
            if (field->name != e->member.field) continue;
            *off += (uint32_t)field->byte_offset;
            return !field->is_bitfield;
        }
        return false;
    }
    if (e->kind == SC_EXPR_INDEX) {
        const ScType *array = e->index.base->ty;
        const ScExpr *index = e->index.index;
        if (array == nullptr || array->kind != SC_TY_ARRAY || index->kind != SC_EXPR_INT ||
            index->int_lit.val >= array->array.len || !lir_static_address(lc, e->index.base, off)) return false;
        *off += (uint32_t)(index->int_lit.val * sc_layout_of(lc->target, array->array.elem).size);
        return true;
    }
    return false;
}

static void lir_add_data_pointer(ScLirProgram *prog, ScLirDataPointer pointer) {
    if (prog->data_pointer_count == prog->data_pointer_cap) {
        size_t cap = prog->data_pointer_cap == 0 ? 8 : prog->data_pointer_cap * 2;
        ScLirDataPointer *grown = realloc(prog->data_pointers, cap * sizeof *grown);
        if (grown == nullptr) abort();
        prog->data_pointers = grown;
        prog->data_pointer_cap = cap;
    }
    prog->data_pointers[prog->data_pointer_count++] = pointer;
}

static bool lir_static_pointer(ScLirLower *lc, uint32_t off, const ScExpr *init) {
    while (init->kind == SC_EXPR_CAST && init->ty != nullptr && init->ty->kind == SC_TY_PTR) init = init->cast.expr;
    if (init->kind == SC_EXPR_NULLPTR) return true;
    if (init->kind == SC_EXPR_INT) {
        lir_write_le(lc->prog->data + off, init->int_lit.val, 8);
        return true;
    }
    /* The Mach-O linker writes no rebase fixups, which its position-independent images need. */
    if (lc->target->obj_fmt == SC_OBJ_MACHO64) return false;
    ScLirDataPointer pointer = { .offset = off };
    if (init->kind == SC_EXPR_STR) {
        pointer.in_rodata = true;
        pointer.target = lir_add_rodata(lc->prog, sc_intern_str(lc->intern, init->str_sym),
                                        sc_intern_len(lc->intern, init->str_sym));
    } else {
        bool address = init->kind == SC_EXPR_UNARY && init->unary.op == SC_TOK_AMP;
        if (!address && (init->ty == nullptr || init->ty->kind != SC_TY_ARRAY)) return false;
        if (!lir_static_address(lc, address ? init->unary.operand : init, &pointer.target)) return false;
    }
    lir_add_data_pointer(lc->prog, pointer);
    return true;
}

/* The bytes that string literal `init` stores in array `ty`, without its NUL.
 * nullptr when `ty` is not a character array or is too short: Backend A's C
 * then rejects the program or reads the literal as a pointer. */
static const char *lir_char_array_text(const ScLirLower *lc, const ScType *ty, const ScExpr *init, size_t *len) {
    const ScType *elem = ty->array.elem;
    if (elem->kind != SC_TY_PRIM ||
        (elem->prim != SC_PRIM_CHAR && elem->prim != SC_PRIM_I8 && elem->prim != SC_PRIM_U8)) return nullptr;
    /* sc_bytes("...") is a slice, not a literal that can fill an array. */
    if (init->ty == nullptr || init->ty->kind != SC_TY_PTR) return nullptr;
    *len = sc_intern_len(lc->intern, init->str_sym);
    return *len <= ty->array.len ? sc_intern_str(lc->intern, init->str_sym) : nullptr;
}

/* Writes the initializer of an object with static storage at `off` in .data,
 * which holds zeros. False, with *failed set to the culprit, when its value is
 * not known at compile time: the program must then be rejected, because the
 * zeros left there would be a wrong value. */
static bool lir_static_init(ScLirLower *lc, uint32_t off, ScType *ty, const ScExpr *init, const ScExpr **failed) {
    *failed = init;
    if (ty == nullptr) return false;
    if (init->has_static_bits) {
        lir_write_le(lc->prog->data + off, init->static_bits, lir_scalar_size(lc->target, ty));
        return true;
    }
    if (init->kind == SC_EXPR_STR && ty->kind == SC_TY_ARRAY) {
        size_t len = 0;
        const char *text = lir_char_array_text(lc, ty, init, &len);
        if (text == nullptr) return false;
        memcpy(lc->prog->data + off, text, len);
        return true;
    }
    if (init->kind != SC_EXPR_INIT_LIST) return ty->kind == SC_TY_PTR && lir_static_pointer(lc, off, init);
    if (ty->kind == SC_TY_SLICE) return false;
    if (ty->kind != SC_TY_ARRAY && ty->kind != SC_TY_STRUCT) {
        return init->init_list.count == 0 ||
               (init->init_list.count == 1 && lir_static_init(lc, off, ty, init->init_list.items[0].value, failed));
    }
    for (size_t k = 0; k < init->init_list.count; ++k) {
        const ScInitItem *item = &init->init_list.items[k];
        *failed = item->value;
        uint64_t at = 0;
        if (ty->kind == SC_TY_ARRAY) {
            if (item->destination >= ty->array.len) return false;
            at = item->destination * sc_layout_of(lc->target, ty->array.elem).size;
        } else {
            if (item->destination >= ty->record->field_count) return false;
            const ScStructField *field = &ty->record->fields[item->destination];
            if (field->is_bitfield) {
                if (!item->value->has_static_bits) return false;
                lir_write_bits_le(lc->prog->data + off, field->bit_offset, field->bit_width, item->value->static_bits);
                continue;
            }
            at = field->byte_offset;
        }
        if (!lir_static_init(lc, off + (uint32_t)at, item->destination_type, item->value, failed)) return false;
    }
    return true;
}

static bool lir_lower_static_init(ScLirLower *lc, uint32_t off, ScType *ty, const ScExpr *init) {
    const ScExpr *failed = nullptr;
    if (init == nullptr || lir_static_init(lc, off, ty, init, &failed)) return true;
    bool pointer = lc->target->obj_fmt == SC_OBJ_MACHO64 && failed->ty != nullptr &&
                   (failed->ty->kind == SC_TY_PTR || failed->ty->kind == SC_TY_ARRAY);
    sc_diag_error(lc->diag, "SC0802", failed->span, pointer
                  ? "native backend does not support pointers in static initializers on macOS targets; "
                    "compile with --backend=filcc"
                  : "native backend cannot evaluate this static initializer at compile time; "
                    "use a constant expression or compile with --backend=filcc");
    return false;
}

uint32_t lir_add_bb(ScLirFunc *fn) {
    return sc_lir_add_block(fn);
}

uint32_t lir_new_vreg(ScLirFunc *fn) {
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
void lir_emit(ScLirLower *lc, ScLirInst ins) {
    ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb];
    if (bb->term.kind != LIR_TERM_NONE) return;
    if (ins.location.span.file_id == SC_FILE_NONE) ins.location.span = lc->span;
    if (sc_lir_op_is(ins.op, SC_OP_NO_DST)) ins.dst = SC_VREG_NONE;
    if (sc_lir_op_is(ins.op, SC_OP_NO_A)) ins.a = SC_VREG_NONE;
    if (!sc_lir_op_is(ins.op, SC_OP_READS_B)) ins.b = SC_VREG_NONE;
    if (!sc_lir_op_is(ins.op, SC_OP_DST2)) ins.dst2 = SC_VREG_NONE;
    sc_lir_append(bb, ins);
}

void lir_jmp(ScLirLower *lc, uint32_t target) {
    ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb];
    if (bb->term.kind == LIR_TERM_NONE) {
        bb->term = (ScLirTerm){ .kind = LIR_TERM_JMP, .target = target, .location.span = lc->span };
    }
}

void lir_jnz(ScLirLower *lc, uint32_t cond, uint32_t t_bb, uint32_t f_bb) {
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

const ScLirVar *lir_lookup_var(const ScLirLower *lc, ScSymId name) {
    for (size_t i = lc->var_count; i > 0; --i) {
        if (lc->vars[i - 1].name == name) {
            return &lc->vars[i - 1];
        }
    }
    return nullptr;
}

uint8_t lir_scalar_size(const ScTargetInfo *target, ScType *ty) {
    if (ty == nullptr) return 8;
    ScLayout l = sc_layout_of(target, ty);
    if (l.size == 1 || l.size == 2 || l.size == 4 || l.size == 8) {
        return (uint8_t)l.size;
    }
    return 8;
}

bool lir_is_float(const ScType *ty) {
    return ty != nullptr && ty->kind == SC_TY_PRIM &&
           (ty->prim == SC_PRIM_F32 || ty->prim == SC_PRIM_F64);
}

bool lir_is_f32(const ScType *ty) {
    return ty != nullptr && ty->kind == SC_TY_PRIM && ty->prim == SC_PRIM_F32;
}

/* Pointers are unsigned addresses; every other type, _BitInt included,
 * follows the shared C rule (sema/ctype.c). */
bool lir_is_unsigned(const ScTargetInfo *t, const ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->kind == SC_TY_PTR) return true;
    return sc_ctype_is_unsigned(t, ty);
}

static uint32_t lir_canon_bits(ScLirLower *lc, uint32_t v, uint32_t bits, bool is_u);
uint32_t lir_k(ScLirLower *lc, int64_t v);

ScCType lir_cty_common(ScCType a, ScCType b) {
    if (sc_ctype_is_int(a) && sc_ctype_is_int(b)) {
        return sc_ctype_common(a, b);
    }
    a = sc_ctype_promote(a);
    b = sc_ctype_promote(b);
    if (a.bits == b.bits) return (ScCType){ SC_C_INT, a.bits, a.is_u || b.is_u, false };
    return a.bits > b.bits ? a : b;
}

ScLirOp lir_fp_binary_op(ScTokKind op) {
    switch (op) {
        case SC_TOK_PLUS:  return LIR_FADD;
        case SC_TOK_MINUS: return LIR_FSUB;
        case SC_TOK_STAR:  return LIR_FMUL;
        case SC_TOK_SLASH: return LIR_FDIV;
        default:           return LIR_NOP;
    }
}

static bool lir_both_f32(ScCType a, ScCType b) {
    return a.kind == SC_C_FLOAT && a.bits == 32 && b.kind == SC_C_FLOAT && b.bits == 32;
}

/* every value of `from` is representable in `to` (so the register is unchanged) */
static bool lir_cty_fits(ScCType from, ScCType to) {
    if (from.kind == SC_C_BOOL) return true;
    if (from.kind != SC_C_INT) return false;
    if (from.bits < to.bits) return from.is_u || !to.is_u;
    return from.bits == to.bits && from.is_u == to.is_u;
}

uint32_t lir_op2(ScLirLower *lc, ScLirOp op, uint32_t a, uint32_t b);

static uint32_t lir_int_to_float(ScLirLower *lc, uint32_t value, uint8_t size) {
    uint32_t result = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_I2F, .dst = result, .a = value, .size_bytes = size });
    return result;
}

/* LIR_I2F is signed, so unsigned values >= 2^63
 * are halved with the low bit kept as a sticky bit, converted, and doubled:
 * one rounding, the same result as C's correctly rounded conversion. */
static uint32_t lir_u64_to_float(ScLirLower *lc, uint32_t v, uint8_t size) {
    uint32_t slot = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = slot, .imm = 8 });
    uint32_t big_bb = lir_add_bb(lc->fn), small_bb = lir_add_bb(lc->fn), join_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_op2(lc, LIR_CMP_LT, v, lir_k(lc, 0)), big_bb, small_bb);

    lc->cur_bb = small_bb;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = lir_int_to_float(lc, v, size), .size_bytes = 8 });
    lir_jmp(lc, join_bb);

    lc->cur_bb = big_bb;
    uint32_t half = lir_op2(lc, LIR_OR, lir_op2(lc, LIR_SHR, v, lir_k(lc, 1)), lir_op2(lc, LIR_AND, v, lir_k(lc, 1)));
    uint32_t hf = lir_int_to_float(lc, half, size);
    uint32_t doubled = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_FADD, .dst = doubled, .a = hf, .b = hf, .size_bytes = size });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = doubled, .size_bytes = 8 });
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
static uint32_t lir_convert(ScLirLower *lc, uint32_t v, ScCType from, ScCType to) {
    if (to.kind == SC_C_FLOAT) {
        if (from.kind == SC_C_FLOAT) return v;
        if (from.kind == SC_C_INT && from.bits >= 64 && from.is_u) return lir_u64_to_float(lc, v, 0);
        return lir_int_to_float(lc, v, 0);
    }
    if (to.kind == SC_C_BOOL) {
        if (from.kind == SC_C_BOOL) return v;
        uint32_t r = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = from.kind == SC_C_FLOAT ? LIR_FCMP_NE : LIR_CMP_NE,
                                  .dst = r, .a = v, .b = lir_k(lc, 0) });
        return r;
    }
    if (from.kind == SC_C_FLOAT) {
        if (to.kind == SC_C_INT && to.bits >= 64 && to.is_u) return lir_f64_to_u64(lc, v);
        uint32_t r = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_F2I, .dst = r, .a = v });
        v = r;
        from = (ScCType){ SC_C_INT, 64, false, false };
    }
    if (to.kind != SC_C_INT || to.bits >= 64) return v;
    if (lir_cty_fits(from, to)) return v;
    return lir_canon_bits(lc, v, to.bits, to.is_u);
}

/* Converts the value of expression `src` (nullptr: of unknown type) to `to`. */
static uint32_t lir_coerce(ScLirLower *lc, uint32_t v, const ScExpr *src, const ScType *to) {
    ScCType from = src != nullptr ? lir_cty(lc, src) : (ScCType){ SC_C_OTHER, 64, false, false };
    return lir_convert(lc, v, from, sc_ctype_of_type(lc->target, to));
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

static bool lir_bf_is_signed(const ScTargetInfo *t, const ScType *ty) {
    return sc_type_is_integer(ty) && !sc_ctype_is_unsigned(t, ty);
}

uint32_t lir_k(ScLirLower *lc, int64_t v) {
    uint32_t r = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = v });
    return r;
}

uint32_t lir_op2(ScLirLower *lc, ScLirOp op, uint32_t a, uint32_t b) {
    uint32_t r = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = op, .dst = r, .a = a, .b = b });
    return r;
}

/* M5c: branch to a trap block unless `ok` is non-zero. */
void lir_trap_unless(ScLirLower *lc, uint32_t ok) {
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
    uint32_t page_mask = lir_k(lc, (int64_t)lc->target->page_size - 1);
    uint32_t residue = lir_op2(lc, LIR_AND, base, page_mask);
    uint32_t aligned = lir_op2(lc, LIR_CMP_EQ, residue, lir_k(lc, 0));
    uint32_t nonzero = lir_op2(lc, LIR_CMP_NE, base, lir_k(lc, 0));
    uint32_t last_base = lir_op2(lc, LIR_SUB, lir_k(lc, -1), len);
    uint32_t fits = lir_op2(lc, LIR_UCMP_LE, base, last_base);
    lir_trap_unless(lc, lir_op2(lc, LIR_AND, aligned, lir_op2(lc, LIR_AND, nonzero, fits)));
    return base;
}

/* M5c: canonical register form of an N-bit value (sign- or zero-extended to 64). */
static uint32_t lir_canon_bits(ScLirLower *lc, uint32_t v, uint32_t bits, bool is_u) {
    if (bits == 0 || bits >= 64) return v;
    uint32_t sh = lir_op2(lc, LIR_SHL, v, lir_k(lc, (int64_t)(64 - bits)));
    return lir_op2(lc, is_u ? LIR_SHR : LIR_SAR, sh, lir_k(lc, (int64_t)(64 - bits)));
}

/* M5c: converts a canonical operand of C type `from` to the common type `c`.
 * Only (promoted) signed int -> unsigned int, and a conversion to a narrower
 * _BitInt common type, change the register; every other integer conversion
 * to the common type keeps the canonical 64-bit form. */
static uint32_t lir_to_common(ScLirLower *lc, uint32_t v, ScCType from, ScCType c) {
    /* A narrow bit-precise common type holds its operands at its own width. */
    if (c.bit_precise && c.bits < 64) {
        return lir_cty_fits(from, c) ? v : lir_canon_bits(lc, v, c.bits, c.is_u);
    }
    if (c.bits != 32 || !c.is_u || sc_ctype_promote(from).is_u) return v;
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

/*
 * `a op b` as the plan says: Q13's check, the operation, --trap-overflow's
 * trap, and the wrap to the computation type's width. op is the base operator
 * (+, not += or ++); a and b are already in plan.type. Floats (is_f) and
 * operands that are not both integers compute in 64 bits; other_is_u then
 * picks the unsigned forms, as pointers need.
 */
static uint32_t lir_arith(ScLirLower *lc, ScArithPlan plan, ScTokKind op, uint32_t a, uint32_t b, bool is_f,
                          bool other_is_u) {
    bool ints = sc_ctype_is_int(plan.type);
    uint32_t cbits = ints ? plan.type.bits : 64;
    bool is_u = ints ? plan.type.is_u : other_is_u;
    if (plan.check == SC_ARITH_DIVISOR) {
        lir_check_divisor(lc, a, b, is_u, cbits);
    } else if (plan.check == SC_ARITH_SHIFT) {
        lir_check_shift(lc, b, cbits);
    }
    uint32_t r = lir_new_vreg(lc->fn);
    ScLirOp lop = LIR_ADD;
    switch (op) {
        case SC_TOK_PLUS:    lop = is_f ? LIR_FADD : LIR_ADD; break;
        case SC_TOK_MINUS:   lop = is_f ? LIR_FSUB : LIR_SUB; break;
        case SC_TOK_STAR:    lop = is_f ? LIR_FMUL : LIR_MUL; break;
        case SC_TOK_SLASH:   lop = is_f ? LIR_FDIV : (is_u ? LIR_UDIV : LIR_SDIV); break;
        case SC_TOK_PERCENT: lop = is_u ? LIR_UREM : LIR_SREM; break;
        case SC_TOK_LSHIFT:  lop = LIR_SHL; break;
        case SC_TOK_RSHIFT:  lop = is_u ? LIR_SHR : LIR_SAR; break;
        case SC_TOK_AMP:     lop = LIR_AND; break;
        case SC_TOK_PIPE:    lop = LIR_OR; break;
        case SC_TOK_CARET:   lop = LIR_XOR; break;
        case SC_TOK_EQEQ:    lop = LIR_CMP_EQ; break;
        case SC_TOK_BANG_EQ: lop = LIR_CMP_NE; break;
        case SC_TOK_LT:      lop = is_u ? LIR_UCMP_LT : LIR_CMP_LT; break;
        case SC_TOK_LT_EQ:   lop = is_u ? LIR_UCMP_LE : LIR_CMP_LE; break;
        case SC_TOK_GT:      lop = is_u ? LIR_UCMP_GT : LIR_CMP_GT; break;
        case SC_TOK_GT_EQ:   lop = is_u ? LIR_UCMP_GE : LIR_CMP_GE; break;
        case SC_TOK_AMPAMP:  lop = LIR_AND; break;
        case SC_TOK_PIPEPIPE:lop = LIR_OR; break;
        default: break;
    }
    lir_emit(lc, (ScLirInst){ .op = lop, .dst = r, .a = a, .b = b, .trap_ovf = plan.trap_overflow });
    if (plan.trap_overflow) lir_trap_ovf_narrow(lc, r, cbits);
    /* M5c: results narrower than 64 bits wrap (signed with -fwrapv semantics) */
    if (plan.wraps) r = lir_canon_bits(lc, r, cbits, is_u);
    return r;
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
uint32_t lir_lower_lvalue_addr(ScLirLower *lc, const ScExpr *e);
static uint32_t lir_bf_base(ScLirLower *lc, const ScExpr *member);

uint32_t lir_lower_expr(ScLirLower *lc, const ScExpr *e);
static void lir_store_drop_flag(ScLirLower *lc, ScSymId name, bool live);

static bool lir_is_aggregate_ty(const ScType *ty);
static uint32_t lir_alloca_aligned(ScLirLower *lc, uint64_t bytes, uint32_t align);
static uint32_t lir_alloca(ScLirLower *lc, uint64_t bytes);
static uint32_t lir_lower_call(ScLirLower *lc, const ScExpr *e, uint32_t *out_dst2);
void lir_lower_slice_pair(ScLirLower *lc, const ScExpr *e, uint32_t *out_ptr, uint32_t *out_len);
static void lir_init_into(ScLirLower *lc, uint32_t dst, const ScType *ty, const ScExpr *init);

static uint32_t lir_ptr_add(ScLirLower *lc, uint32_t base, uint64_t off) {
    return off == 0 ? base : lir_op2(lc, LIR_ADD, base, lir_k(lc, (int64_t)off));
}

/* An aggregate initializer without a lowering must stop the build: leaving the
 * destination alone would give it a wrong value. */
static void lir_reject_aggregate(ScLirLower *lc, const ScExpr *value) {
    if (lc->unsupported) return;
    lc->unsupported = true;
    sc_diag_error(lc->diag, "SC0802", value->span, value->kind == SC_EXPR_STR
                  ? "native backend can initialize only a character array that is long enough from a string literal"
                  : "native backend cannot lower this aggregate initializer; compile with --backend=filcc");
}

/* Stores a string literal in the character array at `dst` and zeros the rest. */
static void lir_store_string(ScLirLower *lc, uint32_t dst, const ScType *ty, const ScExpr *value) {
    size_t len = 0;
    const char *text = lir_char_array_text(lc, ty, value, &len);
    if (text == nullptr) {
        lir_reject_aggregate(lc, value);
        return;
    }
    if (len > 0) {
        uint32_t src = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_STR_ADDR, .dst = src, .imm = lir_add_rodata(lc->prog, text, len) });
        lir_emit_copy_bytes(lc, dst, src, len);
    }
    if (len < ty->array.len) lir_emit_zero_bytes(lc, lir_ptr_add(lc, dst, len), ty->array.len - len);
}

/* Stores `value` (of declared type `ty`) at address `dst`: aggregates are
 * initialized in place or copied from their source, scalars converted. */
static void lir_store_value(ScLirLower *lc, uint32_t dst, const ScType *ty, const ScExpr *value) {
    if (ty == nullptr || value == nullptr) return; /* rejected by typeck (SC0228); never lowered */
    if (ty->kind == SC_TY_STRUCT || ty->kind == SC_TY_ARRAY) {
        if (value->kind == SC_EXPR_INIT_LIST && value->capture_temporary == nullptr) {
            lir_init_into(lc, dst, ty, value);
            return;
        }
        if (ty->kind == SC_TY_ARRAY && value->kind == SC_EXPR_STR) {
            lir_store_string(lc, dst, ty, value);
            return;
        }
        uint64_t sz = sc_layout_of(lc->target, (ScType *)ty).size;
        /* lir_lower_lvalue_addr keeps the value of a temporary that is dropped. */
        uint32_t src = value->kind == SC_EXPR_CALL && value->capture_temporary == nullptr
                           ? lir_lower_call(lc, value, nullptr) : lir_lower_lvalue_addr(lc, value);
        if (src != SC_VREG_NONE) lir_emit_copy_bytes(lc, dst, src, sz);
        else lir_reject_aggregate(lc, value);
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
            const ScInitItem *item = &init->init_list.items[i];
            lir_store_value(lc, lir_ptr_add(lc, dst, item->destination * elem_sz), item->destination_type, item->value);
        }
        return;
    }
    const ScStructInfo *si = ty->record;
    bool has_bf = false;
    for (size_t k = 0; k < si->field_count; ++k) has_bf = has_bf || si->fields[k].is_bitfield;
    if (has_bf || init->init_list.count < si->field_count) lir_emit_zero_bytes(lc, dst, sz);
    for (size_t i = 0; i < init->init_list.count; ++i) {
        const ScInitItem *it = &init->init_list.items[i];
        size_t fi = it->destination;
        if (fi >= si->field_count) continue;
        const ScStructField *sf = &si->fields[fi];
        if (sf->is_bitfield) {
            uint32_t v = lir_coerce(lc, lir_lower_expr(lc, it->value), it->value, it->destination_type);
            (void)lir_bf_write(lc, dst, sf, v);
            continue;
        }
        lir_store_value(lc, lir_ptr_add(lc, dst, sf->byte_offset), it->destination_type, it->value);
    }
}

static uint32_t lir_bf_base(ScLirLower *lc, const ScExpr *member) {
    return member->member.is_arrow ? lir_lower_expr(lc, member->member.base)
                                   : lir_lower_lvalue_addr(lc, member->member.base);
}

uint32_t lir_scale_index(ScLirLower *lc, uint32_t idx, uint64_t elem_sz) {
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

/* Check the evaluated index before forming the address of the element. */
static void lir_emit_index_check(ScLirLower *lc, uint32_t idx, uint32_t len) {
    lir_trap_unless(lc, lir_op2(lc, LIR_UCMP_LT, idx, len));
}

static uint32_t lir_lower_lvalue_addr_impl(ScLirLower *lc, const ScExpr *e);
static uint32_t lir_aggregate_temp(ScLirLower *lc, const ScExpr *ae, const ScType *ty, uint32_t min_align);

static void lir_note_volatile(ScLirFunc *fn, const ScExpr *e) {
    if (e->ty != nullptr && e->ty->is_volatile) sc_lir_mark(fn, SC_LIR_VOLATILE_ACCESS);
    if (e->kind == SC_EXPR_MEMBER) {
        const ScType *base = e->member.base->ty;
        if (e->member.is_arrow && base != nullptr && base->kind == SC_TY_PTR) base = base->ptr.inner;
        if (base != nullptr && base->is_volatile) sc_lir_mark(fn, SC_LIR_VOLATILE_ACCESS);
    }
}

uint32_t lir_lower_lvalue_addr(ScLirLower *lc, const ScExpr *e) {
    if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) return SC_VREG_NONE;
    ScSpan saved = lc->span;
    if (e->span.file_id != SC_FILE_NONE) lc->span = e->span;
    lir_note_volatile(lc->fn, e);
    /* ADR 0004: an identifier that moves a flagged variable clears its flag. */
    if (e->kind == SC_EXPR_IDENT && e->clears_drop_flag) lir_store_drop_flag(lc, e->ident, false);
    uint32_t result = lir_lower_lvalue_addr_impl(lc, e);
    const ScTemporaryDrop *capture = e->capture_temporary;
    if (capture != nullptr && capture->drop_destructors != nullptr) {
        uint32_t storage = lir_lookup_var(lc, capture->storage)->slot_vreg;
        uint32_t live = lir_lookup_var(lc, capture->live)->slot_vreg;
        lir_emit_copy_bytes(lc, storage, result, sc_layout_of(lc->target, e->ty).size);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = live, .b = lir_k(lc, 1), .size_bytes = 1 });
        result = storage;
    }
    lc->span = saved;
    sc_recursion_leave(lc->diag);
    return result;
}

/* `argv[i]` where a byte slice is expected: a view of the argument's bytes. */
static bool lir_is_argument_bytes(const ScExpr *e) {
    return e->kind == SC_EXPR_INDEX && e->index.crt_argc != nullptr && e->ty != nullptr && e->ty->kind == SC_TY_SLICE;
}

/* `x = y` for a struct or slice; the address of x. */
static uint32_t lir_assign_aggregate(ScLirLower *lc, const ScExpr *e) {
    const ScExpr *lhs = e->binary.lhs, *rhs = e->binary.rhs;
    bool value_first = sc_assign_value_first(e);
    uint32_t dst = value_first ? SC_VREG_NONE : lir_lower_lvalue_addr(lc, lhs);
    if (lhs->ty->kind == SC_TY_STRUCT) {
        uint32_t src = rhs->kind == SC_EXPR_CALL ? lir_lower_call(lc, rhs, nullptr) : lir_lower_lvalue_addr(lc, rhs);
        if (value_first) dst = lir_lower_lvalue_addr(lc, lhs);
        if (dst != SC_VREG_NONE && src != SC_VREG_NONE) {
            lir_emit_copy_bytes(lc, dst, src, sc_layout_of(lc->target, lhs->ty).size);
        }
        return dst;
    }
    uint32_t ptr = SC_VREG_NONE, len = SC_VREG_NONE;
    lir_lower_slice_pair(lc, rhs, &ptr, &len);
    if (value_first) dst = lir_lower_lvalue_addr(lc, lhs);
    if (dst != SC_VREG_NONE) {
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = dst, .b = ptr, .size_bytes = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_ptr_add(lc, dst, 8), .b = len, .size_bytes = 8 });
    }
    return dst;
}

static uint32_t lir_lower_lvalue_addr_impl(ScLirLower *lc, const ScExpr *e) {
    if (e->kind == SC_EXPR_IDENT) {
        const ScLirVar *v = lir_lookup_var(lc, e->ident);
        if (v != nullptr) {
            if (!e->is_array_param) return v->slot_vreg;
            /* The parameter's home holds the caller's array address. */
            uint32_t addr = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = addr, .a = v->slot_vreg,
                                      .size_bytes = lc->target->ptr_size, .is_unsigned = true });
            return addr;
        }
        const ScLirGlobalVar *gv = lir_lookup_global_var(lc, e->ident);
        if (gv != nullptr) {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_DATA_ADDR, .dst = r, .imm = (int64_t)gv->data_off });
            return r;
        }
        uint32_t off;
        if (lir_global_const_data(lc, e->ident, e->span, &off)) {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_DATA_ADDR, .dst = r, .imm = (int64_t)off });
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
        lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = tmp, .imm = (int64_t)(lay.size > 0 ? lay.size : 8),
                                 .stack_align = lay.align });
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
    if ((e->kind == SC_EXPR_STR || e->kind == SC_EXPR_SUBSLICE || lir_is_argument_bytes(e)) &&
        e->ty != nullptr && e->ty->kind == SC_TY_SLICE) {
        return lir_aggregate_temp(lc, e, e->ty, 8);
    }
    if (e->kind == SC_EXPR_TERNARY && (e->ty->kind == SC_TY_STRUCT || e->ty->kind == SC_TY_SLICE)) {
        ScLayout layout = sc_layout_of(lc->target, e->ty);
        uint32_t slot = lir_alloca_aligned(lc, layout.size, layout.align);
        uint32_t yes = lir_add_bb(lc->fn), no = lir_add_bb(lc->fn), join = lir_add_bb(lc->fn);
        lir_jnz(lc, lir_lower_expr(lc, e->ternary.cond), yes, no);
        lc->cur_bb = yes;
        lir_store_value(lc, slot, e->ty, e->ternary.then_expr);
        lir_jmp(lc, join);
        lc->cur_bb = no;
        lir_store_value(lc, slot, e->ty, e->ternary.else_expr);
        lir_jmp(lc, join);
        lc->cur_bb = join;
        return slot;
    }
    /* C 6.3.2.1p3: a selected array is the address of the selected arm. */
    if (e->kind == SC_EXPR_TERNARY && e->ty->kind == SC_TY_ARRAY) return lir_lower_expr(lc, e);
    if (e->kind == SC_EXPR_BINARY && e->binary.op == SC_TOK_EQ &&
        (e->ty->kind == SC_TY_STRUCT || e->ty->kind == SC_TY_SLICE)) {
        /* The value of an assignment is a copy, not the target itself. */
        ScLayout layout = sc_layout_of(lc->target, e->ty);
        uint32_t copy = lir_alloca_aligned(lc, layout.size, layout.align);
        uint32_t target = lir_assign_aggregate(lc, e);
        if (target != SC_VREG_NONE) lir_emit_copy_bytes(lc, copy, target, layout.size);
        return copy;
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
        /* A base that is itself a sub-slice or conditional is evaluated before the index, as in Backend A. */
        const ScExpr *base = e->index.base;
        uint32_t sl_addr = SC_VREG_NONE;
        if ((base->kind == SC_EXPR_SUBSLICE || base->kind == SC_EXPR_TERNARY || lir_is_argument_bytes(base)) &&
            base->ty->kind == SC_TY_SLICE) {
            sl_addr = lir_lower_lvalue_addr(lc, base);
        }
        bool retain = lc->prog->retain_bounds_checks;
        ScIndexPlan plan = sc_index_plan(e, retain);
        uint32_t first = SC_VREG_NONE;
        if (sc_index_base_first(e)) {
            if (plan.kind == SC_INDEX_SLICE) {
                /* The index may store to the slice variable: hold its value. */
                if (sl_addr == SC_VREG_NONE) sl_addr = lir_aggregate_temp(lc, base, base->ty, 8);
            } else {
                first = plan.kind == SC_INDEX_ARRAY ? lir_lower_lvalue_addr(lc, base) : lir_lower_expr(lc, base);
            }
        }
        uint32_t idx = lir_lower_expr(lc, e->index.index);
        if (plan.kind == SC_INDEX_SLICE) {
            if (sl_addr == SC_VREG_NONE) sl_addr = lir_lower_lvalue_addr(lc, base);
            uint32_t ptr_v = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = ptr_v, .a = sl_addr, .size_bytes = 8, .is_unsigned = true });
            if (plan.check_bounds && (retain || !e->index.bounds_after_check)) {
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
        if (plan.kind == SC_INDEX_ARRAY) {
            uint32_t base_addr = first != SC_VREG_NONE ? first : lir_lower_lvalue_addr(lc, base);
            if (plan.check_bounds) {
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
            if (plan.kind == SC_INDEX_ARGV && plan.check_bounds) {
                lir_emit_index_check(lc, idx, lir_lower_expr(lc, plan.argv_count));
            }
            uint32_t ptr_v = first != SC_VREG_NONE ? first : lir_lower_expr(lc, base);
            if (plan.kind == SC_INDEX_CSTR) lir_emit_index_check(lc, idx, lir_emit_strlen(lc, ptr_v));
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
static uint32_t lir_lower_expr_kind(ScLirLower *lc, const ScExpr *e);
static uint32_t lir_f64_to_f32(ScLirLower *lc, uint32_t v);
static uint32_t lir_f32_to_f64(ScLirLower *lc, uint32_t v);

ScLirOp lir_f32_binary_op(ScLirLower *lc, const ScExpr *e) {
    if (e->kind != SC_EXPR_BINARY) return LIR_NOP;
    ScLirOp op = lir_fp_binary_op(e->binary.op);
    if (op == LIR_NOP) return op;
    ScCType type = lir_cty(lc, e);
    return type.kind == SC_C_FLOAT && type.bits == 32 ? op : LIR_NOP;
}

static uint32_t lir_integer_f32(ScLirLower *lc, uint32_t value, ScCType type) {
    if (type.bits >= 64 && type.is_u) return lir_u64_to_float(lc, value, 4);
    return lir_int_to_float(lc, value, 4);
}

static uint32_t lir_f32_arith_operand(ScLirLower *lc, const ScExpr *expr) {
    ScCType type = lir_cty(lc, expr);
    if (!sc_ctype_is_int(type)) return lir_lower_f32_operand(lc, expr);
    return lir_integer_f32(lc, lir_lower_expr(lc, expr), type);
}

/* Keep homogeneous arithmetic in binary32 between the load and store.
 * Widening a signaling NaN at the load would quiet it before arithmetic. */
uint32_t lir_lower_f32_operand(ScLirLower *lc, const ScExpr *e) {
    while (e->kind == SC_EXPR_BIT_CAST) {
        e = e->cast.expr;
        if (!lir_is_f32(e->ty)) return lir_lower_expr(lc, e);
    }
    if (e->kind == SC_EXPR_INDEX || e->kind == SC_EXPR_IDENT || e->kind == SC_EXPR_MEMBER ||
        (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_STAR)) {
        uint32_t addr = lir_lower_lvalue_addr(lc, e);
        uint32_t bits = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = bits, .a = addr, .size_bytes = 4,
                                  .is_unsigned = true, .location.span = e->span });
        return bits;
    }
    ScLirOp op = lir_f32_binary_op(lc, e);
    if (op != LIR_NOP) {
        if (!sc_recursion_enter(lc->diag, e->span)) return SC_VREG_NONE;
        uint32_t a = lir_f32_arith_operand(lc, e->binary.lhs);
        uint32_t b = lir_f32_arith_operand(lc, e->binary.rhs);
        sc_recursion_leave(lc->diag);
        if (lc->diag->recursion_limit_exceeded) return SC_VREG_NONE;
        uint32_t r = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = op, .dst = r, .a = a, .b = b, .size_bytes = 4, .location.span = e->span });
        return r;
    }
    return lir_f64_to_f32(lc, lir_lower_expr(lc, e));
}

uint32_t lir_lower_expr(ScLirLower *lc, const ScExpr *e) {
    if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) return SC_VREG_NONE;
    /* Native integers are one 64-bit register; wider _BitInt needs Backend A. */
    if (!lc->unsupported && e->ty != nullptr && e->ty->kind == SC_TY_BITINT && e->ty->bitint.bits > 64) {
        lc->unsupported = true;
        sc_diag_error(lc->diag, "SC0806", e->span,
                      "_BitInt wider than 64 bits is not supported by the native backend; build with the C backend");
    }
    ScSpan saved = lc->span;
    if (e->span.file_id != SC_FILE_NONE) lc->span = e->span;
    lir_note_volatile(lc->fn, e);
    /* ADR 0004: an identifier that moves a flagged variable clears its flag;
     * a store of the whole variable sets it once the store is done. */
    if (e->kind == SC_EXPR_IDENT && e->clears_drop_flag) lir_store_drop_flag(lc, e->ident, false);
    uint32_t result = lir_lower_expr_impl(lc, e);
    if (e->sets_drop_flag && e->kind == SC_EXPR_BINARY && e->binary.lhs->kind == SC_EXPR_IDENT) {
        lir_store_drop_flag(lc, e->binary.lhs->ident, true);
    }
    lc->span = saved;
    sc_recursion_leave(lc->diag);
    return result;
}

/* Exact small integer casts provide binary32 constants without a runtime
 * conversion, regardless of the active rounding mode. */
bool lir_f32_select_literal(const ScExpr *e, int32_t *value) {
    if (e->kind != SC_EXPR_CAST || !lir_is_f32(e->ty)) return false;
    const ScExpr *operand = e->cast.expr;
    bool negative = operand->kind == SC_EXPR_UNARY && operand->unary.op == SC_TOK_MINUS;
    if (negative) operand = operand->unary.operand;
    if (operand->kind != SC_EXPR_INT || operand->int_lit.val > (UINT64_C(1) << 24) ||
        (negative && operand->int_lit.is_unsigned)) return false;
    *value = negative ? -(int32_t)operand->int_lit.val : (int32_t)operand->int_lit.val;
    return true;
}

bool lir_same_select_operand(const ScExpr *a, const ScExpr *b) {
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
    ScCType a = lir_cty(lc, left), b = lir_cty(lc, right);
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
        if (sc_ctype_is_int(a) && sc_ctype_is_int(b)) {
            ScCType common = lir_cty_common(a, b);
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
    if (a.kind == SC_C_FLOAT && a.bits == 32) {
        return lir_op2(lc, LIR_FABS_IF_NEG, lir_lower_expr(lc, left), SC_VREG_NONE);
    }
    if (!sc_ctype_is_int(a) || !sc_ctype_is_int(b) || lc->prog->trap_overflow) return SC_VREG_NONE;
    ScCType result = sc_ctype_promote(a);
    if (lir_cty_common(a, b).is_u || result.is_u) return SC_VREG_NONE;
    uint32_t out = lir_op2(lc, LIR_ABS_I64, lir_lower_expr(lc, left), SC_VREG_NONE);
    return lir_canon_bits(lc, out, result.bits, false);
}

/* The element size a pointer of type ty steps by (C23 6.5.6), or 0 when ty is
 * not a pointer. A void or zero-sized pointee steps by bytes. */
static uint64_t lir_ptr_step(ScLirLower *lc, const ScType *ty) {
    if (ty == nullptr || ty->kind != SC_TY_PTR) return 0;
    uint64_t size = ty->ptr.inner != nullptr ? sc_layout_of(lc->target, ty->ptr.inner).size : 1;
    return size != 0 ? size : 1;
}

/* Pointer arithmetic in elements: p + n and p - n move by n elements (n + p
 * as well), and p - q counts the elements between them. */
static uint32_t lir_ptr_arith(ScLirLower *lc, ScTokKind op, uint32_t a, const ScType *at, uint32_t b,
                              const ScType *bt) {
    uint64_t a_step = lir_ptr_step(lc, at), b_step = lir_ptr_step(lc, bt);
    if (a_step != 0 && b_step != 0) {
        uint32_t bytes = lir_op2(lc, LIR_SUB, a, b);
        return a_step == 1 ? bytes : lir_op2(lc, LIR_SDIV, bytes, lir_k(lc, (int64_t)a_step));
    }
    if (a_step != 0) return lir_op2(lc, op == SC_TOK_MINUS ? LIR_SUB : LIR_ADD, a, lir_scale_index(lc, b, a_step));
    return lir_op2(lc, LIR_ADD, lir_scale_index(lc, a, b_step), b);
}

/*
 * An lvalue that an assignment reads and writes once: a scalar at an address,
 * or a bitfield through its record's address. Compound assignment and ++/--
 * both go through it, so they cannot disagree about how a place is updated.
 */
typedef struct LirPlace {
    uint32_t addr;
    const ScStructField *bf; /* nullptr for a scalar */
    const ScType *ty;
} LirPlace;

static LirPlace lir_place(ScLirLower *lc, const ScExpr *e) {
    const ScStructField *bf = sc_expr_bitfield(e);
    return (LirPlace){ bf != nullptr ? lir_bf_base(lc, e) : lir_lower_lvalue_addr(lc, e), bf, e->ty };
}

static uint32_t lir_place_load(ScLirLower *lc, LirPlace p) {
    if (p.bf != nullptr) return lir_bf_read(lc, p.addr, p.bf);
    uint32_t r = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = r, .a = p.addr, .size_bytes = lir_scalar_size(lc->target, (ScType *)p.ty),
                              .is_unsigned = lir_is_unsigned(lc->target, p.ty), .is_f32 = lir_is_f32(p.ty) });
    return r;
}

/*
 * `x op= y` with x already read as cur: computes cur op rhs as the plan says,
 * converts the result to x's type, stores it and returns it (the expression's
 * value). op is the compound operator, ++ or --. place_t and rhs_t are the C
 * types of x and y; other_is_u picks unsigned forms when they are not both
 * integers (pointers).
 */
static uint32_t lir_place_update(ScLirLower *lc, LirPlace p, ScTokKind op, uint32_t cur, ScCType place_t, uint32_t rhs,
                                 ScCType rhs_t, bool other_is_u) {
    /* M5c: `x op= y` is `x = (T)(x op y)` with x op y evaluated in C's common
     * type of x and y (shifts: promoted x). Before v5.2.0 y was first narrowed
     * to T, which broke / % and >>, and the stored value was not narrowed. */
    static constexpr ScCType c_double = { SC_C_FLOAT, 64, false, false };
    bool is_f = place_t.kind == SC_C_FLOAT || rhs_t.kind == SC_C_FLOAT;
    ScTokKind base = sc_arith_base_op(op);
    uint64_t step = lir_ptr_step(lc, p.ty);
    if (step != 0 && (base == SC_TOK_PLUS || base == SC_TOK_MINUS)) {
        /* p += n, p++: n elements (C23 6.5.6) */
        rhs = lir_scale_index(lc, rhs, step);
    }
    bool is_shift = base == SC_TOK_LSHIFT || base == SC_TOK_RSHIFT;
    ScArithPlan plan = sc_arith_plan(op, place_t, rhs_t, lc->prog->trap_overflow);
    ScCType cty = sc_ctype_is_int(plan.type) ? plan.type : place_t;
    if (is_f) {
        cur = lir_convert(lc, cur, place_t, c_double);
        rhs = lir_convert(lc, rhs, rhs_t, c_double);
        cty = c_double;
    } else if (sc_ctype_is_int(plan.type) && !is_shift) {
        cur = lir_to_common(lc, cur, place_t, cty);
        rhs = lir_to_common(lc, rhs, rhs_t, cty);
    }
    /* Converting to a narrower x wraps the result again at x's width, which
     * subsumes wrapping at the operation's. Otherwise the result wraps here:
     * lir_convert skips a conversion to the same type. */
    if (sc_ctype_is_int(place_t) && place_t.bits < cty.bits) plan.wraps = false;
    uint32_t res = lir_arith(lc, plan, base, cur, rhs, is_f, other_is_u);
    res = lir_convert(lc, res, cty, place_t);
    if (p.bf != nullptr) return lir_bf_write(lc, p.addr, p.bf, res);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = p.addr, .b = res, .size_bytes = lir_scalar_size(lc->target, (ScType *)p.ty),
                              .is_f32 = lir_is_f32(p.ty) });
    return res;
}

static uint32_t lir_lower_arena_alloc(ScLirLower *lc, const ScExpr *e) {
    const ScLirArenaRegion *reg = lc->arena_region;
    while (reg != nullptr && reg->stmt != e->arena_alloc.region) {
        reg = reg->prev;
    }
    if (reg == nullptr) {
        sc_diag_error(lc->diag, "SC0807", e->span, "native arena allocation has no active region");
        lc->unsupported = true;
        return lir_k(lc, 0);
    }
    ScLayout layout = sc_layout_of(lc->target, e->ty->ptr.inner);
    ScNativeArenaPlan plan;
    /* The invariant of the chunk list is an eight-byte-aligned cursor.
     * Current checked object types require at most that alignment. */
    if (!sc_native_plan_arena(layout.size, layout.align, lc->target->page_size, &plan)) {
        sc_diag_error(lc->diag, "SC0807", e->span, "unsupported native arena size or alignment");
        lc->unsupported = true;
        return lir_k(lc, 0);
    }

    /* M5d: arenas grow by chained chunks, like Backend A's runtime
     * (stdlib/arena.h). Before v5.3.0 a native arena was one fixed
     * 64 KiB mapping and trapped when full, where Backend A grew. */
    uint32_t off0 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = off0, .a = reg->off_slot, .size_bytes = 8 });
    uint32_t cap0 = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cap0, .a = reg->cap_slot, .size_bytes = 8 });
    uint32_t sz_v = lir_k(lc, (int64_t)plan.object_bytes);
    uint32_t past_end = lir_op2(lc, LIR_UCMP_GT, off0, cap0);
    uint32_t remaining = lir_op2(lc, LIR_SUB, cap0, off0);
    uint32_t too_small = lir_op2(lc, LIR_UCMP_GT, sz_v, remaining);
    uint32_t full = lir_op2(lc, LIR_OR, past_end, too_small);
    uint32_t grow_bb = lir_add_bb(lc->fn);
    uint32_t ok_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, full, grow_bb, ok_bb);

    lc->cur_bb = grow_bb;
    uint32_t ncap_v = lir_k(lc, (int64_t)plan.mapping_bytes);
    uint32_t nbase = lir_arena_map(lc, ncap_v);
    uint32_t old_base = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = old_base, .a = reg->base_slot, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = nbase, .b = old_base, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_op2(lc, LIR_ADD, nbase, lir_k(lc, 8)), .b = ncap_v, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = reg->base_slot, .b = nbase, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = reg->cap_slot, .b = ncap_v, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = reg->off_slot, .b = lir_k(lc, SC_NATIVE_ARENA_HEADER), .size_bytes = 8 });
    lir_jmp(lc, ok_bb);

    lc->cur_bb = ok_bb;
    uint32_t cur_off = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = cur_off, .a = reg->off_slot, .size_bytes = 8 });
    uint32_t base = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = base, .a = reg->base_slot, .size_bytes = 8 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = reg->off_slot, .b = lir_op2(lc, LIR_ADD, cur_off, sz_v), .size_bytes = 8 });
    return lir_op2(lc, LIR_ADD, base, cur_off);
}

/* Keep a temporary pointer or slice until its full expression drops it.
 * lir_lower_lvalue_addr keeps a record. */
static void lir_capture_owner(ScLirLower *lc, const ScTemporaryDrop *capture, uint32_t ptr, uint32_t len) {
    if (capture == nullptr || capture->drop_destructors == nullptr) return;
    uint32_t storage = lir_lookup_var(lc, capture->storage)->slot_vreg;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = storage, .b = ptr, .size_bytes = 8 });
    if (len != SC_VREG_NONE) {
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_ptr_add(lc, storage, 8), .b = len, .size_bytes = 8 });
    }
    uint32_t live = lir_lookup_var(lc, capture->live)->slot_vreg;
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = live, .b = lir_k(lc, 1), .size_bytes = 1 });
}

static uint32_t lir_lower_expr_impl(ScLirLower *lc, const ScExpr *e) {
    const ScTemporaryDrop *capture = e->capture_temporary;
    if (capture == nullptr) return lir_lower_expr_kind(lc, e);
    if (e->ty->kind != SC_TY_PTR) return lir_lower_lvalue_addr(lc, e);
    uint32_t value = lir_lower_expr_kind(lc, e);
    lir_capture_owner(lc, capture, value, SC_VREG_NONE);
    return value;
}

static uint32_t lir_lower_expr_kind(ScLirLower *lc, const ScExpr *e) {
    /* M5d: C 6.3.2.1p3 array-to-pointer decay. An array lvalue in rvalue
     * position is its address; loading from it read the first 8 elements as a
     * pointer (sc_memcmp(a, b, n) on arrays crashed natively). */
    if (e->ty != nullptr && e->ty->kind == SC_TY_ARRAY &&
        (e->kind == SC_EXPR_IDENT || e->kind == SC_EXPR_MEMBER || e->kind == SC_EXPR_INDEX ||
         e->kind == SC_EXPR_INIT_LIST || (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_STAR))) {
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
            /* Not strlen: a literal can hold NULs, and its extent covers all of it. */
            uint32_t off = lir_add_rodata(lc->prog, sc_intern_str(lc->intern, e->str_sym),
                                          sc_intern_len(lc->intern, e->str_sym));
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
                const ScLirGlobalConst *constant = lir_lookup_global_const(lc, e->ident);
                if (constant == nullptr && !lc->unsupported) {
                    lc->unsupported = true;
                    sc_diag_error(lc->diag, "SC0802", e->span,
                                  "native backend cannot find the value of this name; compile with --backend=filcc");
                }
                uint32_t r = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = constant != nullptr ? constant->val : 0 });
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
                /* x++ is x += 1, the 1 an int (C23 6.5.3.1): one path for every
                 * type, so a float adds 1.0 and a bitfield traps like an int. */
                LirPlace place = lir_place(lc, e->unary.operand);
                uint32_t old_v = lir_place_load(lc, place);
                uint32_t one = lir_k(lc, 1);
                /* 1 fits every integer type, so it is given in the operation's type
                 * (the plan is unchanged) and needs no conversion. */
                ScCType place_t = lir_cty(lc, e->unary.operand);
                ScCType one_t = sc_arith_plan_incdec(e->unary.op, place_t, false).type;
                if (!sc_ctype_is_int(one_t)) one_t = (ScCType){ SC_C_INT, 32, false, false };
                uint32_t nw = lir_place_update(lc, place, e->unary.op, old_v, place_t, one, one_t,
                                               lir_is_unsigned(lc->target, e->unary.operand->ty));
                return e->unary.is_postfix ? old_v : nw;
            }
            uint32_t v = lir_lower_expr(lc, e->unary.operand);
            uint32_t r = lir_new_vreg(lc->fn);
            ScCType oc = lir_cty(lc, e->unary.operand);
            bool o_int = sc_ctype_is_int(oc);
            ScCType op_c = sc_ctype_promote(oc);
            uint32_t o_bits = o_int ? op_c.bits : 64;
            bool o_u = o_int && op_c.is_u;
            if (e->unary.op == SC_TOK_MINUS) {
                if (sc_arith_plan_negate(oc, lc->prog->trap_overflow).trap_overflow) {
                    /* M5c: -x traps on overflow under --trap-overflow, as with -ftrapv */
                    lir_emit(lc, (ScLirInst){ .op = LIR_SUB, .dst = r, .a = lir_k(lc, 0), .b = v, .trap_ovf = true });
                    lir_trap_ovf_narrow(lc, r, o_bits);
                    return lir_canon_bits(lc, r, o_bits, o_u);
                }
                lir_emit(lc, (ScLirInst){
                    .op = oc.kind == SC_C_FLOAT ? LIR_FNEG : LIR_NEG,
                    .dst = r, .a = v,
                });
                /* M5c: -INT_MIN wraps at 32 bits; -(unsigned)x is reduced mod 2^32 */
                return o_int ? lir_canon_bits(lc, r, o_bits, o_u) : r;
            }
            if (e->unary.op == SC_TOK_BANG) {
                if (oc.kind == SC_C_FLOAT) {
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
                if (e->binary.lhs->ty != nullptr &&
                    (e->binary.lhs->ty->kind == SC_TY_STRUCT || e->binary.lhs->ty->kind == SC_TY_SLICE)) {
                    return lir_assign_aggregate(lc, e);
                }
                /* Evaluate a target with side effects once, including its bounds check, before the RHS. */
                const ScStructField *bf = sc_expr_bitfield(e->binary.lhs);
                bool early = sc_assign_target_first(e);
                uint32_t address = SC_VREG_NONE;
                if (early) address = bf != nullptr ? lir_bf_base(lc, e->binary.lhs) : lir_lower_lvalue_addr(lc, e->binary.lhs);
                bool raw_f32 = lir_is_f32(e->binary.lhs->ty) &&
                               (lir_f32_binary_op(lc, e->binary.rhs) != LIR_NOP ||
                                (e->binary.rhs->kind == SC_EXPR_BIT_CAST && lir_is_f32(e->binary.rhs->ty)));
                uint32_t val = raw_f32 ? lir_lower_f32_operand(lc, e->binary.rhs) : lir_lower_expr(lc, e->binary.rhs);
                if (!raw_f32) val = lir_coerce(lc, val, e->binary.rhs, e->binary.lhs->ty);
                if (bf != nullptr) {
                    return lir_bf_write(lc, early ? address : lir_bf_base(lc, e->binary.lhs), bf, val);
                }
                uint32_t addr = early ? address : lir_lower_lvalue_addr(lc, e->binary.lhs);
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
                /* The place is read after the right operand is evaluated. */
                bool value_first = sc_assign_value_first(e);
                LirPlace place = {};
                if (!value_first) place = lir_place(lc, e->binary.lhs);
                uint32_t rhs = lir_lower_expr(lc, e->binary.rhs);
                if (value_first) place = lir_place(lc, e->binary.lhs);
                uint32_t cur = lir_place_load(lc, place);
                return lir_place_update(lc, place, e->binary.op, cur, lir_cty(lc, e->binary.lhs), rhs,
                                        lir_cty(lc, e->binary.rhs),
                                        lir_is_unsigned(lc->target, e->binary.lhs->ty) ||
                                            lir_is_unsigned(lc->target, e->binary.rhs->ty));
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
            ScCType at = lir_cty(lc, e->binary.lhs);
            ScCType bt = lir_cty(lc, e->binary.rhs);
            ScLirOp fop = lir_fp_binary_op(e->binary.op);
            ScCType floating = sc_ctype_common_float(at, bt);
            bool narrow = floating.kind == SC_C_FLOAT && floating.bits == 32;
            if (fop != LIR_NOP && narrow) {
                return lir_f32_to_f64(lc, lir_lower_f32_operand(lc, e));
            }
            uint32_t a = lir_lower_expr(lc, e->binary.lhs);
            uint32_t b = lir_lower_expr(lc, e->binary.rhs);
            if (lc->diag->recursion_limit_exceeded) return SC_VREG_NONE;
            bool is_f = at.kind == SC_C_FLOAT || bt.kind == SC_C_FLOAT;
            if (is_f) {
                ScCType fty = { SC_C_FLOAT, 64, false, false };
                a = narrow && sc_ctype_is_int(at) ? lir_f32_to_f64(lc, lir_integer_f32(lc, a, at))
                                                 : lir_convert(lc, a, at, fty);
                b = narrow && sc_ctype_is_int(bt) ? lir_f32_to_f64(lc, lir_integer_f32(lc, b, bt))
                                                 : lir_convert(lc, b, bt, fty);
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
            if ((e->binary.op == SC_TOK_PLUS || e->binary.op == SC_TOK_MINUS) &&
                (lir_ptr_step(lc, e->binary.lhs->ty) != 0 || lir_ptr_step(lc, e->binary.rhs->ty) != 0)) {
                return lir_ptr_arith(lc, e->binary.op, a, e->binary.lhs->ty, b, e->binary.rhs->ty);
            }
            ScArithPlan plan = sc_arith_plan(e->binary.op, at, bt, lc->prog->trap_overflow);
            bool is_shift = (e->binary.op == SC_TOK_LSHIFT || e->binary.op == SC_TOK_RSHIFT);
            if (sc_ctype_is_int(plan.type) && !is_shift) {
                a = lir_to_common(lc, a, at, plan.type);
                b = lir_to_common(lc, b, bt, plan.type);
            }
            return lir_arith(lc, plan, e->binary.op, a, b, false, at.is_u || bt.is_u /* pointers compare unsigned */);
        }
        case SC_EXPR_INDEX:
        case SC_EXPR_MEMBER: {
            const ScStructField *bf = sc_expr_bitfield(e);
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

            ScCType result = lir_cty(lc, e);
            bool narrow = result.kind == SC_C_FLOAT && result.bits == 32;
            lc->cur_bb = t_bb;
            uint32_t tv = lir_lower_expr(lc, e->ternary.then_expr);
            ScCType tt = lir_cty(lc, e->ternary.then_expr);
            tv = narrow && sc_ctype_is_int(tt) ? lir_f32_to_f64(lc, lir_integer_f32(lc, tv, tt))
                                              : lir_convert(lc, tv, tt, result);
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = res_slot, .b = tv, .size_bytes = 8 });
            lir_jmp(lc, j_bb);

            lc->cur_bb = e_bb;
            uint32_t ev = lir_lower_expr(lc, e->ternary.else_expr);
            ScCType et = lir_cty(lc, e->ternary.else_expr);
            ev = narrow && sc_ctype_is_int(et) ? lir_f32_to_f64(lc, lir_integer_f32(lc, ev, et))
                                              : lir_convert(lc, ev, et, result);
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
        case SC_EXPR_BIT_CAST: {
            const ScExpr *source = e->cast.expr;
            if (lir_is_f32(e->ty)) {
                if (lir_is_f32(source->ty)) return lir_lower_expr(lc, source);
                return lir_f32_to_f64(lc, lir_lower_f32_operand(lc, e));
            }
            uint32_t bits = lir_is_f32(source->ty) ? lir_lower_f32_operand(lc, source) : lir_lower_expr(lc, source);
            ScCType dst = lir_cty(lc, e);
            return sc_ctype_is_int(dst) ? lir_canon_bits(lc, bits, dst.bits, dst.is_u) : bits;
        }
        case SC_EXPR_TYPE_QUERY: {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = (int64_t)e->type_query.value });
            return r;
        }
        case SC_EXPR_SIZEOF_EXPR: {
            if (sc_expr_is_open_end(e)) return SC_VREG_NONE; /* The sub-slice supplies its base's length. */
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = (int64_t)e->sizeof_expr.value });
            return r;
        }
        case SC_EXPR_GENERIC: /* type checking must select and erase it */
            abort();
        case SC_EXPR_DROP_FREE: {
            /* Native code has no free (ADR 0001, decision 7): the drop glue's
             * heap release is a no-op here. */
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
            return r;
        }
        case SC_EXPR_ARENA_ALLOC:
            return lir_lower_arena_alloc(lc, e);
        default: {
            uint32_t r = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
            return r;
        }
    }
}

static void lir_lower_slice_pair_impl(ScLirLower *lc, const ScExpr *ae, uint32_t *out_ptr, uint32_t *out_len);

void lir_lower_slice_pair(ScLirLower *lc, const ScExpr *ae, uint32_t *out_ptr, uint32_t *out_len) {
    if (ae == nullptr || !sc_recursion_enter(lc->diag, ae->span)) {
        *out_ptr = SC_VREG_NONE;
        *out_len = SC_VREG_NONE;
        return;
    }
    ScSpan saved = lc->span;
    if (ae->span.file_id != SC_FILE_NONE) lc->span = ae->span;
    lir_lower_slice_pair_impl(lc, ae, out_ptr, out_len);
    lir_capture_owner(lc, ae->capture_temporary, *out_ptr, *out_len);
    lc->span = saved;
    sc_recursion_leave(lc->diag);
}

static void lir_lower_slice_pair_impl(ScLirLower *lc, const ScExpr *ae, uint32_t *out_ptr, uint32_t *out_len) {
    if (ae->kind == SC_EXPR_STR) {
        /* The NUL lir_add_rodata appends keeps an empty slice's pointer valid. */
        size_t len = sc_intern_len(lc->intern, ae->str_sym);
        *out_ptr = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_STR_ADDR, .dst = *out_ptr,
                                  .imm = lir_add_rodata(lc->prog, sc_intern_str(lc->intern, ae->str_sym), len) });
        *out_len = lir_k(lc, (int64_t)len);
        return;
    }
    if (lir_is_argument_bytes(ae)) {
        /* The same checked argv load, read as the pointer it is, then measured. */
        ScExpr argument = *ae;
        argument.ty = ae->index.base->ty->ptr.inner;
        *out_ptr = lir_lower_expr(lc, &argument);
        *out_len = lir_emit_strlen(lc, *out_ptr);
        return;
    }
    if (ae->kind == SC_EXPR_SUBSLICE) {
        bool capture = sc_subslice_capture_first(ae);
        uint32_t lo = SC_VREG_NONE, hi = SC_VREG_NONE;
        if (!capture) {
            lo = lir_lower_expr(lc, ae->subslice.lo);
            hi = lir_lower_expr(lc, ae->subslice.hi);
        }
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
        if (capture) {
            lo = lir_lower_expr(lc, ae->subslice.lo);
            hi = lir_lower_expr(lc, ae->subslice.hi);
        }
        if (sc_expr_is_open_end(ae->subslice.hi)) hi = base_len;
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

static bool lir_is_aggregate_ty(const ScType *ty) {
    return ty != nullptr && (ty->kind == SC_TY_STRUCT || ty->kind == SC_TY_SLICE);
}

static uint32_t lir_alloca_aligned(ScLirLower *lc, uint64_t bytes, uint32_t align) {
    uint32_t slot = lir_new_vreg(lc->fn);
    /* Checked object sizes are at most INT32_MAX. Retain ABI word padding. */
    uint64_t padded = bytes == 0 ? 8 : (bytes + 7) & ~UINT64_C(7);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = slot, .imm = (int64_t)padded, .stack_align = align });
    return slot;
}

static uint32_t lir_alloca(ScLirLower *lc, uint64_t bytes) {
    return lir_alloca_aligned(lc, bytes, 8);
}

static bool lir_type_has_volatile(const ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->is_volatile) return true;
    if (ty->kind == SC_TY_ARRAY) return lir_type_has_volatile(ty->array.elem);
    if (ty->kind == SC_TY_STRUCT && ty->record != nullptr) {
        for (size_t i = 0; i < ty->record->field_count; ++i) {
            if (lir_type_has_volatile(ty->record->fields[i].type)) return true;
        }
    }
    return false;
}

static uint32_t lir_typed_alloca(ScLirLower *lc, const ScType *ty, uint64_t bytes, uint8_t width) {
    uint32_t slot = lir_new_vreg(lc->fn);
    bool is_vol = lir_type_has_volatile(ty);
    lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = slot, .imm = (int64_t)bytes,
                              .stack_align = sc_layout_of(lc->target, (ScType *)ty).align,
                              .size_bytes = width,
                              .narrow_slot = width < 8 && !is_vol && sc_type_is_integer(ty),
                              .is_volatile = is_vol,
                              .is_unsigned = lir_is_unsigned(lc->target, ty),
                              .slice_descriptor = ty->kind == SC_TY_SLICE });
    return slot;
}

uint32_t lir_addr_off(ScLirLower *lc, uint32_t base, uint64_t off) {
    if (off == 0) return base;
    uint32_t ov = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = ov, .imm = (int64_t)off });
    uint32_t p = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_ADD, .dst = p, .a = base, .b = ov });
    return p;
}

/* Materialize an aggregate (struct or slice) value into a fresh temp padded to
 * a multiple of 8 bytes, so ABI moves can always transfer whole 8-byte words. */
static uint32_t lir_aggregate_temp(ScLirLower *lc, const ScExpr *ae, const ScType *ty, uint32_t min_align) {
    ScLayout layout = sc_layout_of(lc->target, (ScType *)ty);
    uint32_t align = layout.align < min_align ? min_align : layout.align;
    uint32_t tmp = lir_alloca_aligned(lc, layout.size, align);
    if (ty->kind == SC_TY_SLICE) {
        uint32_t p = SC_VREG_NONE, l = SC_VREG_NONE;
        lir_lower_slice_pair(lc, ae, &p, &l);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = tmp, .b = p, .size_bytes = 8 });
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(lc, tmp, 8), .b = l, .size_bytes = 8 });
    } else {
        uint32_t src = lir_lower_lvalue_addr(lc, ae);
        if (src != SC_VREG_NONE) lir_emit_copy_bytes(lc, tmp, src, layout.size);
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

/* Every built-in (sema/builtins.c) is an intrinsic native lowering expands itself. */
static bool lir_is_intrinsic_name(const char *cs) { return sc_builtin_find(cs) != nullptr; }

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
    if (!sc_abi_compute_sig(lc->arena, lc->target, rty, ptys, n, &sig)) {
        sc_diag_error(lc->diag, "SC0807", e->span, "native call arguments exceed the signed stack offset range");
        lc->unsupported = true;
        return lir_k(lc, 0);
    }

    /* Q6: strict left-to-right evaluation: the called pointer, then the arguments. */
    uint32_t fn_ptr = indirect ? lir_lower_expr(lc, e->call.callee) : SC_VREG_NONE;
    uint32_t *vals = sc_arena_alloc_array(lc->arena, uint32_t, n > 0 ? n : 1);
    for (size_t i = 0; i < n; ++i) {
        const ScExpr *ae = e->call.args[i];
        if (sig.args[i].cls.is_aggregate) {
            bool win_copy = lc->target->call_conv == SC_CC_WIN64 && sig.args[i].cls.pass == SC_PASS_INDIRECT;
            vals[i] = lir_aggregate_temp(lc, ae, ptys[i], win_copy ? 16 : 8);
        } else {
            uint32_t v = lir_lower_expr(lc, ae);
            v = lir_coerce(lc, v, ae, ptys[i]);
            if (sig.args[i].cls.is_f32) v = lir_f64_to_f32(lc, v);
            vals[i] = v;
        }
    }

    bool agg_ret = sig.ret.is_aggregate && sig.ret.pass != SC_PASS_VOID;
    uint32_t ret_buf = SC_VREG_NONE;
    if (agg_ret || sig.has_sret) {
        uint32_t align = sig.has_sret && lc->target->call_conv == SC_CC_WIN64 ? 16 : sig.ret.align;
        ret_buf = lir_alloca_aligned(lc, sig.ret.size, align);
    }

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
    ScCType rt = sc_ctype_of_type(lc->target, e->ty);
    if (rt.kind == SC_C_INT || rt.kind == SC_C_BOOL) {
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
        if (!indirect && cn != SC_SYM_NONE && e->call.is_builtin_call) {
            const char *name = sc_intern_str(lc->intern, cn);
            if (strcmp(name, "sc_cell_get") == 0 && e->call.arg_count == 1) {
                uint32_t ptr = lir_lower_expr(lc, e->call.args[0]);
                uint64_t sz = sc_layout_of(lc->target, e->ty).size;
                uint32_t slot = lir_alloca(lc, sz > 0 ? sz : 8);
                lir_emit_copy_bytes(lc, slot, ptr, sz);
                return slot;
            }
            if (strcmp(name, "sc_cell_set") == 0 && e->call.arg_count == 2) {
                /* The value may read the cell, so it is complete before the cell changes. */
                const ScType *vty = e->call.args[1]->ty;
                uint32_t ptr = lir_lower_expr(lc, e->call.args[0]);
                uint64_t sz = sc_layout_of(lc->target, (ScType *)vty).size;
                uint32_t val_slot = lir_alloca(lc, sz > 0 ? sz : 8);
                lir_store_value(lc, val_slot, vty, e->call.args[1]);
                lir_emit_copy_bytes(lc, ptr, val_slot, sz);
                return SC_VREG_NONE;
            }
            if (strcmp(name, "sc_cell_replace") == 0 && e->call.arg_count == 2) {
                uint32_t ptr = lir_lower_expr(lc, e->call.args[0]);
                uint64_t sz = sc_layout_of(lc->target, e->ty).size;
                uint32_t val_slot = lir_alloca(lc, sz > 0 ? sz : 8);
                lir_store_value(lc, val_slot, e->ty, e->call.args[1]);
                uint32_t old_slot = lir_alloca(lc, sz > 0 ? sz : 8);
                lir_emit_copy_bytes(lc, old_slot, ptr, sz);
                lir_emit_copy_bytes(lc, ptr, val_slot, sz);
                return old_slot;
            }
            if (strcmp(name, "sc_lock_acquire") == 0 || strcmp(name, "sc_lock_unlock") == 0 ||
                strcmp(name, "sc_lock_release") == 0 || strcmp(name, "sc_mutex_lock") == 0 ||
                strcmp(name, "sc_mutex_unlock") == 0 || strcmp(name, "sc_thread_spawn") == 0 ||
                strcmp(name, "sc_thread_join") == 0 || strcmp(name, "sc_thread_drop_handle") == 0 ||
                strcmp(name, "sc_thread_scope") == 0 || strcmp(name, "sc_thread_scope_spawn") == 0 ||
                strcmp(name, "sc_thread_scope_drop") == 0) {
                sc_diag_error(lc->diag, "SC0802", e->span,
                              "native backend does not support runtime sync/thread builtins yet; compile with Backend A (C23/Fil-C)");
                lc->unsupported = true;
                return SC_VREG_NONE;
            }
        }
        if (e->call.callee->ty != nullptr && e->call.callee->ty->kind == SC_TY_FUNC &&
            e->call.callee->ty->func.is_filc_extern) {
            sc_diag_error(lc->diag, "SC0802", e->span,
                          "native backend does not support [[sc::filc_extern]] calls; compile with --backend=filcc");
            lc->unsupported = true;
            return SC_VREG_NONE;
        }
        if (indirect || cn == SC_SYM_NONE || !e->call.is_builtin_call ||
            !lir_is_intrinsic_name(sc_intern_str(lc->intern, cn))) {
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
    ScByteCallPlan plan = sc_byte_call_plan(e);
    bool guarded = plan.step_count != 0;
    uint32_t remaining[SC_BUILTIN_MAX_PARAMS] = {};
    uint32_t count = SC_VREG_NONE;
    size_t ai = 0;
    size_t step_count = guarded ? plan.step_count : e->call.arg_count;
    for (size_t s = 0; s < step_count; ++s) {
        ScByteCallStep step = guarded ? plan.steps[s] : (ScByteCallStep){ .arg = s };
        size_t i = step.arg;
        if (step.check_extent) {
            lir_trap_unless(lc, lir_op2(lc, LIR_UCMP_LE, count, remaining[i]));
            continue;
        }
        const ScExpr *ae = e->call.args[i];
        const ScExpr *byte_index = step.byte_index;
        if (byte_index != nullptr) {
            /* Keep the pointer and length from the same evaluated slice. */
            uint32_t ptr, len;
            lir_lower_slice_pair(lc, byte_index->index.base, &ptr, &len);
            uint32_t index = lir_lower_expr(lc, byte_index->index.index);
            lir_emit_index_check(lc, index, len);
            remaining[i] = lir_op2(lc, LIR_SUB, len, index);
            args[ai++] = lir_op2(lc, LIR_ADD, ptr, index);
        } else if (ae->ty != nullptr && ae->ty->kind == SC_TY_SLICE) {
            uint32_t ptr_v = SC_VREG_NONE, len_v = SC_VREG_NONE;
            lir_lower_slice_pair(lc, ae, &ptr_v, &len_v);
            args[ai++] = ptr_v;
            args[ai++] = len_v;
        } else {
            uint32_t value = lir_lower_expr(lc, ae);
            if (guarded) value = lir_coerce(lc, value, ae, e->call.callee->ty->func.params[i]);
            if (guarded && i == plan.length_arg) count = value;
            args[ai++] = value;
        }
    }
    (void)ai;
    uint32_t r = lir_new_vreg(lc->fn);
    ScSymId cname = e->call.callee->kind == SC_EXPR_IDENT ? e->call.callee->ident : SC_SYM_NONE;
    const ScBuiltin *bi = cname != SC_SYM_NONE ? sc_builtin_find(sc_intern_str(lc->intern, cname)) : nullptr;
    if (bi != nullptr && e->call.arg_count == bi->sig.param_count) return lir_lower_builtin(lc, bi, e, args, r);
    /* An intrinsic name with an arity the type checker should have rejected. */
    lir_emit(lc, (ScLirInst){ .op = LIR_TRAP });
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = r, .imm = 0 });
    return r;
}

void lir_lower_stmt_impl(ScLirLower *lc, const ScStmt *s);

static void lir_debug_child_scope(ScLirLower *lc, ScSpan span) {
    ScLirDebugScope *parent = lc->debug_scope;
    ScLirDebugScope *child = sc_arena_alloc(lc->arena, ScLirDebugScope);
    *child = (ScLirDebugScope){ .span = span, .next = parent->children };
    parent->children = child;
    lc->debug_scope = child;
}

void lir_debug_after_declaration(ScLirLower *lc, const ScStmt *stmt) {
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

void lir_lower_stmt(ScLirLower *lc, const ScStmt *s) {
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
    /* Release each chunk before removing it from the chain. */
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
    lir_trap_unless(lc, lir_op2(lc, LIR_CMP_EQ, rc, lir_k(lc, 0)));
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

static void lir_store_drop_flag(ScLirLower *lc, ScSymId name, bool live) {
    const ScLirVar *v = lir_lookup_var(lc, sc_drop_flag_name(lc->intern, name));
    if (v == nullptr) abort(); /* a marked move or store must have a declaration in scope */
    uint32_t k = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_CONST, .dst = k, .imm = live ? 1 : 0 });
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = v->slot_vreg, .b = k, .size_bytes = v->size_bytes });
}

static void lir_declare_drop_flag(ScLirLower *lc, ScSymId name, ScSpan span, bool live, bool is_static) {
    ScType *ty = lc->sema->ty_bool;
    uint8_t width = lir_scalar_size(lc->target, ty);
    uint32_t slot, offset = 0;
    if (is_static) {
        offset = lir_alloc_data(lc->prog, lc->diag, span, width, width);
        if (offset == UINT32_MAX) {
            lc->unsupported = true;
            return;
        }
        lc->prog->data[offset] = live;
        slot = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_DATA_ADDR, .dst = slot, .imm = offset });
    } else {
        slot = lir_typed_alloca(lc, ty, width, width);
    }
    ScSymId flag = sc_drop_flag_name(lc->intern, name);
    lir_push_var(lc, flag, slot, width);
    lir_debug_var(lc, flag, ty, span, slot, false, is_static, offset, true);
    if (!is_static) lir_store_drop_flag(lc, name, live);
}

/* One exit drop: the destructors the value reaches (native code frees nothing,
 * ADR 0001 decision 7), behind a null check for an owned pointer. */
static void lir_lower_drop(ScLirLower *lc, const ScDropPlan *drop) {
    if (drop->native_call == nullptr) {
        /* An owned slice's elements: their destructors, last first. */
        if (drop->native_body != nullptr) {
            ScLirDebugScope *scope = lc->debug_scope;
            /* A generated drop can carry a declaration span before the
             * current lexical scope, including the known-live exit after
             * a conditional overwrite. That span cannot describe a child
             * scope in DWARF. */
            ScSpan span = drop->native_body->span;
            if (scope != nullptr &&
                (drop->guard != SC_DROP_ALWAYS || span.file_id != scope->span.file_id || span.offset < scope->span.offset ||
                 (uint64_t)span.offset + span.len > (uint64_t)scope->span.offset + scope->span.len)) {
                lc->debug_scope = nullptr;
            }
            lir_lower_stmt(lc, drop->native_body);
            lc->debug_scope = scope;
        }
        return;
    }
    if (drop->native_nonnull == nullptr) {
        (void)lir_lower_expr(lc, drop->native_call);
        return;
    }
    uint32_t call_bb = lir_add_bb(lc->fn);
    uint32_t join_bb = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_lower_expr(lc, drop->native_nonnull), call_bb, join_bb);
    lc->cur_bb = call_bb;
    (void)lir_lower_expr(lc, drop->native_call);
    lir_jmp(lc, join_bb);
    lc->cur_bb = join_bb;
}

static void lir_lower_arena_exit(ScLirLower *lc, const ScExitAction *a) {
    const ScLirArenaRegion *region = lc->arena_region;
    while (region != nullptr && region->stmt != a->stmt) region = region->prev;
    if (region == nullptr) {
        sc_diag_error(lc->diag, "SC0807", a->stmt->span, "native arena exit has no active region");
        lc->unsupported = true;
        return;
    }
    lir_free_arena_chain(lc, region);
    lc->arena_region = region->prev; /* later cleanup runs outside it */
}

/* Lower the exit plan for this edge, testing flags only for conditional drops. */
static void lir_lower_exit(ScLirLower *lc, const ScExitPlan *plan) {
    const ScLirArenaRegion *saved_region = lc->arena_region;
    for (uint32_t i = 0; i < plan->count; ++i) {
        const ScExitAction *a = &plan->actions[i];
        switch (a->kind) {
            case SC_EXIT_DEFER:
                lir_lower_stmt(lc, a->stmt);
                break;
            case SC_EXIT_DROP: {
                ScDropPlan drop = sc_exit_drop_plan(a);
                if (drop.guard == SC_DROP_SKIP) break;
                if (drop.guard == SC_DROP_ALWAYS) {
                    lir_lower_drop(lc, &drop);
                    break;
                }
                /* ADR 0004: owned on some paths only, so the drop flag decides. */
                ScSymId name = drop.guard == SC_DROP_SCOPE_FLAG ? sc_drop_flag_name(lc->intern, drop.flag) : drop.flag;
                const ScLirVar *flag = lir_lookup_var(lc, name);
                if (flag == nullptr) abort(); /* a MAYBE drop must have a declaration in scope */
                uint32_t live = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = live, .a = flag->slot_vreg,
                                          .size_bytes = flag->size_bytes, .is_unsigned = true });
                uint32_t drop_bb = lir_add_bb(lc->fn);
                uint32_t done_bb = lir_add_bb(lc->fn);
                lir_jnz(lc, live, drop_bb, done_bb);
                lc->cur_bb = drop_bb;
                lir_lower_drop(lc, &drop);
                lir_jmp(lc, done_bb);
                lc->cur_bb = done_bb;
                break;
            }
            case SC_EXIT_ARENA:
                lir_lower_arena_exit(lc, a);
                break;
        }
    }
    lc->arena_region = saved_region;
}

static size_t lir_begin_temporary_drops(ScLirLower *lc, const ScTemporaryDrop *plan) {
    size_t saved = lc->var_count;
    for (; plan != nullptr; plan = plan->next) {
        if (plan->drop_destructors == nullptr) continue;
        ScLayout layout = sc_layout_of(lc->target, plan->type);
        lir_push_var(lc, plan->storage, lir_alloca_aligned(lc, layout.size, layout.align), 8);
        uint32_t live = lir_alloca(lc, 1);
        lir_push_var(lc, plan->live, live, 1);
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = live, .b = lir_k(lc, 0), .size_bytes = 1 });
    }
    return saved;
}

static void lir_finish_temporary_drops(ScLirLower *lc, const ScTemporaryDrop *plan, size_t saved) {
    if (plan == nullptr) return;
    ScLirDebugScope *scope = lc->debug_scope;
    /* The generated blocks reuse the call's span. They have no source scope
     * and can run after that span, including after a variable's initializer. */
    lc->debug_scope = nullptr;
    for (; plan != nullptr; plan = plan->next) {
        if (plan->drop_destructors != nullptr) lir_lower_stmt(lc, plan->drop_destructors);
    }
    lc->debug_scope = scope;
    lc->var_count = saved;
}

static uint32_t lir_lower_full_expr(ScLirLower *lc, const ScExpr *e) {
    const ScTemporaryDrop *plan = e->temporary_drops;
    size_t saved = lir_begin_temporary_drops(lc, plan);
    uint32_t value = lir_lower_expr(lc, e);
    lir_finish_temporary_drops(lc, plan, saved);
    return value;
}

static void lir_lower_arena_stmt(ScLirLower *lc, const ScStmt *s) {
    switch (s->kind) {
        case SC_STMT_ARENA: {
            uint32_t cap_v = lir_k(lc, SC_NATIVE_ARENA_MIN);
            uint32_t base = lir_arena_map(lc, cap_v);
            /* Chunk header: [0] next chunk (0: mmap memory is zeroed), [8] size. */
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = lir_op2(lc, LIR_ADD, base, lir_k(lc, 8)), .b = cap_v, .size_bytes = 8 });
            uint32_t base_slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = base_slot, .imm = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = base_slot, .b = base, .size_bytes = 8 });
            uint32_t off_slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = off_slot, .imm = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = off_slot, .b = lir_k(lc, SC_NATIVE_ARENA_HEADER), .size_bytes = 8 });
            uint32_t cap_slot = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_ALLOCA, .dst = cap_slot, .imm = 8 });
            lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = cap_slot, .b = cap_v, .size_bytes = 8 });
            ScLirArenaRegion region = {
                .stmt = s,
                .prev = lc->arena_region,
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
            while (region != nullptr && region->stmt != s->arena_op.region) region = region->prev;
            if (region == nullptr) {
                sc_diag_error(lc->diag, "SC0807", s->span, "native arena operation has no active region");
                lc->unsupported = true;
                break;
            }
            /* Both reset and free drain the chunk chain and zero off/cap so
             * closed regions maintain base == 0 ==> off == 0 && cap == 0. */
            lir_reset_arena(lc, region);
            break;
        }
        default: abort();
    }
}

void lir_lower_stmt_impl(ScLirLower *lc, const ScStmt *s) {
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            bool was_unsafe = lc->in_unsafe;
            lc->in_unsafe |= s->block.is_unsafe;
            lc->scope_depth++;
            lir_loop_lower_statements(lc, s);
            lir_lower_exit(lc, &s->exit);
            while (lc->var_count > 0 && lc->vars[lc->var_count - 1].scope_depth == lc->scope_depth) {
                lc->var_count--;
            }
            lc->scope_depth--;
            lc->in_unsafe = was_unsafe;
            break;
        }
        case SC_STMT_DEFER:
            break; /* runs where an exit plan names it */
        case SC_STMT_ARENA:
        case SC_STMT_ARENA_RESET:
        case SC_STMT_ARENA_FREE:
            lir_lower_arena_stmt(lc, s);
            break;
        case SC_STMT_VAR: {
            if (s->var.resolved_type->is_volatile) sc_lir_mark(lc->fn, SC_LIR_VOLATILE_ACCESS);
            ScLayout lay = sc_layout_of(lc->target, s->var.resolved_type);
            uint64_t sz = lay.size > 0 ? lay.size : 8;
            uint8_t scalar_sz = lir_scalar_size(lc->target, s->var.resolved_type);
            if (s->var.is_static) {
                size_t al = lay.align > 0 ? (size_t)lay.align : 8;
                uint32_t off = lir_alloc_data(lc->prog, lc->diag, s->span, (size_t)sz, al);
                if (off == UINT32_MAX) {
                    lc->unsupported = true;
                    break;
                }
                if (!lir_lower_static_init(lc, off, s->var.resolved_type, s->var.init)) lc->unsupported = true;
                uint32_t slot = lir_new_vreg(lc->fn);
                lir_emit(lc, (ScLirInst){ .op = LIR_DATA_ADDR, .dst = slot, .imm = (int64_t)off });
                lir_push_var(lc, s->var.name, slot, scalar_sz);
                lir_debug_var(lc, s->var.name, s->var.resolved_type, s->span, slot, false, true, off, s->var.init != nullptr);
                lc->vars[lc->var_count - 1].is_f32 = lir_is_f32(s->var.resolved_type);
                lc->vars[lc->var_count - 1].in_data = true;
                lc->vars[lc->var_count - 1].data_off = off;
                if (s->var.drop_flag) lir_declare_drop_flag(lc, s->var.name, s->span, true, true);
                break;
            }
            uint32_t slot = lir_typed_alloca(lc, s->var.resolved_type, sz, scalar_sz);
            lir_push_var(lc, s->var.name, slot, scalar_sz);
            lir_debug_var(lc, s->var.name, s->var.resolved_type, s->span, slot, false, false, 0, s->var.init != nullptr);
            lc->vars[lc->var_count - 1].is_f32 = lir_is_f32(s->var.resolved_type);
            if (s->var.drop_flag) lir_declare_drop_flag(lc, s->var.name, s->span, s->var.init != nullptr, false);
            if (s->var.init != nullptr) {
                const ScTemporaryDrop *plan = s->var.init->temporary_drops;
                size_t saved = lir_begin_temporary_drops(lc, plan);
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
                    bool raw_f32 = lir_is_f32(s->var.resolved_type) && s->var.init->kind == SC_EXPR_BIT_CAST &&
                                   lir_is_f32(s->var.init->ty);
                    uint32_t v = raw_f32 ? lir_lower_f32_operand(lc, s->var.init) : lir_lower_expr(lc, s->var.init);
                    if (!raw_f32) v = lir_coerce(lc, v, s->var.init, s->var.resolved_type);
                    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = v, .size_bytes = scalar_sz,
                                              .is_f32 = !raw_f32 && lir_is_f32(s->var.resolved_type) });
                }
                lir_finish_temporary_drops(lc, plan, saved);
            }
            break;
        }
        case SC_STMT_EXPR: {
            const ScExpr *expr = s->expr.expr;
            const ScTemporaryDrop *plan = expr->temporary_drops;
            size_t saved = lir_begin_temporary_drops(lc, plan);
            const ScStmt *overwrite = sc_overwrite_body(s);
            if (overwrite != nullptr) lir_lower_stmt(lc, overwrite);
            else (void)lir_lower_expr(lc, expr);
            lir_finish_temporary_drops(lc, plan, saved);
            break;
        }
        case SC_STMT_IF: {
            uint32_t c = lir_lower_full_expr(lc, s->if_s.cond);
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
            lc->break_target = (ScLirJumpTarget){ .block = x_bb };
            lc->continue_target = (ScLirJumpTarget){ .block = c_bb };
            lc->cur_bb = b_bb;
            lir_lower_stmt(lc, s->while_s.body);
            lir_jmp(lc, c_bb);

            lc->cur_bb = c_bb;
            uint32_t c = lir_lower_full_expr(lc, s->while_s.cond);
            lir_jnz(lc, c, b_bb, x_bb);

            lc->break_target = outer_break;
            lc->continue_target = outer_continue;
            lc->cur_bb = x_bb;
            break;
        }
        case SC_STMT_WHILE: {
            ScLirLoopPlan plan = {};
            if (lir_loop_lower_whole(lc, s, &plan)) break;
            uint32_t c_bb = lir_add_bb(lc->fn);
            uint32_t b_bb = lir_add_bb(lc->fn);
            uint32_t x_bb = lir_add_bb(lc->fn);
            lir_jmp(lc, c_bb);

            lc->cur_bb = c_bb;
            uint32_t c = lir_lower_full_expr(lc, s->while_s.cond);
            lir_jnz(lc, c, b_bb, x_bb);

            ScLirJumpTarget outer_break = lc->break_target;
            ScLirJumpTarget outer_continue = lc->continue_target;
            lc->break_target = (ScLirJumpTarget){ .block = x_bb };
            lc->continue_target = (ScLirJumpTarget){ .block = c_bb };
            lc->cur_bb = b_bb;
            lir_lower_stmt(lc, s->while_s.body);
            lir_jmp(lc, c_bb);
            lc->break_target = outer_break;
            lc->continue_target = outer_continue;
            lc->cur_bb = x_bb;
            break;
        }
        case SC_STMT_FOR: {
            ScLirLoopPlan plan = {};
            if (lir_loop_lower_whole(lc, s, &plan)) break;
            lc->scope_depth++;
            if (s->for_s.init != nullptr) lir_lower_stmt(lc, s->for_s.init);
            uint32_t c_bb = lir_add_bb(lc->fn);
            uint32_t b_bb = lir_add_bb(lc->fn);
            uint32_t s_bb = lir_add_bb(lc->fn);
            uint32_t x_bb = lir_add_bb(lc->fn);
            lir_loop_lower_fast_path(lc, s, &plan, c_bb);
            lir_jmp(lc, c_bb);

            lc->cur_bb = c_bb;
            if (s->for_s.cond != nullptr) {
                uint32_t c = lir_lower_full_expr(lc, s->for_s.cond);
                lir_jnz(lc, c, b_bb, x_bb);
            } else {
                lir_jmp(lc, b_bb);
            }

            ScLirJumpTarget outer_break = lc->break_target;
            ScLirJumpTarget outer_continue = lc->continue_target;
            lc->break_target = (ScLirJumpTarget){ .block = x_bb };
            lc->continue_target = (ScLirJumpTarget){ .block = s_bb };
            lc->cur_bb = b_bb;
            lir_lower_stmt(lc, s->for_s.body);
            lir_jmp(lc, s_bb);

            lc->cur_bb = s_bb;
            if (s->for_s.step != nullptr) (void)lir_lower_full_expr(lc, s->for_s.step);
            lir_jmp(lc, c_bb);
            lc->break_target = outer_break;
            lc->continue_target = outer_continue;
            lc->cur_bb = x_bb;
            lir_lower_exit(lc, &s->exit);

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
                const ScTemporaryDrop *plan = s->ret.expr->temporary_drops;
                size_t saved = lir_begin_temporary_drops(lc, plan);
                uint32_t tmp = lir_aggregate_temp(lc, s->ret.expr, s->ret.expr->ty, 8);
                lir_finish_temporary_drops(lc, plan, saved);
                lir_lower_exit(lc, &s->exit);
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
                rv = lir_lower_full_expr(lc, s->ret.expr);
                if (lc->ret_ty != nullptr) rv = lir_coerce(lc, rv, s->ret.expr, lc->ret_ty);
                if (lc->sig.ret.pass == SC_PASS_DIRECT && lc->sig.ret.is_f32) rv = lir_f64_to_f32(lc, rv);
            }
            lir_lower_exit(lc, &s->exit);
            lir_ret(lc, rv);
            break;
        }
        case SC_STMT_BREAK:
        case SC_STMT_CONTINUE: {
            ScLirJumpTarget target = s->kind == SC_STMT_BREAK ? lc->break_target : lc->continue_target;
            lir_lower_exit(lc, &s->exit);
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
            lir_lower_exit(lc, &s->exit);
            lir_jmp(lc, lbb);
            lc->cur_bb = lir_add_bb(lc->fn);
            break;
        }
        case SC_STMT_SWITCH: {
            const ScExpr *cond = s->switch_s.cond;
            uint32_t cv = lir_lower_full_expr(lc, cond);
            ScCType type = lir_cty(lc, cond);
            cv = lir_convert(lc, cv, type, sc_ctype_promote(type));
            uint32_t join_bb = lir_add_bb(lc->fn);
            ScLirJumpTarget outer_break = lc->break_target;
            lc->break_target = (ScLirJumpTarget){ .block = join_bb };
            size_t count = s->switch_s.case_count;
            uint32_t *entries = count ? sc_arena_alloc_array(lc->arena, uint32_t, count) : nullptr;
            uint32_t fallback = join_bb;
            for (size_t ci = 0; ci < count; ++ci) {
                entries[ci] = lir_add_bb(lc->fn);
                if (s->switch_s.cases[ci].is_default) fallback = entries[ci];
            }
            for (size_t ci = 0; ci < count; ++ci) {
                const ScSwitchCase *c = &s->switch_s.cases[ci];
                if (c->is_default) continue;
                uint32_t next = lir_add_bb(lc->fn);
                uint32_t eq = lir_op2(lc, LIR_CMP_EQ, cv, lir_k(lc, c->value));
                lir_jnz(lc, eq, entries[ci], next);
                lc->cur_bb = next;
            }
            lir_jmp(lc, fallback);
            for (size_t ci = 0; ci < count; ++ci) {
                const ScSwitchCase *c = &s->switch_s.cases[ci];
                lc->cur_bb = entries[ci];
                for (size_t si = 0; si < c->stmt_count; ++si) {
                    const ScStmt *cs = c->stmts[si];
                    if (lc->fn->blocks[lc->cur_bb].term.kind != LIR_TERM_NONE &&
                        cs->kind != SC_STMT_LABEL && cs->kind != SC_STMT_DEFER &&
                        cs->kind != SC_STMT_STATIC_ASSERT) {
                        lc->cur_bb = lir_add_bb(lc->fn);
                    }
                    lir_lower_stmt(lc, cs);
                }
                lir_jmp(lc, ci + 1 < count ? entries[ci + 1] : join_bb);
            }
            lc->break_target = outer_break;
            lc->cur_bb = join_bb;
            break;
        }
        default:
            break;
    }
}

/* A global lowered to its value instead of to storage. */
static bool lir_is_global_const(const ScTargetInfo *target, const ScDecl *d) {
    return d->global.is_const && d->global.init != nullptr && d->global.init->kind == SC_EXPR_INT &&
           d->global.init->has_static_bits && !lir_is_float(d->global.resolved_type) &&
           sc_ctype_of_type(target, d->global.resolved_type).kind != SC_C_OTHER;
}

bool sc_lir_lower(ScArena *arena,
                  ScInterner *intern,
                  ScDiagEngine *diag,
                  const ScTargetInfo *target,
                  const ScSemaContext *sema,
                  const ScTranslationUnit *tu,
                  ScLirProgram *out_prog) {
    /* The program's functions with bodies, then the drop glue whose
     * destructor calls native code runs (ADR 0001). */
    size_t fn_count = 0;
    for (size_t i = 0; i < tu->decl_count; ++i) {
        if (tu->decls[i]->kind == SC_DECL_FUNC && tu->decls[i]->func.body != nullptr) {
            fn_count++;
        }
    }
    for (size_t g = 0; g < sema->glue_count; ++g) fn_count += sema->glue[g].destructors_only != nullptr;
    const ScDecl **fn_decls = sc_arena_alloc_array(arena, const ScDecl *, fn_count > 0 ? fn_count : 1);
    size_t fn_decl_count = 0;
    for (size_t i = 0; i < tu->decl_count; ++i) {
        if (tu->decls[i]->kind == SC_DECL_FUNC && tu->decls[i]->func.body != nullptr) {
            fn_decls[fn_decl_count++] = tu->decls[i];
        }
    }
    for (size_t g = 0; g < sema->glue_count; ++g) {
        if (sema->glue[g].destructors_only != nullptr) fn_decls[fn_decl_count++] = sema->glue[g].destructors_only;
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
            if (d->global.is_atomic) {
                sc_diag_error(diag, "SC0802", d->span,
                              "native backend does not support _Atomic globals yet; compile with Backend A (C23/Fil-C)");
                return false;
            }
            if (d->global.is_thread_local) {
                sc_diag_error(diag, "SC0802", d->span,
                              "native backend does not support thread_local globals yet; compile with Backend A (C23/Fil-C)");
                return false;
            }
            if (d->global.resolved_type != nullptr && d->global.resolved_type->kind == SC_TY_STRUCT &&
                d->global.resolved_type->record != nullptr && d->global.resolved_type->record->is_runtime_builtin) {
                sc_diag_error(diag, "SC0802", d->span,
                              "native backend does not support ScMutex/ScLockGuard/ScJoinHandle/ScThreadScope globals yet; compile with Backend A (C23/Fil-C)");
                return false;
            }
            if (lir_is_global_const(target, d)) {
                gconst_count++;
            } else if (d->global.resolved_type != nullptr) {
                gvar_count++;
            }
        } else if (d->kind == SC_DECL_FUNC) {
            if (d->func.is_filc_extern) {
                sc_diag_error(diag, "SC0802", d->span,
                              "native backend does not support [[sc::filc_extern]] declarations; compile with --backend=filcc");
                return false;
            }
            if (d->func.resolved_ret_type != nullptr && d->func.resolved_ret_type->kind == SC_TY_STRUCT &&
                d->func.resolved_ret_type->record != nullptr && d->func.resolved_ret_type->record->is_runtime_builtin) {
                sc_diag_error(diag, "SC0802", d->span,
                              "native backend does not support ScMutex/ScLockGuard/ScJoinHandle/ScThreadScope values yet; compile with Backend A (C23/Fil-C)");
                return false;
            }
            for (size_t p = 0; p < d->func.param_count; ++p) {
                const ScType *pt = d->func.params[p].resolved_type;
                if (pt != nullptr && pt->kind == SC_TY_PTR) pt = pt->ptr.inner;
                if (pt != nullptr && pt->kind == SC_TY_STRUCT && pt->record != nullptr &&
                    pt->record->is_runtime_builtin) {
                    sc_diag_error(diag, "SC0802", d->func.params[p].span,
                                  "native backend does not support ScMutex/ScLockGuard/ScJoinHandle/ScThreadScope parameters yet; compile with Backend A (C23/Fil-C)");
                    return false;
                }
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
            if (d->kind == SC_DECL_GLOBAL && lir_is_global_const(target, d)) {
                gconsts[gi++] = (ScLirGlobalConst){
                    .name = sc_decl_emitted_name(d),
                    .val = (int64_t)d->global.init->static_bits,
                    .type = d->global.resolved_type,
                    .data_off = UINT32_MAX,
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
        ScLirLower lc = {
            .arena = arena, .diag = diag, .intern = intern, .target = target, .prog = out_prog,
            .globals = gconsts, .global_count = gconst_count, .gvars = gvars,
        };
        for (size_t i = 0; i < tu->decl_count; ++i) {
            const ScDecl *d = tu->decls[i];
            if (d->kind != SC_DECL_GLOBAL || d->global.resolved_type == nullptr) continue;
            if (lir_is_global_const(target, d)) continue;
            ScType *gty = d->global.resolved_type;
            ScLayout lay = sc_layout_of(target, gty);
            size_t sz = lay.size > 0 ? (size_t)lay.size : 8;
            size_t al = lay.align > 0 ? (size_t)lay.align : 8;
            uint32_t off = lir_alloc_data(out_prog, diag, d->span, sz, al);
            if (off == UINT32_MAX) return false;
            gvars[lc.gvar_count++] = (ScLirGlobalVar){
                .name = sc_decl_emitted_name(d),
                .data_off = off,
                .scalar_size = lir_scalar_size(target, gty),
                .is_f32 = lir_is_f32(gty),
            };
            if (!lir_lower_static_init(&lc, off, gty, d->global.init)) return false;
        }
    }

    size_t fi = 0;
    for (size_t i = 0; i < fn_decl_count; ++i) {
        const ScDecl *d = fn_decls[i];

        ScLirFunc *fn = &out_prog->funcs[fi++];
        fn->name = sc_decl_emitted_name(d);
        fn->debug_name = d->name;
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
        if (!sc_abi_compute_sig(arena, target, d->func.resolved_ret_type, ptys, np, &lc.sig)) {
            sc_diag_error(diag, "SC0807", d->span, "native parameters exceed the signed stack offset range");
            return false;
        }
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
                uint32_t slot = lir_alloca_aligned(&lc, ssz, a->cls.align);
                if (lir_type_has_volatile(pt)) {
                    ScLirBlock *cur_bb = &lc.fn->blocks[lc.cur_bb];
                    if (cur_bb->inst_count > 0 && cur_bb->insts[cur_bb->inst_count - 1].op == LIR_ALLOCA &&
                        cur_bb->insts[cur_bb->inst_count - 1].dst == slot) {
                        cur_bb->insts[cur_bb->inst_count - 1].is_volatile = true;
                    }
                }
                if (a->cls.pass == SC_PASS_INDIRECT) {
                    lir_emit_copy_bytes(&lc, slot, pvals[p][0], ssz);
                } else {
                    for (uint32_t j = 0; j < a->loc_count; ++j) {
                        uint8_t w = a->locs[j].width;
                        lir_emit(&lc, (ScLirInst){ .op = LIR_STORE, .a = lir_addr_off(&lc, slot, a->locs[j].mem_off),
                                                   .b = pvals[p][j], .size_bytes = w });
                    }
                }
                if (pname != SC_SYM_NONE) lir_push_var(&lc, pname, slot, 8);
                lir_debug_var(&lc, pname, pt, d->func.params[p].span, slot, true, false, 0, true);
            } else {
                uint8_t sz = pt->kind == SC_TY_ARRAY ? target->ptr_size : lir_scalar_size(target, pt);
                uint32_t slot = lir_typed_alloca(&lc, pt, 8, sz);
                /* float params arrive as single bits: a raw 4-byte store is the in-memory float */
                lir_emit(&lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = pvals[p][0], .size_bytes = sz });
                if (pname != SC_SYM_NONE) {
                    lir_push_var(&lc, pname, slot, sz);
                    lc.vars[lc.var_count - 1].is_f32 = lir_is_f32(pt);
                }
                lir_debug_var(&lc, pname, pt, d->func.params[p].span, slot, true, false, 0, true);
            }
        }

        for (size_t p = 0; p < d->func.param_count; ++p) {
            if (d->func.params[p].drop_flag) lir_declare_drop_flag(&lc, d->func.params[p].name, d->func.params[p].span, true, false);
        }
        lir_lower_stmt(&lc, d->func.body);
        if (diag->recursion_limit_exceeded || lc.unsupported) {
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
    free(prog->data_pointers);
    prog->funcs = nullptr;
    prog->func_count = 0;
    prog->data_pointers = nullptr;
    prog->data_pointer_count = 0;
    prog->data_pointer_cap = 0;
    prog->rodata = nullptr;
    prog->rodata_len = 0;
    prog->rodata_cap = 0;
    prog->data = nullptr;
    prog->data_len = 0;
    prog->data_cap = 0;
}
