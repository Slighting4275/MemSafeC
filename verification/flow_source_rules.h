/* Fixed preprocessing patterns for the rules in FRONTEND_FLOW.md. */
static bool admit_region_inputs(const char *unit) {
    if (!cleanup_body(unit, "static ScRegionCheck *sc_region_callee(const ScRegionProgram *program, ScSymId name) {",
        "if (name == SC_SYM_NONE) return nullptr; "
        "for (size_t i = 0; i < program->count; ++i) { "
        "if (program->functions[i].fn->name == name) return &program->functions[i]; "
        "} "
        "return nullptr; "
        "}")) return false;
    if (!cleanup_body(unit, "static uint32_t sc_region_add_origin(ScRegionCheck *check, ScRegionOrigin origin) {",
        "if (check->origin_count == check->origin_cap) { "
        "uint32_t capacity = check->origin_cap == 0 ? 32 : check->origin_cap * 2; "
        "ScRegionOrigin *items = realloc(check->origins, (size_t)capacity * sizeof(*items)); "
        "if (items == nullptr) abort(); "
        "check->origins = items; "
        "check->origin_cap = capacity; "
        "} "
        "uint32_t id = check->origin_count++; "
        "check->origins[id] = origin; "
        "return id; "
        "}")) return false;
    if (!cleanup_body(unit, "static bool sc_region_is_static(const ScType *type) {",
        "return type->kind == SC_TY_PTR && type->ptr.is_static_lt; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_parameter(ScRegionCheck *check, uint32_t arg, uint32_t leaf,",
        "const ScRegionLayout *layout, ScRegionParameter *parameters) { "
        "if (layout->slots == 0) return; "
        "if (layout->field_count != 0 && !layout->coarse) { "
        "for (uint32_t i = 0; i < layout->field_count; ++i) { "
        "const ScRegionField *field = &layout->fields[i]; "
        "sc_region_parameter(check, arg, leaf + field->slot, field->layout, parameters); "
        "} "
        "return; "
        "} "
        "ScRegionParameter *parameter = &parameters[leaf]; "
        "parameter->arg = arg; "
        "parameter->leaf = leaf; "
        "ScRegionOrigin origin = { "
        ".kind = SC_REGION_PARAM, .local = arg, .parameter = parameter, .input_member = SC_LOCAL_NONE, "
        "}; "
        "const ScType *type = layout->type; "
        "parameter->type = type; "
        "const ScType *inner = type->kind == SC_TY_PTR ? type->ptr.inner "
        ": type->kind == SC_TY_SLICE ? type->slice.elem : nullptr; "
        "if (inner != nullptr && sc_type_contains_reference(inner)) { "
        "const ScRegionLayout *memory = sc_region_layout(check, inner, false); "
        "parameter->pointee = (ScRegionView){ .layout = memory, .slot = check->slot_count, "
        ".origin = check->origin_count, .weak = type->kind == SC_TY_SLICE }; "
        "parameter->origin = parameter->pointee.origin; "
        "parameter->first_effect = check->summary.effect_count; "
        "check->summary.effect_count += memory->slots; "
        "check->summary.output_count += memory->slots != 0; "
        "check->slot_count += memory->slots; "
        "sc_region_address_object(check, parameter->pointee, origin); "
        "parameter->first_input = check->origin_count; "
        "for (uint32_t i = 0; i < memory->slots; ++i) { "
        "origin.input_member = i; "
        "(void)sc_region_add_origin(check, origin); "
        "} "
        "} else if (sc_region_is_static(type)) { "
        "parameter->origin = SC_REGION_STATIC; "
        "} else { "
        "parameter->origin = sc_region_add_origin(check, origin); "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_summary_inputs(ScRegionCheck *check) {",
        "ScRegionSummary *summary = &check->summary; "
        "summary->input_count = check->origin_count - (SC_REGION_NULL + 1); "
        "ScRegionInput *inputs = ((ScRegionInput *)sc_arena_calloc_aligned((check->scratch), (summary->input_count), sizeof(ScRegionInput), alignof(ScRegionInput))); "
        "for (uint32_t i = 0; i < summary->input_count; ++i) { "
        "const ScRegionOrigin *origin = &check->origins[i + SC_REGION_NULL + 1]; "
        "const ScRegionParameter *parameter = origin->parameter; "
        "inputs[i] = (ScRegionInput){ .arg = parameter->arg, .leaf = parameter->leaf, .member = origin->input_member }; "
        "if (origin->view.layout != nullptr) { "
        "inputs[i].projection = origin->view.origin - parameter->pointee.origin; "
        "inputs[i].address_count = parameter->pointee.layout->origins; "
        "} "
        "} "
        "summary->inputs = inputs; "
        "ScRegionOutput *outputs = ((ScRegionOutput *)sc_arena_calloc_aligned((check->scratch), (summary->output_count), sizeof(ScRegionOutput), alignof(ScRegionOutput))); "
        "uint32_t count = 0; "
        "for (uint32_t arg = 0; arg < check->fn->local_count && check->fn->locals[arg].is_param; ++arg) { "
        "const ScRegionLocal *local = &check->locals[arg]; "
        "for (uint32_t leaf = 0; leaf < sc_region_width(local->view); ++leaf) { "
        "const ScRegionParameter *parameter = &local->parameters[leaf]; "
        "uint32_t width = sc_region_width(parameter->pointee); "
        "if (width == 0) continue; "
        "outputs[count++] = (ScRegionOutput){ "
        ".arg = arg, .leaf = leaf, .first_effect = parameter->first_effect, "
        ".effect_count = width, .weak = parameter->pointee.weak, "
        "}; "
        "} "
        "} "
        "summary->outputs = outputs; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScRegionView sc_region_local_view(const ScRegionCheck *check, ScMirPlace place) {",
        "if (place.local >= check->fn->local_count) return (ScRegionView){}; "
        "return sc_region_project(check->locals[place.local].view, place.ref_path); "
        "}")) return false;
    if (!cleanup_body(unit, "static ScRegionView sc_region_target_view(const ScRegionCheck *check, uint32_t id, ScMirPlace place) {",
        "if(id==SC_REGION_UNKNOWN)return check->unknown_memory;"
        "return sc_region_project(check->origins[id].view, place.ref_path); "
        "}")) return false;
    if (!cleanup_body(unit, "static const ScBitSet *sc_region_untracked(const ScRegionCheck *check, uint32_t local) {",
        "if (local == SC_LOCAL_NONE) return &check->static_value; "
        "if (local < check->fn->local_count && check->fn->locals[local].type->kind == SC_TY_NULLPTR) return &check->null_value; "
        "return &check->unknown; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_copy(ScBitSet *dst, const ScBitSet *src) {",
        "if (dst != src) memcpy(dst->words, src->words, dst->num_words * sizeof(*dst->words)); "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_fill_parameter(ScBitSet *state, ScRegionView view, uint32_t origin) {",
        "if (sc_region_width(view) == 0) return; "
        "if (view.layout->field_count == 0 || view.layout->coarse) { "
        "sc_region_fill(state, view, sc_region_is_static(view.layout->type) ? SC_REGION_STATIC : origin); "
        "return; "
        "} "
        "bool array = view.layout->type->kind == SC_TY_ARRAY; "
        "for (uint32_t i = 0; i < view.layout->field_count; ++i) { "
        "sc_region_fill_parameter(state, sc_region_child(view, array ? SC_FIELD_ELEMENT : i), origin); "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_seed_arguments(const ScRegionCheck *check, ScBitSet *state, uint32_t local) {",
        "const ScRegionLocal *entry = &check->locals[local]; "
        "for (uint32_t i = 0; i < sc_region_width(entry->view); ++i) { "
        "const ScRegionParameter *parameter = &entry->parameters[i]; "
        "ScBitSet *value = &state[entry->view.slot + i]; "
        "sc_bitset_clear_all(value); "
        "sc_bitset_set(value, parameter->origin); "
        "for (uint32_t j = 0; j < sc_region_width(parameter->pointee); ++j) { "
        "ScBitSet *member = &state[parameter->pointee.slot + j]; "
        "sc_bitset_clear_all(member); "
        "sc_bitset_set(member, parameter->first_input + j); "
        "} "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_add_summary(ScRegionCheck *check, ScBitSet *dst, const ScBitSet *src) {",
        "check->summary_changed = sc_bitset_union_with(dst, src) || check->summary_changed; "
        "}")) return false;
    if (!cleanup_body(unit, "static bool sc_scope_encloses(const ScMirScope *outer, const ScMirScope *inner) {",
        "while (inner->depth > outer->depth) inner = inner->parent; "
        "return inner == outer; "
        "}")) return false;
    if (!cleanup_body(unit, "static bool sc_arena_encloses(const ScStmt *outer, const ScStmt *inner) {",
        "for (; inner != nullptr; inner = inner->arena_s.parent_arena) { "
        "if (inner == outer) return true; "
        "} "
        "return false; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_escape(const ScRegionCheck *check, ScDiagEngine *diag, ScSpan span,",
        "uint32_t id, bool is_return) { "
        "const ScRegionOrigin *origin = &check->origins[id]; "
        "ScDiagLabel label; "
        "if (origin->kind == SC_REGION_ARENA) { "
        "label = (ScDiagLabel){ .span = origin->arena->stmt->span, .message = \"backing arena declared here\" }; "
        "} else { "
        "label = (ScDiagLabel){ .span = check->fn->locals[origin->local].span, "
        ".message = origin->kind == SC_REGION_PARAM "
        "? \"reference originates from this parameter\" "
        ": \"backing local declared here\" }; "
        "} "
        "const char *code = origin->kind == SC_REGION_ARENA ? \"SC0403\" : is_return ? \"SC0402\" : \"SC0405\"; "
        "const char *message = is_return "
        "? (origin->kind == SC_REGION_ARENA ? \"cannot return a reference to a local arena\" "
        ": \"cannot return a reference to storage that does not outlive the call\") "
        ": \"cannot store a reference in storage that can outlive its backing region\"; "
        "sc_diag_emit(diag, SC_DIAG_ERROR, code, span, message, &label, 1, nullptr, nullptr); "
        "}")) return false;
    if (!cleanup_body(unit, "static bool sc_region_check_store(const ScRegionCheck *check, const ScBitSet *value,",
        "const ScBitSet *targets, ScDiagEngine *diag, ScSpan span) { "
        "if (diag == nullptr) return false; "
        "for (uint32_t src = SC_REGION_NULL + 1; src < check->origin_count; ++src) { "
        "if (!sc_bitset_test(value, src)) continue; "
        "for (uint32_t dst = 0; dst < check->origin_count; ++dst) { "
        "if (sc_bitset_test(targets, dst) && !sc_region_outlives(check, src, dst)) { "
        "sc_region_escape(check, diag, span, src, false); "
        "return true; "
        "} "
        "} "
        "} "
        "return false; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_record_write(ScRegionCheck *check, uint32_t id, uint32_t slot, const ScBitSet *value) {",
        "if (!check->summarize || check->origins[id].kind != SC_REGION_PARAM) return; "
        "const ScRegionParameter *parameter = check->origins[id].parameter; "
        "ScRegionView view = parameter->pointee; "
        "if (slot < view.slot || slot - view.slot >= sc_region_width(view)) return; "
        "sc_region_add_summary(check, &check->summary.effects[parameter->first_effect + slot - view.slot].writes, value); "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_record_store(ScRegionCheck *check, const ScBitSet *state, uint32_t id,",
        "ScRegionView dst, ScRegionView src, const ScBitSet *fallback) { "
        "if (!check->summarize || check->origins[id].kind != SC_REGION_PARAM) return; "
        "uint32_t width = sc_region_width(dst); "
        "uint32_t source_width = sc_region_width(src); "
        "if (source_width != 0 && source_width != width) { "
        "sc_bitset_clear_all(&check->combined); "
        "for (uint32_t i = 0; i < source_width; ++i) { "
        "(void)sc_bitset_union_with(&check->combined, &state[src.slot + i]); "
        "} "
        "source_width = 0; "
        "fallback = &check->combined; "
        "} "
        "for (uint32_t i = 0; i < width; ++i) { "
        "const ScBitSet *value = source_width != 0 ? &state[src.slot + i] : fallback; "
        "sc_region_record_write(check, id, dst.slot + i, value); "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_check_return(const ScRegionCheck *check, const ScBitSet *state,",
        "const ScMirStmt *stmt, ScDiagEngine *diag) { "
        "ScRegionView view = sc_region_local_view(check, stmt->src); "
        "for (uint32_t i = 0; i < sc_region_width(view); ++i) { "
        "for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) { "
        "ScRegionKind kind = check->origins[id].kind; "
        "if ((kind == SC_REGION_LOCAL || kind == SC_REGION_ARENA || sc_region_is_noescape(&check->origins[id])) && "
        "sc_bitset_test(&state[view.slot + i], id)) { "
        "sc_region_escape(check, diag, stmt->span, id, true); "
        "return; "
        "} "
        "} "
        "} "
        "const ScBitSet *value = sc_region_width(view) == 1 ? &state[view.slot] : sc_region_untracked(check, stmt->src.local); "
        "if (sc_region_not_static(check, value, check->fn->ret_type, sc_region_view_type(view)) != SC_REGION_NULL) { "
        "sc_diag_error(diag, \"SC0404\", stmt->span, \"returned pointer does not satisfy required 'static lifetime\"); "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static const ScBitSet *sc_region_argument_leaf(const ScRegionCheck *check, const ScBitSet *state,",
        "const ScMirStmt *call, uint32_t arg, uint32_t leaf) { "
        "if (arg >= call->call_arg_count) return &check->unknown; "
        "uint32_t local = call->ref_args[arg]; "
        "ScRegionView view = sc_region_local_view(check, sc_place_local(local)); "
        "if (leaf < sc_region_width(view)) return &state[view.slot + leaf]; "
        "return sc_region_untracked(check, local); "
        "}")) return false;
    if (!cleanup_body(unit, "static const ScType *sc_region_leaf_type(const ScRegionLayout *layout, uint32_t leaf) {",
        "if (layout->coarse || layout->field_count == 0) return layout->type; "
        "for (uint32_t i = 0; i < layout->field_count; ++i) { "
        "const ScRegionField *field = &layout->fields[i]; "
        "if (leaf >= field->slot && leaf - field->slot < field->layout->slots) { "
        "return sc_region_leaf_type(field->layout, leaf - field->slot); "
        "} "
        "} "
        "return layout->type; "
        "}")) return false;
    if (!cleanup_body(unit, "static const ScType *sc_region_formal(const ScMirStmt *call, size_t arg) {",
        "const ScType *sig = call->callee_type; "
        "return sig != nullptr && sig->kind == SC_TY_FUNC && arg < sig->func.param_count ? sig->func.params[arg] : nullptr; "
        "}")) return false;
    if (!cleanup_body(unit, "static const ScType *sc_region_opaque_memory(const ScType *formal) {",
        "if (formal == nullptr) return nullptr; "
        "if (formal->kind == SC_TY_PTR) return formal->ptr.inner; "
        "if (formal->kind == SC_TY_SLICE) return formal->slice.elem; "
        "return nullptr; "
        "}")) return false;
    if (!cleanup_body(unit, "static bool sc_region_opaque_writes(const ScType *formal, const ScType *memory) {",
        "if (!sc_type_contains_reference(memory)) return false; "
        "if (formal->kind == SC_TY_SLICE) return !formal->slice.is_const_elem; "
        "return memory->kind == SC_TY_SLICE || !memory->is_const; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_opaque_call(ScRegionCheck *check, ScBitSet *state, const ScMirStmt *call,",
        "ScRegionView dst, ScDiagEngine *diag) { "
        "bool writes = false; "
        "bool reads = false; "
        "for (size_t a = 0; a < call->call_arg_count; ++a) { "
        "const ScType *type = sc_region_formal(call, a); "
        "const ScType *memory = sc_region_opaque_memory(type); "
        "reads |= sc_type_contains_reference(memory); "
        "writes |= sc_region_opaque_writes(type, memory); "
        "} "
        "if (sc_region_width(dst) == 0 && !reads) return; "
        "sc_bitset_clear_all(&check->mapped); "
        "sc_bitset_set(&check->mapped, SC_REGION_UNKNOWN); "
        "for (uint32_t a = 0; a < call->call_arg_count; ++a) { "
        "uint32_t local = call->ref_args[a]; "
        "ScRegionView actual = sc_region_local_view(check, sc_place_local(local)); "
        "const ScType *formal = sc_region_formal(call, a); "
        "for (uint32_t l = 0; l < sc_region_width(actual); ++l) { "
        "const ScType *leaf = formal != nullptr && formal->kind == SC_TY_PTR "
        "? formal : sc_region_leaf_type(actual.layout, l); "
        "const ScBitSet *input = &state[actual.slot + l]; "
        "if (leaf->kind != SC_TY_PTR || !leaf->ptr.is_noescape) (void)sc_bitset_union_with(&check->mapped, input); "
        "for (uint32_t id = SC_REGION_NULL + 1; id < check->origin_count; ++id) { "
        "if (!sc_bitset_test(input, id)) continue; "
        "ScRegionView memory = check->origins[id].view; "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) { "
        "(void)sc_bitset_union_with(&check->mapped, &state[memory.slot + i]); "
        "} "
        "} "
        "} "
        "} "
        "bool reported = sc_region_read_value(check, &check->mapped, diag, call->span); "
        "if (reported) diag = nullptr; "
        "for (uint32_t i = 0; i < sc_region_width(dst); ++i) { "
        "const ScType *type = sc_region_leaf_type(dst.layout, i); "
        "sc_region_copy(&state[dst.slot + i], sc_region_is_static(type) ? &check->static_value : &check->mapped); "
        "} "
        "if (!writes) return; "
        "for (uint32_t a = 0; a < call->call_arg_count; ++a) { "
        "const ScType *type = sc_region_formal(call, a); "
        "if (!sc_region_opaque_writes(type, sc_region_opaque_memory(type))) continue; "
        "sc_region_copy(&check->targets, sc_region_argument_leaf(check, state, call, a, 0)); "
        "if (sc_region_check_store(check, &check->mapped, &check->targets, diag, call->span)) diag = nullptr; "
        "for (uint32_t id = 0; id < check->origin_count; ++id) { "
        "if (!sc_bitset_test(&check->targets, id)) continue; "
        "ScRegionView memory = check->origins[id].view; "
        "for (uint32_t i = 0; i < sc_region_width(memory); ++i) { "
        "sc_region_record_write(check, id, memory.slot + i, &check->mapped); "
        "(void)sc_bitset_union_with(&state[memory.slot + i], &check->mapped); "
        "} "
        "} "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_region_allocate_solver(ScRegionCheck *check) {",
        "uint32_t width = check->slot_count; "
        "uint32_t blocks = check->fn->block_count; "
        "ScArena *arena = check->scratch; "
        "check->outputs = ((ScBitSet *)sc_arena_calloc_aligned((arena), ((size_t)blocks * width), sizeof(ScBitSet), alignof(ScBitSet))); "
        "check->state = ((ScBitSet *)sc_arena_calloc_aligned((arena), (width), sizeof(ScBitSet), alignof(ScBitSet))); "
        "check->reachable = ((bool *)sc_arena_calloc_aligned((arena), (blocks), sizeof(bool), alignof(bool))); "
        "check->call_entry = ((ScBitSet *)sc_arena_calloc_aligned((arena), (width), sizeof(ScBitSet), alignof(ScBitSet))); "
        "check->call_written = ((bool *)sc_arena_calloc_aligned((arena), (width), sizeof(bool), alignof(bool))); "
        "for (uint32_t l = 0; l < width; ++l) { "
        "check->state[l] = sc_bitset_new(arena, check->origin_count); "
        "check->call_entry[l] = sc_bitset_new(arena, check->origin_count); "
        "for (uint32_t b = 0; b < blocks; ++b) { "
        "check->outputs[(size_t)b * width + l] = sc_bitset_new(arena, check->origin_count); "
        "} "
        "} "
        "}")) return false;
    return true;
}

static bool admit_mir_flow(const char *unit) {
    if (!cleanup_body(unit, "static uint32_t sc_mir_add_block(ScMirFunc *fn) {",
        "if (fn->block_count >= fn->block_cap) { "
        "if (fn->block_cap > 2147483647u) abort(); "
        "uint32_t nc = fn->block_cap == 0 ? 16 : fn->block_cap * 2; "
        "ScMirBlock *nb = realloc(fn->blocks, nc * sizeof(ScMirBlock)); "
        "if (nb == nullptr) abort(); "
        "fn->blocks = nb; "
        "fn->block_cap = nc; "
        "} "
        "uint32_t id = fn->block_count++; "
        "fn->blocks[id] = (ScMirBlock){ .id = id }; "
        "return id; "
        "}")) return false;
    if (!cleanup_body(unit, "static uint32_t sc_mir_label_block(ScLowerCtx *lc, ScSymId name) {",
        "for (ScMirLabel *label = lc->labels; label != nullptr; label = label->next) { "
        "if (label->name == name) return label->block; "
        "} "
        "ScMirLabel *label = ((ScMirLabel *)sc_arena_calloc_aligned((lc->arena), 1, sizeof(ScMirLabel), alignof(ScMirLabel))); "
        "*label = (ScMirLabel){ .name = name, .block = sc_mir_add_block(lc->fn), .next = lc->labels }; "
        "lc->labels = label; "
        "return label->block; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_mir_store(ScLowerCtx *lc, uint32_t value, const ScType *slot, ScSpan span) {",
        "if (value == SC_LOCAL_NONE || slot == nullptr || slot->kind != SC_TY_PTR || slot->ptr.is_nullable) return; "
        "sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NONNULL_STORE, .span = span, .src = sc_place_local(value) }); "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_mir_term_goto(ScLowerCtx *lc, uint32_t target, ScSpan span) {",
        "ScMirBlock *bb = &lc->fn->blocks[lc->cur_block]; "
        "if (bb->term.kind == SC_TERM_NONE) { "
        "bb->term = (ScMirTerm){ .kind = SC_TERM_GOTO, .span = span, .target = target }; "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_mir_term_branch(ScLowerCtx *lc, uint32_t t_bb, uint32_t f_bb, ScSpan span) {",
        "ScMirBlock *bb = &lc->fn->blocks[lc->cur_block]; "
        "if (bb->term.kind == SC_TERM_NONE) { "
        "bb->term = (ScMirTerm){ "
        ".kind = SC_TERM_BRANCH, "
        ".span = span, "
        ".target = t_bb, "
        ".false_target = f_bb, "
        "}; "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_mir_term_condition(ScLowerCtx *lc, const ScExpr *cond,",
        "uint32_t then_bb, uint32_t else_bb) { "
        "if (cond->kind == SC_EXPR_BOOL || cond->kind == SC_EXPR_INT) { "
        "bool taken = cond->kind == SC_EXPR_BOOL ? cond->bool_val : cond->int_lit.val != 0; "
        "sc_mir_term_goto(lc, taken ? then_bb : else_bb, cond->span); "
        "} else { "
        "sc_mir_term_branch(lc, then_bb, else_bb, cond->span); "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_mir_term_return(ScLowerCtx *lc, ScSpan span) {",
        "ScMirBlock *bb = &lc->fn->blocks[lc->cur_block]; "
        "if (bb->term.kind == SC_TERM_NONE) { "
        "bb->term = (ScMirTerm){ .kind = SC_TERM_RETURN, .span = span }; "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_enter_scope(ScLowerCtx *lc) {",
        "if (lc->scope_depth == 4294967295u) abort(); "
        "ScMirScope *scope = ((ScMirScope *)sc_arena_calloc_aligned((lc->arena), 1, sizeof(ScMirScope), alignof(ScMirScope))); "
        "*scope = (ScMirScope){ .parent = lc->scope, .depth = ++lc->scope_depth }; "
        "lc->scope = scope; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_mir_ref(ScLowerCtx *lc, ScMirRefKind kind, ScSpan span,",
        "ScMirPlace dst, ScMirPlace src) { "
        "sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_REF, .ref_kind = kind, "
        ".span = span, .dst = dst, .src = src }); "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_ref_use(ScLowerCtx *lc, uint32_t local, ScSpan span) {",
        "sc_mir_ref(lc, SC_REF_USE, span, sc_place_local(SC_LOCAL_NONE), sc_place_local(local)); "
        "}")) return false;
    if (!cleanup_body(unit, "static ScMirPlace sc_ref_indirect(ScLowerCtx *lc, const ScExpr *e) {",
        "uint32_t local = sc_lower_expr(lc, e, nullptr, false); "
        "if (e->ty != nullptr && e->ty->kind == SC_TY_PTR && e->ty->ptr.is_nullable && "
        "sc_type_contains_owning_array(e->ty->ptr.inner)) { "
        "sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NULL_CHECK, .span = e->span, .src = sc_place_local(local) }); "
        "} "
        "if (lc->owner_read == e) return lc->owner_place; "
        "return sc_ref_pointee(lc, sc_ref_snapshot(lc, local, e->span)); "
        "}")) return false;
    if (!cleanup_body(unit, "static ScMirPlace sc_ref_array(ScLowerCtx *lc, const ScExpr *e) {",
        "if (e->is_array_param || e->kind == SC_EXPR_TERNARY) return sc_ref_indirect(lc, e); "
        "return sc_ref_place(lc, e); "
        "}")) return false;
    if (!cleanup_body(unit, "static ScMirPlace sc_ref_projected_place(ScLowerCtx *lc, const ScExpr *e, const ScMirPlace *array) {",
        "if (!sc_recursion_enter(lc->diag, e->span)) return sc_place_local(SC_STORAGE_UNKNOWN); "
        "ScMirPlace place = sc_ref_place_impl(lc, e, array); "
        "sc_recursion_leave(lc->diag); "
        "return place; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScMirPlace sc_ref_place(ScLowerCtx *lc, const ScExpr *e) {",
        "return sc_ref_projected_place(lc, e, nullptr); "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_add_pred(ScMirBlock *bb, uint32_t pred) {",
        "if (bb->pred_count && bb->preds[bb->pred_count - 1] == pred) return; "
        "if (bb->pred_count >= bb->pred_cap) { "
        "size_t nc = bb->pred_cap == 0 ? 4 : bb->pred_cap * 2; "
        "uint32_t *np = realloc(bb->preds, nc * sizeof(uint32_t)); "
        "if (np == nullptr) abort(); "
        "bb->preds = np; "
        "bb->pred_cap = nc; "
        "} "
        "bb->preds[bb->pred_count++] = pred; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_build_preds(ScMirFunc *fn) {",
        "for (uint32_t i = 0; i < fn->block_count; ++i) { "
        "ScMirTerm t = fn->blocks[i].term; "
        "if (t.kind == SC_TERM_GOTO && t.target < fn->block_count) { "
        "sc_add_pred(&fn->blocks[t.target], i); "
        "} else if (t.kind == SC_TERM_BRANCH) { "
        "if (t.target < fn->block_count) sc_add_pred(&fn->blocks[t.target], i); "
        "if (t.false_target < fn->block_count) sc_add_pred(&fn->blocks[t.false_target], i); "
        "} "
        "} "
        "}")) return false;
    return true;
}

static bool admit_lir_flow(const char *unit) {
    if (!cleanup_body(unit, "void lir_jmp(ScLirLower *lc, uint32_t target) {",
        "ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb]; "
        "if (bb->term.kind == LIR_TERM_NONE) { "
        "bb->term = (ScLirTerm){ .kind = LIR_TERM_JMP, .target = target, .location.span = lc->span }; "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "void lir_jnz(ScLirLower *lc, uint32_t cond, uint32_t t_bb, uint32_t f_bb) {",
        "ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb]; "
        "if (bb->term.kind == LIR_TERM_NONE) { "
        "bb->term = (ScLirTerm){ .kind = LIR_TERM_JNZ, .cond = cond, .target = t_bb, .false_target = f_bb, "
        ".location.span = lc->span }; "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void lir_ret(ScLirLower *lc, uint32_t val) {",
        "ScLirBlock *bb = &lc->fn->blocks[lc->cur_bb]; "
        "if (bb->term.kind != LIR_TERM_NONE) return; "
        "ScLirTerm t = { .kind = LIR_TERM_RET, .ret_val = val, .ret_val2 = SC_VREG_NONE, .location.span = lc->span }; "
        "if (val != SC_VREG_NONE) { "
        "if (lc->sig.ret.pass == SC_PASS_DIRECT && !lc->sig.ret.is_aggregate && lc->sig.ret_loc_count == 1) { "
        "t.ret_locs[0] = lc->sig.ret_locs[0]; "
        "t.ret_loc_count = 1; "
        "} else if (lc->sig.ret.pass == SC_PASS_VOID || lc->sig.ret.pass == SC_PASS_DIRECT) { "
        "t.ret_val = SC_VREG_NONE; "
        "} else { "
        "t.ret_locs[0] = lc->sig.sret_ret_loc; "
        "t.ret_loc_count = 1; "
        "} "
        "} "
        "bb->term = t; "
        "}")) return false;
    return true;
}

static bool admit_destructor_selection(const char *unit) {
    if (!cleanup_body(unit, "static bool sc_type_reaches_destructor(const ScType *t) {",
        "if (t->kind == SC_TY_ARRAY) { "
        "return sc_type_needs_drop(t) && sc_type_reaches_destructor(t->array.elem); "
        "} "
        "if (t->kind == SC_TY_STRUCT) { "
        "const ScStructInfo *r = t->record; "
        "return r->drop_fn != SC_SYM_NONE || r->drop_ptr_fn != SC_SYM_NONE || "
        "(sc_struct_has_glue(r) && r->reaches_destructor); "
        "} "
        "if (t->kind == SC_TY_PTR && t->ptr.is_owned && t->ptr.inner->kind == SC_TY_STRUCT) { "
        "return sc_type_reaches_destructor(t->ptr.inner); "
        "} "
        "if (t->kind == SC_TY_SLICE && t->slice.is_owned) return sc_type_reaches_destructor(t->slice.elem); "
        "return false; "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_glue_settle_destructors(ScSemaContext *ctx) {",
        "for (bool changed = true; changed;) { "
        "changed = false; "
        "for (size_t i = 0; i < ctx->struct_count; ++i) { "
        "ScStructInfo *r = ctx->structs[i]; "
        "if (r->reaches_destructor || !sc_struct_has_glue(r)) continue; "
        "for (size_t f = 0; f < r->field_count; ++f) { "
        "if (sc_type_is_owned(r->fields[f].type) && sc_type_reaches_destructor(r->fields[f].type)) { "
        "r->reaches_destructor = changed = true; "
        "break; "
        "} "
        "} "
        "} "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static void sc_glue_mark(ScTypeChecker *tc, const ScType *t) {",
        "if (t->kind == SC_TY_ARRAY) { "
        "sc_glue_mark(tc, t->array.elem); "
        "} else if (t->kind == SC_TY_PTR && t->ptr.is_owned) { "
        "sc_glue_mark(tc, t->ptr.inner); "
        "} else if (t->kind == SC_TY_SLICE && t->slice.is_owned) { "
        "sc_glue_mark(tc, t->slice.elem); "
        "} else if (t->kind == SC_TY_STRUCT && sc_struct_has_glue(t->record) && !t->record->needs_glue) { "
        "ScStructInfo *r = t->record; "
        "r->needs_glue = true; "
        "static constexpr char prefix[] = \"_sc_drop_struct_\"; "
        "const char *tag = sc_intern_str(tc->ctx->intern, r->name); "
        "size_t tag_len = strlen(tag); "
        "char *name = ((char *)sc_arena_calloc_aligned((tc->ctx->arena), (sizeof prefix - 1 + tag_len), sizeof(char), alignof(char))); "
        "memcpy(name, prefix, sizeof prefix - 1); "
        "memcpy(name + sizeof prefix - 1, tag, tag_len); "
        "r->glue_name = sc_intern_n(tc->ctx->intern, name, sizeof prefix - 1 + tag_len); "
        "for (size_t f = 0; f < r->field_count; ++f) sc_glue_mark(tc, r->fields[f].type); "
        "} "
        "}")) return false;
    if (!cleanup_body(unit, "static bool sc_drop_is_deep(const ScType *ty) {",
        "if (sc_drop_is_qualified(ty)) return true; "
        "if (ty->kind == SC_TY_ARRAY) return true; "
        "if (ty->kind == SC_TY_STRUCT) return sc_struct_has_glue(ty->record); "
        "if (ty->kind == SC_TY_PTR && ty->ptr.is_owned && ty->ptr.inner->kind == SC_TY_STRUCT) { "
        "return sc_struct_has_glue(ty->ptr.inner->record); "
        "} "
        "if (ty->kind == SC_TY_SLICE && ty->slice.is_owned) return sc_type_is_owned(ty->slice.elem); "
        "return false; "
        "}")) return false;
    if (!cleanup_body(unit, "static const ScExpr *sc_exit_drop_glue(ScTypeChecker *tc, ScSymId name, ScType *ty, ScSpan span) {",
        "ScExpr *var = sc_glue_ident(tc, name, ty, span); "
        "if (ty->kind == SC_TY_STRUCT) { "
        "const ScStructInfo *r = ty->record; "
        "if (r->drop_fn != SC_SYM_NONE) return sc_glue_destructor_call(tc, r->drop_fn, sc_glue_address_of(tc, var)); "
        "if (sc_struct_has_glue(r) && r->reaches_destructor) { "
        "sc_glue_mark(tc, ty); "
        "return sc_glue_call(tc, r->glue_name, sc_glue_fn_type(tc, r), sc_glue_address_of(tc, var)); "
        "} "
        "} else if (ty->kind == SC_TY_PTR && ty->ptr.is_owned && ty->ptr.inner->kind == SC_TY_STRUCT) { "
        "const ScStructInfo *r = ty->ptr.inner->record; "
        "if (r->drop_ptr_fn != SC_SYM_NONE) return sc_glue_destructor_call(tc, r->drop_ptr_fn, var); "
        "if (r->drop_fn != SC_SYM_NONE) return sc_glue_destructor_call(tc, r->drop_fn, var); "
        "if (sc_struct_has_glue(r) && r->reaches_destructor) { "
        "sc_glue_mark(tc, ty->ptr.inner); "
        "return sc_glue_call(tc, r->glue_name, sc_glue_fn_type(tc, r), var); "
        "} "
        "} "
        "return nullptr; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExitAction sc_make_drop_action(ScTypeChecker *tc, ScSymId name, ScType *ty, ScSpan span) {",
        "ScExitAction action = { "
        ".kind = SC_EXIT_DROP, .name = name, .type = ty, .depth = tc->scope_depth, "
        ".glue = sc_exit_drop_glue(tc, name, ty, span), "
        "}; "
        "if (sc_drop_is_deep(ty)) { "
        "action.drop = sc_drop_place(tc, sc_glue_ident(tc, name, ty, span), ty, true, 0); "
        "if (ty->kind == SC_TY_ARRAY || ty->kind == SC_TY_SLICE) { "
        "action.drop_destructors = sc_drop_place(tc, sc_glue_ident(tc, name, ty, span), ty, false, 0); "
        "} "
        "} "
        "return action; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExitAction *sc_overwrite_action(ScTypeChecker *tc, ScType *ty, ScSpan span) {",
        "ScSymId old = sc_intern(tc->ctx->intern, \"_sc_old\"); "
        "ScExitAction *a = ((ScExitAction *)sc_arena_calloc_aligned((tc->ctx->arena), 1, sizeof(ScExitAction), alignof(ScExitAction))); "
        "*a = sc_make_drop_action(tc, old, ty, span); "
        "a->overwrite = true; "
        "a->in_value = true; "
        "return a; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScDecl *sc_glue_function(ScTypeChecker *tc, const ScStructInfo *r, bool frees) {",
        "ScSpan span = r->decl_span; "
        "ScType *signature = sc_glue_fn_type(tc, r); "
        "ScSymId self = sc_intern(tc->ctx->intern, \"_sc_self\"); "
        "ScExpr *place = sc_glue_ident(tc, self, signature->func.params[0], span); "
        "ScStmt *body = sc_drop_record_fields(tc, place, nullptr, 0, frees); "
        "return sc_make_glue_function(tc, r->glue_name, self, signature, body, span); "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExpr *sc_glue_new_expr(ScTypeChecker *tc, ScExprKind kind, ScType *ty, ScSpan span) {",
        "ScExpr *e = ((ScExpr *)sc_arena_calloc_aligned((tc->ctx->arena), 1, sizeof(ScExpr), alignof(ScExpr))); "
        "*e = (ScExpr){ .kind = kind, .span = span, .ty = ty }; "
        "return e; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExpr *sc_glue_ident(ScTypeChecker *tc, ScSymId name, ScType *ty, ScSpan span) {",
        "ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_IDENT, ty, span); "
        "e->ident = name; "
        "return e; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExpr *sc_glue_address_of(ScTypeChecker *tc, ScExpr *place) {",
        "ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_UNARY, sc_make_ptr(tc->ctx->arena, place->ty, false, false), place->span); "
        "e->unary = (typeof(e->unary)){ .op = SC_TOK_AMP, .operand = place }; "
        "return e; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExpr *sc_glue_member(ScTypeChecker *tc, ScExpr *base, const char *field, ScType *ty) {",
        "ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_MEMBER, ty, base->span); "
        "e->member = (typeof(e->member)){ .base = base, .field = sc_intern(tc->ctx->intern, field) }; "
        "return e; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExpr *sc_glue_binary(ScTypeChecker *tc, ScTokKind op, ScExpr *lhs, ScExpr *rhs, ScType *ty) {",
        "ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_BINARY, ty, lhs->span); "
        "e->binary = (typeof(e->binary)){ .op = op, .lhs = lhs, .rhs = rhs }; "
        "return e; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExpr *sc_glue_int(ScTypeChecker *tc, int64_t value, ScType *ty, ScSpan span) {",
        "ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_INT, ty, span); "
        "e->int_lit = (typeof(e->int_lit)){ .val = (uint64_t)value, .is_unsigned = sc_type_is_unsigned_int(ty) }; "
        "return e; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExpr *sc_glue_not_null(ScTypeChecker *tc, ScExpr *pointer) {",
        "return sc_glue_binary(tc, SC_TOK_BANG_EQ, pointer, "
        "sc_glue_new_expr(tc, SC_EXPR_NULLPTR, tc->ctx->ty_nullptr, pointer->span), tc->ctx->ty_bool); "
        "}")) return false;
    if (!cleanup_body(unit, "static ScExpr *sc_glue_call(ScTypeChecker *tc, ScSymId fn, ScType *fn_type, ScExpr *arg) {",
        "ScExpr **args = ((ScExpr * *)sc_arena_calloc_aligned((tc->ctx->arena), (1), sizeof(ScExpr *), alignof(ScExpr *))); "
        "args[0] = arg; "
        "ScExpr *call = sc_glue_new_expr(tc, SC_EXPR_CALL, fn_type->func.ret, arg->span); "
        "call->call = (typeof(call->call)){ .callee = sc_glue_ident(tc, fn, fn_type, arg->span), .args = args, .arg_count = 1 }; "
        "return call; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScType *sc_glue_record_type(ScTypeChecker *tc, const ScStructInfo *record) {",
        "ScType *t = ((ScType *)sc_arena_calloc_aligned((tc->ctx->arena), 1, sizeof(ScType), alignof(ScType))); "
        "t->kind = SC_TY_STRUCT; "
        "t->record = (ScStructInfo *)record; "
        "return t; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScType *sc_glue_fn_type(ScTypeChecker *tc, const ScStructInfo *record) {",
        "ScType *ft = ((ScType *)sc_arena_calloc_aligned((tc->ctx->arena), 1, sizeof(ScType), alignof(ScType))); "
        "ft->kind = SC_TY_FUNC; "
        "ft->func.ret = tc->ctx->ty_void; "
        "ft->func.param_count = 1; "
        "ft->func.params = ((ScType * *)sc_arena_calloc_aligned((tc->ctx->arena), (1), sizeof(ScType *), alignof(ScType *))); "
        "ft->func.params[0] = sc_make_ptr(tc->ctx->arena, sc_glue_record_type(tc, record), false, false); "
        "return ft; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScStmt *sc_glue_new_stmt(ScTypeChecker *tc, ScStmtKind kind, ScSpan span) {",
        "ScStmt *s = ((ScStmt *)sc_arena_calloc_aligned((tc->ctx->arena), 1, sizeof(ScStmt), alignof(ScStmt))); "
        "s->kind = kind; "
        "s->span = span; "
        "return s; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScStmt *sc_glue_expr_stmt(ScTypeChecker *tc, ScExpr *e) {",
        "if (e == nullptr) return nullptr; "
        "ScStmt *s = sc_glue_new_stmt(tc, SC_STMT_EXPR, e->span); "
        "s->expr.expr = e; "
        "return s; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScStmt *sc_glue_block(ScTypeChecker *tc, ScStmt **stmts, size_t count, ScSpan span) {",
        "ScStmt *s = sc_glue_new_stmt(tc, SC_STMT_BLOCK, span); "
        "s->block.stmts = ((ScStmt * *)sc_arena_calloc_aligned((tc->ctx->arena), (count > 0 ? count : 1), sizeof(ScStmt *), alignof(ScStmt *))); "
        "for (size_t i = 0; i < count; ++i) s->block.stmts[i] = stmts[i]; "
        "s->block.count = count; "
        "s->block.is_unsafe = true; "
        "return s; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScStmt *sc_glue_if(ScTypeChecker *tc, ScExpr *cond, ScStmt *then_br) {",
        "ScStmt *s = sc_glue_new_stmt(tc, SC_STMT_IF, cond->span); "
        "s->if_s.cond = cond; "
        "s->if_s.then_br = then_br; "
        "return s; "
        "}")) return false;
    if (!cleanup_body(unit, "static ScStmt *sc_glue_var(ScTypeChecker *tc, ScSymId name, ScType *ty, ScExpr *init) {",
        "ScStmt *s = sc_glue_new_stmt(tc, SC_STMT_VAR, init->span); "
        "s->var.name = name; "
        "s->var.resolved_type = ty; "
        "s->var.init = init; "
        "return s; "
        "}")) return false;
    return true;
}
