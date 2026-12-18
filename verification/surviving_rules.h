/* One arbitrary cell and one arbitrary origin. Lift pointwise by inclusion.
 * Each fault removes one premise or corrupts the transformer. */
static bool survival_step(unsigned fault) {
    for(unsigned m=0;m<8192;m++){
        bool before=m&1,old=m&2,hit=m&4,may=m&8,full=m&16;
        bool rhs=m&32,source=m&64,normal=m&128,future=m&256;
        bool read=m&512,actual=m&1024,skipped=m&2048,same=m&4096;
        if((before&&!old&&fault!=1)||(hit&&!may&&fault!=2)||
           (rhs&&!source&&fault!=3)||(actual&&!read&&fault!=4))continue;
        // full certifies a complete store on this route when selected.
        bool concrete=hit&&!skipped&&same;
        if(full&&!hit&&fault!=5)continue;
        bool must=normal&&full&&(!skipped||fault==6)&&(same||fault==7);
        if(concrete&&!may)return false; // even on a terminal prefix
        if(!normal)continue;
        bool next=(old&&!must)||(may&&source&&fault!=8);
        bool observed=(concrete?rhs:before);
        if(observed&&!next)return false;
        bool old_use=read||(!must&&future&&fault!=9);
        bool new_use=may&&future&&fault!=10;
        if((actual&&!old_use)||(future&&!(concrete?new_use:old_use)))return false;
    }
    return true;
}

static bool survival_decode(const char *r) {
    Source s={.next=strstr(r,"if (early[b]")};
    if(!s.next||!need(&s,"if(early[b]"))return false;
    bool both=borrow_choice(&s,"&&","||");
    if(!need(&s,"(!kills[b]"))return false;
    bool either=borrow_choice(&s,"||","&&");
    if(!need(&s,"block->term.kind==SC_TERM_RETURN)) covered=false; if(!kills[b]"))return false;
    bool add=borrow_choice(&s,"||","&&");
    if(!need(&s,"!open[b]) open[b]=changed=true;"))return false;
    Source t={.next=strstr(r,"if (!*selection")};
    if(!t.next||!need(&t,"if(!*selection"))return false;
    bool narrow=borrow_choice(&t,"&&","||");
    if(!need(&t,"*selection==field) continue;"))return false;
    for(unsigned i=0;i<128;i++){
        bool early=i&1,kill=i&2,ret=i&4,open=i&8,path=i&16,witness=i&32,upper=i&64;
        bool end=either?(!kill||ret):(!kill&&ret);
        bool bad=path&&(both?(early&&end):(early||end));
        bool emit=path&&(add?(!kill||!open):(!kill&&!open));
        if(emit!=(path&&!kill&&!open)||bad!=(path&&(early||(ret&&!kill))))return false;
        if(witness&&path&&!kill&&!(open||emit))return false;
        if((!open||upper)&&(!(path&&!kill)||upper)&&(open||emit)&&!upper)return false;
    }
    // Distinct nonzero selectors are interchangeable. 0 covers every field.
    for(unsigned a=0;a<4;a++)for(unsigned b=0;b<4;b++){
        unsigned out=(narrow?(!a&&a==b):(!a||a==b))?a:0;
        for(unsigned x=1;x<4;x++){
            bool covers=!x||!out||out==x;
            if((!a||!b||a==x||b==x)&&!covers)return false;
            if(a&&a==b&&x!=a&&covers)return false;
            if(a!=b&&!covers)return false;
        }
    }
    return true;
}

static bool survival_bodies(const char *r) {
    if(!cleanup_body(r,"static void sc_region_mutations(",
        "ScRegionCheck *check, const ScBitSet *targets, uint16_t field) { "
        "if (!check->summarize) return; "
        "ScBitSet *row = &check->summary.mutates; "
        "for (uint32_t i = 0; i < check->summary.input_count; ++i) { "
        "uint32_t id = SC_REGION_NULL + 1 + i; "
        "if (!sc_bitset_test(targets, id)) continue; "
        "if (!row->words) { "
        "*row = sc_bitset_new(check->scratch, check->origin_count); "
        "check->summary.written_fields = ((uint16_t *)sc_arena_calloc_aligned((check->scratch), (check->summary.input_count), sizeof(uint16_t), alignof(uint16_t))); "
        "} "
        "uint16_t *selection = &check->summary.written_fields[i]; "
        "if (sc_bitset_test(row, id)) { "
        "if (!*selection || *selection == field) continue; "
        "*selection = 0; "
        "} else { "
        "*selection = field; "
        "} "
        "sc_bitset_set(row, id); "
        "check->summary_changed = true; "
        "} "
        "}"))return false;
    if(!cleanup_body(r,"static bool sc_region_same_leaf(",
        "const ScRegionCheck *check, const ScBitSet *state, "
        "const ScMirStmt *call, const ScMirFunc *fn, const ScMirBlock *block, "
        "size_t index, ScMirPlace place, uint32_t root, uint32_t member) { "
        "if (!place.has_deref || !place.ref_path || place.has_index || place.overlap_at) return false; "
        "uint32_t p = place.local; "
        "if (p >= fn->local_count) return false; "
        "if (!fn->locals[p].is_param) { "
        "if (!fn->locals[p].is_temp) return false; "
        "while (index) { "
        "const ScMirStmt *copy = &block->stmts[--index]; "
        "if (copy->kind != SC_MIR_REF || copy->dst.local != p) continue; "
        "if (copy->ref_kind != SC_REF_COPY || copy->src.has_deref || copy->src.ref_path) return false; "
        "p = copy->src.local; "
        "break; "
        "} "
        "} "
        "if (p >= fn->local_count || !fn->locals[p].is_param || p >= call->call_arg_count) return false; "
        "const ScType *type = fn->locals[p].type; "
        "ScRegionView base = check->origins[root].view; "
        "if (type->kind != SC_TY_PTR || type->ptr.inner->kind != SC_TY_STRUCT || "
        "type->ptr.inner->record != base.layout->type->record) return false; "
        "const ScBitSet *actual = sc_region_argument_leaf(check, state, call, p, 0); "
        "if (sc_bitset_count(actual) != 1 || !sc_bitset_test(actual, root)) return false; "
        "ScRegionView leaf = sc_region_project(base, place.ref_path); "
        "return !leaf.weak && sc_region_width(leaf) == 1 && leaf.slot == base.slot + member && "
        "!leaf.layout->coarse && sc_type_is_reference(leaf.layout->type); "
        "}"))return false;
    if(!cleanup_body(r,"static bool sc_region_covered(",
        "const ScMirFunc *fn, const bool *kills, const bool *early) { "
        "bool *open = calloc(fn->block_count, sizeof(bool)); "
        "if (!open) abort(); "
        "bool changed, covered = true; "
        "do { "
        "changed = false; "
        "for (uint32_t b = 0; b < fn->block_count; ++b) { "
        "const ScMirBlock *block = &fn->blocks[b]; "
        "bool path = b == 0; "
        "for (size_t i = 0; i < block->pred_count; ++i) path |= open[block->preds[i]]; "
        "if (!path) continue; "
        "if (early[b] || (!kills[b] && block->term.kind == SC_TERM_RETURN)) covered = false; "
        "if (!kills[b] && !open[b]) open[b] = changed = true; "
        "} "
        "} while (changed); "
        "free(open); "
        "return covered; "
        "}"))return false;
    if(!cleanup_body(r,"static bool sc_region_replaced(",
        "const ScRegionCheck *check, const ScBitSet *state, const ScMirStmt *call, "
        "const ScRegionCheck *callee, const ScRegionInput *in, const ScBitSet *returned) { "
        "const ScMirFunc *fn = callee->fn; "
        "if (!fn || !fn->block_count || !callee->summary.may_return || in->member == SC_LOCAL_NONE || "
        "in->arg >= call->call_arg_count || in->leaf || callee->summary.output_count < 2) return false; "
        "const ScBitSet *actual = sc_region_argument_leaf(check, state, call, in->arg, 0); "
        "if (sc_bitset_count(actual) != 1) return false; "
        "uint32_t root = 0; "
        "while (root < check->origin_count && !sc_bitset_test(actual, root)) ++root; "
        "if (root == check->origin_count || check->origins[root].kind != SC_REGION_LOCAL) return false; "
        "ScRegionView view = check->origins[root].view; "
        "if (view.weak || in->member >= sc_region_width(view) || view.layout->coarse || "
        "view.layout->type->kind != SC_TY_STRUCT || view.origin != check->locals[check->origins[root].local].view.origin) "
        "return false; "
        "bool *kills = calloc(fn->block_count, sizeof(bool)); "
        "bool *early = calloc(fn->block_count, sizeof(bool)); "
        "if (!kills || !early) abort(); "
        "bool valid = true, loaded = false; "
        "for (uint32_t b = 0; valid && b < fn->block_count; ++b) { "
        "const ScMirBlock *block = &fn->blocks[b]; "
        "for (size_t i = 0; valid && i < block->stmt_count; ++i) { "
        "const ScMirStmt *s = &block->stmts[i]; "
        "switch (s->kind) { "
        "case SC_MIR_REF: "
        "if (s->ref_kind == SC_REF_USE) break; "
        "if (s->ref_kind == SC_REF_COPY) { "
        "valid = s->dst.local < fn->local_count && fn->locals[s->dst.local].is_temp && "
        "!s->src.has_deref && !s->src.ref_path; "
        "break; "
        "} "
        "if (s->ref_kind == SC_REF_LOAD) { "
        "loaded = true; "
        "early[b] |= !kills[b]; "
        "valid = s->dst.local < fn->local_count && fn->locals[s->dst.local].is_temp && "
        "sc_region_same_leaf(check, state, call, fn, block, i, s->src, root, in->member); "
        "break; "
        "} "
        "uint32_t src = s->src.local; "
        "valid = s->ref_kind == SC_REF_STORE && src < fn->local_count && src < call->call_arg_count && "
        "fn->locals[src].is_param && sc_type_is_reference(fn->locals[src].type) && "
        "!s->src.has_deref && !s->src.ref_path && "
        "sc_region_same_leaf(check, state, call, fn, block, i, s->dst, root, in->member) && "
        "sc_bitset_test(returned, callee->locals[src].parameters[0].origin); "
        "kills[b] |= valid; "
        "break; "
        "case SC_MIR_INIT: case SC_MIR_READ_PLACE: case SC_MIR_NULL_CHECK: "
        "case SC_MIR_DEREF_READ: case SC_MIR_DEREF_WRITE: case SC_MIR_NONNULL_STORE: "
        "case SC_MIR_RETURN_VAL: case SC_MIR_BOUNDS_CHECK: break; "
        "default: valid = false; break; "
        "} "
        "} "
        "} "
        "bool result = valid && loaded && sc_region_covered(fn, kills, early); "
        "free(early); "
        "free(kills); "
        "return result; "
        "}"))return false;
    return survival_decode(r);
}
/* Two-bit normal language quotient. Bit 0 denotes an unmodified
 * return, bit 1 a return with a full store. Concatenate witnesses. */
static bool survival_composition(unsigned fault) {
    for(unsigned a=0;a<4;a++)for(unsigned b=0;b<4;b++){
        unsigned paths=0;
        for(unsigned i=0;i<2;i++)for(unsigned j=0;j<2;j++)
            if((a&(1u<<i))&&(b&(1u<<j)))paths|=1u<<(i|j);
        bool exists=a&&b;
        bool clean=(a&b&1)!=0;
        if((exists!=(paths!=0))||clean!=((paths&1)!=0))return false;
        bool definite=(exists||fault==1)&&!clean;
        if(definite!=(paths==2))return false;
        bool branch=(a||b)&&!(fault==2?(a&b&1):((a|b)&1));
        if(branch!=((a|b)==2))return false;
    }
    // An observed load through a formal may have already lost its
    // member marker. Its own store source is the alternative trigger.
    for(unsigned m=0;m<128;m++){
        bool member=m&1,own=m&2,active=m&4,alias=m&8,shared=m&16;
        bool peer=m&32,writes=m&64;
        if((alias&&!shared&&fault!=3)||(peer&&!writes&&fault!=4))continue;
        bool feed=member||(fault!=5&&own&&active);
        if(alias&&peer&&(member||(own&&active))&&!(feed&&shared&&writes))return false;
    }
    // Induction on exited scopes. Equal depth needs the planner's
    // drop-before-release order. A prior explicit reset is excluded.
    for(unsigned m=0;m<32;m++){
        bool pending=m&1,owner=m&2,drop=m&4,live=m&8,reset=m&16;
        if((pending&&!live)||(pending&&reset&&fault!=6)||
           (pending&&owner&&!drop&&fault!=7))continue;
        if(pending&&reset)return false;
        if(pending&&!drop&&(!live||owner))return false;
    }
    return true;
}
static bool reject_survival_operator(char *r,const char *key) {
    char *p=strstr(r,key);
    if(!p)return false;
    p+=strlen(key)-2;
    if(strncmp(p,"||",2))return false;
    memcpy(p,"&&",2);
    bool rejected=!survival_decode(r);
    memcpy(p,"||",2);
    return rejected;
}
static int survival_proof(char **paths) {
    static char r[2*1024*1024];
    if(!read_preprocessed(paths[2],r,sizeof r)||!survival_bodies(r)||!call_bodies(r)||
       !admit_origin_creation(r)||!survival_step(0))return 1;
    for(unsigned f=1;f<=10;f++)if(survival_step(f))return 1;
    if(!survival_composition(0))return 1;
    for(unsigned f=1;f<=7;f++)if(survival_composition(f))return 1;
    if(!reject_survival_operator(r,"early[b] ||")||
       !reject_survival_operator(r,"*selection ||")||
       !reject_cleanup_mutation(r,"kills[b] |= valid",0,'X',survival_bodies)||
       !reject_cleanup_mutation(r,"leaf.slot == base.slot + member",0,'X',survival_bodies))return 1;
    puts("PASS surviving induction: overwrite coverage, prefix mutation and backward demand, 21 rejections");
    return 0;
}
