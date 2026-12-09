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
    const ScStmt *decl = copy ? loop->for_s.init : lc->preceding_statement;
    if (lc->in_unsafe || lc->guarded_index_count != 0 || !lir_window_zero(decl)) return plan;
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
    lc->fn->has_byte_windows = true;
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
    if (!lc->in_unsafe && lc->guarded_index_count == 0 && stmt->kind == SC_STMT_VAR && !stmt->var.is_static &&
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
    lc->guarded_indices = plan.access + 1;
    lc->guarded_index_count = plan.count - 1;
    lir_lower_stmt(lc, stmt);
    lc->guarded_indices = nullptr;
    lc->guarded_index_count = 0;
}
