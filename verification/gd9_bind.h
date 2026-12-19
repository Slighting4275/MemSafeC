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
    PART("fn->incoming = nullptr;");
    PART("for (uint32_t l = 0; l < fn->local_count; ++l) {");
    PART("const ScRegionLocal *local = &check->locals[l];");
    PART("if (local->parameters == nullptr) continue;");
    PART("if (!sc_type_is_reference(fn->locals[l].type))");
    PART("sc_region_range(check, &fn->incoming, local->view, false);");
    PART("for (uint32_t i = 0; i < sc_region_width(local->view); ++i)");
    PART("sc_region_range(check, &fn->incoming, local->parameters[i].pointee, false);");
    PART("}");
    PART("for (uint32_t b = 0; b < fn->block_count; ++b)");
    PART("for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {");
    PART("fn->blocks[b].stmts[i].loan_flow = nullptr;");
    PART("if (fn->blocks[b].stmts[i].kind == SC_MIR_DROP) fn->blocks[b].stmts[i].drop_reads = nullptr;");
    PART("else fn->blocks[b].stmts[i].loan_call = nullptr;");
    PART("}"); PART("}");
#undef PART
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
