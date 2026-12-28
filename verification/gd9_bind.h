/* A holder that is a local keeps the type of that local. Every other one is
 * a slot below loan_slots, because the numbering loop gave it that rank. */
static bool named(const char *unit){
    const char *p=strstr(unit,"static void sc_region_name_holders(");
    return p&&accept(&p,"static void sc_region_name_holders(const ScRegionCheck *check, ScRegionView view) {")&&
        accept(&p,"ScMirFunc *fn = check->export_fn;")&&
        accept(&p,"for (uint32_t i = 0; i < sc_region_width(view); ++i) {")&&
        accept(&p,"uint32_t holder = check->holders[view.slot + i];")&&
        accept(&p,"if (holder >= fn->local_count) fn->loan_types[holder - fn->local_count] = sc_region_lane_type(view.layout, i);")&&
        accept(&p,"}")&&accept(&p,"}");
}
/* What a parameter refers to, and one summary leaf for each deeper row. */
static bool incoming(const char *unit){
    const char *p=strstr(unit,"static void sc_region_incoming(");
    return p&&accept(&p,"static void sc_region_incoming(ScRegionCheck *check, const ScRegionParameter *parameter) {")&&
        accept(&p,"ScLoanRange **list = &check->export_fn->incoming;")&&
        accept(&p,"sc_region_range(check, list, parameter->pointee, false);")&&
        accept(&p,"for (uint32_t k = 0; k < parameter->deep_count; ++k) {")&&
        accept(&p,"sc_region_leaf_holder(check, list, parameter->pointee.slot + sc_region_width(parameter->pointee) + k, false);")&&
        accept(&p,"(*list)->below = SC_BELOW_ANY;")&&accept(&p,"}")&&accept(&p,"}");
}
/* Closed C fragment. The allocator, width, reference classifier and range
 * constructors are contracted separately. Reject unknown statement shapes. */
static bool binding(const char *unit){
    const char *p=strstr(unit,"static void sc_region_bind_holders(");
    if(!p)return false;
#define PART(x) do {if(!accept(&p,x))return false;}while(0)
    PART("static void sc_region_bind_holders(ScRegionCheck *check, ScArena *arena, ScMirFunc *fn) {");
    PART("if (fn->local_count > SC_STORAGE_UNKNOWN) abort();");
    PART("check->export_arena = arena;");
    PART("check->export_fn = fn;");
    PART("check->holders = ((uint32_t *)sc_arena_calloc_aligned((check->scratch), (check->slot_count), sizeof(uint32_t), alignof(uint32_t)));");
    PART("fn->loan_slots = fn->loan_scratch = 0;");
    PART("for (uint32_t i = 0; i < check->slot_count; ++i) check->holders[i] = SC_LOCAL_NONE;");
    PART("for (uint32_t i = 0; i < fn->local_count; ++i) {");
    PART("ScRegionView v = check->locals[i].view;");
    PART("if (sc_region_width(v) == 1");
    bool both=accept(&p,"&&");
    if(!both)PART("||");
    PART("sc_type_is_reference(fn->locals[i].type)) {");
    PART("if (!v.slot || v.slot >= check->slot_count) abort();");
    PART("check->holders[v.slot] = i;");
    PART("}");
    PART("}");
    PART("for (uint32_t i = 0; i < check->slot_count; ++i) {");
    PART("if (i == 0) continue;");
    PART("if (check->holders[i]");
    bool occupied=accept(&p,"!=");
    if(!occupied)PART("==");
    PART("SC_LOCAL_NONE) continue;");
    PART("if (fn->loan_slots");
    bool inclusive=accept(&p,">=");
    if(!inclusive)PART(">");
    PART("SC_STORAGE_UNKNOWN - fn->local_count) abort();");
    PART("check->holders[i] = fn->local_count +");
    bool post=accept(&p,"fn->loan_slots++;");
    if(!post)PART("++fn->loan_slots;");
    PART("}");
    /* One type per persistent slot, set by the only writer of that array. */
    PART("fn->loan_types = ((const ScType * *)sc_arena_calloc_aligned((arena), (fn->loan_slots), sizeof(const ScType *), alignof(const ScType *)));");
    PART("fn->has_loop = false;");
    PART("for (uint32_t b = 0; b < fn->block_count; ++b)");
    PART("for (size_t p = 0; p < fn->blocks[b].pred_count; ++p) fn->has_loop |= fn->blocks[b].preds[p]");
    /* Some edge of every cycle does not go to a higher block. */
    PART(">= b;");
    PART("for (uint32_t l = 0; l < fn->local_count; ++l) {");
    PART("const ScRegionLocal *local = &check->locals[l];");
    PART("sc_region_name_holders(check, local->view);");
    PART("for (uint32_t i = 0; local->parameters != nullptr && i < sc_region_width(local->view); ++i)");
    PART("sc_region_name_holders(check, local->parameters[i].pointee);");
    PART("sc_region_name_holders(check, check->allocations[l].recent);");
    PART("sc_region_name_holders(check, check->allocations[l].older);");
    PART("}");
    PART("fn->incoming = nullptr;");
    PART("for (uint32_t l = 0; l < fn->local_count; ++l) {");
    PART("const ScRegionLocal *local = &check->locals[l];");
    PART("if (local->parameters == nullptr) continue;");
    PART("if (!sc_type_is_reference(fn->locals[l].type))");
    PART("sc_region_range(check, &fn->incoming, local->view, false);");
    PART("for (uint32_t i = 0; i < sc_region_width(local->view); ++i)");
    PART("sc_region_incoming(check, &local->parameters[i]);");
    PART("}");
    PART("for (uint32_t b = 0; b < fn->block_count; ++b)");
    PART("for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {");
    PART("fn->blocks[b].stmts[i].loan_flow = nullptr;");
    PART("if (fn->blocks[b].stmts[i].kind == SC_MIR_DROP) fn->blocks[b].stmts[i].drop_reads = nullptr;");
    PART("else fn->blocks[b].stmts[i].loan_call = nullptr;");
    PART("}"); PART("}");
#undef PART
    if(!named(unit)||!incoming(unit))return false;
    /* Prefix induction. Track the formal coefficient of the fresh
     * rank and the constant added to local_count + rank. Capacity is
     * compared in the three order classes before taking the successor. */
    for(unsigned bits=0;bits<4;bits++){
        bool unit_width=bits&1,reference=bits&2;
        bool direct=both?(unit_width&&reference):(unit_width||reference);
        if(direct!=(unit_width&&reference))return false;
        bool skip=occupied?direct:!direct;
        for(int order=-1;order<=1;order++){
            bool stop=!skip&&(inclusive?order>=0:order>0);
            if(stop!=(!direct&&order>=0))return false;
            if(stop)continue;
            unsigned rank_delta=!skip;
            unsigned offset=skip||post?0:1;
            if(skip!=direct||rank_delta!=(unsigned)!direct||offset)return false;
        }
    }
    return true;
}
