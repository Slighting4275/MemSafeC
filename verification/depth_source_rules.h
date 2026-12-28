#ifndef MSC_VERIFICATION_DEPTH_SOURCE_RULES_H
#define MSC_VERIFICATION_DEPTH_SOURCE_RULES_H

/* Exact admitted bodies of the functions that follow references below the
 * first pointer (ADR 0010). As in cleanup_source_rules.h, acceptance binds a
 * reviewed text. It is not by itself a statement about reachable memory. */
static bool admit_loan_depth(const char *unit) {
    if (!cleanup_body(unit, "static bool sc_step_conflict(const ScLoan *step, const ScType *type, ScMirPlace access) {",
        "if (step->base != nullptr && type != nullptr && step->base != type) { "
        "ScRefRelation in = sc_type_ref_relation(type, step->base); "
        "if (!in.copied) return in.derived || sc_type_ref_relation(step->base, type).derived; } "
        "ScMirPlace path = step->through != nullptr ? *step->through : step->place; path.local = access.local; "
        "return sc_place_conflicts(path, access); }")) return false;
    if (!cleanup_body(unit, "static void sc_copied_loans(ScBitSet *copied, const ScLoan *loans, uint32_t n_loans, uint32_t from, uint32_t avoided) {",
        "sc_bitset_clear_all(copied); (void)sc_bitset_union_with(copied, &loans[from].parents); bool changed; "
        "do { changed = false; for (uint32_t k = 0; k < n_loans; ++k) { "
        "if (k == avoided || !loans[k].may_copy || !sc_bitset_test(copied, k)) continue; "
        "changed |= sc_bitset_union_with(copied, &loans[k].parents); } } while (changed); }")) return false;
    if (!cleanup_body(unit, "static bool sc_loans_apart(ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t n_loans, ScMirPlace access) {",
        "if (!access.has_deref || access.local >= n_locals) return false; "
        "const ScBitSet *own = &st->loans[access.local]; bool found = false; "
        "for (uint32_t j = 0; j < n_loans; ++j) { if (!loans[j].may_copy || !sc_bitset_test(own, j)) continue; "
        "if (!found) sc_bitset_clear_all(&st->apart); found = true; "
        "sc_copied_loans(&st->sources, loans, n_loans, j, SC_LOCAL_NONE); "
        "for (uint32_t k = 0; k < n_loans; ++k) { "
        "if (k == j || loans[k].parents.words == nullptr || sc_bitset_test(&st->apart, k)) continue; "
        "const ScBitSet *around = &st->sources; if (sc_bitset_test(around, k)) { "
        "sc_copied_loans(&st->around, loans, n_loans, j, k); around = &st->around; } "
        "if (sc_bitset_intersects(&loans[k].parents, around)) sc_bitset_set(&st->apart, k); } } return found; "
        "}")) return false;
    if (!cleanup_body(unit, "static bool sc_apart_conflict(const ScBorrowState *st, const ScLoan *loans, uint32_t site) {",
        "const ScBitSet *row = &loans[site].ancestors; "
        "return sc_bitset_test(&st->apart, site) || (row->words != nullptr && sc_bitset_intersects(row, &st->apart)); "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_inherit_invalid(ScBorrowState *st, uint32_t dst, uint32_t src) {",
        "if (!st->invalid[src] || st->invalid[dst]) return; st->invalid[dst] = true; "
        "st->invalid_is_arena[dst] = st->invalid_is_arena[src]; st->invalid_span[dst] = st->invalid_span[src]; "
        "st->invalid_msg[dst] = st->invalid_msg[src]; }")) return false;
    if (!cleanup_body(unit, "static bool sc_call_issues_loan(const ScMirStmt *s) {",
        "return s->return_sources != nullptr || "
        "(s->kind == SC_MIR_CALL && s->loan_call != nullptr && s->loan_call->issues_loan); }")) return false;
    if (!cleanup_body(unit, "static uint32_t sc_loan_stride(const ScMirFunc *fn, const ScMirStmt *s) {",
        "return fn->has_loop && (s->kind == SC_MIR_CALL || s->arena_region != nullptr) ? 2 : 1; }")) return false;
    if (!cleanup_body(unit, "static uint32_t sc_issued_loans(const ScMirFunc *fn, const ScMirStmt *s) {",
        "uint32_t count = s->kind == SC_MIR_BORROW || sc_call_issues_loan(s); "
        "if (s->kind == SC_MIR_CALL && s->loan_call != nullptr) { "
        "if (s->loan_call->issued > (4294967295U) / 2 - 1) abort(); count += s->loan_call->issued; } "
        "return count * sc_loan_stride(fn, s); }")) return false;
    if (!cleanup_body(unit, "static bool sc_age_loan(ScBorrowState *st, uint32_t n_locals, ScLoan *loans, uint32_t n_loans, uint32_t site) {",
        "uint32_t earlier = site + 1; bool growth = false; for (uint32_t l = 0; l < n_locals; ++l) { "
        "if (!sc_bitset_test(&st->loans[l], site)) continue; sc_bitset_clear(&st->loans[l], site); "
        "sc_bitset_set(&st->loans[l], earlier); } if (loans[site].ancestors.words != nullptr) { "
        "growth |= sc_bitset_union_with(&loans[earlier].ancestors, &loans[site].ancestors); "
        "growth |= sc_bitset_union_with(&loans[earlier].parents, &loans[site].parents); } "
        "for (uint32_t k = 0; k < n_loans; ++k) { "
        "ScBitSet *rows[] = { &loans[k].ancestors, &loans[k].parents }; for (size_t i = 0; i < 2; ++i) { "
        "if (rows[i]->words == nullptr || !sc_bitset_test(rows[i], site) || sc_bitset_test(rows[i], earlier)) continue; "
        "sc_bitset_set(rows[i], earlier); growth = true; } } return growth; }")) return false;
    if (!cleanup_body(unit, "static bool sc_loans_overlap(const ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t ka, uint32_t kb) {",
        "const ScLoan *a = &loans[ka], *b = &loans[kb]; "
        "if (ka == kb || sc_place_conflicts(a->place, b->place) || "
        "sc_ancestor_conflict(loans, b, st, n_locals, a->place) || sc_ancestor_conflict(loans, a, st, n_locals, b->place)) return true; "
        "bool from_a = a->ancestors.words != nullptr, from_b = b->ancestors.words != nullptr; "
        "if ((from_b && sc_bitset_test(&b->ancestors, ka)) || (from_a && sc_bitset_test(&a->ancestors, kb))) return true; "
        "if (!from_a || !from_b || !sc_bitset_intersects(&a->ancestors, &b->ancestors)) return false; "
        "for (uint32_t i = 0; i < a->ancestors.num_bits; ++i) { const ScLoan *x = &loans[i]; "
        "if ((i != ka && !sc_bitset_test(&a->ancestors, i)) || x->parents.words == nullptr) continue; "
        "for (uint32_t j = 0; j < b->ancestors.num_bits; ++j) { const ScLoan *y = &loans[j]; "
        "if (i == j || (j != kb && !sc_bitset_test(&b->ancestors, j)) || y->parents.words == nullptr || "
        "!sc_bitset_intersects(&x->parents, &y->parents)) continue; "
        "ScMirPlace path = y->through != nullptr ? *y->through : y->place; "
        "if (path.local == SC_LOCAL_NONE) path.local = 0; if (sc_step_conflict(x, y->base, path)) return true; "
        "} } return false; }")) return false;
    if (!cleanup_body(unit, "static bool sc_is_further_down(const ScBorrowState *st, const ScLoan *loans, ScUsePair use, uint32_t ka, uint32_t kb) {",
        "return use.below && st->below[use.b] == kb + 1 && "
        "(ka == kb || (loans[ka].ancestors.words != nullptr && sc_bitset_test(&loans[ka].ancestors, kb))); }")) return false;
    if (!cleanup_body(unit, "static bool sc_uses_overlap(const ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t n_loans, ScUsePair use) {",
        "if (use.a >= n_locals || use.b >= n_locals || st->invalid[use.a] || st->invalid[use.b]) return false; "
        "const ScType *a = st->types[use.a], *b = st->types[use.b]; if (a != nullptr && b != nullptr) { "
        "ScRefRelation how = sc_type_ref_relation(a, b); "
        "if (!how.copied && !how.derived && !sc_type_ref_relation(b, a).derived) return false; } "
        "if (!sc_bitset_any(&st->loans[use.a]) || !sc_bitset_any(&st->loans[use.b])) return false; "
        "for (uint32_t ka = 0; ka < n_loans; ++ka) { if (!sc_bitset_test(&st->loans[use.a], ka)) continue; "
        "if (use.object != 0 && loans[ka].object != 0 && loans[ka].object != use.object) continue; "
        "for (uint32_t kb = 0; kb < n_loans; ++kb) { "
        "if (sc_bitset_test(&st->loans[use.b], kb) && !sc_is_further_down(st, loans, use, ka, kb) && "
        "sc_loans_overlap(st, n_locals, loans, ka, kb)) return true; } } return false; }")) return false;
    if (!cleanup_body(unit, "static bool sc_reads_overlap(const ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t n_loans,",
        "const ScLoanRange *a, const ScLoanRange *b) { "
        "if (a->input != 0 && a->input == b->input && (a->input != a->below || a->first == b->first)) return false; "
        "if (a->input == 0 && a->first == b->first && a->root == b->root) return false; "
        "ScUsePair use = { .a = a->first, .b = b->first, "
        ".below = a->first == b->first || (a->root == b->root && a->below != 0 && "
        "(a->below == SC_BELOW_ANY || a->below == b->below)) }; "
        "return sc_uses_overlap(st, n_locals, loans, n_loans, use); }")) return false;
    if (!cleanup_body(unit, "static bool sc_call_writes_arg(const ScMirStmt *s, size_t i) {",
        "const ScType *sig = s->callee_type; "
        "return sig != nullptr && sig->kind == SC_TY_FUNC && i < sig->func.param_count && sc_type_is_mut_borrow(sig->func.params[i]); "
        "}")) return false;
    if (!cleanup_body(unit, "static bool sc_call_aliases(const ScBorrowState *st, const ScLoan *loans, uint32_t n_loans,",
        "uint32_t n_locals, const ScMirStmt *s) { const ScLoanCall *call = s->loan_call; "
        "for (size_t a = 0; a < s->call_arg_count; ++a) { bool writes = sc_call_writes_arg(s, a); "
        "for (size_t b = a + 1; b < s->call_arg_count; ++b) { "
        "ScUsePair use = { .a = s->call_args[a], .b = s->call_args[b] }; "
        "if ((writes || sc_call_writes_arg(s, b)) && sc_uses_overlap(st, n_locals, loans, n_loans, use)) return true; "
        "} if (call == nullptr) continue; if (call->arg_writes != nullptr) writes = call->arg_writes[a]; "
        "for (size_t b = 0; b < s->call_arg_count; ++b) { "
        "for (const ScLoanRange *r = call->reads[b]; r != nullptr; r = r->next) { "
        "ScUsePair use = { .a = s->call_args[a], .b = r->first, .object = a == b ? r->object : 0, .below = a == b }; "
        "if ((writes || r->writes_through) && sc_uses_overlap(st, n_locals, loans, n_loans, use)) return true; "
        "if (a != 0 || !r->writes_through) continue; for (size_t c = 0; c < s->call_arg_count; ++c) "
        "for (const ScLoanRange *q = call->reads[c]; q != nullptr; q = q->next) "
        "if (q != r && (sc_reads_overlap(st, n_locals, loans, n_loans, r, q) || "
        "sc_reads_overlap(st, n_locals, loans, n_loans, q, r))) return true; } } } return false; }")) return false;
    if (!cleanup_body(unit, "static void sc_write_through_holders(ScBorrowState *st, uint32_t n_locals, const ScLoan *loans, uint32_t n_loans,",
        "const ScLoanRange *ranges, ScSpan span, const char *reason) { "
        "for (const ScLoanRange *r = ranges; r != nullptr; r = r->next) { if (!r->writes_through) continue; "
        "ScMirPlace through = sc_place_local(r->first); "
        "if (r->written_field) through.fields[through.field_depth++] = r->written_field - 1; "
        "through.has_deref = true; "
        "sc_invalidate_conflicting(st, n_locals, loans, n_loans, through, true, r->first, span, reason); } }")) return false;
    if (!cleanup_body(unit, "static uint32_t sc_access_through(ScMirPlace access) {",
        "return access.has_deref ? access.local : SC_LOCAL_NONE; }")) return false;
    if (!cleanup_body(unit, "static void sc_create_loans(ScArena *arena, const ScMirFunc *fn, const ScMirStmt *s, ScLoan *loans,",
        "uint32_t n_loans, uint32_t first) { uint32_t stride = sc_loan_stride(fn, s); "
        "uint32_t count = sc_issued_loans(fn, s) / stride; "
        "const ScLoanEffect *row = s->kind == SC_MIR_CALL && s->loan_call != nullptr ? s->loan_call->effects : nullptr; "
        "for (uint32_t n = 0; n < count; ++n) { "
        "ScLoan loan = { .place = sc_place_local(SC_LOCAL_NONE), .arena_region = s->arena_region, .origin_span = s->span }; "
        "bool derived = true; if (s->kind == SC_MIR_BORROW) { "
        "ScMirPlace path = s->through != nullptr ? *s->through : s->src; "
        "derived = s->src.has_deref || s->through != nullptr; loan.place = s->src; loan.through = s->through; "
        "if (path.local < fn->local_count) loan.base = sc_type_pointee(fn->locals[path.local].type); "
        "loan.is_mut = s->is_mut; loan.is_two_phase = s->is_two_phase; "
        "} else if (n == 0 && sc_call_issues_loan(s)) { "
        "loan.is_mut = s->return_sources == nullptr || sc_type_is_mut_borrow(fn->locals[s->dst.local].type); "
        "for (const ScLoanEffect *r = row; r != nullptr; r = r->next) loan.may_copy |= r->returned_parent && r->may_copy; "
        "} else { while (!row->issues) row = row->next; loan.is_mut = row->is_mut; "
        "loan.may_copy = row->may_copy; row = row->next; } for (uint32_t k = 0; k < stride; ++k) { "
        "loan.id = first + n * stride + k; "
        "if (s->kind == SC_MIR_BORROW && s->arena_region != nullptr) loan.object = sc_loan_object(s->dst.local, k != 0); "
        "loan.ancestors = derived ? sc_bitset_new(arena, n_loans) : (ScBitSet){}; "
        "loan.parents = derived ? sc_bitset_new(arena, n_loans) : (ScBitSet){}; loans[loan.id] = loan; } } }")) return false;
    if (!cleanup_body(unit, "static bool sc_bitset_any(const ScBitSet *bs) {",
        "if (bs == nullptr || bs->words == nullptr) return false; "
        "for (uint32_t w = 0; w < bs->num_words; ++w) { if (bs->words[w] != 0) return true; } return false; }")) return false;
    if (!cleanup_body(unit, "static void sc_check_call_mut_aliasing(ScDiagEngine *diag, const ScBorrowState *st,",
        "const ScLoan *loans, uint32_t n_loans, uint32_t n_locals, const ScMirStmt *s) { "
        "if (diag == nullptr || !sc_call_aliases(st, loans, n_loans, n_locals, s)) return; "
        "ScDiagLabel labels[1] = { "
        "{ .span = s->span, .message = \"aliasing arguments passed to mutable borrow parameter\", .is_primary = true }, "
        "}; sc_diag_emit(diag, SC_DIAG_ERROR, \"SC0401\", s->span, "
        "\"cannot pass aliasing borrows when a parameter is mutable\", labels, 1, "
        "\"Safe C23 enforces Aliasing XOR Mutability (Polonius NLL)\", "
        "\"pass non-overlapping arguments or avoid aliasing a mutable borrow in the same call\"); }")) return false;
    if (!cleanup_body(unit, "static void sc_apply_drop_transfers(ScBorrowState *st, const ScDropTransfer *rows) {",
        "bool changed; do { changed = false; for (const ScDropTransfer *row = rows; row; row = row->next) { "
        "uint32_t dst = row->to, src = row->from; "
        "changed |= sc_bitset_union_with(&st->loans[dst], &st->loans[src]); "
        "if (st->invalid[src] && !st->invalid[dst]) { sc_loan_assign(st, dst, src, true); changed = true; } } "
        "} while (changed); }")) return false;
    return true;
}

static bool admit_region_depth(const char *unit) {
    if (!cleanup_body(unit, "static const ScType *sc_region_lane_type(const ScRegionLayout *layout, uint32_t leaf) {",
        "return layout->coarse ? nullptr : sc_region_leaf_type(layout, leaf); }")) return false;
    if (!cleanup_body(unit, "static uint32_t sc_region_member_end(const ScRegionLayout *layout, uint32_t member) {",
        "return layout->coarse ? (4294967295U) : member + 1; }")) return false;
    if (!cleanup_body(unit, "static ScRegionLanes sc_region_lanes(ScRegionView view, uint32_t member, uint32_t end) {",
        "uint32_t width = sc_region_width(view); "
        "if (width != 0 && view.layout->coarse) return (ScRegionLanes){ view.slot, view.slot + 1 }; "
        "if (member >= width) return (ScRegionLanes){}; "
        "return (ScRegionLanes){ view.slot + member, view.slot + (end < width ? end : width) }; }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_is_opaque(const ScType *type) {",
        "while (type != nullptr && type->kind == SC_TY_ARRAY) type = type->array.elem; "
        "if (type == nullptr || type->kind == SC_TY_PRIM) return type == nullptr || type->prim == SC_PRIM_VOID; "
        "return type->kind == SC_TY_STRUCT && type->record->field_count == 0 && type->record->completion_order == (18446744073709551615UL); "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_parameter_members(ScRegionCheck *check, ScRegionParameter *parameter, ScRegionOrigin origin) {",
        "const ScRegionLayout *memory = parameter->pointee.layout; uint32_t firsts[SC_REGION_DEEP_MAX]; "
        "parameter->first_input = check->origin_count; for (uint32_t i = 0; i < memory->slots; ++i) { "
        "const ScType *lane = sc_region_lane_type(memory, i); const ScType *held = sc_type_pointee(lane); "
        "origin.input_member = i; origin.view = (ScRegionView){}; "
        "if (lane == nullptr || sc_type_contains_reference(held) || (sc_region_is_opaque(held) && !sc_region_is_static(lane))) { "
        "if (parameter->deep_count < SC_REGION_DEEP_MAX) firsts[parameter->deep_count++] = i; "
        "origin.view = (ScRegionView){ .layout = &sc_region_coarse, .slot = check->slot_count + parameter->deep_count - 1, "
        ".origin = check->origin_count, .weak = true }; } (void)sc_region_add_origin(check, origin); } "
        "for (uint32_t k = 0; k < parameter->deep_count; ++k) { origin.input_member = firsts[k]; "
        "origin.deep_end = k + 1 < SC_REGION_DEEP_MAX ? sc_region_member_end(memory, firsts[k]) : (4294967295U); "
        "origin.view = (ScRegionView){ .layout = &sc_region_coarse, .slot = check->slot_count + k, "
        ".origin = check->origin_count, .weak = true }; (void)sc_region_add_origin(check, origin); } "
        "check->slot_count += parameter->deep_count; check->summary.effect_count += parameter->deep_count; "
        "check->summary.deep_count += parameter->deep_count; }")) return false;
    if (!cleanup_body(unit, "static const ScType *sc_region_walk_path(const ScType *type, const ScMirFieldPath *path, bool *owned) {",
        "if (path == nullptr) return type; type = sc_region_walk_path(type, path->parent, owned); "
        "if (type != nullptr && (type->kind == SC_TY_PTR || type->kind == SC_TY_SLICE)) { *owned = true; "
        "type = sc_type_pointee(type); if (path->field == SC_FIELD_ELEMENT) return type; } "
        "if (type == nullptr) return nullptr; if (type->kind == SC_TY_ARRAY) return type->array.elem; "
        "return type->kind == SC_TY_STRUCT && path->field < type->record->field_count ? type->record->fields[path->field].type : nullptr; "
        "}")) return false;
    if (!cleanup_body(unit, "static const ScType *sc_region_place_type(const ScRegionCheck *check, ScMirPlace place) {",
        "if (place.local >= check->fn->local_count) return nullptr; "
        "const ScType *type = check->fn->locals[place.local].type; bool owned = false; "
        "return sc_region_walk_path(place.has_deref ? sc_type_pointee(type) : type, place.ref_path, &owned); }")) return false;
    if (!cleanup_body(unit, "static void sc_region_use_name(ScRegionCheck *check, ScRegionProgram *program, ScSymId name) {",
        "if (check->summary.names.words != nullptr) sc_bitset_set(&check->summary.names, name); "
        "else if (name >= program->name_count) program->name_count = name + 1; }")) return false;
    if (!cleanup_body(unit, "static void sc_region_use_record(ScRegionCheck *check, ScRegionProgram *program, const ScType *type) {",
        "while (type != nullptr && type->kind == SC_TY_ARRAY) type = type->array.elem; "
        "if (type == nullptr || type->kind != SC_TY_STRUCT) return; "
        "for (size_t i = 0; i < type->record->field_count; ++i) { "
        "sc_region_use_name(check, program, type->record->fields[i].name); "
        "sc_region_use_record(check, program, type->record->fields[i].type); } }")) return false;
    if (!cleanup_body(unit, "static const ScType *sc_region_use_path(ScRegionCheck *check, ScRegionProgram *program, const ScType *type, const ScMirFieldPath *path) {",
        "if (path == nullptr) return type; type = sc_region_use_path(check, program, type, path->parent); "
        "bool owned = false; const ScMirFieldPath step = { .field = path->field }; "
        "const ScType *record = type != nullptr && (type->kind == SC_TY_PTR || type->kind == SC_TY_SLICE) ? sc_type_pointee(type) : type; "
        "if (path->field != SC_FIELD_ELEMENT && record != nullptr && record->kind == SC_TY_STRUCT && path->field < record->record->field_count) "
        "sc_region_use_name(check, program, record->record->fields[path->field].name); "
        "return sc_region_walk_path(type, &step, &owned); }")) return false;
    if (!cleanup_body(unit, "static void sc_region_use_place(ScRegionCheck *check, ScRegionProgram *program, ScMirPlace place, bool moves) {",
        "if (place.local >= check->fn->local_count) return; "
        "const ScType *type = check->fn->locals[place.local].type; "
        "type = sc_region_use_path(check, program, place.has_deref ? sc_type_pointee(type) : type, place.ref_path); "
        "if (type == nullptr) check->summary.any_name = true; "
        "if (moves) sc_region_use_record(check, program, type); }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_moves_values(const ScMirStmt *stmt) {",
        "switch (stmt->kind) { case SC_MIR_BORROW: case SC_MIR_DEREF_READ: case SC_MIR_DEREF_WRITE: "
        "case SC_MIR_NULL_CHECK: case SC_MIR_ASSUME_NONNULL: case SC_MIR_ASSUME_NULL: "
        "case SC_MIR_BOUNDS_CHECK: return false; case SC_MIR_REF: return stmt->ref_kind != SC_REF_ADDRESS; "
        "default: return true; } }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_leads_on(ScRegionCheck *check, const ScType *type) {",
        "const ScRegionLayout *layout = sc_region_layout(check, type, false); "
        "for (uint32_t i = 0; i < layout->slots; ++i) { const ScType *lane = sc_region_lane_type(layout, i); "
        "const ScType *held = sc_type_pointee(lane); "
        "if (lane == nullptr || held == nullptr || sc_type_contains_reference(held) || sc_region_is_opaque(held)) return true; "
        "} return false; }")) return false;
    if (!cleanup_body(unit, "static void sc_region_use_names(ScRegionCheck *check, ScRegionProgram *program) {",
        "const ScMirFunc *fn = check->fn; if (fn->is_unsafe || fn->has_unsafe) check->summary.any_name = true; "
        "for (uint32_t l = 0; l < fn->local_count; ++l) sc_region_use_record(check, program, fn->locals[l].type); "
        "for (uint32_t b = 0; b < fn->block_count; ++b) { "
        "for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) { "
        "const ScMirStmt *stmt = &fn->blocks[b].stmts[i]; if (stmt->kind == SC_MIR_DROP) { "
        "const ScType *type = stmt->exit_action ? stmt->exit_action->type : sc_region_place_type(check, stmt->dst); "
        "if (type == nullptr || sc_type_is_owned(type)) check->summary.any_name = true; } "
        "sc_region_use_place(check, program, stmt->dst, sc_region_moves_values(stmt)); "
        "sc_region_use_place(check, program, stmt->src, sc_region_moves_values(stmt)); "
        "if (stmt->kind != SC_MIR_CALL || sc_region_callee(program, stmt->callee_name) != nullptr) continue; "
        "for (size_t a = 0; a < stmt->call_arg_count; ++a) { uint32_t local = stmt->ref_args[a]; "
        "if (local >= fn->local_count || sc_region_leads_on(check, fn->locals[local].type)) check->summary.any_name = true; "
        "} } } }")) return false;
    if (!cleanup_body(unit, "static void sc_region_close_names(ScRegionProgram *program) {",
        "bool changed; do { changed = false; for (size_t f = 0; f < program->count; ++f) { "
        "ScRegionSummary *summary = &program->functions[f].summary; "
        "const ScMirFunc *fn = program->functions[f].fn; "
        "for (uint32_t b = 0; b < fn->block_count && !summary->any_name; ++b) { "
        "for (size_t i = 0; i < fn->blocks[b].stmt_count && !summary->any_name; ++i) { "
        "const ScMirStmt *stmt = &fn->blocks[b].stmts[i]; "
        "const ScRegionCheck *callee = stmt->kind == SC_MIR_CALL ? sc_region_callee(program, stmt->callee_name) : nullptr; "
        "if (callee == nullptr) continue; summary->any_name = callee->summary.any_name; "
        "changed |= summary->any_name; "
        "changed |= sc_bitset_union_with(&summary->names, &callee->summary.names); } } } } while (changed); }")) return false;
    if (!cleanup_body(unit, "static ScSymId sc_region_lane_name(const ScRegionLayout *layout, uint32_t lane) {",
        "ScSymId name = SC_SYM_NONE; for (bool found = true; found && !layout->coarse;) { found = false; "
        "for (uint32_t i = 0; i < layout->field_count && !found; ++i) { "
        "const ScRegionField *field = &layout->fields[i]; "
        "if (lane < field->slot || lane - field->slot >= field->layout->slots) continue; "
        "if (layout->type->kind == SC_TY_STRUCT) name = layout->type->record->fields[i].name; "
        "lane -= field->slot; layout = field->layout; found = true; } } return name; }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_unused(const ScRegionCheck *check, const ScRegionLayout *layout, uint32_t lane) {",
        "if (check->used == nullptr || check->used->any_name) return false; "
        "ScSymId name = sc_region_lane_name(layout, lane); "
        "return name != SC_SYM_NONE && (name >= check->used->names.num_bits || !sc_bitset_test(&check->used->names, name)); "
        "}")) return false;
    if (!cleanup_body(unit, "static bool sc_region_in_owned(const ScRegionCheck *check, ScMirPlace place) {",
        "if (place.local >= check->fn->local_count) return false; "
        "const ScType *type = check->fn->locals[place.local].type; "
        "if (place.has_deref) type = sc_type_pointee(type); "
        "else if (type->kind != SC_TY_STRUCT && type->kind != SC_TY_ARRAY && sc_type_is_owned(type) && place.ref_path == nullptr) return true; "
        "bool owned = false; (void)sc_region_walk_path(type, place.ref_path, &owned); return owned; }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_shared_below(const ScRegionOrigin *src, const ScRegionOrigin *dst) {",
        "if (src->input_member == SC_LOCAL_NONE || dst->input_member == SC_LOCAL_NONE) return false; "
        "uint32_t src_end = src->deep_end != 0 ? src->deep_end : src->input_member + 1; "
        "uint32_t dst_end = dst->deep_end != 0 ? dst->deep_end : dst->input_member + 1; "
        "return src->input_member < dst_end && dst->input_member < src_end; }")) return false;
    if (!cleanup_body(unit, "static ScRegionView sc_region_memory(const ScRegionCheck *check, uint32_t id) {",
        "return id == SC_REGION_UNKNOWN ? check->unknown_memory : check->origins[id].view; }")) return false;
    if (!cleanup_body(unit, "static void sc_region_reach_start(ScRegionCheck *check, ScRegionReach *reach) {",
        "if (reach->origins.words == nullptr) { "
        "reach->origins = sc_bitset_new(check->scratch, check->origin_count); "
        "reach->writable = sc_bitset_new(check->scratch, check->origin_count); "
        "reach->pending = ((uint32_t *)sc_arena_calloc_aligned((check->scratch), (2 * (size_t)check->origin_count), sizeof(uint32_t), alignof(uint32_t))); "
        "} sc_bitset_clear_all(&reach->origins); sc_bitset_clear_all(&reach->writable); reach->count = 0; }")) return false;
    if (!cleanup_body(unit, "static void sc_region_reach_value(const ScRegionCheck *check, ScRegionReach *reach, const ScBitSet *value, const ScType *leaf) {",
        "const ScType *memory = sc_type_pointee(leaf); "
        "if (memory != nullptr && memory->kind == SC_TY_FUNC) return; "
        "bool writes = leaf == nullptr || sc_type_is_mut_borrow(leaf); "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (id == SC_REGION_NULL || !sc_bitset_test(value, id)) continue; "
        "if (sc_bitset_test(&reach->origins, id) && (!writes || sc_bitset_test(&reach->writable, id))) continue; "
        "sc_bitset_set(&reach->origins, id); if (writes) sc_bitset_set(&reach->writable, id); "
        "reach->pending[reach->count++] = id; } }")) return false;
    if (!cleanup_body(unit, "static void sc_region_reach_all(const ScRegionCheck *check, ScRegionReach *reach, const ScBitSet *state) {",
        "while (reach->count > 0) { "
        "ScRegionView memory = sc_region_memory(check, reach->pending[--reach->count]); "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) "
        "if (!sc_region_unused(check, memory.layout, i)) sc_region_reach_value(check, reach, &state[memory.slot + i], sc_region_lane_type(memory.layout, i)); "
        "} }")) return false;
    if (!cleanup_body(unit, "static const ScBitSet *sc_region_reach_below(ScRegionCheck *check, ScRegionReach *reach, const ScBitSet *state,",
        "const ScBitSet *address, uint32_t member, uint32_t end) { sc_region_reach_start(check, reach); "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (id == SC_REGION_NULL || !sc_bitset_test(address, id)) continue; "
        "if (id <= SC_REGION_STATIC) sc_bitset_set(&reach->origins, id); "
        "ScRegionView memory = sc_region_memory(check, id); "
        "ScRegionLanes lanes = sc_region_lanes(memory, member, end); "
        "for (uint32_t slot = lanes.first; slot < lanes.end; ++slot) "
        "if (!sc_region_unused(check, memory.layout, slot - memory.slot)) "
        "sc_region_reach_value(check, reach, &state[slot], sc_region_lane_type(memory.layout, slot - memory.slot)); "
        "} "
        "if (sc_bitset_test(&reach->origins, SC_REGION_UNKNOWN)) sc_bitset_set(&reach->writable, SC_REGION_UNKNOWN); "
        "sc_region_reach_all(check, reach, state); return &reach->origins; }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_can_hold(const ScType *to, const ScType *from) {",
        "ScRefRelation how = sc_type_ref_relation(sc_type_pointee(from), sc_type_pointee(to)); "
        "return how.copied || how.derived; }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_wants(ScRegionWant want, const ScType *lane) {",
        "return (!want.is_mut || lane == nullptr || sc_type_is_mut_borrow(lane)) && "
        "(want.leaf == nullptr || sc_region_can_hold(want.leaf, lane)); }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_add_deep_writes(const ScRegionSummary *summary, ScBitSet *row) {",
        "if (summary->deep_count == 0) return false; bool loads = false, deep = false; "
        "for (uint32_t j = 0; j < summary->input_count && !deep; ++j) { "
        "if (summary->inputs[j].member == SC_LOCAL_NONE || !sc_bitset_test(row, SC_REGION_NULL + 1 + j)) continue; "
        "loads = true; deep = summary->inputs[j].deep; } "
        "for (uint32_t e = 0; e < summary->effect_count && !loads; ++e) loads = sc_bitset_intersects(row, &summary->effects[e].writes); "
        "if (!loads) return false; bool changed = false; "
        "for (uint32_t e = 0; deep && e < summary->effect_count; ++e) changed |= sc_bitset_union_with(row, &summary->effects[e].writes); "
        "for (uint32_t d = 0; d < summary->deep_count; ++d) changed |= sc_bitset_union_with(row, &summary->effects[summary->deep[d].effect].writes); "
        "return changed; }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_in_group(const ScRegionStored *stored, uint32_t group, const ScType *lane) {",
        "const ScType *type = stored->types[group]; "
        "return stored->any || type == lane || (type != nullptr && lane != nullptr && sc_types_equal(type, lane)); "
        "}")) return false;
    if (!cleanup_body(unit, "static ScRegionStored sc_region_stored_types(const ScRegionCheck *check) {",
        "ScRegionStored stored = {}; for (uint32_t id = 0; id < check->origin_count && !stored.any; ++id) { "
        "if (!sc_bitset_test(&check->reach.writable, id)) continue; "
        "ScRegionView memory = sc_region_memory(check, id); "
        "for (uint32_t i = 0; i < sc_region_width(memory) && !stored.any; ++i) { "
        "if (sc_region_unused(check, memory.layout, i)) continue; "
        "const ScType *lane = sc_region_lane_type(memory.layout, i); uint32_t k = 0; "
        "while (k < stored.count && !sc_region_in_group(&stored, k, lane)) ++k; "
        "if (k < stored.count) continue; "
        "if (k == sizeof stored.types / sizeof *stored.types) stored = (ScRegionStored){ .count = 1, .any = true }; "
        "else stored.types[stored.count++] = lane; } } return stored; }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_opaque_store(ScRegionCheck *check, ScBitSet *state, uint32_t id,",
        "const ScRegionStored *stored, uint32_t group) { ScRegionView memory = sc_region_memory(check, id); "
        "bool found = false; for (uint32_t i = 0; i < sc_region_width(memory); ++i) { "
        "if (sc_region_unused(check, memory.layout, i)) continue; "
        "if (stored != nullptr && !sc_region_in_group(stored, group, sc_region_lane_type(memory.layout, i))) continue; "
        "found = true; sc_region_record_write(check, id, memory.slot + i, &check->mapped); "
        "(void)sc_bitset_union_with(&state[memory.slot + i], &check->mapped); } return found; }")) return false;
    if (!cleanup_body(unit, "static const ScBitSet *sc_region_deep_targets(ScRegionCheck *check, const ScBitSet *entry, const ScMirStmt *call, const ScRegionDeep *deep) {",
        "const ScBitSet *address = sc_region_argument_leaf(check, entry, call, deep->arg, deep->leaf); "
        "(void)sc_region_reach_below(check, &check->reach, entry, address, deep->member, deep->end); "
        "return &check->reach.writable; }")) return false;
    if (!cleanup_body(unit, "static void sc_region_call_deep_writes(ScRegionCheck *check, const ScBitSet *entry, ScBitSet *state,",
        "const ScMirStmt *call, const ScRegionSummary *summary, ScDiagEngine *diag) { "
        "for (uint32_t d = 0; d < summary->deep_count; ++d) { "
        "const ScBitSet *writes = &summary->effects[summary->deep[d].effect].writes; "
        "if (sc_bitset_count(writes) == 0) continue; "
        "const ScBitSet *targets = sc_region_deep_targets(check, entry, call, &summary->deep[d]); "
        "ScRegionStored stored = sc_region_stored_types(check); for (uint32_t g = 0; g < stored.count; ++g) { "
        "ScRegionWant want = { .leaf = stored.any ? nullptr : stored.types[g] }; "
        "sc_region_substitute(check, entry, call, summary, writes, want, &check->mapped); "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (!sc_bitset_test(targets, id) || !sc_region_opaque_store(check, state, id, &stored, g)) continue; "
        "sc_bitset_clear_all(&check->targets); sc_bitset_set(&check->targets, id); "
        "if (sc_region_check_store(check, &check->mapped, &check->targets, diag, call->span)) diag = nullptr; "
        "} } } }")) return false;
    if (!cleanup_body(unit, "static bool sc_region_is_spawn(const ScMirStmt *call) {",
        "const ScType *sig = call->callee_type; "
        "return sig != nullptr && sig->kind == SC_TY_FUNC && sig->func.builtin != nullptr && "
        "sig->func.builtin->id == SC_BI_THREAD_SCOPE_SPAWN && call->call_arg_count == 3; }")) return false;
    if (!cleanup_body(unit, "static ScRegionTargets sc_region_targets(const ScRegionCheck *check, const ScMirStmt *call) {",
        "const ScType *sig = call->callee_type; bool spawn = sc_region_is_spawn(call); "
        "if (sig != nullptr && sig->kind == SC_TY_FUNC && sig->func.builtin != nullptr && !spawn) "
        "return (ScRegionTargets){ .stores = true }; "
        "if (sig == nullptr || sig->kind != SC_TY_FUNC || !check->program->is_complete || "
        "(call->callee_name != SC_SYM_NONE && !spawn)) return (ScRegionTargets){ .stores = true, .mutates = true }; "
        "size_t given = spawn ? 1 : sig->func.param_count; ScRegionTargets targets = {}; "
        "for (size_t i = 0; i < check->program->count; ++i) { "
        "const ScMirFunc *fn = check->program->functions[i].fn; "
        "const ScRegionSummary *summary = &check->program->functions[i].summary; size_t params = 0; "
        "while (params < fn->local_count && fn->locals[params].is_param) ++params; "
        "if (!fn->address_taken || params != given) continue; "
        "targets.mutates |= summary->mutates.words != nullptr; "
        "for (uint32_t e = 0; e < summary->effect_count; ++e) targets.stores |= sc_bitset_count(&summary->effects[e].writes) != 0; "
        "} return targets; }")) return false;
    if (!cleanup_body(unit, "static const ScType *sc_region_passed_type(const ScRegionCheck *check, const ScMirStmt *call, uint32_t a, uint32_t leaf) {",
        "const ScType *formal = sc_region_formal(call, a); if (sc_type_is_reference(formal)) return formal; "
        "return sc_region_lane_type(sc_region_local_view(check, sc_place_local(call->ref_args[a])).layout, leaf); "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_reach(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *call, uint32_t first, uint32_t end) {",
        "check->used = nullptr; sc_region_reach_start(check, &check->reach); "
        "for (uint32_t a = first; a < end; ++a) { "
        "ScRegionView actual = sc_region_local_view(check, sc_place_local(call->ref_args[a])); "
        "for (uint32_t l = 0; l < sc_region_width(actual); ++l) "
        "sc_region_reach_value(check, &check->reach, &state[actual.slot + l], sc_region_passed_type(check, call, a, l)); "
        "} sc_region_reach_all(check, &check->reach, state); }")) return false;
    if (!cleanup_body(unit, "static void sc_region_opaque_value(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *call,",
        "const ScType *leaf, ScBitSet *value) { sc_bitset_clear_all(value); "
        "sc_bitset_set(value, SC_REGION_UNKNOWN); "
        "for (uint32_t a = sc_region_is_spawn(call); a < call->call_arg_count; ++a) { "
        "ScRegionView actual = sc_region_local_view(check, sc_place_local(call->ref_args[a])); "
        "for (uint32_t l = 0; l < sc_region_width(actual); ++l) { "
        "const ScType *from = sc_region_passed_type(check, call, a, l); "
        "if (from != nullptr && from->kind == SC_TY_PTR && from->ptr.is_noescape) continue; "
        "if (sc_region_can_hold(leaf, from)) (void)sc_bitset_union_with(value, &state[actual.slot + l]); } } "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (!sc_bitset_test(&check->reach.origins, id)) continue; "
        "ScRegionView memory = sc_region_memory(check, id); "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) { "
        "if (sc_region_can_hold(leaf, sc_region_lane_type(memory.layout, i))) "
        "(void)sc_bitset_union_with(value, &state[memory.slot + i]); } } }")) return false;
    if (!cleanup_body(unit, "static void sc_region_use_arguments(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *call) {",
        "if (!check->summarize) return; for (uint32_t a = 0; a < call->call_arg_count; ++a) { "
        "uint32_t local = call->ref_args[a]; "
        "if (local < check->fn->local_count && sc_type_is_reference(check->fn->locals[local].type)) "
        "(void)sc_region_read_value(check, sc_region_pointer(check, state, local), nullptr, call->span); } }")) return false;
    if (!cleanup_body(unit, "static const ScType *sc_region_holder_type(const ScRegionCheck *check, uint32_t holder) {",
        "const ScMirFunc *fn = check->export_fn; "
        "return holder < fn->local_count ? fn->locals[holder].type : fn->loan_types[holder - fn->local_count]; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_relate(const ScRegionCheck *check, ScLoanCall *call, ScLoanEffect *row, const ScType *leaf) {",
        "const ScType *to = sc_type_pointee(leaf); "
        "row->is_mut = leaf == nullptr || sc_type_is_mut_borrow(leaf); "
        "for (ScLoanRange *r = row->sources; r != nullptr; r = r->next) { "
        "ScRefRelation how = sc_type_ref_relation(sc_type_pointee(sc_region_holder_type(check, r->first)), to); "
        "if (row->returned_parent && r->direct) how = (ScRefRelation){ .derived = true }; "
        "row->may_copy |= how.copied && (how.derived || row->returned_parent); "
        "if (how.derived || !how.copied) how = (ScRefRelation){ .derived = true }; r->copied = how.copied; "
        "r->derived = how.derived; row->issues |= how.derived && !row->returned_parent; } "
        "call->issued += row->issues; }")) return false;
    if (!cleanup_body(unit, "static uint32_t sc_region_loan_object(const ScRegionCheck *check, uint32_t id) {",
        "if (check->origins[id].kind != SC_REGION_ARENA) return 0; "
        "for (uint32_t l = 0; l < check->fn->local_count; ++l) { "
        "const ScRegionAllocation *site = &check->allocations[l]; if (site->arena == nullptr) continue; "
        "if (id >= site->recent.origin && id - site->recent.origin < site->recent.layout->origins) return sc_loan_object(l, false); "
        "if (id >= site->older.origin && id - site->older.origin < site->older.layout->origins) return sc_loan_object(l, true); "
        "} return 0; }")) return false;
    if (!cleanup_body(unit, "static void sc_region_direct_holder(ScRegionCheck *check, const ScMirStmt *s, uint32_t arg, uint32_t slot, ScLoanRange **list) {",
        "sc_region_leaf_holder(check, list, slot, false); "
        "uint32_t local = s->ref_args[arg], named = s->call_args[arg]; "
        "(*list)->direct = local < check->fn->local_count && sc_type_is_reference(check->fn->locals[local].type); "
        "if ((*list)->direct && named < check->fn->local_count && sc_type_is_reference(check->fn->locals[named].type)) (*list)->first = named; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_opaque_sources(ScRegionCheck *check, const ScMirStmt *s, const ScType *leaf, ScLoanEffect *row) {",
        "for (uint32_t a = sc_region_is_spawn(s); a < s->call_arg_count; ++a) { "
        "uint32_t local = s->ref_args[a]; "
        "ScRegionView actual = sc_region_local_view(check, sc_place_local(local)); "
        "for (uint32_t l = 0; l < sc_region_width(actual); ++l) { "
        "const ScType *from = sc_region_passed_type(check, s, a, l); "
        "if (from != nullptr && from->kind == SC_TY_PTR && from->ptr.is_noescape) continue; "
        "if (!sc_region_can_hold(leaf, from)) continue; "
        "sc_region_direct_holder(check, s, a, actual.slot + l, &row->sources); "
        "row->sources->writes_through = from == nullptr || sc_type_is_mut_borrow(from); } } "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (!sc_bitset_test(&check->reach.origins, id)) continue; "
        "ScRegionView memory = sc_region_memory(check, id); "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) { "
        "const ScType *from = sc_region_lane_type(memory.layout, i); "
        "if (!sc_region_can_hold(leaf, from)) continue; "
        "sc_region_leaf_holder(check, &row->sources, memory.slot + i, false); "
        "row->sources->writes_through = from == nullptr || sc_type_is_mut_borrow(from); } } }")) return false;
    if (!cleanup_body(unit, "static ScLoanEffect *sc_region_add_row(ScRegionCheck *check, ScLoanCall *call, uint32_t *count) {",
        "ScLoanEffect *row = ((ScLoanEffect *)sc_arena_calloc_aligned((check->export_arena), 1, sizeof(ScLoanEffect), alignof(ScLoanEffect))); "
        "ScLoanEffect **tail = &call->effects; while (*tail != nullptr) tail = &(*tail)->next; *tail = row; "
        "++*count; return row; }")) return false;
    if (!cleanup_body(unit, "static void sc_region_export_scope(ScRegionCheck *check, const ScBitSet *state, ScMirStmt *s, ScLoanCall *call, uint32_t *count) {",
        "ScLoanEffect *held = sc_region_add_row(check, call, count); "
        "ScLoanEffect *taken = sc_region_add_row(check, call, count); taken->taken = true; "
        "call->issues_loan = true; sc_region_opaque_sources(check, s, nullptr, held); "
        "for (ScLoanRange *r = held->sources; r != nullptr; r = r->next) { r->copied = true; "
        "if (!r->writes_through) continue; "
        "ScLoanRange *own = ((ScLoanRange *)sc_arena_calloc_aligned((check->export_arena), 1, sizeof(ScLoanRange), alignof(ScLoanRange))); "
        "*own = *r; own->next = taken->sources; taken->sources = own; } "
        "const ScBitSet *scope = sc_region_argument_leaf(check, state, s, 0, 0); "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { if (!sc_bitset_test(scope, id)) continue; "
        "ScRegionView memory = sc_region_memory(check, id); "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) { "
        "sc_region_leaf_holder(check, &held->destinations, memory.slot + i, true); "
        "sc_region_leaf_holder(check, &taken->destinations, memory.slot + i, true); } } }")) return false;
    if (!cleanup_body(unit, "static void sc_region_export_opaque(ScRegionCheck *check, const ScBitSet *state, ScMirStmt *s) {",
        "if (!s->call_arg_count) return; ScRegionTargets targets = sc_region_targets(check, s); "
        "bool spawn = sc_region_is_spawn(s); ScRegionView dst = sc_region_local_view(check, s->dst); "
        "ScLoanCall *call = ((ScLoanCall *)sc_arena_calloc_aligned((check->export_arena), 1, sizeof(ScLoanCall), alignof(ScLoanCall))); "
        "call->reads = ((ScLoanRange * *)sc_arena_calloc_aligned((check->export_arena), (s->call_arg_count), sizeof(ScLoanRange *), alignof(ScLoanRange *))); "
        "s->loan_call = call; for (uint32_t a = spawn; a < s->call_arg_count; ++a) { "
        "uint32_t local = s->ref_args[a]; "
        "ScRegionView actual = sc_region_local_view(check, sc_place_local(local)); "
        "if (sc_region_width(actual) == 0 || sc_type_is_reference(check->fn->locals[local].type)) continue; "
        "for (uint32_t l = 0; l < sc_region_width(actual); ++l) { "
        "const ScType *lane = sc_region_lane_type(actual.layout, l); "
        "sc_region_leaf_holder(check, &call->reads[a], actual.slot + l, false); "
        "call->reads[a]->writes_through = targets.mutates && (lane == nullptr || sc_type_is_mut_borrow(lane)); "
        "call->reads[a]->root = a << 16; } } for (uint32_t a = spawn; a < s->call_arg_count; ++a) { "
        "sc_region_reach(check, state, s, a, a + 1); for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (!sc_bitset_test(&check->reach.origins, id)) continue; "
        "ScRegionView memory = sc_region_memory(check, id); "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) { "
        "const ScType *lane = sc_region_lane_type(memory.layout, i); "
        "sc_region_leaf_holder(check, &call->reads[a], memory.slot + i, false); "
        "call->reads[a]->writes_through = targets.mutates && (lane == nullptr || sc_type_is_mut_borrow(lane)); "
        "call->reads[a]->root = a << 16; } } } "
        "sc_region_reach(check, state, s, spawn, (uint32_t)s->call_arg_count); uint32_t count = 0; "
        "if (sc_type_is_reference(check->fn->locals[s->dst.local].type)) { "
        "const ScType *result = check->fn->locals[s->dst.local].type; if (!sc_region_is_static(result)) { "
        "ScLoanEffect *row = sc_region_add_row(check, call, &count); row->returned_parent = true; "
        "sc_region_opaque_sources(check, s, result, row); sc_region_relate(check, call, row, result); } "
        "} else { for (uint32_t i = 0; i < sc_region_width(dst); ++i) { "
        "const ScType *lane = sc_region_lane_type(dst.layout, i); "
        "ScLoanEffect *row = sc_region_add_row(check, call, &count); "
        "sc_region_opaque_sources(check, s, lane, row); "
        "sc_region_leaf_holder(check, &row->destinations, dst.slot + i, false); "
        "sc_region_relate(check, call, row, lane); } } "
        "if (spawn) sc_region_export_scope(check, state, s, call, &count); if (targets.stores) { "
        "ScRegionStored stored = sc_region_stored_types(check); for (uint32_t g = 0; g < stored.count; ++g) { "
        "const ScType *lane = stored.any ? nullptr : stored.types[g]; "
        "ScLoanEffect *row = sc_region_add_row(check, call, &count); "
        "sc_region_opaque_sources(check, s, lane, row); sc_region_relate(check, call, row, lane); "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (!sc_bitset_test(&check->reach.writable, id)) continue; "
        "ScRegionView memory = sc_region_memory(check, id); "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) "
        "if (sc_region_in_group(&stored, g, sc_region_lane_type(memory.layout, i))) "
        "sc_region_leaf_holder(check, &row->destinations, memory.slot + i, true); } } } "
        "if (count > check->export_fn->loan_scratch) check->export_fn->loan_scratch = count; }")) return false;
    if (!cleanup_body(unit, "static uint32_t sc_region_input_below(const ScRegionSummary *summary, uint32_t j) {",
        "const ScRegionInput *in = &summary->inputs[j]; if (in->member == SC_LOCAL_NONE) return SC_BELOW_ANY; "
        "for (uint32_t k = j; k < summary->input_count; ++k) { "
        "const ScRegionInput *deep = &summary->inputs[k]; "
        "if (deep->arg != in->arg || deep->leaf != in->leaf) break; "
        "if (deep->deep && in->member >= deep->member && in->member < deep->end) return SC_REGION_NULL + 1 + k; "
        "} return 0; }")) return false;
    if (!cleanup_body(unit, "static void sc_region_export_uses(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *s, const ScRegionSummary *summary,",
        "ScLoanCall *call, bool *arg_writes, const ScBitSet *facts, bool writes) { "
        "const ScBitSet *row = sc_region_call_inputs(check, state, s, summary, facts); "
        "for (uint32_t j = 0; j < summary->input_count; ++j) { const ScRegionInput *in = &summary->inputs[j]; "
        "uint32_t id = SC_REGION_NULL + 1 + j; "
        "if (in->arg >= s->call_arg_count || !sc_bitset_test(row, id)) continue; "
        "uint32_t local = s->ref_args[in->arg]; "
        "if (in->member == SC_LOCAL_NONE && local < check->fn->local_count && "
        "sc_type_is_reference(check->fn->locals[local].type)) { arg_writes[in->arg] |= writes; continue; } "
        "ScLoanRange *before = call->reads[in->arg]; "
        "sc_region_input_holders(check, state, s, in, (ScRegionWant){ .is_mut = writes }, &call->reads[in->arg]); "
        "for (ScLoanRange *r = call->reads[in->arg]; r != before; r = r->next) { "
        "r->root = in->arg << 16 | in->leaf; r->input = id; r->below = sc_region_input_below(summary, j); "
        "r->writes_through = writes; "
        "r->written_field = writes && !in->deep && sc_bitset_test(facts, id) ? summary->written_fields[j] : 0; "
        "} } }")) return false;
    if (!cleanup_body(unit, "static void sc_region_row_sources(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *s, const ScRegionCheck *callee,",
        "const ScBitSet *inputs, const ScType *leaf, ScLoanEffect *row) { "
        "const ScRegionSummary *summary = &callee->summary; "
        "for (uint32_t j = 0; j < summary->input_count; ++j) { const ScRegionInput *in = &summary->inputs[j]; "
        "if (in->arg >= s->call_arg_count || !sc_bitset_test(inputs, SC_REGION_NULL + 1 + j) || "
        "(row->returned_parent && sc_region_replaced(check, state, s, callee, in, inputs))) continue; "
        "sc_region_input_holders(check, state, s, in, (ScRegionWant){ .leaf = leaf }, &row->sources); } }")) return false;
    if (!cleanup_body(unit, "static void sc_region_export_deep(ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *s,",
        "const ScRegionCheck *callee, ScLoanCall *call, uint32_t *count) { "
        "const ScRegionSummary *summary = &callee->summary; "
        "for (uint32_t d = 0; d < summary->deep_count; ++d) { "
        "const ScBitSet *writes = &summary->effects[summary->deep[d].effect].writes; "
        "if (sc_bitset_count(writes) == 0) continue; "
        "const ScBitSet *targets = sc_region_deep_targets(check, state, s, &summary->deep[d]); "
        "ScRegionStored stored = sc_region_stored_types(check); for (uint32_t g = 0; g < stored.count; ++g) { "
        "const ScType *lane = stored.any ? nullptr : stored.types[g]; "
        "ScLoanEffect *row = sc_region_add_row(check, call, count); "
        "sc_region_row_sources(check, state, s, callee, sc_region_call_inputs(check, state, s, summary, writes), lane, row); "
        "sc_region_relate(check, call, row, lane); for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (!sc_bitset_test(targets, id)) continue; ScRegionView memory = sc_region_memory(check, id); "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) "
        "if (!sc_region_unused(check, memory.layout, i) && sc_region_in_group(&stored, g, sc_region_lane_type(memory.layout, i))) "
        "sc_region_leaf_holder(check, &row->destinations, memory.slot + i, true); } } } }")) return false;
    if (!cleanup_body(unit, "static void sc_region_incoming(ScRegionCheck *check, const ScRegionParameter *parameter) {",
        "ScLoanRange **list = &check->export_fn->incoming; "
        "sc_region_range(check, list, parameter->pointee, false); "
        "for (uint32_t k = 0; k < parameter->deep_count; ++k) { "
        "sc_region_leaf_holder(check, list, parameter->pointee.slot + sc_region_width(parameter->pointee) + k, false); "
        "(*list)->below = SC_BELOW_ANY; } }")) return false;
    if (!cleanup_body(unit, "static void sc_region_name_holders(const ScRegionCheck *check, ScRegionView view) {",
        "ScMirFunc *fn = check->export_fn; for (uint32_t i = 0; i < sc_region_width(view); ++i) { "
        "uint32_t holder = check->holders[view.slot + i]; "
        "if (holder >= fn->local_count) fn->loan_types[holder - fn->local_count] = sc_region_lane_type(view.layout, i); "
        "} }")) return false;
    if (!cleanup_body(unit, "static void sc_region_drop_below(ScRegionCheck *check, ScBitSet *state, ScMirStmt *stmt, ScRegionView view,",
        "uint32_t member, uint32_t end, bool writes, ScDiagEngine *diag) { "
        "sc_region_reach_start(check, &check->below); "
        "ScRegionLanes lanes = sc_region_lanes(view, member, end); "
        "for (uint32_t slot = lanes.first; slot < lanes.end; ++slot) "
        "sc_region_reach_value(check, &check->below, &state[slot], sc_region_lane_type(view.layout, slot - view.slot)); "
        "sc_region_reach_all(check, &check->below, state); "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (!sc_bitset_test(&check->below.origins, id)) continue; "
        "ScRegionView memory = sc_region_memory(check, id); "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) { "
        "if (sc_region_unused(check, memory.layout, i)) continue; "
        "const ScType *lane = sc_region_lane_type(memory.layout, i); "
        "bool written = writes && (lane == nullptr || sc_type_is_mut_borrow(lane)); "
        "if (written) sc_region_mutations(check, &state[memory.slot + i], 0); if (diag && check->export_fn) { "
        "sc_region_leaf_holder(check, &stmt->drop_reads, memory.slot + i, false); "
        "stmt->drop_reads->writes_through = written; } "
        "(void)sc_region_read_value(check, &state[memory.slot + i], diag, stmt->span); } } }")) return false;
    if (!cleanup_body(unit, "static void sc_walk_add_value(ScDropWalk *w, ScWalkValues *values, uint32_t slot, unsigned depth) {",
        "ScWalkFact *p = ((ScWalkFact *)sc_arena_calloc_aligned((&w->pool), 1, sizeof(ScWalkFact), alignof(ScWalkFact))); "
        "*p = (ScWalkFact){ slot, depth, values->list }; values->list = p; }")) return false;
    if (!cleanup_body(unit, "static void sc_walk_below(ScDropWalk *w, ScWalkValues *values, uint32_t slot) {",
        "if (values->seen == nullptr) values->seen = ((bool *)sc_arena_calloc_aligned((&w->pool), (w->caller->slot_count), sizeof(bool), alignof(bool))); "
        "uint32_t *pending = ((uint32_t *)sc_arena_calloc_aligned((&w->pool), (w->caller->slot_count), sizeof(uint32_t), alignof(uint32_t))); "
        "uint32_t count = 0; pending[count++] = slot; while (count > 0) { "
        "const ScBitSet *row = &w->state[pending[--count]]; "
        "for (uint32_t id = 0; id < w->caller->origin_count; ++id) { if (!sc_bitset_test(row, id)) continue; "
        "ScRegionView memory = sc_region_memory(w->caller, id); "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) { uint32_t next = memory.slot + i; "
        "if (values->seen[next] || sc_region_unused(w->caller, memory.layout, i)) continue; "
        "values->seen[next] = true; sc_walk_add_value(w, values, next, 3); pending[count++] = next; } } } }")) return false;
    if (!cleanup_body(unit, "static ScWalkFact *sc_walk_input(ScDropWalk *w, const ScWalkFact *base, uint32_t member, uint32_t end, bool deep) {",
        "ScWalkValues values = {}; if (member == SC_LOCAL_NONE) { "
        "sc_walk_add_value(w, &values, base->slot, base->depth); return values.list; } "
        "uint32_t count = base->slot ? w->caller->origin_count : 1; for (uint32_t id = 0; id < count; ++id) { "
        "ScRegionView view = base->slot ? sc_region_memory(w->caller, id) : w->self; "
        "if (base->slot && !sc_bitset_test(&w->state[base->slot], id)) continue; "
        "ScRegionLanes lanes = sc_region_lanes(view, member, end); "
        "for (uint32_t slot = lanes.first; slot < lanes.end; ++slot) { "
        "if (deep) sc_walk_below(w, &values, slot); "
        "else sc_walk_add_value(w, &values, slot, base->depth < 3 ? base->depth + 1 : 3); } } "
        "return values.list; }")) return false;
    if (!cleanup_body(unit, "static void sc_walk_store_below(ScDropWalk *w, const ScWalkFact *base, const ScRegionDeep *deep, ScWalkFact value) {",
        "if (!value.slot) return; "
        "for (const ScWalkFact *p = sc_walk_input(w, base, deep->member, deep->end, true); p; p = p->next) { "
        "for (uint32_t id = 0; id < w->caller->origin_count; ++id) { "
        "ScRegionView memory = sc_region_memory(w->caller, id); "
        "if (p->slot < memory.slot || p->slot - memory.slot >= sc_region_width(memory)) continue; "
        "w->changed |= sc_drop_union(w->caller, w->state, w->event, id, p->slot, value.slot, w->diag); } } }")) return false;
    if (!cleanup_body(unit, "static bool sc_walk_gives(const ScBitSet *row, uint32_t bit) {",
        "return sc_bitset_test(row, bit) || sc_bitset_test(row, SC_REGION_UNKNOWN); }")) return false;
    if (!cleanup_body(unit, "static ScWalkFact *sc_walk_target(ScDropWalk *w, const ScMirStmt *s, uint32_t arg, uint32_t leaf) {",
        "if (arg >= s->call_arg_count) return nullptr; "
        "ScRegionView target = sc_region_local_view(w->body, sc_place_local(s->ref_args[arg])); "
        "return leaf < sc_region_width(target) ? w->facts[target.slot + leaf] : nullptr; }")) return false;
    return true;
}

static bool admit_lowering_depth(const char *unit) {
    if (!cleanup_body(unit, "static void sc_arg_read(ScLowerCtx *lc, uint32_t *arg, uint32_t snapshot) {",
        "ScArgRead *read = ((ScArgRead *)sc_arena_calloc_aligned((lc->arena), 1, sizeof(ScArgRead), alignof(ScArgRead))); "
        "*read = (ScArgRead){ .arg = arg, .snapshot = snapshot, .block = lc->cur_block, .block_count = lc->fn->block_count, "
        ".stmt = lc->fn->blocks[lc->cur_block].stmt_count, .next = lc->arg_reads }; lc->arg_reads = read; }")) return false;
    if (!cleanup_body(unit, "static bool sc_may_change(const ScMirStmt *stmt, uint32_t local, bool has_address) {",
        "return stmt->dst.local == local || (has_address && (stmt->kind == SC_MIR_CALL || stmt->kind == SC_MIR_DROP || "
        "stmt->dst.has_deref || stmt->src.has_deref)); }")) return false;
    if (!cleanup_body(unit, "static void sc_settle_arg_reads(const ScLowerCtx *lc) {",
        "const ScMirFunc *fn = lc->fn; "
        "for (const ScArgRead *read = lc->arg_reads; read != nullptr; read = read->next) { "
        "bool has_address = false, changed = false; for (uint32_t b = 0; b < fn->block_count; ++b) "
        "for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) { "
        "const ScMirStmt *stmt = &fn->blocks[b].stmts[i]; "
        "has_address |= stmt->src.local == *read->arg && !stmt->src.has_deref && "
        "(stmt->kind == SC_MIR_BORROW || (stmt->kind == SC_MIR_REF && stmt->ref_kind == SC_REF_ADDRESS)); } "
        "for (uint32_t b = 0; b < fn->block_count && !changed; ++b) { "
        "if (b != read->block && (b < read->block_count || b > read->call_block)) continue; "
        "size_t end = b == read->call_block ? read->call_stmt : fn->blocks[b].stmt_count; "
        "for (size_t i = b == read->block ? read->stmt : 0; i < end && !changed; ++i) "
        "changed = sc_may_change(&fn->blocks[b].stmts[i], *read->arg, has_address); } "
        "if (changed) *read->arg = read->snapshot; } }")) return false;
    if (!cleanup_body(unit, "static void sc_write_through(ScLowerCtx *lc, const ScExpr *e, ScMirPlace place, ScMirPlace storage, ScSpan span) {",
        "const ScMirPlace *through = sc_borrow_through(lc, e, place, storage); if (through == nullptr) return; "
        "sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_WRITE, .span = span, .dst = *through, .src = storage }); "
        "}")) return false;
    return true;
}

#endif
