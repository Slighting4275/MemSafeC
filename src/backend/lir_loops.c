/*
 * Loop patterns: native lowering for loop shapes with faster forms than the
 * scalar loop. Vector loops, narrow PCM loops, planar and byte image loops,
 * truncating pack loops, checked byte windows, and lookahead proofs.
 *
 * Statement lowering in lir.c reaches this module only through the
 * loop-pattern interface in lir_lower.h. The patterns build LIR with the
 * lowering helpers declared there and keep their cross-statement context in
 * lc->loops.
 */

#include "backend/lir_lower.h"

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
    sc_lir_mark(lc->fn, SC_LIR_VECTORS);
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

/* Loop versioning for bounded planar and packed slices. The original loop
 * remains the continuation, with its original traps and access order. */
typedef struct ScPlanarSlice {
    ScVectorSlice slice;
    uint8_t stride;
    bool written;
} ScPlanarSlice;

static bool lir_planar_subscript(const ScExpr *e) {
    return e != nullptr && e->kind == SC_EXPR_INDEX && lir_vector_slice(e->index.base) && !e->ty->is_volatile;
}

static bool lir_planar_index(const ScExpr *e, const ScVrpBinding *iv) {
    return lir_planar_subscript(e) && lir_uses_binding(e->index.index, iv);
}

static uint32_t lir_planar_length(ScLirLower *lc, const ScExpr *slice) {
    uint32_t slot = lir_lower_lvalue_addr(lc, slice);
    uint32_t addr = lir_op2(lc, LIR_ADD, slot, lir_k(lc, 8));
    uint32_t len = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = len, .a = addr,
                              .size_bytes = 8, .is_unsigned = true });
    return len;
}

static void lir_planar_guard(ScLirLower *lc, ScPlanarSlice *slices, size_t n, const ScExpr *bound,
                             uint32_t count, uint32_t setup, uint32_t tail) {
    uint32_t ends[8];
    uint8_t max_bytes = 1;
    for (size_t i = 0; i < n; ++i) {
        uint8_t bytes = slices[i].stride * slices[i].slice.bytes;
        if (bytes > max_bytes) max_bytes = bytes;
    }
    uint32_t ok = lir_op2(lc, LIR_UCMP_LE, count, lir_k(lc, (int64_t)(UINT64_MAX / max_bytes)));
    for (size_t i = 0; i < n; ++i) {
        ScPlanarSlice *s = &slices[i];
        uint32_t base = s->slice.base = lir_vector_base(lc, &s->slice);
        ends[i] = lir_narrow_end(lc, base, count, s->stride * s->slice.bytes);
        ok = lir_op2(lc, LIR_AND, ok, lir_op2(lc, LIR_UCMP_GE, ends[i], base));
        if (s->stride != 1 || s->slice.expr->vrp_binding != bound->vrp_binding) {
            uint32_t required = lir_scale_index(lc, count, s->stride);
            uint32_t available = lir_planar_length(lc, s->slice.expr);
            ok = lir_op2(lc, LIR_AND, ok, lir_op2(lc, LIR_UCMP_LE, required, available));
        }
        for (size_t j = 0; j < i; ++j) {
            if (!s->written && !slices[j].written) continue;
            uint32_t apart = lir_narrow_apart(lc, base, ends[i], slices[j].slice.base, ends[j]);
            ok = lir_op2(lc, LIR_AND, ok, apart);
        }
    }
    lir_jnz(lc, ok, setup, tail);
    lc->cur_bb = setup;
    if (lc->target->arch == SC_ARCH_X86_64) {
        for (size_t i = 0; i < n; ++i) {
            uint32_t copy = lir_new_vreg(lc->fn);
            lir_emit(lc, (ScLirInst){ .op = LIR_COPY, .dst = copy, .a = slices[i].slice.base, .keep_copy = true });
            slices[i].slice.base = copy;
        }
    }
}

static uint32_t lir_planar_entry(ScLirLower *lc, uint32_t count, uint8_t lanes, uint32_t tail) {
    uint32_t limit = lir_op2(lc, LIR_AND, count, lir_k(lc, -(int64_t)lanes));
    uint32_t guard = lir_add_bb(lc->fn);
    sc_lir_mark(lc->fn, SC_LIR_VECTORS);
    sc_lir_mark(lc->fn, SC_LIR_PLANAR_VECTORS);
    lc->fn->blocks[lc->cur_bb].simd_tail_plus_one = tail + 1;
    lir_jnz(lc, limit, guard, tail);
    lc->cur_bb = guard;
    return limit;
}

static void lir_planar_latch(ScLirLower *lc, const ScExpr *index, uint32_t iv, uint32_t limit,
                             uint8_t lanes, uint32_t body, uint32_t tail) {
    uint32_t next = lir_op2(lc, LIR_ADD, iv, lir_k(lc, lanes));
    uint32_t index_slot = lir_lower_lvalue_addr(lc, index);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = index_slot, .b = next, .size_bytes = 8 });
    uint32_t exit = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_op2(lc, LIR_UCMP_LT, next, limit), body, exit);
    lc->cur_bb = exit;
    if (lc->target->x86_avx2) lir_emit(lc, (ScLirInst){ .op = LIR_VZEROUPPER });
    lir_jmp(lc, tail);
}

typedef struct ScByteLoop {
    const ScExpr *input;
    const ScExpr *output[4];
    uint8_t channels;
    ScLirOp op;
    ScSpan span;
} ScByteLoop;

static ScByteLoop lir_match_byte_widen(ScLirLower *lc, const ScStmt *body, const ScVrpBinding *iv) {
    size_t n = body->block.count;
    const ScVrpBinding *offset = iv;
    uint8_t channels = 1;
    size_t first = 0;
    if (n == 4 || n == 5) {
        const ScStmt *pos = body->block.stmts[0];
        const ScExpr *mul = lir_narrow_binary(lir_narrow_initializer(lc, pos, LIR_C_INT, 64, true), SC_TOK_STAR);
        channels = (uint8_t)(n - 1);
        if (mul == nullptr || !lir_uses_binding(mul->binary.lhs, iv) ||
            !lir_narrow_int(mul->binary.rhs, channels)) return (ScByteLoop){};
        offset = pos->var.vrp_binding;
        first = 1;
    } else if (n != 1) {
        return (ScByteLoop){};
    }
    ScByteLoop plan = { .op = LIR_VBYTE_WIDEN, .channels = channels, .span = body->span };
    for (uint8_t c = 0; c < channels; ++c) {
        const ScExpr *assign = lir_narrow_assignment(body->block.stmts[first + c]);
        if (assign == nullptr || !lir_planar_index(assign->binary.lhs, iv) ||
            !lir_is_f32(assign->binary.lhs->ty)) return (ScByteLoop){};
        const ScExpr *read = lir_narrow_cast(lc, assign->binary.rhs, LIR_C_FLOAT, 32, false);
        if (!lir_planar_subscript(read) || !lir_narrow_type(lc, read->ty, LIR_C_INT, 8, true)) {
            return (ScByteLoop){};
        }
        const ScExpr *pos = read->index.index;
        if (c != 0) {
            pos = lir_narrow_binary(pos, SC_TOK_PLUS);
            if (pos == nullptr || !lir_narrow_int(pos->binary.rhs, c)) return (ScByteLoop){};
            pos = pos->binary.lhs;
        }
        const ScExpr *in = read->index.base;
        if (!lir_uses_binding(pos, offset) || (c != 0 && !lir_uses_binding(in, plan.input->vrp_binding))) {
            return (ScByteLoop){};
        }
        plan.input = in;
        plan.output[c] = assign->binary.lhs->index.base;
    }
    return plan;
}

static bool lir_byte_clamp(const ScExpr *e, const ScVrpBinding *value, ScTokKind op, double limit) {
    if (e == nullptr || e->kind != SC_EXPR_TERNARY) return false;
    const ScExpr *cond = lir_narrow_binary(e->ternary.cond, op);
    if (cond == nullptr || !lir_uses_binding(cond->binary.lhs, value) ||
        !lir_uses_binding(e->ternary.then_expr, value)) return false;
    const ScExpr *bounds[] = { cond->binary.rhs, e->ternary.else_expr };
    for (size_t i = 0; i < 2; ++i) {
        const ScExpr *bound = bounds[i];
        int32_t integer;
        if (lir_f32_select_literal(bound, &integer)) {
            if ((double)integer != limit) return false;
        } else {
            if (bound->kind != SC_EXPR_CAST || !lir_is_f32(bound->ty) ||
                bound->cast.expr->kind != SC_EXPR_FLOAT || bound->cast.expr->float_val != limit) return false;
        }
    }
    return true;
}

static ScByteLoop lir_match_byte_pack(ScLirLower *lc, const ScStmt *body, const ScVrpBinding *iv) {
    if (body->block.count != 4) return (ScByteLoop){};
    ScStmt *const *s = body->block.stmts;
    const ScExpr *input = lir_narrow_initializer(lc, s[0], LIR_C_FLOAT, 32, false);
    if (!lir_planar_index(input, iv) || !lir_is_f32(input->ty) ||
        !lir_byte_clamp(lir_narrow_initializer(lc, s[1], LIR_C_FLOAT, 32, false),
                        s[0]->var.vrp_binding, SC_TOK_GT, 0.0) ||
        !lir_byte_clamp(lir_narrow_initializer(lc, s[2], LIR_C_FLOAT, 32, false),
                        s[1]->var.vrp_binding, SC_TOK_LT, 255.0)) return (ScByteLoop){};
    const ScExpr *assign = lir_narrow_assignment(s[3]);
    if (assign == nullptr || !lir_planar_index(assign->binary.lhs, iv) ||
        !lir_narrow_type(lc, assign->binary.lhs->ty, LIR_C_INT, 8, true)) return (ScByteLoop){};
    const ScExpr *value = lir_narrow_cast(lc, assign->binary.rhs, LIR_C_INT, 8, true);
    const ScExpr *wide = lir_narrow_cast(lc, value, LIR_C_INT, 32, false);
    if (wide == nullptr) wide = lir_narrow_cast(lc, value, LIR_C_INT, 32, true);
    if (!lir_uses_binding(wide, s[2]->var.vrp_binding) &&
        !lir_uses_binding(value, s[2]->var.vrp_binding)) return (ScByteLoop){};
    return (ScByteLoop){ .op = LIR_VBYTE_PACK, .channels = 1, .input = input->index.base,
                         .output = { assign->binary.lhs->index.base }, .span = assign->span };
}

static uint32_t lir_planar_splat(ScLirLower *lc, uint32_t scalar, uint8_t lanes) {
    uint32_t vector = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_VSPLAT, .dst = vector, .a = scalar, .lane_bytes = 4, .vector_lanes = lanes });
    return vector;
}

static uint32_t lir_rgb_shuffle(ScLirLower *lc) {
    uint8_t mask[32];
    for (size_t i = 0; i < sizeof mask; ++i) {
        mask[i] = i % 4 == 0 ? (uint8_t)((i % 16) / 4 * 3) : 0x80;
    }
    uint32_t addr = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_STR_ADDR, .dst = addr,
                              .imm = lir_add_rodata(lc->prog, (const char *)mask, sizeof mask) });
    uint32_t reg = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_VLOAD, .dst = reg, .a = addr, .size_bytes = 4,
                              .lane_bytes = 4, .vector_lanes = 8 });
    return reg;
}

static bool lir_lower_byte_loop(ScLirLower *lc, const ScStmt *stmt, uint32_t tail) {
    const ScVrpBinding *iv_binding = lir_vector_induction(lc, stmt);
    const ScStmt *body_stmt = stmt->for_s.body;
    if (iv_binding == nullptr || body_stmt->kind != SC_STMT_BLOCK || body_stmt->block.is_unsafe) return false;
    ScByteLoop plan = lir_match_byte_widen(lc, body_stmt, iv_binding);
    if (plan.op == LIR_NOP) plan = lir_match_byte_pack(lc, body_stmt, iv_binding);
    if (plan.op == LIR_NOP) return false;
    bool neon = lc->target->arch == SC_ARCH_AARCH64;
    bool avx2 = lc->target->x86_avx2;

    bool pack = plan.op == LIR_VBYTE_PACK;
    uint8_t lanes = neon || avx2 || pack ? 8 : 4;
    if (pack && avx2) lanes = 16;
    ScPlanarSlice slices[5] = { { .slice = { .expr = plan.input, .bytes = pack ? 4 : 1 }, .stride = plan.channels } };
    for (uint8_t c = 0; c < plan.channels; ++c) {
        slices[c + 1] = (ScPlanarSlice){ .slice = { .expr = plan.output[c], .bytes = pack ? 1 : 4 },
                                        .stride = 1, .written = true };
    }
    const ScExpr *cond = stmt->for_s.cond;
    uint32_t count = lir_lower_expr(lc, cond->binary.rhs);
    uint32_t limit = lir_planar_entry(lc, count, lanes, tail);
    uint32_t setup = lir_add_bb(lc->fn), body = lir_add_bb(lc->fn);
    lir_planar_guard(lc, slices, plan.channels + 1, cond->binary.rhs->member.base, count, setup, tail);
    uint32_t extra[2];
    size_t n_extra = 0;
    if (pack) {
        extra[n_extra++] = lir_planar_splat(lc, lir_k(lc, 0), lanes / 2);
        extra[n_extra++] = lir_planar_splat(lc, lir_k(lc, UINT32_C(0x437f0000)), lanes / 2); /* 255.0f */
    } else if (plan.channels == 3 && avx2) {
        extra[n_extra++] = lir_rgb_shuffle(lc);
    } else if (plan.channels > 1 && !neon) {
        extra[n_extra++] = lir_planar_splat(lc, lir_k(lc, 255), lanes);
    }

    lir_jmp(lc, body);
    lc->cur_bb = body;
    lc->fn->blocks[body].simd_body = true;
    uint32_t iv = lir_lower_expr(lc, cond->binary.lhs);
    uint32_t *args = sc_arena_alloc_array(lc->arena, uint32_t, 6);
    uint32_t input, output, n_args = 0;
    if (pack) {
        input = lir_vector_address(lc, &slices[0].slice, iv);
        output = lir_vector_address(lc, &slices[1].slice, iv);
    } else {
        /* Keep the bases live and address each output only when it is stored. */
        input = slices[0].slice.base;
        output = slices[1].slice.base;
        args[n_args++] = iv;
        for (uint8_t c = 1; c < plan.channels; ++c) args[n_args++] = slices[c + 1].slice.base;
    }
    for (size_t i = 0; i < n_extra; ++i) args[n_args++] = extra[i];
    lir_emit(lc, (ScLirInst){ .op = plan.op, .a = input, .b = output, .args = args, .arg_count = n_args,
                              .vector_lanes = lanes, .imm = plan.channels, .location.span = plan.span });
    lir_planar_latch(lc, cond->binary.lhs, iv, limit, lanes, body, tail);
    return true;
}

/* A bounded expression graph for a single loop version, with the branches
 * resolved and eligible leaf helper calls expanded. Zero denotes no value. */
enum {
    SC_PLANAR_SLICES = 8,
    SC_PLANAR_VALUES = 96,
    SC_PLANAR_LOCALS = 24,
    SC_PLANAR_PREDICATES = 2,
};

typedef struct ScPlanarValue {
    const ScExpr *expr;
    ScLirOp op;
    uint8_t lhs, rhs;
    bool invariant;
    uint32_t reg, scalar;
} ScPlanarValue;

typedef struct ScPlanarLocal {
    const ScVrpBinding *binding;
    uint8_t value;
} ScPlanarLocal;

typedef struct ScPlanarVersion {
    ScPlanarValue values[SC_PLANAR_VALUES];
    ScPlanarLocal locals[SC_PLANAR_LOCALS];
    uint8_t store_slice[SC_PLANAR_SLICES], store_value[SC_PLANAR_SLICES];
    ScSpan store_span[SC_PLANAR_SLICES];
    uint8_t value_count, local_count, store_count;
    uint8_t inline_constant;
    unsigned written;
} ScPlanarVersion;

typedef struct ScPlanarTransform {
    const ScVrpBinding *iv;
    ScPlanarSlice slices[SC_PLANAR_SLICES];
    const ScExpr *predicates[SC_PLANAR_PREDICATES];
    uint8_t slice_count, predicate_count;
} ScPlanarTransform;

typedef struct ScPlanarParameters {
    const ScDecl *fn;
    uint8_t args[4];
} ScPlanarParameters;

static int lir_planar_slice_id(ScPlanarTransform *plan, const ScExpr *expr, bool written) {
    for (uint8_t i = 0; i < plan->slice_count; ++i) {
        if (plan->slices[i].slice.expr->vrp_binding == expr->vrp_binding) {
            plan->slices[i].written |= written;
            return i;
        }
    }
    if (plan->slice_count == SC_PLANAR_SLICES) return -1;
    uint8_t id = plan->slice_count++;
    plan->slices[id] = (ScPlanarSlice){ .slice = { .expr = expr, .bytes = 4 }, .stride = 1, .written = written };
    return id;
}

static int lir_planar_local(const ScPlanarVersion *version, const ScVrpBinding *binding) {
    for (uint8_t i = 0; i < version->local_count; ++i) {
        if (version->locals[i].binding == binding) return i;
    }
    return -1;
}

static bool lir_planar_literal(const ScExpr *e) {
    if (!lir_is_f32(e->ty)) return false;
    if (e->kind == SC_EXPR_FLOAT) return true;
    if (e->kind != SC_EXPR_CAST) return false;
    int32_t integer;
    return e->cast.expr->kind == SC_EXPR_FLOAT || lir_f32_select_literal(e, &integer);
}

static uint8_t lir_planar_value(ScPlanarVersion *v, const ScExpr *e, ScLirOp op, uint8_t a, uint8_t b) {
    for (uint8_t id = 1; id <= v->value_count; ++id) {
        const ScPlanarValue *value = &v->values[id];
        if (value->op != op || value->lhs != a || value->rhs != b) continue;
        if (op != LIR_VSPLAT || lir_same_select_operand(value->expr, e)) return id;
        if (value->expr->kind == SC_EXPR_CAST && e->kind == SC_EXPR_CAST) {
            const ScExpr *x = value->expr->cast.expr, *y = e->cast.expr;
            if (x->kind == SC_EXPR_FLOAT && y->kind == SC_EXPR_FLOAT &&
                memcmp(&x->float_val, &y->float_val, sizeof x->float_val) == 0) return id;
        }
    }
    if (v->value_count == SC_PLANAR_VALUES - 1) return 0;
    uint8_t id = ++v->value_count;
    bool invariant = op == LIR_VSPLAT ||
                     (op != LIR_VLOAD && v->values[a].invariant && v->values[b].invariant);
    v->values[id] = (ScPlanarValue){ .expr = e, .op = op, .lhs = a, .rhs = b,
                                      .invariant = invariant, .reg = SC_VREG_NONE, .scalar = SC_VREG_NONE };
    return id;
}

static const ScDecl *lir_find_planar_helper(const ScLirLower *lc, const ScExpr *call) {
    const ScExpr *callee = call->call.callee;
    if (callee->kind != SC_EXPR_IDENT || callee->ty->kind != SC_TY_FUNC || callee->vrp_binding != nullptr ||
        call->call.arg_count > 4) return nullptr;
    for (size_t i = 0; i < lc->tu->decl_count; ++i) {
        const ScDecl *decl = lc->tu->decls[i];
        if (decl->name != callee->ident || decl->kind != SC_DECL_FUNC || decl->func.body == nullptr) continue;
        const ScStmt *body = decl->func.body;
        if (!decl->func.is_static || decl->func.is_variadic || decl->func.is_unsafe ||
            decl->func.param_count != call->call.arg_count || !lir_is_f32(decl->func.resolved_ret_type) ||
            body->kind != SC_STMT_BLOCK || body->block.is_unsafe || body->block.count != 1 ||
            body->block.stmts[0]->kind != SC_STMT_RETURN) return nullptr;
        return decl;
    }
    return nullptr;
}

static uint8_t lir_planar_expr(ScLirLower *lc, ScPlanarTransform *plan, ScPlanarVersion *v, const ScExpr *e,
                                const ScPlanarParameters *parameters, unsigned depth) {
    if (e == nullptr || depth > 24 || e->ty == nullptr || e->ty->is_volatile || !lir_is_f32(e->ty)) return 0;
    if (lir_planar_literal(e)) return lir_planar_value(v, e, LIR_VSPLAT, 0, 0);
    switch (e->kind) {
        case SC_EXPR_IDENT: {
            if (parameters == nullptr) {
                int local = lir_planar_local(v, e->vrp_binding);
                return local < 0 ? 0 : v->locals[local].value;
            }
            if (e->vrp_binding == nullptr) return 0;
            for (size_t i = 0; i < parameters->fn->func.param_count; ++i) {
                if (parameters->fn->func.params[i].name == e->ident) return parameters->args[i];
            }
            return 0;
        }
        case SC_EXPR_INDEX: {
            if (parameters != nullptr || !lir_planar_index(e, plan->iv)) return 0;
            int slice = lir_planar_slice_id(plan, e->index.base, false);
            if (slice < 0 || (v->written & (1u << slice)) != 0) return 0;
            return lir_planar_value(v, e, LIR_VLOAD, (uint8_t)slice, 0);
        }
        case SC_EXPR_BINARY: {
            ScLirOp op = lir_f32_binary_op(lc, e);
            if (op == LIR_NOP) return 0;
            uint8_t a = lir_planar_expr(lc, plan, v, e->binary.lhs, parameters, depth + 1);
            uint8_t b = lir_planar_expr(lc, plan, v, e->binary.rhs, parameters, depth + 1);
            if (a == 0 || b == 0) return 0;
            return lir_planar_value(v, e, op, a, b);
        }
        case SC_EXPR_CALL: {
            if (parameters != nullptr) return 0;
            const ScDecl *fn = lir_find_planar_helper(lc, e);
            if (fn == nullptr) return 0;
            ScPlanarParameters args = { .fn = fn };
            for (size_t i = 0; i < fn->func.param_count; ++i) {
                const ScType *type = fn->func.params[i].resolved_type;
                if (!lir_is_f32(type) || type->is_volatile) return 0;
                args.args[i] = lir_planar_expr(lc, plan, v, e->call.args[i], nullptr, depth + 1);
                if (args.args[i] == 0) return 0;
            }
            return lir_planar_expr(lc, plan, v, fn->func.body->block.stmts[0]->ret.expr, &args, depth + 1);
        }
        default: return 0;
    }
}

static bool lir_planar_statement(ScLirLower *lc, ScPlanarTransform *plan, ScPlanarVersion *v, const ScStmt *stmt,
                                  unsigned depth) {
    if (stmt == nullptr) return true;
    if (depth > 8) return false;
    if (stmt->kind == SC_STMT_BLOCK && !stmt->block.is_unsafe) {
        uint8_t locals = v->local_count;
        for (size_t i = 0; i < stmt->block.count; ++i) {
            if (!lir_planar_statement(lc, plan, v, stmt->block.stmts[i], depth + 1)) return false;
        }
        v->local_count = locals;
        return true;
    }
    if (stmt->kind == SC_STMT_VAR) {
        const ScExpr *init = lir_narrow_initializer(lc, stmt, LIR_C_FLOAT, 32, false);
        if (init == nullptr || v->local_count == SC_PLANAR_LOCALS) return false;
        uint8_t value = lir_planar_expr(lc, plan, v, init, nullptr, 0);
        if (value == 0) return false;
        v->locals[v->local_count++] = (ScPlanarLocal){ .binding = stmt->var.vrp_binding, .value = value };
        return true;
    }
    const ScExpr *assign = lir_narrow_assignment(stmt);
    if (assign == nullptr) return false;
    const ScExpr *dst = assign->binary.lhs;
    if (dst->ty->is_volatile || !lir_is_f32(dst->ty)) return false;
    uint8_t value = lir_planar_expr(lc, plan, v, assign->binary.rhs, nullptr, 0);
    if (value == 0) return false;
    if (dst->kind == SC_EXPR_IDENT && dst->vrp_binding != nullptr) {
        int local = lir_planar_local(v, dst->vrp_binding);
        if (local < 0) return false;
        v->locals[local].value = value;
        return true;
    }
    if (!lir_planar_index(dst, plan->iv) || v->store_count == SC_PLANAR_SLICES) return false;
    int slice = lir_planar_slice_id(plan, dst->index.base, true);
    if (slice < 0 || (v->written & (1u << slice)) != 0) return false;
    v->written |= 1u << slice;
    v->store_slice[v->store_count] = (uint8_t)slice;
    v->store_span[v->store_count] = assign->span;
    v->store_value[v->store_count++] = value;
    return true;
}

static bool lir_uniform_leaf(ScLirLower *lc, const ScPlanarTransform *plan, const ScExpr *e) {
    if (e->ty == nullptr || e->ty->is_volatile || !lir_cty_arith_int(lir_cty(lc, e))) return false;
    if (e->kind == SC_EXPR_INT || e->kind == SC_EXPR_BOOL) return true;
    if (e->kind != SC_EXPR_IDENT) return false;
    if (e->vrp_binding != nullptr) {
        return e->vrp_binding != plan->iv && !e->vrp_binding->address_taken &&
               lir_lookup_var(lc, e->ident) != nullptr;
    }
    return lir_lookup_var(lc, e->ident) == nullptr && lir_lookup_global_var(lc, e->ident) == nullptr;
}

static bool lir_uniform_condition(ScLirLower *lc, const ScPlanarTransform *plan, const ScExpr *e) {
    if (lir_uniform_leaf(lc, plan, e)) return true;
    if (e->kind != SC_EXPR_BINARY || (e->binary.op != SC_TOK_EQEQ && e->binary.op != SC_TOK_BANG_EQ)) return false;
    return lir_uniform_leaf(lc, plan, e->binary.lhs) && lir_uniform_leaf(lc, plan, e->binary.rhs);
}

static uint32_t lir_planar_scalar(ScLirLower *lc, ScPlanarVersion *v, uint8_t id) {
    ScPlanarValue *value = &v->values[id];
    if (value->op == LIR_VSPLAT) return lir_lower_f32_operand(lc, value->expr);
    if (value->scalar != SC_VREG_NONE) return value->scalar;
    uint32_t a = lir_planar_scalar(lc, v, value->lhs);
    uint32_t b = lir_planar_scalar(lc, v, value->rhs);
    value->scalar = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = value->op, .a = a, .b = b, .dst = value->scalar, .size_bytes = 4,
                              .location.span = value->expr->span });
    return value->scalar;
}

static bool lir_planar_exact_bits(const ScExpr *expr, uint32_t *bits) {
    double literal;
    int32_t integer;
    if (lir_f32_select_literal(expr, &integer)) literal = (double)integer;
    else if (expr->kind == SC_EXPR_CAST && expr->cast.expr->kind == SC_EXPR_FLOAT) literal = expr->cast.expr->float_val;
    else return false;
    float rounded = (float)literal;
    if (literal != (double)rounded) return false;
    memcpy(bits, &rounded, sizeof *bits);
    return true;
}

static void lir_planar_choose_constant(ScPlanarVersion *v) {
    unsigned uses[SC_PLANAR_VALUES] = {};
    unsigned constants = 0;
    for (uint8_t i = 1; i <= v->value_count; ++i) {
        const ScPlanarValue *value = &v->values[i];
        if (value->op == LIR_VSPLAT) ++constants;
        else if (value->op != LIR_VLOAD && !value->invariant) {
            ++uses[value->lhs];
            ++uses[value->rhs];
        }
    }
    for (uint8_t i = 0; i < v->store_count; ++i) ++uses[v->store_value[i]];
    if (constants < 9) return;
    /* Leave one SIMD register free in large expressions by materializing
     * a single-use exact constant at its use, entirely in registers. */
    for (uint8_t i = 1; i <= v->value_count; ++i) {
        uint32_t bits;
        if (uses[i] == 1 && v->values[i].op == LIR_VSPLAT &&
            lir_planar_exact_bits(v->values[i].expr, &bits)) {
            v->inline_constant = i;
            return;
        }
    }
}

static uint32_t lir_emit_planar_value(ScLirLower *lc, const ScPlanarTransform *plan, ScPlanarVersion *version,
                                      uint8_t id, uint32_t iv, uint32_t setup, ScLirInst shape) {
    ScPlanarValue *value = &version->values[id];
    if (value->reg != SC_VREG_NONE) return value->reg;
    uint32_t bits;
    if (id == version->inline_constant && lir_planar_exact_bits(value->expr, &bits)) {
        value->reg = lir_planar_splat(lc, lir_k(lc, bits), shape.vector_lanes);
        return value->reg;
    }
    shape.dst = lir_new_vreg(lc->fn);
    shape.location.span = value->expr->span;
    if (value->invariant) {
        /* Use target binary32 arithmetic even for invariants such as 1/255.
         * Evaluate it only on a path that will do at least one full vector. */
        uint32_t body = lc->cur_bb;
        lc->cur_bb = setup;
        value->reg = lir_planar_splat(lc, lir_planar_scalar(lc, version, id), shape.vector_lanes);
        lc->cur_bb = body;
        return value->reg;
    }
    if (value->op == LIR_VLOAD) {
        shape.op = LIR_VLOAD;
        shape.a = lir_vector_address(lc, &plan->slices[value->lhs].slice, iv);
    } else {
        shape.op = LIR_VBINARY;
        shape.imm = value->op;
        shape.a = lir_emit_planar_value(lc, plan, version, value->lhs, iv, setup, shape);
        shape.b = lir_emit_planar_value(lc, plan, version, value->rhs, iv, setup, shape);
    }
    lir_emit(lc, shape);
    value->reg = shape.dst;
    return value->reg;
}

static void lir_planar_version(ScLirLower *lc, const ScPlanarTransform *plan, ScPlanarVersion *v,
                                const ScExpr *cond, uint32_t limit, uint8_t lanes, uint32_t setup, uint32_t tail) {
    uint32_t body = lir_add_bb(lc->fn);
    lc->cur_bb = body;
    lc->fn->blocks[body].simd_body = true;
    uint32_t iv = lir_lower_expr(lc, cond->binary.lhs);
    ScLirInst shape = { .vector_lanes = lanes, .lane_bytes = 4, .size_bytes = 4, .vector_float = true };
    for (uint8_t i = 0; i < v->store_count; ++i) {
        uint32_t value = lir_emit_planar_value(lc, plan, v, v->store_value[i], iv, setup, shape);
        /* If a later expression needs this slice's old lane values, capture
         * them before this store. Other slice loads can wait until first use. */
        for (uint8_t id = 1; id <= v->value_count; ++id) {
            if (v->values[id].op == LIR_VLOAD && v->values[id].lhs == v->store_slice[i]) {
                lir_emit_planar_value(lc, plan, v, id, iv, setup, shape);
            }
        }
        uint32_t addr = lir_vector_address(lc, &plan->slices[v->store_slice[i]].slice, iv);
        ScLirInst store = shape;
        store.op = LIR_VSTORE;
        store.a = addr;
        store.b = value;
        store.location.span = v->store_span[i];
        lir_emit(lc, store);
    }
    lir_planar_latch(lc, cond->binary.lhs, iv, limit, lanes, body, tail);
    lc->cur_bb = setup;
    lir_jmp(lc, body);
}

static void lir_planar_dispatch(ScLirLower *lc, const ScPlanarTransform *plan, const uint32_t *setups,
                                unsigned level, unsigned variant) {
    if (level == plan->predicate_count) {
        lir_jmp(lc, setups[variant]);
        return;
    }
    uint32_t condition = lir_lower_expr(lc, plan->predicates[level]);
    uint32_t yes = lir_add_bb(lc->fn), no = lir_add_bb(lc->fn);
    lir_jnz(lc, condition, yes, no);
    lc->cur_bb = yes;
    lir_planar_dispatch(lc, plan, setups, level + 1, variant | (1u << level));
    lc->cur_bb = no;
    lir_planar_dispatch(lc, plan, setups, level + 1, variant);
}

static bool lir_lower_planar_transform(ScLirLower *lc, const ScStmt *stmt, uint32_t tail) {
    ScPlanarTransform plan = { .iv = lir_vector_induction(lc, stmt) };
    const ScStmt *body = stmt->for_s.body;
    if (plan.iv == nullptr || body->kind != SC_STMT_BLOCK || body->block.is_unsafe || body->block.count < 2 ||
        body->block.count > 24) return false;

    for (size_t i = 0; i < body->block.count; ++i) {
        const ScStmt *child = body->block.stmts[i];
        if (child->kind != SC_STMT_IF) continue;
        const ScExpr *pred = child->if_s.cond;
        if (plan.predicate_count == SC_PLANAR_PREDICATES || !lir_uniform_condition(lc, &plan, pred)) return false;
        plan.predicates[plan.predicate_count++] = pred;
    }

    unsigned variants = 1u << plan.predicate_count;
    ScPlanarVersion version[1u << SC_PLANAR_PREDICATES] = {};
    for (unsigned path = 0; path < variants; ++path) {
        unsigned pred = 0;
        for (size_t i = 0; i < body->block.count; ++i) {
            const ScStmt *s = body->block.stmts[i];
            if (s->kind == SC_STMT_IF) s = (path & (1u << pred++)) != 0 ? s->if_s.then_br : s->if_s.else_br;
            if (!lir_planar_statement(lc, &plan, &version[path], s, 0)) return false;
        }
        if (version[path].store_count < 2) return false;
    }

    const ScExpr *cond = stmt->for_s.cond;
    uint8_t lanes = sc_lir_vector_bytes(lc->target) / 4;
    uint32_t count = lir_lower_expr(lc, cond->binary.rhs);
    uint32_t limit = lir_planar_entry(lc, count, lanes, tail);
    uint32_t dispatch = lir_add_bb(lc->fn);
    lir_planar_guard(lc, plan.slices, plan.slice_count, cond->binary.rhs->member.base, count, dispatch, tail);
    uint32_t setups[1u << SC_PLANAR_PREDICATES];
    for (unsigned path = 0; path < variants; ++path) setups[path] = lir_add_bb(lc->fn);
    lir_planar_dispatch(lc, &plan, setups, 0, 0);
    for (unsigned path = 0; path < variants; ++path) {
        if (lc->target->arch == SC_ARCH_X86_64) lir_planar_choose_constant(&version[path]);
        lir_planar_version(lc, &plan, &version[path], cond, limit, lanes, setups[path], tail);
    }
    return true;
}

/* A scalar loop with checked packed stores can use the same full-range
 * proof. Versioning leaves conversion, reductions, and store order intact. */
typedef struct ScCheckedPack {
    const ScVrpBinding *index;
    const ScVrpBinding *position;
    uint8_t stride;
    uint8_t store_offsets;
    uint8_t slice_count;
    uint8_t index_count;
    const ScExpr *output;
    ScPlanarSlice slices[SC_PLANAR_SLICES];
    const ScExpr *indices[24];
} ScCheckedPack;

static bool lir_checked_index(ScLirLower *lc, ScCheckedPack *plan, const ScExpr *expr, bool store) {
    if (!lir_planar_subscript(expr)) return false;
    const ScExpr *base = expr->index.base;
    if (lir_lookup_var(lc, base->ident) == nullptr) return false;
    const ScExpr *index = expr->index.index;
    uint8_t stride = 1, offset = 0;
    if (!lir_uses_binding(index, plan->index)) {
        if (index->kind == SC_EXPR_BINARY && index->binary.op == SC_TOK_PLUS) {
            const ScExpr *constant = index->binary.rhs;
            if (constant->kind != SC_EXPR_INT || constant->int_lit.val >= plan->stride) return false;
            offset = (uint8_t)constant->int_lit.val;
            index = index->binary.lhs;
        }
        if (!lir_uses_binding(index, plan->position)) return false;
        stride = plan->stride;
    }
    const ScType *element = base->ty->slice.elem;
    if (element->kind != SC_TY_PRIM || (!sc_type_is_integer(element) && !lir_is_float(element))) return false;
    uint8_t bytes = lir_scalar_size(lc->target, (ScType *)element);
    if (store && stride > 1 && bytes == 1 && !expr->index.bounds_elided) {
        if (plan->output != nullptr && plan->output->vrp_binding != base->vrp_binding) return false;
        plan->output = base;
        plan->store_offsets |= (uint8_t)(1u << offset);
    }
    if (expr->index.bounds_elided) return true;
    if (plan->index_count == sizeof plan->indices / sizeof *plan->indices) return false;
    plan->indices[plan->index_count++] = expr;
    for (uint8_t i = 0; i < plan->slice_count; ++i) {
        ScPlanarSlice *slice = &plan->slices[i];
        if (slice->slice.expr->vrp_binding == base->vrp_binding) {
            if (stride > slice->stride) slice->stride = stride;
            return true;
        }
    }
    if (plan->slice_count == SC_PLANAR_SLICES) return false;
    plan->slices[plan->slice_count++] =
        (ScPlanarSlice){ .slice = { .expr = base, .bytes = bytes }, .stride = stride };
    return true;
}

static bool lir_checked_expression(ScLirLower *lc, ScCheckedPack *plan, const ScExpr *expr, unsigned depth) {
    if (expr == nullptr || depth > 20 || expr->ty == nullptr || expr->ty->is_volatile) return false;
    switch (expr->kind) {
        case SC_EXPR_IDENT:
            return expr->ty->kind == SC_TY_PRIM || expr->ty->kind == SC_TY_ENUM;
        case SC_EXPR_INT: case SC_EXPR_FLOAT: case SC_EXPR_BOOL: case SC_EXPR_CHAR:
            return true;
        case SC_EXPR_CAST:
            return lir_checked_expression(lc, plan, expr->cast.expr, depth + 1);
        case SC_EXPR_INDEX:
            return lir_checked_index(lc, plan, expr, false);
        case SC_EXPR_BINARY:
            switch (expr->binary.op) {
                case SC_TOK_EQ: case SC_TOK_PLUS_EQ: case SC_TOK_MINUS_EQ: case SC_TOK_STAR_EQ:
                case SC_TOK_SLASH_EQ: case SC_TOK_PERCENT_EQ: case SC_TOK_AMP_EQ: case SC_TOK_PIPE_EQ:
                case SC_TOK_CARET_EQ: case SC_TOK_LSHIFT_EQ: case SC_TOK_RSHIFT_EQ:
                    return false;
                default:
                    return lir_checked_expression(lc, plan, expr->binary.lhs, depth + 1) &&
                           lir_checked_expression(lc, plan, expr->binary.rhs, depth + 1);
            }
        case SC_EXPR_TERNARY:
            return lir_checked_expression(lc, plan, expr->ternary.cond, depth + 1) &&
                   lir_checked_expression(lc, plan, expr->ternary.then_expr, depth + 1) &&
                   lir_checked_expression(lc, plan, expr->ternary.else_expr, depth + 1);
        case SC_EXPR_CALL:
            if (expr->call.callee->kind != SC_EXPR_IDENT || expr->call.callee->ty->kind != SC_TY_FUNC) return false;
            for (size_t i = 0; i < expr->call.arg_count; ++i) {
                if (!lir_checked_expression(lc, plan, expr->call.args[i], depth + 1)) return false;
            }
            return expr->ty->kind == SC_TY_PRIM;
        default:
            return false;
    }
}

static bool lir_checked_statement(ScLirLower *lc, ScCheckedPack *plan, const ScStmt *s, unsigned depth) {
    if (s == nullptr) return true;
    if (depth > 8) return false;
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            if (s->block.is_unsafe || s->block.count > 24) return false;
            const ScVrpBinding *saved = plan->position;
            for (size_t i = 0; i < s->block.count; ++i) {
                if (!lir_checked_statement(lc, plan, s->block.stmts[i], depth + 1)) return false;
            }
            plan->position = saved;
            return true;
        }
        case SC_STMT_IF:
            return lir_checked_expression(lc, plan, s->if_s.cond, 0) &&
                   lir_checked_statement(lc, plan, s->if_s.then_br, depth + 1) &&
                   lir_checked_statement(lc, plan, s->if_s.else_br, depth + 1);
        case SC_STMT_VAR: {
            if (s->var.is_static || s->var.vrp_binding == nullptr || s->var.vrp_binding->address_taken ||
                s->var.resolved_type->is_volatile || s->var.resolved_type->kind != SC_TY_PRIM ||
                !lir_checked_expression(lc, plan, s->var.init, 0)) return false;
            const ScExpr *mul = lir_narrow_binary(lir_narrow_initializer(lc, s, LIR_C_INT, 64, true), SC_TOK_STAR);
            if (mul == nullptr || !lir_uses_binding(mul->binary.lhs, plan->index)) return true;
            unsigned stride = lir_narrow_int(mul->binary.rhs, 3) ? 3 : lir_narrow_int(mul->binary.rhs, 4) ? 4 : 0;
            if (stride == 0) return true;
            if (plan->stride != 0) return false;
            plan->position = s->var.vrp_binding;
            plan->stride = (uint8_t)stride;
            return true;
        }
        case SC_STMT_EXPR: {
            const ScExpr *e = s->expr.expr;
            if (e->kind != SC_EXPR_BINARY || (e->binary.op != SC_TOK_EQ && e->binary.op != SC_TOK_PLUS_EQ)) return false;
            const ScExpr *dst = e->binary.lhs;
            if (dst->kind == SC_EXPR_IDENT) {
                if (dst->ty->kind != SC_TY_PRIM || dst->ty->is_volatile ||
                    lir_uses_binding(dst, plan->index) || lir_uses_binding(dst, plan->position)) return false;
            } else if (!lir_checked_index(lc, plan, dst, true)) return false;
            return lir_checked_expression(lc, plan, e->binary.rhs, 0);
        }
        default:
            return false;
    }
}

static bool lir_lower_guarded_pack(ScLirLower *lc, const ScStmt *stmt) {
    ScCheckedPack plan = { .index = lir_vector_induction(lc, stmt) };
    if (plan.index == nullptr || !lir_checked_statement(lc, &plan, stmt->for_s.body, 0) ||
        plan.stride == 0 || plan.store_offsets != (1u << plan.stride) - 1u) return false;

    const ScExpr *bound = stmt->for_s.cond->binary.rhs;
    uint32_t count = lir_lower_expr(lc, bound);
    uint32_t guard = lir_add_bb(lc->fn), checked = lir_add_bb(lc->fn);
    uint32_t proven = lir_add_bb(lc->fn), done = lir_add_bb(lc->fn);
    lir_jnz(lc, count, guard, done);
    lc->cur_bb = guard;
    lir_planar_guard(lc, plan.slices, plan.slice_count, bound->member.base, count, proven, checked);

    lc->loops.in_guarded_pack = true;
    lc->loops.guarded_indices = plan.indices;
    lc->loops.guarded_index_count = plan.index_count;
    lir_lower_stmt_impl(lc, stmt);
    lir_jmp(lc, done);
    lc->loops.guarded_indices = nullptr;
    lc->loops.guarded_index_count = 0;
    lc->cur_bb = checked;
    lir_lower_stmt_impl(lc, stmt);
    lir_jmp(lc, done);
    lc->cur_bb = done;
    lc->loops.in_guarded_pack = false;
    return true;
}


static bool lir_trunc_clamp(ScLirLower *lc, const ScExpr *e, const ScVrpBinding *value, bool lower) {
    if (e == nullptr || e->kind != SC_EXPR_TERNARY) return false;
    const ScExpr *cond = lir_narrow_binary(e->ternary.cond, lower ? SC_TOK_GT : SC_TOK_LT);
    uint32_t bound = lower ? 0 : 255;
    if (cond == nullptr || !lir_uses_binding(cond->binary.lhs, value) ||
        !lir_uses_binding(e->ternary.then_expr, value) || !lir_narrow_int(cond->binary.rhs, bound) ||
        !lir_narrow_int(e->ternary.else_expr, bound)) return false;
    /* A signed value compared with an unsigned zero would keep negatives. */
    return !lir_cty_common(lir_cty(lc, cond->binary.lhs), lir_cty(lc, cond->binary.rhs)).is_u;
}

static bool lir_trunc_clamps(ScLirLower *lc, ScStmt *const *s) {
    return lir_trunc_clamp(lc, lir_narrow_initializer(lc, s[1], LIR_C_INT, 32, false), s[0]->var.vrp_binding, true) &&
           lir_trunc_clamp(lc, lir_narrow_initializer(lc, s[2], LIR_C_INT, 32, false), s[1]->var.vrp_binding, false);
}

static bool lir_unsigned_byte(const ScType *type) {
    return type->kind == SC_TY_PRIM && type->prim == SC_PRIM_U8 && !type->is_volatile;
}

static const ScExpr *lir_trunc_helper_input(ScLirLower *lc, const ScExpr *call, const ScVrpBinding *iv) {
    if (call == nullptr || call->kind != SC_EXPR_CALL || call->call.arg_count != 1 ||
        !lir_unsigned_byte(call->ty)) return nullptr;
    const ScExpr *callee = call->call.callee, *read = call->call.args[0];
    if (callee->kind != SC_EXPR_IDENT || callee->ty->kind != SC_TY_FUNC || callee->vrp_binding != nullptr ||
        !lir_planar_index(read, iv) || !lir_is_f32(read->ty)) return nullptr;
    for (size_t i = 0; i < lc->tu->decl_count; ++i) {
        const ScDecl *d = lc->tu->decls[i];
        if (d->kind != SC_DECL_FUNC || d->name != callee->ident || d->func.body == nullptr) continue;
        const ScStmt *body = d->func.body;
        if (!d->func.is_static || d->func.is_unsafe || d->func.is_variadic || d->func.param_count != 1 ||
            !lir_unsigned_byte(d->func.resolved_ret_type) || !lir_is_f32(d->func.params[0].resolved_type) ||
            d->func.params[0].resolved_type->is_volatile || body->kind != SC_STMT_BLOCK || body->block.is_unsafe ||
            body->block.count != 4) return nullptr;
        ScStmt *const *s = body->block.stmts;
        const ScExpr *cast = lir_narrow_initializer(lc, s[0], LIR_C_INT, 32, false);
        const ScExpr *arg = lir_narrow_cast(lc, cast, LIR_C_INT, 32, false);
        if (arg == nullptr || arg->kind != SC_EXPR_IDENT || arg->ident != d->func.params[0].name ||
            !lir_trunc_clamps(lc, s) || s[3]->kind != SC_STMT_RETURN) return nullptr;
        const ScExpr *value = lir_narrow_cast(lc, s[3]->ret.expr, LIR_C_INT, 8, true);
        return lir_uses_binding(value, s[2]->var.vrp_binding) ? read->index.base : nullptr;
    }
    return nullptr;
}

static ScTruncLoop lir_match_trunc_byte(ScLirLower *lc, const ScStmt *body, const ScVrpBinding *iv) {
    ScStmt *const *s = body->block.stmts;
    const ScExpr *assign, *input = nullptr;
    if (body->block.count == 1) {
        assign = lir_narrow_assignment(s[0]);
        if (assign != nullptr) input = lir_trunc_helper_input(lc, assign->binary.rhs, iv);
    } else if (body->block.count == 4) {
        assign = lir_narrow_assignment(s[3]);
        const ScExpr *cast = lir_narrow_initializer(lc, s[0], LIR_C_INT, 32, false);
        const ScExpr *read = lir_narrow_cast(lc, cast, LIR_C_INT, 32, false);
        if (assign != nullptr && lir_planar_index(read, iv) && lir_is_f32(read->ty) && lir_trunc_clamps(lc, s) &&
            lir_uses_binding(lir_narrow_cast(lc, assign->binary.rhs, LIR_C_INT, 8, true), s[2]->var.vrp_binding)) {
            input = read->index.base;
        }
    } else return (ScTruncLoop){};
    if (input == nullptr || !lir_planar_index(assign->binary.lhs, iv) ||
        !lir_unsigned_byte(assign->binary.lhs->ty)) return (ScTruncLoop){};
    return (ScTruncLoop){ .input = { input }, .packed = assign->binary.lhs->index.base,
                          .colors = 1, .span = assign->span };
}

static bool lir_is_byte_word(ScLirLower *lc, const ScExpr *e, const ScVrpBinding *value) {
    return lir_uses_binding(lir_narrow_cast(lc, e, LIR_C_INT, 32, true), value);
}

static const ScExpr *lir_match_word_out(ScLirLower *lc, const ScStmt *s, const ScVrpBinding *iv,
                                        const ScVrpBinding *low, const ScVrpBinding *high) {
    const ScExpr *assign = lir_narrow_assignment(s);
    if (assign == nullptr || !lir_planar_index(assign->binary.lhs, iv) ||
        !lir_narrow_type(lc, assign->binary.lhs->ty, LIR_C_INT, 16, false)) return nullptr;
    const ScExpr *bits = lir_narrow_binary(lir_narrow_cast(lc, assign->binary.rhs, LIR_C_INT, 16, false), SC_TOK_PIPE);
    if (bits == nullptr || !lir_is_byte_word(lc, bits->binary.lhs, low)) return nullptr;
    if (high == nullptr) {
        if (!lir_narrow_int(bits->binary.rhs, 0xff00U)) return nullptr;
    } else {
        const ScExpr *shift = lir_narrow_binary(bits->binary.rhs, SC_TOK_LSHIFT);
        if (shift == nullptr || !lir_is_byte_word(lc, shift->binary.lhs, high) ||
            !lir_narrow_int(shift->binary.rhs, 8)) return nullptr;
    }
    return assign->binary.lhs->index.base;
}

static bool lir_selector_uses(const ScExpr *e, const ScVrpBinding *binding) {
    if (e->kind == SC_EXPR_BINARY) {
        return lir_uses_binding(e->binary.lhs, binding) || lir_uses_binding(e->binary.rhs, binding);
    }
    return lir_uses_binding(e, binding);
}

static bool lir_match_rgb_out(ScLirLower *lc, ScTruncLoop *plan, const ScStmt *block,
                              const ScPlanarTransform *loop, const ScVrpBinding *const rgb[3]) {
    if (block == nullptr || block->kind != SC_STMT_BLOCK || block->block.is_unsafe || block->block.count != 4) return false;
    ScStmt *const *s = block->block.stmts;
    const ScExpr *pos = lir_narrow_binary(lir_narrow_initializer(lc, s[0], LIR_C_INT, 64, true), SC_TOK_STAR);
    if (pos == nullptr || !lir_uses_binding(pos->binary.lhs, loop->iv) || !lir_narrow_int(pos->binary.rhs, 3)) return false;
    for (uint8_t c = 0; c < 3; ++c) {
        const ScExpr *assign = lir_narrow_assignment(s[c + 1]);
        if (assign == nullptr) return false;
        const ScExpr *out = assign->binary.lhs;
        if (!lir_planar_subscript(out) || out->ty->kind != SC_TY_PRIM ||
            (out->ty->prim != SC_PRIM_CHAR && out->ty->prim != SC_PRIM_U8)) return false;
        const ScExpr *offset = out->index.index;
        if (c != 0) {
            offset = lir_narrow_binary(offset, SC_TOK_PLUS);
            if (offset == nullptr || !lir_narrow_int(offset->binary.rhs, c)) return false;
            offset = offset->binary.lhs;
        }
        if (!lir_uses_binding(offset, s[0]->var.vrp_binding)) return false;
        if (c == 0) plan->packed = out->index.base;
        if (!lir_uses_binding(out->index.base, plan->packed->vrp_binding)) return false;
        const ScExpr *cast = assign->binary.rhs;
        if (cast->kind != SC_EXPR_CAST || cast->ty->kind != SC_TY_PRIM || cast->ty->prim != out->ty->prim) return false;
        const ScExpr *value = cast->cast.expr;
        if (c == 1) {
            if (!lir_uses_binding(value, rgb[c])) return false;
        } else {
            if (value->kind != SC_EXPR_TERNARY || !lir_uses_binding(value->ternary.then_expr, rgb[2 - c]) ||
                !lir_uses_binding(value->ternary.else_expr, rgb[c])) return false;
            if (c == 0) {
                if (!lir_uniform_condition(lc, loop, value->ternary.cond) ||
                    lir_selector_uses(value->ternary.cond, s[0]->var.vrp_binding)) return false;
                plan->reverse = value->ternary.cond;
            } else {
                const ScExpr *a = plan->reverse, *b = value->ternary.cond;
                /* The two stores must use the same stable selector. */
                if (!lir_same_select_operand(a, b)) return false;
            }
        }
    }
    return true;
}

static bool lir_match_weights(ScLirLower *lc, ScTruncLoop *plan, const ScExpr *value,
                              const ScVrpBinding *const rgb[3]) {
    const ScExpr *shift = lir_narrow_binary(value, SC_TOK_RSHIFT);
    if (shift == nullptr || !lir_narrow_int(shift->binary.rhs, 8)) return false;
    const ScExpr *term = lir_narrow_binary(shift->binary.lhs, SC_TOK_PLUS);
    if (term == nullptr || term->binary.rhs->kind != SC_EXPR_INT || term->binary.rhs->int_lit.val > 255) return false;
    plan->bias = (uint16_t)term->binary.rhs->int_lit.val;
    term = term->binary.lhs;
    unsigned total = 0;
    for (unsigned c = 3; c > 0; --c) {
        const ScExpr *weighted = term;
        if (c > 1) {
            const ScExpr *plus = lir_narrow_binary(term, SC_TOK_PLUS);
            if (plus == nullptr) return false;
            weighted = plus->binary.rhs;
            term = plus->binary.lhs;
        }
        const ScExpr *mul = lir_narrow_binary(weighted, SC_TOK_STAR);
        if (mul == nullptr || !lir_is_byte_word(lc, mul->binary.lhs, rgb[c - 1]) ||
            mul->binary.rhs->kind != SC_EXPR_INT || mul->binary.rhs->int_lit.val > 256) return false;
        plan->weight[c - 1] = (uint16_t)mul->binary.rhs->int_lit.val;
        total += plan->weight[c - 1];
    }
    return total <= 256;
}

static const ScExpr *lir_byte_reduction(ScLirLower *lc, const ScStmt *s, const ScVrpBinding *sample,
                                       const ScVrpBinding *iv, ScLirOp op) {
    const ScExpr *e = s->kind == SC_STMT_EXPR ? s->expr.expr : nullptr;
    if (e == nullptr || e->kind != SC_EXPR_BINARY) return nullptr;
    const ScExpr *dst = e->binary.lhs, *value = e->binary.rhs;
    const ScVrpBinding *acc = dst->vrp_binding;
    LirCTy type = lir_cty_of_type(lc->target, dst->ty);
    if (!lir_uses_binding(dst, acc) || acc == sample || acc == iv || acc->address_taken ||
        dst->ty->is_volatile || type.kind != LIR_C_INT || !type.is_u || lir_lookup_var(lc, dst->ident) == nullptr) {
        return nullptr;
    }
    if (op == LIR_ADD) {
        return e->binary.op == SC_TOK_PLUS_EQ && lir_uses_binding(value, sample) ? dst : nullptr;
    }
    if (e->binary.op != SC_TOK_EQ || value->kind != SC_EXPR_TERNARY) return nullptr;
    const ScExpr *cond = lir_narrow_binary(value->ternary.cond, op == LIR_MIN_I64 ? SC_TOK_LT : SC_TOK_GT);
    return cond != nullptr && lir_uses_binding(cond->binary.lhs, sample) &&
           lir_uses_binding(cond->binary.rhs, acc) && lir_uses_binding(value->ternary.then_expr, sample) &&
           lir_uses_binding(value->ternary.else_expr, acc) ? dst : nullptr;
}

static ScTruncLoop lir_analyze_trunc_loop(ScLirLower *lc, const ScStmt *stmt) {
    ScPlanarTransform loop = { .iv = lir_vector_induction(lc, stmt) };
    const ScStmt *body = stmt->for_s.body;
    if (loop.iv == nullptr || body->kind != SC_STMT_BLOCK || body->block.is_unsafe) return (ScTruncLoop){};
    if (body->block.count != 7) return lir_match_trunc_byte(lc, body, loop.iv);
    ScStmt *const *s = body->block.stmts;
    ScTruncLoop plan = { .colors = 3, .span = s[3]->span };
    const ScVrpBinding *rgb[3];
    for (size_t i = 0; i < 3; ++i) {
        const ScExpr *init = lir_narrow_initializer(lc, s[i], LIR_C_INT, 8, true);
        plan.input[i] = lir_trunc_helper_input(lc, init, loop.iv);
        if (plan.input[i] == nullptr) return (ScTruncLoop){};
        rgb[i] = s[i]->var.vrp_binding;
    }
    if (s[3]->kind != SC_STMT_IF || !lir_uniform_condition(lc, &loop, s[3]->if_s.cond)) return (ScTruncLoop){};
    plan.word_mode = s[3]->if_s.cond;
    const ScStmt *words = s[3]->if_s.then_br;
    if (words->kind != SC_STMT_BLOCK || words->block.is_unsafe || words->block.count != 2) return (ScTruncLoop){};
    plan.words[0] = lir_match_word_out(lc, words->block.stmts[0], loop.iv, rgb[2], rgb[1]);
    plan.words[1] = lir_match_word_out(lc, words->block.stmts[1], loop.iv, rgb[0], nullptr);
    if (plan.words[0] == nullptr || plan.words[1] == nullptr ||
        !lir_match_rgb_out(lc, &plan, s[3]->if_s.else_br, &loop, rgb)) return (ScTruncLoop){};
    const ScExpr *light = lir_narrow_initializer(lc, s[4], LIR_C_INT, 32, true);
    if (!lir_match_weights(lc, &plan, light, rgb)) return (ScTruncLoop){};
    plan.sum = lir_byte_reduction(lc, s[5], s[4]->var.vrp_binding, loop.iv, LIR_ADD);
    plan.peak = lir_byte_reduction(lc, s[6], s[4]->var.vrp_binding, loop.iv, LIR_MAX_I64);
    if (plan.sum == nullptr || plan.peak == nullptr) return (ScTruncLoop){};
    const ScVrpBinding *changed[] = { rgb[0], rgb[1], rgb[2], plan.sum->vrp_binding, plan.peak->vrp_binding };
    for (size_t i = 0; i < sizeof changed / sizeof *changed; ++i) {
        if (lir_selector_uses(plan.word_mode, changed[i]) || lir_selector_uses(plan.reverse, changed[i])) {
            return (ScTruncLoop){};
        }
    }
    return plan;
}

static uint32_t lir_metrics_splat(ScLirLower *lc, uint64_t bits, uint8_t lane_bytes, uint8_t lanes) {
    uint32_t vector = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_VSPLAT, .dst = vector, .a = lir_k(lc, (int64_t)bits),
                              .lane_bytes = lane_bytes, .vector_lanes = lanes });
    return vector;
}

static void lir_metrics_update(ScLirLower *lc, uint32_t state, uint32_t bytes, uint32_t zero,
                               ScLirOp op, uint8_t lanes, ScSpan span) {
    uint32_t *args = nullptr;
    if (op == LIR_ADD && lc->target->arch == SC_ARCH_X86_64) {
        args = sc_arena_alloc_array(lc->arena, uint32_t, 1);
        args[0] = zero;
    }
    lir_emit(lc, (ScLirInst){ .op = op == LIR_ADD ? LIR_VBYTE_SUM_ACC : LIR_VBYTE_EXTREME, .imm = op,
                              .dst = state, .a = state, .b = bytes, .args = args, .arg_count = args != nullptr,
                              .vector_lanes = lanes, .lane_bytes = 1, .mutable_def = true, .location.span = span });
}

static void lir_metrics_merge(ScLirLower *lc, const ScExpr *acc, uint32_t state, ScLirOp op, uint8_t lanes) {
    uint32_t reduced = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = op == LIR_ADD ? LIR_VSUM : LIR_VBYTE_EXTREME_FINISH,
                              .dst = reduced, .a = state, .imm = op, .lane_bytes = 8, .vector_lanes = lanes });
    uint32_t seed = lir_lower_expr(lc, acc), merged = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = op, .dst = merged, .a = seed, .b = reduced, .is_unsigned = true });
    uint32_t slot = lir_lower_lvalue_addr(lc, acc);
    /* Narrow unsigned sums are modular too. Reduce in qwords, then retain
     * exactly the original accumulator width at the scalar boundary. */
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = merged,
                              .size_bytes = lir_scalar_size(lc->target, acc->ty) });
}

static uint32_t lir_pack_shuffle(ScLirLower *lc) {
    static constexpr char mask[32] = {
        0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14, -128, -128, -128, -128,
        0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14, -128, -128, -128, -128,
    };
    uint32_t addr = lir_new_vreg(lc->fn), reg = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_STR_ADDR, .dst = addr,
                              .imm = lir_add_rodata(lc->prog, mask, sizeof mask) });
    lir_emit(lc, (ScLirInst){ .op = LIR_VLOAD, .dst = reg, .a = addr, .size_bytes = 4, .lane_bytes = 4,
                              .vector_lanes = 8 });
    return reg;
}

static uint32_t lir_color_weights(ScLirLower *lc, const ScTruncLoop *plan, const uint32_t color[3],
                                  const uint32_t weights[3], uint32_t bias, uint32_t zero, uint8_t lanes) {
    uint32_t *args = sc_arena_alloc_array(lc->arena, uint32_t, 6);
    for (size_t i = 0; i < 3; ++i) {
        args[i] = color[i];
        args[i + 3] = weights[i];
    }
    uint32_t light = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_VBYTE_WEIGHTED, .dst = light, .a = bias, .b = zero, .args = args, .arg_count = 6,
                              .vector_lanes = lanes, .lane_bytes = 1, .location.span = plan->span });
    return light;
}

static void lir_pack_latch(ScLirLower *lc, const ScExpr *index, uint32_t iv, uint32_t limit,
                            uint8_t lanes, uint32_t body, uint32_t exit) {
    uint32_t next = lir_op2(lc, LIR_ADD, iv, lir_k(lc, lanes));
    uint32_t slot = lir_lower_lvalue_addr(lc, index);
    lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = slot, .b = next, .size_bytes = 8 });
    lir_jnz(lc, lir_op2(lc, LIR_UCMP_LT, next, limit), body, exit);
    lc->cur_bb = exit;
}

static void lir_trunc_version(ScLirLower *lc, const ScTruncLoop *plan, const ScExpr *cond, uint32_t count,
                              uint32_t limit, uint8_t lanes, unsigned layout, bool reverse, uint32_t tail) {
    bool x64 = lc->target->arch == SC_ARCH_X86_64, avx = lc->target->x86_avx2;
    uint8_t colors = plan->colors;
    ScPlanarSlice slices[5] = {};
    for (size_t i = 0; i < colors; ++i) {
        slices[i] = (ScPlanarSlice){ .slice = { .expr = plan->input[i], .bytes = 4 }, .stride = 1 };
    }
    slices[colors] = (ScPlanarSlice){ .slice = { .expr = layout == 4 ? plan->words[0] : plan->packed,
                                              .bytes = layout == 4 ? 2 : 1 },
                                     .stride = layout == 3 ? 3 : 1, .written = true };
    if (layout == 4) {
        slices[colors + 1] = (ScPlanarSlice){ .slice = { .expr = plan->words[1], .bytes = 2 }, .stride = 1, .written = true };
    }
    uint32_t setup = lir_add_bb(lc->fn), body = lir_add_bb(lc->fn), convert = lir_add_bb(lc->fn), exit = lir_add_bb(lc->fn);
    lir_planar_guard(lc, slices, colors + (layout == 4 ? 2 : 1), cond->binary.rhs->member.base, count, setup, tail);
    /* IEEE-754 positive magnitudes are ordered by unsigned bits. Comparing
     * bits rejects NaNs and infinities without executing a speculative FP
     * comparison or conversion on any exceptional input. */
    uint32_t bound = lir_planar_splat(lc, lir_k(lc, UINT32_C(0x4effffff)), lanes);
    uint32_t signless = lir_planar_splat(lc, lir_k(lc, INT32_MAX), lanes);
    uint32_t zero = x64 ? lir_planar_splat(lc, lir_k(lc, 0), lanes) : SC_VREG_NONE;
    uint32_t sum = SC_VREG_NONE, peak = SC_VREG_NONE, bias = SC_VREG_NONE, weights[3] = {};
    if (colors == 3) {
        sum = lir_planar_splat(lc, lir_k(lc, 0), lanes);
        peak = lir_planar_splat(lc, lir_k(lc, 0), lanes);
        bias = lir_planar_splat(lc, lir_k(lc, plan->bias * UINT32_C(0x00010001)), lanes);
        for (size_t i = 0; i < 3; ++i) {
            weights[i] = lir_planar_splat(lc, lir_k(lc, plan->weight[i] * UINT32_C(0x00010001)), lanes);
        }
    }
    uint32_t even = SC_VREG_NONE, odd = SC_VREG_NONE;
    if (layout == 3 && x64) {
        if (avx) even = lir_pack_shuffle(lc);
        else {
            even = lir_metrics_splat(lc, UINT64_C(0xffffff), 8, 2);
            odd = lir_metrics_splat(lc, UINT64_C(0xffffff000000), 8, 2);
        }
    }

    lir_jmp(lc, body);
    lc->cur_bb = body;
    lc->fn->blocks[body].simd_body = true;
    uint32_t iv = lir_lower_expr(lc, cond->binary.lhs);
    uint32_t *src = sc_arena_alloc_array(lc->arena, uint32_t, colors);
    for (size_t i = 0; i < colors; ++i) {
        src[i] = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_VF32_INDEX_LOAD, .dst = src[i], .a = slices[i].slice.base, .b = iv,
                                  .size_bytes = 4, .lane_bytes = 4,
                                  .vector_lanes = lanes, .vector_float = true, .location.span = plan->span });
    }
    uint32_t outside = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_VF32_OUTSIDE_I32, .dst = outside, .a = bound, .b = signless,
                              .args = src, .arg_count = colors, .vector_lanes = lanes, .location.span = plan->span });
    lir_jnz(lc, outside, exit, convert);

    lc->cur_bb = convert;
    lc->fn->blocks[convert].simd_body = true;
    uint32_t byte[3];
    for (size_t i = 0; i < colors; ++i) {
        byte[i] = lir_new_vreg(lc->fn);
        lir_emit(lc, (ScLirInst){ .op = LIR_VTRUNC_BYTE, .dst = byte[i], .a = src[i], .b = zero,
                                  .lane_bytes = 1, .vector_lanes = lanes, .location.span = plan->span });
    }
    uint32_t *args = sc_arena_alloc_array(lc->arena, uint32_t, 5);
    bool bgr = reverse || layout == 4;
    args[0] = byte[bgr ? 2 : 0];
    if (colors == 3) {
        args[1] = byte[1];
        args[2] = byte[bgr ? 0 : 2];
    }
    size_t argc = colors;
    if (layout == 4) args[argc++] = slices[colors + 1].slice.base;
    if (even != SC_VREG_NONE) args[argc++] = even;
    if (odd != SC_VREG_NONE) args[argc++] = odd;
    lir_emit(lc, (ScLirInst){ .op = LIR_VPIXEL_STORE, .a = slices[colors].slice.base, .b = iv, .imm = (int64_t)layout,
                              .args = args, .arg_count = argc, .vector_lanes = lanes, .location.span = plan->span });
    if (colors == 3) {
        uint32_t light = lir_color_weights(lc, plan, byte, weights, bias, zero, lanes);
        lir_metrics_update(lc, sum, light, zero, LIR_ADD, lanes, plan->span);
        lir_metrics_update(lc, peak, light, zero, LIR_MAX_I64, lanes, plan->span);
    }
    lir_pack_latch(lc, cond->binary.lhs, iv, limit, lanes, body, exit);
    if (colors == 3) {
        lir_metrics_merge(lc, plan->sum, sum, LIR_ADD, lanes);
        lir_metrics_merge(lc, plan->peak, peak, LIR_MAX_I64, lanes);
    }
    if (avx) lir_emit(lc, (ScLirInst){ .op = LIR_VZEROUPPER });
    lir_jmp(lc, tail);
}

static void lir_lower_trunc_loop(ScLirLower *lc, const ScTruncLoop *plan, const ScStmt *stmt, uint32_t tail) {
    sc_lir_mark(lc->fn, SC_LIR_BYTE_METRICS);
    const ScExpr *cond = stmt->for_s.cond;
    uint8_t lanes = sc_lir_vector_bytes(lc->target) / 4;
    uint32_t count = lir_lower_expr(lc, cond->binary.rhs);
    uint32_t limit = lir_planar_entry(lc, count, lanes, tail);
    if (plan->colors == 1) {
        lir_trunc_version(lc, plan, cond, count, limit, lanes, 1, false, tail);
        return;
    }
    uint32_t words = lir_add_bb(lc->fn), bytes = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_lower_expr(lc, plan->word_mode), words, bytes);
    lc->cur_bb = words;
    lir_trunc_version(lc, plan, cond, count, limit, lanes, 4, true, tail);

    lc->cur_bb = bytes;
    uint32_t bgr = lir_add_bb(lc->fn), rgb = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_lower_expr(lc, plan->reverse), bgr, rgb);
    lc->cur_bb = bgr;
    lir_trunc_version(lc, plan, cond, count, limit, lanes, 3, true, tail);
    lc->cur_bb = rgb;
    lir_trunc_version(lc, plan, cond, count, limit, lanes, 3, false, tail);
}

static bool lir_lower_byte_metrics(ScLirLower *lc, const ScStmt *stmt, uint32_t tail) {
    const ScVrpBinding *iv_binding = lir_vector_induction(lc, stmt);
    const ScStmt *loop = stmt->for_s.body;
    if (iv_binding == nullptr || loop->kind != SC_STMT_BLOCK || loop->block.is_unsafe ||
        loop->block.count < 2 || loop->block.count > 4) return false;
    ScStmt *const *s = loop->block.stmts;
    const ScExpr *sample = lir_narrow_initializer(lc, s[0], LIR_C_INT, 8, true);
    if (!lir_planar_index(sample, iv_binding) || !lir_unsigned_byte(sample->ty)) return false;

    static const ScLirOp ops[] = { LIR_ADD, LIR_MIN_I64, LIR_MAX_I64 };
    const ScExpr *acc[3] = {};
    for (size_t i = 1; i < loop->block.count; ++i) {
        size_t k = 0;
        const ScExpr *dst = nullptr;
        for (; k < 3; ++k) {
            dst = lir_byte_reduction(lc, s[i], s[0]->var.vrp_binding, iv_binding, ops[k]);
            if (dst != nullptr) break;
        }
        if (dst == nullptr || acc[k] != nullptr) return false;
        for (size_t j = 0; j < 3; ++j) {
            if (acc[j] != nullptr && lir_uses_binding(dst, acc[j]->vrp_binding)) return false;
        }
        acc[k] = dst;
    }

    uint8_t lanes = sc_lir_vector_bytes(lc->target);
    sc_lir_mark(lc->fn, SC_LIR_BYTE_METRICS);
    const ScExpr *cond = stmt->for_s.cond;
    uint32_t count = lir_lower_expr(lc, cond->binary.rhs);
    uint32_t limit = lir_planar_entry(lc, count, lanes, tail);
    uint32_t setup = lir_add_bb(lc->fn), body = lir_add_bb(lc->fn), exit = lir_add_bb(lc->fn);
    ScPlanarSlice src = { .slice = { .expr = sample->index.base, .bytes = 1 }, .stride = 1 };
    lir_planar_guard(lc, &src, 1, cond->binary.rhs->member.base, count, setup, tail);
    uint32_t zero = acc[0] != nullptr && lc->target->arch == SC_ARCH_X86_64
                  ? lir_planar_splat(lc, lir_k(lc, 0), lanes / 4) : SC_VREG_NONE;
    uint32_t state[3];
    for (size_t i = 0; i < 3; ++i) {
        if (acc[i] == nullptr) continue;
        state[i] = lir_metrics_splat(lc, ops[i] == LIR_MIN_I64 ? UINT64_MAX : 0, 8, lanes / 8);
    }
    lir_jmp(lc, body);
    lc->cur_bb = body;
    lc->fn->blocks[body].simd_body = true;
    uint32_t iv = lir_lower_expr(lc, cond->binary.lhs);
    uint32_t data = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_VLOAD, .dst = data, .a = lir_vector_address(lc, &src.slice, iv),
                              .lane_bytes = 1, .size_bytes = 1, .vector_lanes = lanes, .location.span = sample->span });
    for (size_t i = 0; i < 3; ++i) {
        if (acc[i] != nullptr) lir_metrics_update(lc, state[i], data, zero, ops[i], lanes, s[0]->span);
    }
    lir_pack_latch(lc, cond->binary.lhs, iv, limit, lanes, body, exit);
    for (size_t i = 0; i < 3; ++i) {
        if (acc[i] != nullptr) lir_metrics_merge(lc, acc[i], state[i], ops[i], lanes);
    }
    if (lc->target->x86_avx2) lir_emit(lc, (ScLirInst){ .op = LIR_VZEROUPPER });
    lir_jmp(lc, tail);
    return true;
}

static void lir_lower_vector_loop(ScLirLower *lc, const ScStmt *stmt, uint32_t tail_bb) {
    if (lir_lower_narrow_loop(lc, stmt, tail_bb)) return;
    if (lir_lower_byte_loop(lc, stmt, tail_bb)) return;
    if (lir_lower_byte_metrics(lc, stmt, tail_bb)) return;
    if (lir_lower_planar_transform(lc, stmt, tail_bb)) return;
    ScVectorLoop loop = {};
    const ScVectorExpr *plan = lir_analyze_vector_loop(lc, stmt, &loop);
    if (plan == nullptr) return;
    sc_lir_mark(lc->fn, SC_LIR_VECTORS);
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

/* Scalar byte loops can check an extent once and run the in-bounds prefix.
 * This also handles overlapping copies: writes before a failed check are
 * observable, and the comparison loop can stop before reaching that check. */
typedef struct ScByteWindow {
    const ScExpr *count;
    const ScExpr *cursor;
    const ScExpr *access[2];
    const ScExpr *start[2];
    const ScExpr *compare;
    const ScExpr *step;
    const ScStmt *copy;
} ScByteWindow;

static bool lir_window_local(const ScLirLower *lc, const ScExpr *e) {
    return e != nullptr && e->kind == SC_EXPR_IDENT && e->vrp_binding != nullptr &&
           !e->vrp_binding->address_taken && !e->vrp_binding->written_in_defer &&
           !e->ty->is_volatile && lir_lookup_var(lc, e->ident) != nullptr;
}

static bool lir_window_size(const ScLirLower *lc, const ScExpr *e) {
    return e != nullptr && e->ty != nullptr && sc_type_is_integer(e->ty) &&
           lir_is_unsigned(lc->target, e->ty) && lir_scalar_size(lc->target, e->ty) == 8;
}

static bool lir_window_name(const ScExpr *e, const ScVrpBinding *binding) {
    return e != nullptr && e->kind == SC_EXPR_IDENT && e->vrp_binding == binding;
}

static bool lir_window_zero(const ScStmt *decl) {
    return decl != nullptr && decl->kind == SC_STMT_VAR && !decl->var.is_static &&
           decl->var.vrp_binding != nullptr && !decl->var.vrp_binding->address_taken &&
           !decl->var.resolved_type->is_volatile && decl->var.init != nullptr &&
           decl->var.init->kind == SC_EXPR_INT && decl->var.init->int_lit.val == 0;
}

static const ScExpr *lir_window_offset(const ScLirLower *lc, const ScExpr *access,
                                       const ScVrpBinding *cursor) {
    if (access == nullptr || access->kind != SC_EXPR_INDEX || access->ty->is_volatile ||
        access->ty->kind != SC_TY_PRIM || !sc_type_is_integer(access->ty) ||
        !lir_is_unsigned(lc->target, access->ty) || lir_scalar_size(lc->target, access->ty) != 1) return nullptr;
    const ScExpr *base = access->index.base, *index = access->index.index;
    if (!lir_window_local(lc, base) || base->ty->kind != SC_TY_SLICE ||
        !lir_window_size(lc, index) || index->kind != SC_EXPR_BINARY || index->binary.op != SC_TOK_PLUS) {
        return nullptr;
    }
    const ScExpr *left = index->binary.lhs, *right = index->binary.rhs;
    const ScExpr *start = lir_window_name(left, cursor) ? right :
                          lir_window_name(right, cursor) ? left : nullptr;
    if (!lir_window_local(lc, start) || !lir_window_size(lc, start) || start->vrp_binding == cursor) {
        return nullptr;
    }
    return start;
}

static const ScStmt *lir_window_statement(const ScStmt *s) {
    if (s != nullptr && s->kind == SC_STMT_BLOCK && s->block.count == 1 && !s->block.is_unsafe) {
        return s->block.stmts[0];
    }
    return s;
}

static ScByteWindow lir_find_byte_window(const ScLirLower *lc, const ScStmt *loop) {
    ScByteWindow plan = {};
    bool copy = loop->kind == SC_STMT_FOR;
    const ScStmt *decl = copy ? loop->for_s.init : lc->loops.preceding_statement;
    if (lc->in_unsafe || lc->loops.guarded_index_count != 0 || !lir_window_zero(decl)) return plan;
    const ScVrpBinding *iv = decl->var.vrp_binding;
    const ScStmt *body = lir_window_statement(copy ? loop->for_s.body : loop->while_s.body);
    const ScExpr *cond = copy ? loop->for_s.cond : loop->while_s.cond;
    if (body == nullptr || body->kind != SC_STMT_EXPR || cond == nullptr ||
        cond->kind != SC_EXPR_BINARY) return plan;
    const ScExpr *pair;
    if (copy) {
        plan.copy = body;
        plan.step = loop->for_s.step;
        pair = body->expr.expr;
        if (pair->kind != SC_EXPR_BINARY || pair->binary.op != SC_TOK_EQ) return (ScByteWindow){};
    } else {
        if (cond->binary.op != SC_TOK_AMPAMP) return plan;
        pair = cond->binary.rhs;
        cond = cond->binary.lhs;
        if (pair->kind != SC_EXPR_BINARY || pair->binary.op != SC_TOK_EQEQ) return plan;
        plan.compare = pair;
        plan.step = body->expr.expr;
    }
    if (plan.step == nullptr || plan.step->kind != SC_EXPR_UNARY || plan.step->unary.op != SC_TOK_PLUSPLUS ||
        !lir_window_name(plan.step->unary.operand, iv) || cond->kind != SC_EXPR_BINARY ||
        cond->binary.op != SC_TOK_LT || !lir_window_name(cond->binary.lhs, iv) ||
        !lir_window_size(lc, cond->binary.lhs) || !lir_window_local(lc, cond->binary.rhs) ||
        !lir_window_size(lc, cond->binary.rhs) || cond->binary.rhs->vrp_binding == iv) {
        return (ScByteWindow){};
    }
    plan.cursor = cond->binary.lhs;
    plan.count = cond->binary.rhs;
    plan.access[0] = pair->binary.lhs;
    plan.access[1] = pair->binary.rhs;
    if (plan.access[0]->kind == SC_EXPR_INDEX && plan.access[1]->kind == SC_EXPR_INDEX &&
        plan.access[0]->index.bounds_elided && plan.access[1]->index.bounds_elided) return (ScByteWindow){};
    for (size_t j = 0; j < 2; ++j) {
        plan.start[j] = lir_window_offset(lc, plan.access[j], iv);
        if (plan.start[j] == nullptr) return (ScByteWindow){};
    }
    return plan;
}

static uint32_t lir_window_min(ScLirLower *lc, uint32_t a, uint32_t b) {
    uint32_t dst = lir_new_vreg(lc->fn);
    lir_emit(lc, (ScLirInst){ .op = LIR_MIN_I64, .dst = dst, .a = a, .b = b, .is_unsigned = true });
    return dst;
}

static uint32_t lir_window_extent(ScLirLower *lc, const ScExpr *slice, const ScExpr *offset, uint32_t *base) {
    uint32_t ptr, len;
    lir_lower_slice_pair(lc, slice, &ptr, &len);
    uint32_t start = lir_lower_expr(lc, offset);
    /* The integer address is dereferenced only inside the checked prefix. */
    *base = lir_op2(lc, LIR_ADD, ptr, start);
    uint32_t remaining = lir_op2(lc, LIR_SUB, len, start);
    uint32_t fits = lir_op2(lc, LIR_UCMP_LE, start, len);
    uint32_t mask = lir_op2(lc, LIR_SUB, lir_k(lc, 0), fits);
    return lir_op2(lc, LIR_AND, remaining, mask);
}

static uint32_t lir_window_load(ScLirLower *lc, uint32_t addr, ScSpan span) {
    uint32_t reg = lir_new_vreg(lc->fn);
    lc->span = span;
    lir_emit(lc, (ScLirInst){ .op = LIR_LOAD, .dst = reg, .a = addr, .size_bytes = 1, .is_unsigned = true });
    return reg;
}

static bool lir_lower_byte_window(ScLirLower *lc, const ScStmt *loop) {
    ScByteWindow plan = lir_find_byte_window(lc, loop);
    if (plan.count == nullptr) return false;
    sc_lir_mark(lc->fn, SC_LIR_BYTE_WINDOWS);
    if (plan.copy != nullptr) {
        ++lc->scope_depth;
        lir_lower_stmt(lc, loop->for_s.init);
    }
    uint32_t count = lir_lower_expr(lc, plan.count);
    uint32_t base[2], extent[2];
    uint32_t limit = count;
    for (size_t j = 0; j < 2; ++j) {
        extent[j] = lir_window_extent(lc, plan.access[j]->index.base, plan.start[j], &base[j]);
        limit = lir_window_min(lc, limit, extent[j]);
    }
    uint32_t head = lir_add_bb(lc->fn), body = lir_add_bb(lc->fn);
    uint32_t exhausted = lir_add_bb(lc->fn), exit = lir_add_bb(lc->fn);
    lir_jmp(lc, head);
    lc->cur_bb = head;
    uint32_t cursor = lir_lower_expr(lc, plan.cursor);
    lir_jnz(lc, lir_op2(lc, LIR_UCMP_LT, cursor, limit), body, exhausted);

    lc->cur_bb = body;
    ScSpan saved = lc->span;
    uint32_t a = lir_op2(lc, LIR_ADD, base[0], cursor);
    uint32_t b = lir_op2(lc, LIR_ADD, base[1], cursor);
    if (plan.compare != nullptr) {
        uint32_t advance = lir_add_bb(lc->fn);
        uint32_t left = lir_window_load(lc, a, plan.access[0]->span);
        uint32_t right = lir_window_load(lc, b, plan.access[1]->span);
        lc->span = plan.compare->span;
        lir_jnz(lc, lir_op2(lc, LIR_CMP_EQ, left, right), advance, exit);
        lc->cur_bb = advance;
    } else {
        uint32_t value = lir_window_load(lc, b, plan.access[1]->span);
        lc->span = plan.copy->span;
        lir_emit(lc, (ScLirInst){ .op = LIR_STORE, .a = a, .b = value, .size_bytes = 1 });
    }
    lc->span = saved;
    (void)lir_lower_expr(lc, plan.step);
    lir_jmp(lc, head);

    /* On exhaustion, limit < count identifies the first invalid iteration.
     * A mismatch jumps directly to exit, so a later invalid access can
     * neither trap early nor discard writes from earlier iterations. */
    lc->cur_bb = exhausted;
    uint32_t fail = lir_add_bb(lc->fn);
    lir_jnz(lc, lir_op2(lc, LIR_CMP_EQ, limit, count), exit, fail);
    lc->cur_bb = fail;

    /* Ordinary native lowering evaluates comparisons left to right and
     * checks the source of a scalar assignment before its destination. */
    size_t first = plan.copy != nullptr ? 1 : 0;
    size_t second = 1 - first;
    size_t failing = first;
    if (plan.access[first]->index.bounds_elided) {
        failing = second;
    } else if (!plan.access[second]->index.bounds_elided) {
        lc->span = plan.access[first]->span;
        lir_trap_unless(lc, lir_op2(lc, LIR_UCMP_LT, cursor, extent[first]));
        failing = second;
    }
    lc->span = plan.access[failing]->span;
    lir_emit(lc, (ScLirInst){ .op = LIR_TRAP });
    lc->span = saved;
    lir_jmp(lc, exit);
    lc->cur_bb = exit;
    if (plan.copy != nullptr) {
        while (lc->var_count > 0 && lc->vars[lc->var_count - 1].scope_depth == lc->scope_depth) {
            --lc->var_count;
        }
        --lc->scope_depth;
    }
    return true;
}

typedef struct ScLookahead {
    const ScExpr *access[8];
    size_t count;
} ScLookahead;

/* Return the remaining-length guard on the path into a loop or past a
 * rejecting if. The subtraction is modular until the first read succeeds. */
static const ScExpr *lir_lookahead_condition(const ScLirLower *lc, const ScStmt *previous) {
    if (previous == nullptr || previous->kind != SC_STMT_IF || previous->if_s.else_br != nullptr) return nullptr;
    const ScStmt *body = lir_window_statement(previous->if_s.then_br);
    if (body == nullptr || body->kind != SC_STMT_RETURN) return nullptr;
    const ScExpr *cond = previous->if_s.cond;
    if (cond->kind == SC_EXPR_BINARY && cond->binary.op == SC_TOK_PIPEPIPE) {
        const ScExpr *other = cond->binary.rhs;
        /* Accept the common pair of rejecting range comparisons. On the
         * false path the second comparison must not modify the first range. */
        if (other->kind != SC_EXPR_BINARY || other->binary.op != SC_TOK_GT ||
            !lir_window_local(lc, other->binary.lhs)) return nullptr;
        const ScExpr *sub = other->binary.rhs;
        if (sub->kind != SC_EXPR_BINARY || sub->binary.op != SC_TOK_MINUS ||
            !lir_window_local(lc, sub->binary.rhs)) return nullptr;
        const ScExpr *len = sub->binary.lhs;
        if (len->kind != SC_EXPR_MEMBER || len->member.is_arrow ||
            !lir_window_local(lc, len->member.base) || len->member.base->ty->kind != SC_TY_SLICE) return nullptr;
        cond = cond->binary.lhs;
    }
    return cond;
}

static bool lir_collect_lookahead(ScLirLower *lc, const ScExpr *e, const ScExpr *slice, const ScExpr *cursor,
                                  uint64_t extent, ScLookahead *plan) {
    if (!sc_recursion_enter(lc->diag, e->span)) return false;
    bool ok = false;
    if (e->kind == SC_EXPR_CAST) {
        ok = lir_collect_lookahead(lc, e->cast.expr, slice, cursor, extent, plan);
    } else if (e->kind == SC_EXPR_BINARY && e->binary.op == SC_TOK_PIPE) {
        ok = lir_collect_lookahead(lc, e->binary.lhs, slice, cursor, extent, plan) &&
             lir_collect_lookahead(lc, e->binary.rhs, slice, cursor, extent, plan);
    } else if (e->kind == SC_EXPR_BINARY && e->binary.op == SC_TOK_LSHIFT &&
               e->binary.rhs->kind == SC_EXPR_INT) {
        ok = lir_collect_lookahead(lc, e->binary.lhs, slice, cursor, extent, plan);
    } else if (e->kind == SC_EXPR_INDEX && !e->ty->is_volatile &&
               lir_window_name(e->index.base, slice->vrp_binding) &&
               plan->count < sizeof plan->access / sizeof *plan->access) {
        const ScExpr *index = e->index.index;
        if (plan->count == 0) {
            ok = lir_window_name(index, cursor->vrp_binding);
        } else {
            ok = index->kind == SC_EXPR_BINARY && index->binary.op == SC_TOK_PLUS &&
                 lir_window_size(lc, index) && lir_window_name(index->binary.lhs, cursor->vrp_binding) &&
                 index->binary.rhs->kind == SC_EXPR_INT && index->binary.rhs->int_lit.val < extent;
        }
        if (ok) plan->access[plan->count++] = e;
    }
    sc_recursion_leave(lc->diag);
    return ok;
}

static void lir_lower_lookahead(ScLirLower *lc, const ScStmt *stmt, const ScExpr *guard, ScTokKind op) {
    ScLookahead plan = {};
    if (!lc->in_unsafe && lc->loops.guarded_index_count == 0 && stmt->kind == SC_STMT_VAR && !stmt->var.is_static &&
        stmt->var.init != nullptr && guard != nullptr && guard->kind == SC_EXPR_BINARY && guard->binary.op == op) {
        const ScExpr *remaining = guard->binary.lhs, *extent = guard->binary.rhs;
        if (remaining->kind == SC_EXPR_BINARY && remaining->binary.op == SC_TOK_MINUS &&
            lir_window_size(lc, remaining) && extent->kind == SC_EXPR_INT && extent->int_lit.val != 0) {
            const ScExpr *len = remaining->binary.lhs, *cursor = remaining->binary.rhs;
            if (len->kind == SC_EXPR_MEMBER && !len->member.is_arrow &&
                strcmp(sc_intern_str(lc->intern, len->member.field), "len") == 0 &&
                lir_window_local(lc, len->member.base) && len->member.base->ty->kind == SC_TY_SLICE &&
                lir_window_local(lc, cursor) && lir_window_size(lc, cursor) &&
                !lir_collect_lookahead(lc, stmt->var.init, len->member.base, cursor, extent->int_lit.val, &plan)) {
                plan.count = 0;
            }
        }
    }
    if (plan.count < 2) {
        lir_lower_stmt(lc, stmt);
        return;
    }
    /* Native evaluation visits the first load before the later loads. Its
     * successful check establishes cursor < len, so len - cursor >= extent
     * is now a mathematical bound on every constant lookahead. */
    lc->loops.guarded_indices = plan.access + 1;
    lc->loops.guarded_index_count = plan.count - 1;
    lir_lower_stmt(lc, stmt);
    lc->loops.guarded_indices = nullptr;
    lc->loops.guarded_index_count = 0;
}

/* ---------------------------------------------------------------------------
 * Loop-pattern interface (lir_lower.h).
 * ------------------------------------------------------------------------- */

bool lir_loop_lower_whole(ScLirLower *lc, const ScStmt *loop, ScLirLoopPlan *plan) {
    if (lir_lower_byte_window(lc, loop)) return true;
    if (loop->kind == SC_STMT_WHILE) {
        lc->loops.preceding_statement = nullptr;
        return false;
    }
    plan->trunc = lir_analyze_trunc_loop(lc, loop);
    return plan->trunc.colors == 0 && !lc->loops.in_guarded_pack && lir_lower_guarded_pack(lc, loop);
}

void lir_loop_lower_fast_path(ScLirLower *lc, const ScStmt *loop, const ScLirLoopPlan *plan, uint32_t scalar_bb) {
    if (plan->trunc.colors != 0) lir_lower_trunc_loop(lc, &plan->trunc, loop, scalar_bb);
    else if (lc->loops.guarded_index_count == 0) lir_lower_vector_loop(lc, loop, scalar_bb);
}

void lir_loop_lower_while_body(ScLirLower *lc, const ScStmt *loop) {
    const ScStmt *outer_body = lc->loops.lookahead_body;
    const ScExpr *outer_guard = lc->loops.lookahead_guard;
    lc->loops.lookahead_body = loop->while_s.body;
    lc->loops.lookahead_guard = loop->while_s.cond;
    lir_lower_stmt(lc, loop->while_s.body);
    lc->loops.lookahead_body = outer_body;
    lc->loops.lookahead_guard = outer_guard;
}

void lir_loop_lower_statements(ScLirLower *lc, const ScStmt *s) {
    const ScStmt *preceding = lc->loops.preceding_statement;
    for (size_t i = 0; i < s->block.count; ++i) {
        const ScStmt *stmt = s->block.stmts[i];
        lc->loops.preceding_statement = stmt->kind == SC_STMT_WHILE && i > 0 ? s->block.stmts[i - 1] : nullptr;
        lir_debug_after_declaration(lc, stmt);
        if (i == 0 && lc->loops.lookahead_body == s) {
            lir_lower_lookahead(lc, stmt, lc->loops.lookahead_guard, SC_TOK_GT_EQ);
        } else {
            const ScExpr *guard = i == 0 ? nullptr : lir_lookahead_condition(lc, s->block.stmts[i - 1]);
            lir_lower_lookahead(lc, stmt, guard, SC_TOK_LT);
        }
    }
    lc->loops.preceding_statement = preceding;
}

bool lir_loop_index_proven(const ScLirLower *lc, const ScExpr *index) {
    for (size_t i = 0; i < lc->loops.guarded_index_count; ++i) {
        if (lc->loops.guarded_indices[i] == index) return true;
    }
    return false;
}
