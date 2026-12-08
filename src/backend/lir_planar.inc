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
    lc->fn->has_vectors = true;
    lc->fn->has_planar_vectors = true;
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

    lc->in_guarded_pack = true;
    lc->guarded_indices = plan.indices;
    lc->guarded_index_count = plan.index_count;
    lir_lower_stmt_impl(lc, stmt);
    lir_jmp(lc, done);
    lc->guarded_indices = nullptr;
    lc->guarded_index_count = 0;
    lc->cur_bb = checked;
    lir_lower_stmt_impl(lc, stmt);
    lir_jmp(lc, done);
    lc->cur_bb = done;
    lc->in_guarded_pack = false;
    return true;
}
