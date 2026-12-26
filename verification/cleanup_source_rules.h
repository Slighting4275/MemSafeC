#ifndef MSC_VERIFICATION_CLEANUP_SOURCE_RULES_H
#define MSC_VERIFICATION_CLEANUP_SOURCE_RULES_H

/* Exact admitted C23 bodies from the preprocessing inputs used to build
 * the release objects. Calls to allocation, AST constructors, diagnostics
 * and symbol lookup have the contracts described in FRONTEND_CLEANUP.md.
 */
static bool cleanup_body(const char *unit, const char *signature, const char *body) {
    const char *start = strstr(unit, signature);
    if (start == nullptr) return false;
    Source source = {.next = start};
    return need(&source, signature) && need(&source, body);
}

static bool verify_cleanup_stack(const char *unit) {
    return cleanup_body(unit, "void sc_exits_push(ScExitStack *st, ScExitAction action) {",
        "if (st->count >= st->cap) {"
        "size_t nc = st->cap == 0 ? 16 : st->cap * 2;"
        "ScExitAction *ne = realloc(st->entries, nc * sizeof *ne);"
        "if (ne == nullptr) abort(); st->entries = ne; st->cap = nc; }"
        "st->entries[st->count++] = action; }") &&
        cleanup_body(unit, "void sc_exits_pop(ScExitStack *st, uint32_t depth) {",
        "while (st->count > 0 && st->entries[st->count - 1].depth >= depth) st->count--; }") &&
        cleanup_body(unit, "ScExitStack sc_exits_snapshot(const ScExitStack *st, ScArena *arena) {",
        "ScExitStack copy = {.count = st->count, .cap = st->count};"
        "if (st->count > 0) {"
        "copy.entries = ((ScExitAction *)sc_arena_calloc_aligned((arena), (st->count), sizeof(ScExitAction), alignof(ScExitAction)));"
        "memcpy(copy.entries, st->entries, st->count * sizeof *copy.entries); } return copy; }");
}

static bool verify_cleanup_planner(const char *unit) {
    return cleanup_body(unit, "typedef enum ScExitKind : uint8_t {",
        "SC_EXIT_DEFER, SC_EXIT_DROP, SC_EXIT_ARENA, } ScExitKind;") &&
        cleanup_body(unit, "ScExitPlan sc_exits_plan(const ScExitStack *st, ScArena *arena, uint32_t target_depth, bool with_arenas) {",
        "size_t first = st->count;"
        "while (first > 0 && st->entries[first - 1].depth > target_depth) first--;"
        "ScExitPlan plan = {}; if (first == st->count) return plan;"
        "plan.actions = ((ScExitAction *)sc_arena_calloc_aligned((arena), (st->count - first), sizeof(ScExitAction), alignof(ScExitAction)));"
        "size_t end = st->count; while (end > first) { size_t begin = end;"
        "uint32_t depth = st->entries[end - 1].depth;"
        "while (begin > first && st->entries[begin - 1].depth == depth) begin--;"
        "static constexpr ScExitKind order[3] = {SC_EXIT_DEFER, SC_EXIT_DROP, SC_EXIT_ARENA};"
        "for (size_t k = 0; k < 3; ++k) {"
        "if (order[k] == SC_EXIT_ARENA && !with_arenas) continue;"
        "for (size_t i = end; i > begin; --i) {"
        "if (st->entries[i - 1].kind == order[k]) plan.actions[plan.count++] = st->entries[i - 1];"
        "} } end = begin; } return plan; }");
}

static bool verify_cleanup_guard(const char *unit) {
    return cleanup_body(unit, "typedef enum ScExitOwns : uint8_t {",
        "SC_OWNS_UNKNOWN, SC_OWNS_YES, SC_OWNS_NO, SC_OWNS_MAYBE, } ScExitOwns;") &&
        cleanup_body(unit, "ScDropPlan sc_exit_drop_plan(const ScExitAction *action) {",
        "if (action->returned || action->owns == SC_OWNS_NO) return (ScDropPlan){.guard = SC_DROP_SKIP};"
        "const ScType *type = action->type;"
        "ScDropPlan plan = {.guard = SC_DROP_ALWAYS, .full_body = action->drop,"
        ".native_body = action->drop_destructors, .native_call = action->glue,};"
        "if (action->owns == SC_OWNS_MAYBE) {"
        "plan.guard = action->overwrite ? SC_DROP_SAVED_FLAG : SC_DROP_SCOPE_FLAG;"
        "plan.flag = action->overwrite ? action->overwrite_guard : action->name; }"
        "if (plan.native_call != nullptr && type->kind == SC_TY_PTR) plan.native_nonnull = plan.native_call->call.args[0];"
        "if (plan.full_body != nullptr) return plan;"
        "if (type->kind == SC_TY_PTR && type->ptr.is_owned) { const ScType *inner = type->ptr.inner;"
        "if (inner->kind == SC_TY_STRUCT && inner->record->drop_ptr_fn != SC_SYM_NONE) {"
        "plan.short_drop = SC_SHORT_DROP_HANDLE; plan.destructor = inner->record->drop_ptr_fn; }"
        "else if (inner->kind == SC_TY_STRUCT && inner->record->drop_fn != SC_SYM_NONE) {"
        "plan.short_drop = SC_SHORT_DROP_POINTER_VALUE; plan.destructor = inner->record->drop_fn; }"
        "else if (inner->kind == SC_TY_PRIM && inner->prim == SC_PRIM_VOID) {"
        "plan.short_drop = SC_SHORT_DROP_POINTER_FREE; }"
        "else { plan.short_drop = SC_SHORT_DROP_POINTER_SIZED; } }"
        "else if (type->kind == SC_TY_SLICE && type->slice.is_owned) { plan.short_drop = SC_SHORT_DROP_SLICE; }"
        "else if (type->kind == SC_TY_STRUCT && type->record->drop_fn != SC_SYM_NONE) {"
        "plan.short_drop = SC_SHORT_DROP_RECORD_VALUE; plan.destructor = type->record->drop_fn; } return plan; }");
}

static bool verify_cleanup_move(const char *unit) {
    return cleanup_body(unit, "typedef enum ScMoveState : uint8_t {",
        "SC_MV_UNREACHABLE = 0, SC_MV_UNINIT, SC_MV_INIT, SC_MV_MOVED, SC_MV_DROPPED, SC_MV_MAYBE_UNINIT, } ScMoveState;") &&
        cleanup_body(unit, "static ScMoveState sc_mv_join(ScMoveState a, ScMoveState b) {",
        "if (a == SC_MV_UNREACHABLE) return b; if (b == SC_MV_UNREACHABLE) return a; if (a == b) return a;"
        "if ((a == SC_MV_MOVED && b == SC_MV_INIT) || (a == SC_MV_INIT && b == SC_MV_MOVED)) { return SC_MV_MOVED; }"
        "return SC_MV_MAYBE_UNINIT; }") &&
        cleanup_body(unit, "static ScMoveState sc_mv_join_may(ScMoveState a, ScMoveState b) {",
        "if (a == SC_MV_INIT || b == SC_MV_INIT) return SC_MV_INIT; return sc_mv_join(a, b); }") &&
        cleanup_body(unit, "static void sc_record_owns(ScExitAction *a, ScMoveState must, ScMoveState may) {",
        "if (must == SC_MV_UNREACHABLE) return;"
        "ScExitOwns now = must == SC_MV_INIT ? SC_OWNS_YES : (may == SC_MV_INIT ? SC_OWNS_MAYBE : SC_OWNS_NO);"
        "if (a->owns == SC_OWNS_UNKNOWN) a->owns = now; else if (a->owns != now) a->owns = SC_OWNS_MAYBE; }") &&
        cleanup_body(unit, "static void sc_transfer_stmt(const ScMirFunc *fn, const ScMirStmt *s, ScMoveState *st, ScDiagEngine *diag) {",
        "switch (s->kind) {"
        "case SC_MIR_INIT: if (s->dst.local < fn->local_count) { st[s->dst.local] = SC_MV_INIT; } break;"
        "case SC_MIR_WRITE_PLACE: if (s->dst.local < fn->local_count && s->dst.field_depth == 0 && !s->dst.has_index) { st[s->dst.local] = SC_MV_INIT; } break;"
        "case SC_MIR_READ_PLACE: if (diag != nullptr) { sc_check_local_readable(diag, fn, st, s->src.local, s->span); } break;"
        "case SC_MIR_MOVE: if (diag != nullptr) { sc_check_local_readable(diag, fn, st, s->src.local, s->span); sc_check_partial_move(diag, fn, s); }"
        "if (s->src.local < fn->local_count) { st[s->src.local] = SC_MV_MOVED; }"
        "if (s->dst.local < fn->local_count) { st[s->dst.local] = SC_MV_INIT; } break;"
        "case SC_MIR_TAKE: if (diag != nullptr) { sc_check_local_readable(diag, fn, st, s->src.local, s->span); }"
        "if (s->dst.local < fn->local_count) { st[s->dst.local] = SC_MV_INIT; } break;"
        "case SC_MIR_BORROW: if (diag != nullptr) { sc_check_local_readable(diag, fn, st, s->src.local, s->span); }"
        "if (s->dst.local < fn->local_count) { st[s->dst.local] = SC_MV_INIT; } break;"
        "case SC_MIR_COPY_BORROW: if (s->dst.local < fn->local_count) { st[s->dst.local] = SC_MV_INIT; } break;"
        "case SC_MIR_DEREF_READ: if (diag != nullptr) { sc_check_local_readable(diag, fn, st, s->src.local, s->span); } break;"
        "case SC_MIR_DEREF_WRITE: if (diag != nullptr) { sc_check_local_readable(diag, fn, st, s->dst.local, s->span); } break;"
        "case SC_MIR_CALL: if (s->dst.local < fn->local_count) { st[s->dst.local] = SC_MV_INIT; } break;"
        "case SC_MIR_DROP: if (s->exit_action != nullptr && s->exit_action->overwrite) break;"
        "if (s->dst.local < fn->local_count && st[s->dst.local] != SC_MV_UNREACHABLE) { st[s->dst.local] = SC_MV_DROPPED; } break;"
        "case SC_MIR_NULL_CHECK: case SC_MIR_ASSUME_NONNULL: case SC_MIR_ASSUME_NULL: case SC_MIR_TAG_CHECK:"
        "case SC_MIR_ASSUME_TAG: case SC_MIR_RESET_TAG: case SC_MIR_ARENA_ENTER: case SC_MIR_ARENA_EXIT:"
        "case SC_MIR_ARENA_RESET: case SC_MIR_ARENA_FREE: case SC_MIR_BOUNDS_CHECK: case SC_MIR_RETURN_VAL:"
        "case SC_MIR_REF: case SC_MIR_NONNULL_STORE: break; } }") &&
        cleanup_body(unit, "static void sc_transfer_block(const ScMirFunc *fn, const ScMirBlock *bb, ScMoveState *st, ScDiagEngine *diag) {",
        "for (size_t i = 0; i < bb->stmt_count; ++i) sc_transfer_stmt(fn, &bb->stmts[i], st, diag); }") &&
        cleanup_body(unit, "static void sc_moves_fixpoint(const ScMirFunc *fn, ScMoveState (*join)(ScMoveState, ScMoveState),",
        "ScMoveState *in_st, ScMoveState *out_st, ScMoveState *tmp) {"
        "size_t n_blocks = fn->block_count; size_t n_locals = fn->local_count;"
        "for (size_t l = 0; l < n_locals; ++l) in_st[l] = fn->locals[l].is_static ? SC_MV_INIT : SC_MV_UNINIT;"
        "bool changed = true; while (changed) { changed = false;"
        "for (size_t b = 0; b < n_blocks; ++b) { const ScMirBlock *bb = &fn->blocks[b]; if (b > 0) {"
        "memset(tmp, SC_MV_UNREACHABLE, n_locals * sizeof(ScMoveState));"
        "for (size_t p = 0; p < bb->pred_count; ++p) { uint32_t pid = bb->preds[p];"
        "for (size_t l = 0; l < n_locals; ++l) { tmp[l] = join(tmp[l], out_st[pid * n_locals + l]); } }"
        "memcpy(&in_st[b * n_locals], tmp, n_locals * sizeof(ScMoveState)); }"
        "else { memcpy(tmp, &in_st[0], n_locals * sizeof(ScMoveState)); }"
        "sc_transfer_block(fn, bb, tmp, nullptr);"
        "if (memcmp(&out_st[b * n_locals], tmp, n_locals * sizeof(ScMoveState)) != 0) {"
        "memcpy(&out_st[b * n_locals], tmp, n_locals * sizeof(ScMoveState)); changed = true; } } } }");
}

static bool verify_cleanup_annotations(const char *unit) {
    return cleanup_body(unit, "static void sc_mark_drop_flags(const ScMirFunc *fn) {",
        "size_t n_locals = fn->local_count; bool *flagged = calloc(n_locals, sizeof(bool));"
        "if (flagged == nullptr) abort(); bool any = false;"
        "for (size_t b = 0; b < fn->block_count; ++b) { const ScMirBlock *bb = &fn->blocks[b];"
        "for (size_t i = 0; i < bb->stmt_count; ++i) { const ScMirStmt *s = &bb->stmts[i];"
        "if (s->kind != SC_MIR_DROP || s->exit_action == nullptr) continue;"
        "if (s->exit_action->overwrite && s->dst.field_depth != 0) continue;"
        "if (s->dst.local >= n_locals || s->exit_action->owns != SC_OWNS_MAYBE) continue;"
        "if (fn->locals[s->dst.local].decl == nullptr) continue;"
        "flagged[s->dst.local] = true; any = true; } }"
        "if (any) { for (size_t l = 0; l < n_locals; ++l) { if (!flagged[l]) continue;"
        "if (fn->locals[l].is_param) ((ScParam *)fn->locals[l].decl)->drop_flag = true;"
        "else ((ScStmt *)fn->locals[l].decl)->var.drop_flag = true; }"
        "for (size_t b = 0; b < fn->block_count; ++b) { const ScMirBlock *bb = &fn->blocks[b];"
        "for (size_t i = 0; i < bb->stmt_count; ++i) { const ScMirStmt *s = &bb->stmts[i];"
        "if (s->origin == nullptr) continue;"
        "if (s->kind == SC_MIR_MOVE && s->src.local < n_locals && flagged[s->src.local] &&"
        "s->src.field_depth == 0 && !s->src.has_deref && !s->src.has_index) { s->origin->clears_drop_flag = true; }"
        "else if (s->kind == SC_MIR_WRITE_PLACE && s->dst.local < n_locals && flagged[s->dst.local] &&"
        "s->dst.field_depth == 0 && !s->dst.has_deref && !s->dst.has_index) {"
        "s->origin->sets_drop_flag = true; ScExitAction *overwrite = s->origin->binary.overwrite;"
        "if (overwrite != nullptr && overwrite->overwrite_store != nullptr) { overwrite->overwrite_store->sets_drop_flag = true; } } } } }"
        "free(flagged); }") &&
        cleanup_body(unit, "static void sc_check_moves_func(ScDiagEngine *diag, const ScMirFunc *fn) {",
        "if (fn->block_count == 0 || fn->local_count == 0) { return; }"
        "size_t n_blocks = fn->block_count; size_t n_locals = fn->local_count;"
        "ScMoveState *in_st = calloc(n_blocks * n_locals, sizeof(ScMoveState));"
        "ScMoveState *out_st = calloc(n_blocks * n_locals, sizeof(ScMoveState));"
        "ScMoveState *may_in = calloc(n_blocks * n_locals, sizeof(ScMoveState));"
        "ScMoveState *tmp = calloc(n_locals, sizeof(ScMoveState)); ScMoveState *may = calloc(n_locals, sizeof(ScMoveState));"
        "if (in_st == nullptr || out_st == nullptr || may_in == nullptr || tmp == nullptr || may == nullptr) { abort(); }"
        "sc_moves_fixpoint(fn, sc_mv_join_may, may_in, out_st, tmp);"
        "memset(out_st, 0, n_blocks * n_locals * sizeof(ScMoveState));"
        "sc_moves_fixpoint(fn, sc_mv_join, in_st, out_st, tmp);"
        "for (size_t b = 0; b < n_blocks; ++b) { const ScMirBlock *bb = &fn->blocks[b];"
        "memcpy(tmp, &in_st[b * n_locals], n_locals * sizeof(ScMoveState));"
        "memcpy(may, &may_in[b * n_locals], n_locals * sizeof(ScMoveState));"
        "for (size_t i = 0; i < bb->stmt_count; ++i) { const ScMirStmt *s = &bb->stmts[i];"
        "if (s->kind == SC_MIR_DROP && s->drop_phase == SC_MIR_DROP_CAPTURED) continue;"
        "if (sc_is_field_drop(s)) { sc_record_owns(s->exit_action, SC_MV_INIT, SC_MV_INIT); continue; }"
        "if (s->kind == SC_MIR_DROP && s->exit_action != nullptr && s->dst.local < n_locals) {"
        "sc_record_owns(s->exit_action, tmp[s->dst.local], may[s->dst.local]); }"
        "else if (s->kind == SC_MIR_DROP && s->exit_action != nullptr && s->exit_action->overwrite) {"
        "sc_record_owns(s->exit_action, SC_MV_INIT, SC_MV_INIT); }"
        "if (s->kind == SC_MIR_DROP && s->exit_action != nullptr && s->exit_action->in_value &&"
        "s->exit_action->owns != SC_OWNS_NO && s->exit_action->owns != SC_OWNS_UNKNOWN) {"
        "sc_diag_emit(diag, SC_DIAG_ERROR, \"SC0309\", s->span,"
        "\"an assignment that drops the value it overwrites must be a statement of its own\", nullptr, 0,"
        "\"the old value is dropped after the store, which needs a statement to run in\","
        "\"assign in its own statement, then use the variable\"); }"
        "if (s->kind == SC_MIR_WRITE_PLACE) sc_check_field_write(diag, fn, s, tmp);"
        "sc_transfer_stmt(fn, s, tmp, diag); sc_transfer_stmt(fn, s, may, nullptr); } }"
        "sc_mark_drop_flags(fn); free(in_st); free(out_st); free(may_in); free(tmp); free(may); }");
}

static bool verify_cleanup_construction(const char *unit) {
    return cleanup_body(unit, "static ScExitPlan sc_exit_plan_here(ScTypeChecker *tc, uint32_t target, bool jump, ScSpan span) {",
        "ScExitPlan plan = sc_exits_plan(&tc->exits, tc->ctx->arena, target, jump);"
        "sc_exit_mark_shadowed(tc, plan.actions, plan.count); sc_exit_check_plan(tc, plan, span); return plan; }") &&
        cleanup_body(unit, "static void sc_exit_mark_shadowed(const ScTypeChecker *tc, ScExitAction *actions, size_t count) {",
        "for (size_t i = 0; i < count; ++i) { if (actions[i].kind != SC_EXIT_DROP) continue;"
        "const ScSymEntry *sym = sc_lookup_sym(tc, actions[i].name);"
        "if(sym!=nullptr&&sym->name!=actions[i].name)sym=sc_lookup_sym(tc,sym->name);"
        "actions[i].shadowed = sym == nullptr || sym->scope_depth != actions[i].depth; } }") &&
        cleanup_body(unit, "static void sc_exit_check_plan(ScTypeChecker *tc, ScExitPlan plan, ScSpan span) {",
        "for (uint32_t i = 0; i < plan.count; ++i) { if (plan.actions[i].kind != SC_EXIT_DROP || !plan.actions[i].shadowed) continue;"
        "char msg[160]; snprintf(msg, sizeof msg,"
        "\"leaving these scopes drops `%s`, which an inner variable of the same name hides here; rename one\","
        "sc_intern_str(tc->ctx->intern, plan.actions[i].name));"
        "sc_diag_error(tc->ctx->diag, \"SC0235\", span, msg); return; } }") &&
        cleanup_body(unit, "static ScStmt *sc_overwrite_block(ScTypeChecker *tc, ScExpr *assign) {",
        "ScExpr *lhs = assign->binary.lhs; ScType *ty = lhs->ty; ScSpan span = assign->span;"
        "ScSymId tmp = sc_intern(tc->ctx->intern, \"_sc_new\"); ScSymId old = sc_intern(tc->ctx->intern, \"_sc_old\");"
        "ScStmt *stmts[4]; size_t n = 0; stmts[n++] = sc_glue_var(tc, tmp, ty, assign->binary.rhs); ScExpr *place = lhs;"
        "if (sc_place_behind_pointer(lhs)) { ScSymId slot = sc_intern(tc->ctx->intern, \"_sc_slot\");"
        "ScExpr *address = sc_glue_address_of(tc, lhs); stmts[n++] = sc_glue_var(tc, slot, address->ty, address);"
        "place = sc_glue_new_expr(tc, SC_EXPR_UNARY, ty, span);"
        "place->unary = (typeof(place->unary)){.op = SC_TOK_STAR, .operand = sc_glue_ident(tc, slot, address->ty, span)}; }"
        "stmts[n++] = sc_glue_var(tc, old, ty, place);"
        "ScExpr *store = sc_glue_binary(tc, SC_TOK_EQ, place, sc_glue_ident(tc, tmp, ty, span), ty);"
        "ScExitAction *drop = assign->binary.overwrite; drop->overwrite_store = store;"
        "stmts[n++] = sc_glue_expr_stmt(tc, store); ScStmt *block = sc_glue_block(tc, stmts, n, span);"
        "block->exit = (ScExitPlan){.actions = drop, .count = 1};"
        "if (lhs->kind == SC_EXPR_IDENT) { ScType *flag_type = tc->ctx->ty_bool;"
        "ScSymId flag = sc_drop_flag_name(tc->ctx->intern, lhs->ident);"
        "drop->overwrite_guard = sc_intern(tc->ctx->intern, \"_sc_was_live\");"
        "ScStmt *guarded[] = {stmts[0],"
        "sc_glue_var(tc, drop->overwrite_guard, flag_type, sc_glue_ident(tc, flag, flag_type, span)),"
        "sc_glue_var(tc, old, ty, sc_glue_borrow(tc, place)), stmts[n - 1],};"
        "drop->guarded_overwrite = sc_glue_block(tc, guarded, sizeof guarded / sizeof guarded[0], span);"
        "drop->guarded_overwrite->exit = block->exit; } return block; }");
}

static bool verify_cleanup_fields(const char *unit) {
    return cleanup_body(unit, "static ScStmt *sc_drop_record_fields(ScTypeChecker *tc, ScExpr *place,",
        "const ScSymId *path, size_t count, bool frees) {"
        "bool arrow = place->ty->kind == SC_TY_PTR;"
        "const ScStructInfo *record = arrow ? place->ty->ptr.inner->record : place->ty->record;"
        "size_t capacity = record->field_count > 0 ? record->field_count : 1;"
        "ScStmt **drops = ((ScStmt * *)sc_arena_calloc_aligned((tc->ctx->arena), (capacity), sizeof(ScStmt *), alignof(ScStmt *)));"
        "size_t n = 0; for (size_t i = record->field_count; i-- > 0;) {"
        "const ScStructField *field = &record->fields[i]; if (!sc_type_is_owned(field->type)) continue;"
        "bool selected = count > 0 && field->name == path[count - 1]; if (selected && count == 1) continue;"
        "ScExpr *member = sc_glue_new_expr(tc, SC_EXPR_MEMBER, field->type, place->span);"
        "member->member = (typeof(member->member)){.base = place, .field = field->name, .is_arrow = arrow};"
        "ScStmt *drop = selected ? sc_drop_record_fields(tc, member, path, count - 1, frees)"
        ": sc_drop_place(tc, member, field->type, frees, 0); if (drop == nullptr) continue;"
        "if (field->is_union_variant) { const ScStructField *tag = &record->fields[record->tag_field_idx];"
        "ScExpr *tag_value = sc_glue_new_expr(tc, SC_EXPR_MEMBER, tag->type, place->span);"
        "tag_value->member = (typeof(tag_value->member)){.base = place, .field = tag->name, .is_arrow = arrow};"
        "ScExpr *when = sc_glue_int(tc, field->when_val, tag->type, place->span);"
        "drop = sc_glue_if(tc, sc_glue_binary(tc, SC_TOK_EQEQ, tag_value, when, tc->ctx->ty_bool), drop); }"
        "drops[n++] = drop; } return n == 0 && count > 0 ? nullptr : sc_glue_block(tc, drops, n, place->span); }");
}

static bool verify_cleanup_registration(const char *unit) {
    return cleanup_body(unit, "static void sc_pop_scope(ScTypeChecker *tc) {",
        "sc_exits_pop(&tc->exits, tc->scope_depth);"
        "while (tc->owned_lifetime != nullptr && tc->owned_lifetime->scope_depth == tc->scope_depth) {"
        "tc->owned_lifetime = tc->owned_lifetime->prev; }"
        "while (tc->sym_count > 0 && tc->syms[tc->sym_count - 1].scope_depth == tc->scope_depth) { tc->sym_count--; }"
        "if (tc->scope_depth > 0) { tc->scope_depth--; } }") &&
        cleanup_body(unit, "static void sc_exit_push_drop(ScTypeChecker *tc, ScSymId name, ScType *ty, const void *decl, ScSpan span) {",
        "if (!sc_type_is_owned(ty)) return; ScExitAction action = sc_make_drop_action(tc, name, ty, span);"
        "action.decl = decl; sc_exits_push(&tc->exits, action); }");
}

/* These are dispatch sites in the existing large type-checking functions.
 * Their callers' conditions, including the validity of the target and the
 * preceding expression and declaration checks, remain premises.
 */
static bool verify_cleanup_edges(const char *unit) {
    const char *stmt = strstr(unit, "static void sc_check_stmt_impl(ScTypeChecker *tc, ScStmt *s) {");
    if (stmt == nullptr) return false;
    return cleanup_body(stmt, "case SC_STMT_BLOCK: {",
        "tc->scope_depth++; for (size_t i = 0; i < s->block.count; ++i) { sc_check_stmt(tc, s->block.stmts[i]); }"
        "bool body = tc->function != nullptr && s == tc->function->func.body;"
        "s->exit = sc_exit_plan_here(tc, body ? tc->param_depth - 1 : tc->scope_depth - 1, false, s->span);"
        "sc_pop_scope(tc); break; }") &&
        cleanup_body(stmt, "case SC_STMT_WHILE:",
        "case SC_STMT_DO_WHILE: { (void)sc_check_expr(tc, s->while_s.cond);"
        "uint32_t outer_break = tc->break_depth, outer_continue = tc->continue_depth;"
        "tc->break_depth = tc->continue_depth = tc->scope_depth; sc_check_stmt(tc, s->while_s.body);"
        "tc->break_depth = outer_break; tc->continue_depth = outer_continue; break; }") &&
        cleanup_body(stmt, "case SC_STMT_FOR: {",
        "tc->scope_depth++; sc_check_stmt(tc, s->for_s.init); (void)sc_check_expr(tc, s->for_s.cond);"
        "(void)sc_check_expr(tc, s->for_s.step);"
        "uint32_t outer_break = tc->break_depth, outer_continue = tc->continue_depth;"
        "tc->break_depth = tc->continue_depth = tc->scope_depth; sc_check_stmt(tc, s->for_s.body);"
        "tc->break_depth = outer_break; tc->continue_depth = outer_continue;"
        "s->exit = sc_exit_plan_here(tc, tc->scope_depth - 1, false, s->span); sc_pop_scope(tc); break; }") &&
        cleanup_body(stmt, "s->exit = sc_exit_plan_here(tc, tc->param_depth - 1, true, s->span);",
        "if (s->ret.expr != nullptr && s->ret.expr->kind == SC_EXPR_IDENT) {"
        "for (uint32_t i = 0; i < s->exit.count; ++i) { ScExitAction *a = &s->exit.actions[i];"
        "if (a->kind == SC_EXIT_DROP && a->name == s->ret.expr->ident) { a->returned = true; break; } } } break; }") &&
        cleanup_body(stmt, "case SC_STMT_DEFER: {",
        "bool was_deferred = tc->in_defer; uint32_t outer_break = tc->break_depth, outer_continue = tc->continue_depth;"
        "tc->function->func.has_defer = true; tc->in_defer = true;"
        "tc->break_depth = tc->continue_depth = (4294967295U);"
        "sc_check_stmt(tc, s->defer_s.body);"
        "tc->break_depth = outer_break; tc->continue_depth = outer_continue;"
        "tc->in_defer = was_deferred;"
        "ScOwnedLifetime *lifetime = ((ScOwnedLifetime *)sc_arena_calloc_aligned((tc->ctx->arena), 1, sizeof(ScOwnedLifetime), alignof(ScOwnedLifetime)));"
        "*lifetime = (ScOwnedLifetime){.scope_depth = tc->scope_depth, .prev = tc->owned_lifetime};"
        "tc->owned_lifetime = lifetime;"
        "sc_exits_push(&tc->exits, (ScExitAction){.kind = SC_EXIT_DEFER, .stmt = s->defer_s.body, .depth = tc->scope_depth}); break; }") &&
        cleanup_body(stmt, "case SC_STMT_ARENA:",
        "s->arena_s.parent_arena = tc->current_arena; tc->current_arena = s;"
        "sc_exits_push(&tc->exits, (ScExitAction){.kind = SC_EXIT_ARENA, .stmt = s, .depth = tc->scope_depth + 1});"
        "sc_check_stmt(tc, s->arena_s.body); sc_exits_pop(&tc->exits, tc->scope_depth + 1);"
        "tc->current_arena = s->arena_s.parent_arena; break;") &&
        cleanup_body(stmt, "case SC_STMT_BREAK:",
        "case SC_STMT_CONTINUE: { uint32_t target = s->kind == SC_STMT_BREAK ? tc->break_depth : tc->continue_depth;"
        "if (target != (4294967295U)) s->exit = sc_exit_plan_here(tc, target, true, s->span);"
        "else if (tc->in_defer) { sc_diag_error(tc->ctx->diag, \"SC0221\", s->span, \"break or continue cannot leave a defer body\"); } break; }") &&
        cleanup_body(stmt, "const ScStmt *arena = jump->arena;",
        "while (arena != nullptr && arena != label->arena) arena = arena->arena_s.parent_arena;"
        "const ScJumpScope *scope = jump->scope;"
        "while(scope!=nullptr&&scope->depth>label->scope_depth)scope=scope->parent;"
        "if (label->scope_depth > jump->scope_depth || scope != label->scope || arena != label->arena) {"
        "sc_diag_error(diag, \"SC0221\", jump->stmt->span, \"goto cannot jump into a nested block or arena scope (Q9)\"); }"
        "const ScOwnedLifetime *lifetime = jump->owned_lifetime;"
        "while (lifetime != nullptr && lifetime->scope_depth > label->scope_depth) lifetime = lifetime->prev;"
        "if (lifetime != label->owned_lifetime) { sc_diag_error(diag, \"SC0221\", jump->stmt->span,"
        "\"goto cannot cross an owned variable's declaration in a surviving scope\"); }"
        "jump->stmt->goto_s.target_arena = label->arena; jump->stmt->goto_s.target_depth = label->scope_depth;"
        "jump->stmt->exit = sc_exits_plan(&jump->exits, tc.ctx->arena, label->scope_depth, true);"
        "sc_exit_check_plan(&tc, jump->stmt->exit, jump->stmt->span);");
}

static bool verify_cleanup_lir(const char *unit) {
    return cleanup_body(unit, "static void lir_lower_arena_exit(ScLirLower *lc, const ScExitAction *a) {",
        "const ScLirArenaRegion *region = lc->arena_region;"
        "while (region != nullptr && region->stmt != a->stmt) region = region->prev;"
        "if (region == nullptr) { sc_diag_error(lc->diag, \"SC0807\", a->stmt->span, \"native arena exit has no active region\");"
        "lc->unsupported = true; return; } lir_free_arena_chain(lc, region); lc->arena_region = region->prev; }") &&
        cleanup_body(unit, "static void lir_lower_exit(ScLirLower *lc, const ScExitPlan *plan) {",
        "const ScLirArenaRegion *saved_region = lc->arena_region;"
        "for (uint32_t i = 0; i < plan->count; ++i) { const ScExitAction *a = &plan->actions[i];"
        "switch (a->kind) { case SC_EXIT_DEFER: lir_lower_stmt(lc, a->stmt); break;"
        "case SC_EXIT_DROP: { ScDropPlan drop = sc_exit_drop_plan(a); if (drop.guard == SC_DROP_SKIP) break;"
        "if (drop.guard == SC_DROP_ALWAYS) { lir_lower_drop(lc, &drop); break; }"
        "ScSymId name = drop.guard == SC_DROP_SCOPE_FLAG ? sc_drop_flag_name(lc->intern, drop.flag) : drop.flag;"
        "const ScLirVar *flag = lir_lookup_var(lc, name); if (flag == nullptr) abort();"
        "uint32_t live = lir_new_vreg(lc->fn);"
        "lir_emit(lc, (ScLirInst){.op = LIR_LOAD, .dst = live, .a = flag->slot_vreg,"
        ".size_bytes = flag->size_bytes, .is_unsigned = true});"
        "uint32_t drop_bb = lir_add_bb(lc->fn); uint32_t done_bb = lir_add_bb(lc->fn);"
        "lir_jnz(lc, live, drop_bb, done_bb); lc->cur_bb = drop_bb;"
        "lir_lower_drop(lc, &drop); lir_jmp(lc, done_bb); lc->cur_bb = done_bb; break; }"
        "case SC_EXIT_ARENA: lir_lower_arena_exit(lc, a); break; } } lc->arena_region = saved_region; }") &&
        cleanup_body(unit, "static void lir_finish_temporary_drops(ScLirLower *lc, const ScTemporaryDrop *plan, size_t saved) {",
        "if (plan == nullptr) return; ScLirDebugScope *scope = lc->debug_scope; lc->debug_scope = nullptr;"
        "for (; plan != nullptr; plan = plan->next) {"
        "if (plan->drop_destructors != nullptr) lir_lower_stmt(lc, plan->drop_destructors); }"
        "lc->debug_scope = scope; lc->var_count = saved; }") &&
        cleanup_body(unit, "static uint32_t lir_lower_full_expr(ScLirLower *lc, const ScExpr *e) {",
        "const ScTemporaryDrop *plan = e->temporary_drops;"
        "size_t saved = lir_begin_temporary_drops(lc, plan); uint32_t value = lir_lower_expr(lc, e);"
        "lir_finish_temporary_drops(lc, plan, saved); return value; }");
}

static bool verify_cleanup_emitter(const char *unit) {
    return cleanup_body(unit, "static void sc_emit_exit(ScEmitter *em, const ScExitPlan *plan) {",
        "for (uint32_t i = 0; i < plan->count; ++i) { const ScExitAction *a = &plan->actions[i];"
        "switch (a->kind) { case SC_EXIT_DEFER: sc_emit_stmt(em, a->stmt); break;"
        "case SC_EXIT_DROP: { ScDropPlan drop = sc_exit_drop_plan(a); if (drop.guard == SC_DROP_SKIP) break;"
        "bool tested = drop.guard != SC_DROP_ALWAYS; if (tested) { sc_indent(em);"
        "fprintf(em->out, \"if (%s%s) {\\n\", drop.guard == SC_DROP_SCOPE_FLAG ? \"_sc_live_\" : \"\","
        "sc_intern_str(em->intern, drop.flag)); em->indent++; }"
        "if (drop.full_body != nullptr) sc_emit_stmt(em, drop.full_body); else sc_emit_short_drop(em, a->name, &drop);"
        "if (tested) { em->indent--; sc_indent(em); fputs(\"}\\n\", em->out); } break; }"
        "case SC_EXIT_ARENA: sc_indent(em);"
        "fprintf(em->out, \"sc_rt_arena_free(&_sc_arena_%s);\\n\", sc_intern_str(em->intern, a->stmt->arena_s.name)); break; } } }") &&
        cleanup_body(unit, "static void sc_emit_temporary_drops(ScEmitter *em, const ScTemporaryDrop *plan) {",
        "for (; plan != nullptr; plan = plan->next) sc_emit_stmt(em, plan->drop); }");
}

#endif
