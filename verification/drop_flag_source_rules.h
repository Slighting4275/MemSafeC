#ifndef MSC_VERIFICATION_DROP_FLAG_SOURCE_RULES_H
#define MSC_VERIFICATION_DROP_FLAG_SOURCE_RULES_H

/* These rules admit production-preprocessed C23 bodies. The symbol-table,
 * memory allocation, AST construction and expression/lowering contracts
 * are the premises described in FRONTEND_DROP_FLAGS.md. */
static bool verify_flag_exit_helpers(const char *unit) {
    return cleanup_body(unit, "ScSymId sc_drop_flag_name(ScInterner *intern, ScSymId name) {",
        "static constexpr char prefix[] = \"_sc_live_\";"
        "const char *base = sc_intern_str(intern, name); size_t base_len = sc_intern_len(intern, name);"
        "size_t len = sizeof prefix - 1 + base_len; char *text = malloc(len); if (text == nullptr) abort();"
        "memcpy(text, prefix, sizeof prefix - 1); memcpy(text + sizeof prefix - 1, base, base_len);"
        "ScSymId flag = sc_intern_n(intern, text, len); free(text); return flag; }") &&
        cleanup_body(unit, "void sc_exits_free(ScExitStack *st) {",
        "free(st->entries); *st = (ScExitStack){}; }");
}

static bool verify_flag_move_helpers(const char *unit) {
    return cleanup_body(unit, "static void sc_check_local_readable(ScDiagEngine *diag, const ScMirFunc *fn,",
        "const ScMoveState *st, uint32_t loc, ScSpan span) {"
        "if (loc == SC_LOCAL_NONE || loc >= fn->local_count) return;"
        "if (fn->locals[loc].is_temp) return;"
        "if (st[loc] == SC_MV_MOVED) { ScDiagLabel lbl = { .span = fn->locals[loc].span,"
        ".message = \"value declared here\", .is_primary = false, };"
        "sc_diag_emit(diag, SC_DIAG_ERROR, \"SC0302\", span, \"use of moved _Owned value\", &lbl, 1,"
        "\"ownership of this value was previously transferred\","
        "\"avoid using the value after moving it, or borrow it instead\"); }"
        "else if (st[loc] == SC_MV_UNINIT || st[loc] == SC_MV_MAYBE_UNINIT) {"
        "sc_diag_error(diag, \"SC0301\", span, \"use of possibly uninitialized variable\"); }"
        "else if (st[loc] == SC_MV_DROPPED) { sc_diag_error(diag, \"SC0303\", span, \"use of dropped value\"); } }") &&
        cleanup_body(unit, "static void sc_check_partial_move(ScDiagEngine *diag, const ScMirFunc *fn, const ScMirStmt *s) {",
        "if (s->src.local >= fn->local_count || s->src.field_depth == 0 || s->src.has_deref) return;"
        "const ScType *root = fn->locals[s->src.local].type;"
        "if (root == nullptr || root->kind != SC_TY_STRUCT || !sc_type_is_owned(root)) return;"
        "sc_diag_error(diag, \"SC0306\", s->span,"
        "\"cannot move an owned field out of a struct that drops its fields; empty the field with _Take\"); }") &&
        cleanup_body(unit, "static void sc_check_field_write(ScDiagEngine *diag, const ScMirFunc *fn, const ScMirStmt *s,",
        "const ScMoveState *must) { uint32_t loc = s->dst.local;"
        "if (loc >= fn->local_count || s->dst.field_depth == 0 || s->dst.has_deref || s->dst.has_index ||"
        "!sc_type_is_owned(s->value_type)) return; ScMoveState now = must[loc];"
        "if (now == SC_MV_INIT || now == SC_MV_UNREACHABLE) return;"
        "bool uninit = now == SC_MV_UNINIT || now == SC_MV_MAYBE_UNINIT;"
        "sc_diag_emit(diag, SC_DIAG_ERROR, uninit ? \"SC0301\" : \"SC0302\", s->span,"
        "uninit ? \"writing an owned field of a struct that may be uninitialized\""
        ": \"writing an owned field of a struct that may have been moved\", nullptr, 0,"
        "\"the struct is not dropped, so the value written here would leak\", \"assign the whole struct instead\"); }") &&
        cleanup_body(unit, "bool sc_check_moves(ScDiagEngine *diag, const ScMirProgram *prog) {",
        "for (size_t i = 0; i < prog->func_count; ++i) { sc_check_moves_func(diag, &prog->funcs[i]); }"
        "return !sc_diag_has_errors(diag); }");
}

static bool verify_flag_overwrite_selector(const char *unit) {
    return cleanup_body(unit, "static inline const ScStmt *sc_overwrite_body(const ScStmt *s) {",
        "const ScStmt *body = s->expr.overwrite; if (body == nullptr) return nullptr;"
        "const ScExitAction *drop = &body->exit.actions[0];"
        "if (drop->owns == SC_OWNS_MAYBE) return drop->guarded_overwrite;"
        "return drop->owns == SC_OWNS_YES ? body : nullptr; }");
}

static bool verify_flag_native_helpers(const char *unit) {
    return cleanup_body(unit, "static void lir_store_drop_flag(ScLirLower *lc, ScSymId name, bool live) {",
        "const ScLirVar *v = lir_lookup_var(lc, sc_drop_flag_name(lc->intern, name));"
        "if (v == nullptr) abort(); uint32_t k = lir_new_vreg(lc->fn);"
        "lir_emit(lc, (ScLirInst){.op = LIR_CONST, .dst = k, .imm = live ? 1 : 0});"
        "lir_emit(lc, (ScLirInst){.op = LIR_STORE, .a = v->slot_vreg, .b = k, .size_bytes = v->size_bytes}); }") &&
        cleanup_body(unit, "static void lir_declare_drop_flag(ScLirLower *lc, ScSymId name, ScSpan span, bool live, bool is_static) {",
        "ScType *ty = lc->sema->ty_bool; uint8_t width = lir_scalar_size(lc->target, ty); uint32_t slot, offset = 0;"
        "if (is_static) { offset = lir_alloc_data(lc->prog, lc->diag, span, width, width);"
        "if (offset == (4294967295U)) { lc->unsupported = true; return; } lc->prog->data[offset] = live;"
        "slot = lir_new_vreg(lc->fn); lir_emit(lc, (ScLirInst){.op = LIR_DATA_ADDR, .dst = slot, .imm = offset}); }"
        "else { slot = lir_typed_alloca(lc, ty, width, width); }"
        "ScSymId flag = sc_drop_flag_name(lc->intern, name); lir_push_var(lc, flag, slot, width);"
        "lir_debug_var(lc, flag, ty, span, slot, false, is_static, offset, true);"
        "if (!is_static) lir_store_drop_flag(lc, name, live); }") &&
        cleanup_body(unit, "uint32_t lir_lower_expr(ScLirLower *lc, const ScExpr *e) {",
        "if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) return SC_VREG_NONE;"
        "if (!lc->unsupported && e->ty != nullptr && e->ty->kind == SC_TY_BITINT && e->ty->bitint.bits > 64) {"
        "lc->unsupported = true; sc_diag_error(lc->diag, \"SC0806\", e->span,"
        "\"_BitInt wider than 64 bits is not supported by the native backend; build with the C backend\"); }"
        "ScSpan saved = lc->span; if (e->span.file_id != SC_FILE_NONE) lc->span = e->span;"
        "lir_note_volatile(lc->fn, e);"
        "if (e->kind == SC_EXPR_IDENT && e->clears_drop_flag) lir_store_drop_flag(lc, e->ident, false);"
        "uint32_t result = lir_lower_expr_impl(lc, e);"
        "if (e->sets_drop_flag && e->kind == SC_EXPR_BINARY && e->binary.lhs->kind == SC_EXPR_IDENT) {"
        "lir_store_drop_flag(lc, e->binary.lhs->ident, true); }"
        "lc->span = saved; sc_recursion_leave(lc->diag); return result; }") &&
        cleanup_body(unit, "uint32_t lir_lower_lvalue_addr(ScLirLower *lc, const ScExpr *e) {",
        "if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) return SC_VREG_NONE;"
        "ScSpan saved = lc->span; if (e->span.file_id != SC_FILE_NONE) lc->span = e->span;"
        "lir_note_volatile(lc->fn, e);"
        "if (e->kind == SC_EXPR_IDENT && e->clears_drop_flag) lir_store_drop_flag(lc, e->ident, false);"
        "uint32_t result = lir_lower_lvalue_addr_impl(lc, e);"
        "const ScTemporaryDrop *capture = e->capture_temporary;"
        "if (capture != nullptr && capture->drop_destructors != nullptr) {"
        "uint32_t storage = lir_lookup_var(lc, capture->storage)->slot_vreg;"
        "uint32_t live = lir_lookup_var(lc, capture->live)->slot_vreg;"
        "lir_emit_copy_bytes(lc, storage, result, sc_layout_of(lc->target, e->ty).size);"
        "lir_emit(lc, (ScLirInst){.op = LIR_STORE, .a = live, .b = lir_k(lc, 1), .size_bytes = 1}); result = storage; }"
        "lc->span = saved; sc_recursion_leave(lc->diag); return result; }") &&
        cleanup_body(unit, "static size_t lir_begin_temporary_drops(ScLirLower *lc, const ScTemporaryDrop *plan) {",
        "size_t saved = lc->var_count; for (; plan != nullptr; plan = plan->next) {"
        "if (plan->drop_destructors == nullptr) continue; ScLayout layout = sc_layout_of(lc->target, plan->type);"
        "lir_push_var(lc, plan->storage, lir_alloca_aligned(lc, layout.size, layout.align), 8);"
        "uint32_t live = lir_alloca(lc, 1); lir_push_var(lc, plan->live, live, 1);"
        "lir_emit(lc, (ScLirInst){.op = LIR_STORE, .a = live, .b = lir_k(lc, 0), .size_bytes = 1}); } return saved; }") &&
        cleanup_body(unit, "static void lir_lower_drop(ScLirLower *lc, const ScDropPlan *drop) {",
        "if (drop->native_call == nullptr) { if (drop->native_body != nullptr) {"
        "ScLirDebugScope *scope = lc->debug_scope; ScSpan span = drop->native_body->span;"
        "if (scope != nullptr && (drop->guard != SC_DROP_ALWAYS || span.file_id != scope->span.file_id ||"
        "span.offset < scope->span.offset || (uint64_t)span.offset + span.len > (uint64_t)scope->span.offset + scope->span.len)) {"
        "lc->debug_scope = nullptr; } lir_lower_stmt(lc, drop->native_body); lc->debug_scope = scope; } return; }"
        "if (drop->native_nonnull == nullptr) { (void)lir_lower_expr(lc, drop->native_call); return; }"
        "uint32_t call_bb = lir_add_bb(lc->fn); uint32_t join_bb = lir_add_bb(lc->fn);"
        "lir_jnz(lc, lir_lower_expr(lc, drop->native_nonnull), call_bb, join_bb); lc->cur_bb = call_bb;"
        "(void)lir_lower_expr(lc, drop->native_call); lir_jmp(lc, join_bb); lc->cur_bb = join_bb; }");
}

static bool verify_flag_native_sites(const char *unit) {
    const char *stmt = strstr(unit, "void lir_lower_stmt_impl(ScLirLower *lc, const ScStmt *s) {");
    const char *func = strstr(unit, "bool sc_lir_lower(ScArena *arena,");
    if (stmt == nullptr || func == nullptr) return false;
    return cleanup_body(stmt, "if (s->var.drop_flag) lir_declare_drop_flag(lc, s->var.name, s->span, true, true);",
        "break; } uint32_t slot = lir_typed_alloca(lc, s->var.resolved_type, sz, scalar_sz);"
        "lir_push_var(lc, s->var.name, slot, scalar_sz);"
        "lir_debug_var(lc, s->var.name, s->var.resolved_type, s->span, slot, false, false, 0, s->var.init != nullptr);"
        "lc->vars[lc->var_count - 1].is_f32 = lir_is_f32(s->var.resolved_type);"
        "if (s->var.drop_flag) lir_declare_drop_flag(lc, s->var.name, s->span, s->var.init != nullptr, false);"
        "if (s->var.init != nullptr) { const ScTemporaryDrop *plan = s->var.init->temporary_drops;"
        "size_t saved = lir_begin_temporary_drops(lc, plan);") &&
        cleanup_body(stmt, "case SC_STMT_EXPR: {",
        "const ScExpr *expr = s->expr.expr; const ScTemporaryDrop *plan = expr->temporary_drops;"
        "size_t saved = lir_begin_temporary_drops(lc, plan); const ScStmt *overwrite = sc_overwrite_body(s);"
        "if (overwrite != nullptr) lir_lower_stmt(lc, overwrite); else (void)lir_lower_expr(lc, expr);"
        "lir_finish_temporary_drops(lc, plan, saved); break; }") &&
        cleanup_body(func, "if (d->func.params[p].drop_flag) lir_declare_drop_flag(&lc, d->func.params[p].name, d->func.params[p].span, true, false);",
        "} lir_lower_stmt(&lc, d->func.body);");
}

static bool verify_flag_c_helpers(const char *unit) {
    return cleanup_body(unit, "static void sc_emit_drop_flag_decl(ScEmitter *em, ScSymId name, bool live, bool is_static) {",
        "sc_indent(em); fprintf(em->out, \"%sbool _sc_live_%s = %s;\\n\", is_static ? \"static \" : \"\","
        "sc_intern_str(em->intern, name), live ? \"true\" : \"false\"); }") &&
        cleanup_body(unit, "static void sc_emit_temporary_decls(ScEmitter *em, const ScTemporaryDrop *plan) {",
        "for (; plan != nullptr; plan = plan->next) { sc_indent(em); fputs(\"union { \", em->out);"
        "sc_emit_type(em, plan->type, \"value\", false); fputs(\"; unsigned char bytes[sizeof(\", em->out);"
        "sc_emit_type(em, plan->type, nullptr, false);"
        "fprintf(em->out, \")]; } %s;\\n\", sc_intern_str(em->intern, plan->storage)); sc_indent(em);"
        "fprintf(em->out, \"bool %s = false;\\n\", sc_intern_str(em->intern, plan->live)); } }") &&
        cleanup_body(unit, "static void sc_emit_expr_value(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty) {",
        "bool lv = em->lvalue_ctx; if (e != nullptr && e->kind != SC_EXPR_MEMBER) em->lvalue_ctx = false;"
        "const ScTemporaryDrop *capture = e != nullptr ? e->capture_temporary : nullptr;"
        "if (capture != nullptr) fputs(\"({ auto _sc_captured = (\", em->out);"
        "if (target_ty != nullptr && target_ty->kind == SC_TY_SLICE && target_ty->slice.is_const_elem &&"
        "e != nullptr && e->ty != nullptr && e->ty->kind == SC_TY_SLICE && !e->ty->slice.is_const_elem &&"
        "e->kind != SC_EXPR_SUBSLICE && e->kind != SC_EXPR_TERNARY) { char name[128];"
        "sc_format_slice_name(em->intern, target_ty, name, sizeof(name)); fputs(\"({ auto _sc_view = (\", em->out);"
        "sc_emit_expr_inner(em, e, is_move_pos, nullptr);"
        "fprintf(em->out, \"); (%s){ .ptr = _sc_view.ptr, .len = _sc_view.len }; })\", name); }"
        "else { sc_emit_expr_inner(em, e, is_move_pos, target_ty); }"
        "if (capture != nullptr) { fprintf(em->out, \"); __builtin_memcpy(%s.bytes, &_sc_captured, sizeof _sc_captured); \""
        "\"%s = true; _sc_captured; })\", sc_intern_str(em->intern, capture->storage),"
        "sc_intern_str(em->intern, capture->live)); } em->lvalue_ctx = lv; }") &&
        cleanup_body(unit, "static void sc_emit_short_drop(ScEmitter *em, ScSymId name, const ScDropPlan *drop) {",
        "if (drop->short_drop == SC_SHORT_DROP_NONE) return; const char *nm = sc_intern_str(em->intern, name);"
        "sc_indent(em); switch (drop->short_drop) { case SC_SHORT_DROP_NONE: break;"
        "case SC_SHORT_DROP_HANDLE: fprintf(em->out, \"if (%s != nullptr) { %s(%s); %s = nullptr; }\\n\","
        "nm, sc_intern_str(em->intern, drop->destructor), nm, nm); break;"
        "case SC_SHORT_DROP_POINTER_VALUE: fprintf(em->out, \"if (%s != nullptr) { %s(%s); SC_FREE_SIZED(%s, sizeof(*%s)); %s = nullptr; }\\n\","
        "nm, sc_intern_str(em->intern, drop->destructor), nm, nm, nm, nm); break;"
        "case SC_SHORT_DROP_POINTER_FREE: fprintf(em->out, \"if (%s != nullptr) { free(%s); %s = nullptr; }\\n\", nm, nm, nm); break;"
        "case SC_SHORT_DROP_POINTER_SIZED: fprintf(em->out, \"if (%s != nullptr) { SC_FREE_SIZED(%s, sizeof(*%s)); %s = nullptr; }\\n\", nm, nm, nm, nm); break;"
        "case SC_SHORT_DROP_SLICE: fprintf(em->out, \"if (%s.ptr != nullptr) { free(%s.ptr); %s.ptr = nullptr; }\\n\", nm, nm, nm); break;"
        "case SC_SHORT_DROP_RECORD_VALUE: fprintf(em->out, \"%s(&%s);\\n\", sc_intern_str(em->intern, drop->destructor), nm); break; } }");
}

static bool verify_flag_c_sites(const char *unit) {
    const char *expr = strstr(unit, "static void sc_emit_expr_inner(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty) {");
    const char *stmt = strstr(unit, "static void sc_emit_stmt(ScEmitter *em, const ScStmt *s) {");
    if (expr == nullptr || stmt == nullptr) return false;
    return cleanup_body(expr, "case SC_EXPR_IDENT: {",
        "const char *nm = sc_intern_str(em->intern, e->ident); if (e->is_drop_temporary) { fprintf(em->out, \"%s.value\", nm); }"
        "else if (e->clears_drop_flag) { fprintf(em->out, \"(_sc_live_%s = false, \", nm);"
        "if (e->ty != nullptr && e->ty->kind == SC_TY_PTR && e->ty->ptr.is_owned) fprintf(em->out, \"_Take(%s)\", nm);"
        "else fputs(nm, em->out); fputc(')', em->out); }"
        "else if (is_move_pos && e->ty != nullptr && e->ty->kind == SC_TY_PTR && e->ty->ptr.is_owned) {"
        "fprintf(em->out, \"_Take(%s)\", nm); } else { fputs(nm, em->out); } break; }") &&
        cleanup_body(expr, "bool rhs_move = (op == SC_TOK_EQ);",
        "const char *flag = e->sets_drop_flag && e->binary.lhs->kind == SC_EXPR_IDENT"
        "? sc_intern_str(em->intern, e->binary.lhs->ident) : nullptr; if (flag != nullptr) fputc('(', em->out);"
        "bool bitwise = op == SC_TOK_AMP || op == SC_TOK_PIPE || op == SC_TOK_CARET;"
        "fputc('(', em->out); if (sc_emit_is_assign_op(op)) sc_emit_lvalue(em, e->binary.lhs);"
        "else if (bitwise) sc_emit_bitwise_operand(em, e->binary.lhs); else sc_emit_expr(em, e->binary.lhs, false, nullptr);"
        "fprintf(em->out, \" %s \", sc_binop_c(op));"
        "if (rhs_move && e->binary.lhs->kind == SC_EXPR_IDENT && e->binary.rhs->kind == SC_EXPR_IDENT &&"
        "e->binary.lhs->ident == e->binary.rhs->ident && !e->binary.rhs->clears_drop_flag) {"
        "const ScType *rty = e->binary.rhs->ty; if (int_operands) fputc('+', em->out);"
        "else if (rty == nullptr || rty->kind != SC_TY_PTR || !rty->ptr.is_owned) fputs(\"*&\", em->out); }"
        "if (bitwise) sc_emit_bitwise_operand(em, e->binary.rhs);"
        "else sc_emit_expr(em, e->binary.rhs, rhs_move, rhs_move ? e->binary.lhs->ty : nullptr);"
        "fputc(')', em->out); if (flag != nullptr) fprintf(em->out, \", _sc_live_%s = true, %s)\", flag, flag); }") &&
        cleanup_body(stmt, "if (em->flag_params != nullptr) {",
        "const ScDecl *fn = em->flag_params; em->flag_params = nullptr;"
        "for (size_t p = 0; p < fn->func.param_count; ++p) {"
        "if (fn->func.params[p].drop_flag) sc_emit_drop_flag_decl(em, fn->func.params[p].name, true, false); } }") &&
        cleanup_body(stmt, "case SC_STMT_VAR: {",
        "const ScTemporaryDrop *plan = s->var.init != nullptr ? s->var.init->temporary_drops : nullptr;"
        "sc_emit_temporary_decls(em, plan); if (s->var.init != nullptr) sc_emit_call_sequence_decls(em, s->var.init->call_sequences);"
        "sc_indent(em); if (s->var.used_at_compile_time || s->var.renamed_for_defer) fputs(\"[[maybe_unused]] \", em->out);"
        "if (s->var.is_static) fputs(\"static \", em->out);"
        "sc_emit_type(em, s->var.resolved_type, sc_intern_str(em->intern, s->var.name), false);"
        "if (s->var.init != nullptr) { fputs(\" = \", em->out); em->static_init = s->var.is_static;"
        "sc_emit_expr_value(em, s->var.init, true, s->var.resolved_type); em->static_init = false; }"
        "else if (sc_type_is_owned(s->var.resolved_type)) {"
        "fputs(s->var.resolved_type->kind == SC_TY_PTR ? \" = nullptr\" : \" = {}\", em->out); }"
        "fputs(\";\\n\", em->out); sc_emit_temporary_drops(em, plan);"
        "if (s->var.drop_flag) sc_emit_drop_flag_decl(em, s->var.name, s->var.is_static || s->var.init != nullptr, s->var.is_static); break; }") &&
        cleanup_body(stmt, "case SC_STMT_EXPR: {",
        "const ScStmt *overwrite = sc_overwrite_body(s); if (overwrite != nullptr) {"
        "const ScTemporaryDrop *plan = s->expr.expr->temporary_drops; if (plan != nullptr) { sc_indent(em);"
        "fputs(\"{\\n\", em->out); em->indent++; sc_emit_temporary_decls(em, plan);"
        "sc_emit_call_sequence_decls(em, s->expr.expr->call_sequences); } sc_emit_stmt(em, overwrite);"
        "if (plan != nullptr) { sc_emit_temporary_drops(em, plan); em->indent--; sc_indent(em); fputs(\"}\\n\", em->out); } break; }"
        "sc_indent(em); fputs(\"(void)(\", em->out); sc_emit_expr(em, s->expr.expr, false, nullptr); fputs(\");\\n\", em->out); break; }");
}

static bool verify_flag_temporary_construction(const char *unit) {
    return cleanup_body(unit, "static bool sc_is_temporary_record(const ScExpr *e) {",
        "return e->kind == SC_EXPR_CALL || (e->kind == SC_EXPR_INIT_LIST && e->init_list.type != nullptr) ||"
        "(e->kind == SC_EXPR_TERNARY && sc_is_temporary_record(e->ternary.then_expr) &&"
        "sc_is_temporary_record(e->ternary.else_expr)); }") &&
        cleanup_body(unit, "static void sc_plan_temporary_move_in(ScTypeChecker *tc, ScExpr *e, ScExpr *full) {",
        "if (e == nullptr || e->ty == nullptr || !sc_type_is_owned(e->ty) || tc->function == nullptr ||"
        "tc->unevaluated || tc->initializing_static || tc->checking_array_bound) return;"
        "if (e->kind == SC_EXPR_TERNARY) { sc_plan_temporary_move_in(tc, e->ternary.then_expr, full);"
        "sc_plan_temporary_move_in(tc, e->ternary.else_expr, full); return; }"
        "if (e->kind == SC_EXPR_CAST) { sc_plan_temporary_move_in(tc, e->cast.expr, full); return; }"
        "ScExpr *base = e; size_t count = 0; bool custom_drop = false;"
        "while (base->kind == SC_EXPR_MEMBER && !base->member.is_arrow && base->member.base->ty->kind == SC_TY_STRUCT) {"
        "base = base->member.base; const ScStructInfo *record = base->ty->record;"
        "custom_drop |= record->drop_fn != SC_SYM_NONE || record->drop_ptr_fn != SC_SYM_NONE; count++; }"
        "if (count == 0 || base->capture_temporary != nullptr) return;"
        "if (!sc_is_temporary_record(base)) { if (base->kind == SC_EXPR_TERNARY) {"
        "sc_diag_error(tc->ctx->diag, \"SC0306\", e->span,"
        "\"moving an owned field through a conditional requires temporary structs on both branches\"); } return; }"
        "if (custom_drop) { sc_diag_error(tc->ctx->diag, \"SC0306\", e->span,"
        "\"use a named value and _Take to move a field governed by a custom destructor\"); return; }"
        "ScSymId *path = ((ScSymId *)sc_arena_calloc_aligned((tc->ctx->arena), (count), sizeof(ScSymId), alignof(ScSymId)));"
        "ScExpr *member = e; for (size_t i = 0; i < count; ++i) { path[i] = member->member.field; member = member->member.base; }"
        "ScType *type = sc_glue_record_type(tc, base->ty->record); ScType *signature = sc_glue_fn_type(tc, type->record);"
        "ScSymId self = sc_intern(tc->ctx->intern, \"_sc_self\");"
        "ScExpr *self_expr = sc_glue_ident(tc, self, signature->func.params[0], base->span);"
        "ScTypeChecker glue_checker = *tc; glue_checker.sym_count = tc->global_sym_count;"
        "ScStmt *drop = sc_drop_record_fields(&glue_checker, self_expr, path, count, true); if (drop == nullptr) return;"
        "ScStmt *destructors = sc_drop_record_fields(&glue_checker, self_expr, path, count, false);"
        "char name[48]; size_t id = tc->temporary_count++; snprintf(name, sizeof name, \"_sc_drop_temporary_%zu\", id);"
        "ScSymId drop_fn = sc_intern(tc->ctx->intern, name);"
        "ScTemporaryGlue *glue = ((ScTemporaryGlue *)sc_arena_calloc_aligned((tc->ctx->arena), 1, sizeof(ScTemporaryGlue), alignof(ScTemporaryGlue)));"
        "*glue = (ScTemporaryGlue){.glue = {.record = type->record,"
        ".with_frees = sc_make_glue_function(tc, drop_fn, self, signature, drop, base->span),"
        ".destructors_only = destructors != nullptr ? sc_make_glue_function(tc, drop_fn, self, signature, destructors, base->span) : nullptr,},"
        ".next = tc->temporary_glue,}; tc->temporary_glue = glue;"
        "snprintf(name, sizeof name, \"_sc_tmp_%zu\", id); ScSymId storage = sc_intern(tc->ctx->intern, name);"
        "ScExpr *place = sc_glue_ident(tc, storage, type, base->span); place->is_drop_temporary = true;"
        "ScSymId live = sc_drop_flag_name(tc->ctx->intern, storage);"
        "ScExpr *guard = sc_glue_ident(tc, live, tc->ctx->ty_bool, base->span);"
        "ScStmt *call = sc_glue_expr_stmt(tc, sc_glue_call(tc, drop_fn, signature, sc_glue_address_of(tc, place)));"
        "ScTemporaryDrop *plan = ((ScTemporaryDrop *)sc_arena_calloc_aligned((tc->ctx->arena), 1, sizeof(ScTemporaryDrop), alignof(ScTemporaryDrop)));"
        "*plan = (ScTemporaryDrop){.storage = storage, .live = live, .type = type,"
        ".drop = sc_glue_if(tc, guard, call), .next = full->temporary_drops,"
        ".moved = path, .moved_depth = count,};"
        "if (destructors != nullptr) plan->drop_destructors = plan->drop;"
        "base->capture_temporary = plan; full->temporary_drops = plan; }") &&
        cleanup_body(unit, "static void sc_plan_temporary_move(ScTypeChecker *tc, ScExpr *e) {",
        "sc_plan_temporary_move_in(tc, e, tc->full_expr != nullptr ? tc->full_expr : e); }");
}

/* MIR dispatch sites provide the declaration-origin correspondence needed
 * by sc_mark_drop_flags for ordinary whole-local moves and assignments.
 * Complete place construction and expression CFG semantics are still
 * separate premises. */
static bool verify_flag_mir_sites(const char *unit) {
    const char *expr = strstr(unit, "static uint32_t sc_lower_expr_impl(ScLowerCtx *lc, const ScExpr *e, ScType *expected_ty, bool allow_move) {");
    if (expr == nullptr) return false;
    return cleanup_body(expr, "if (allow_move && ty->kind != SC_TY_ARRAY && sc_type_is_owned(lc->fn->locals[id].type)) {",
        "uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);"
        "sc_mir_emit(lc, (ScMirStmt){.kind = SC_MIR_MOVE, .span = e->span, .dst = sc_place_local(tmp),"
        ".src = sc_place_local(id), .origin = (ScExpr *)e,}); return tmp; }") &&
        cleanup_body(expr, "else {\n                        sc_mir_emit(lc, (ScMirStmt){\n                            .kind = SC_MIR_WRITE_PLACE,",
        ".span = e->span, .dst = lhs_pl, .src = sc_place_local(rhs_loc), .value_type = e->binary.lhs->ty,"
        ".origin = (ScExpr *)e,}); if (lhs_pl.field_depth == 0) {");
}

#endif
