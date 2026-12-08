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
    lc->fn->has_byte_metrics = true;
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
    lc->fn->has_byte_metrics = true;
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
