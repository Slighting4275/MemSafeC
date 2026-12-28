/* Bind the member visitor to the actual region translation unit. */
static bool destructor_visitor(const char *unit) {
    return cleanup_body(unit,"static void sc_region_drop_reads(",
        "ScRegionCheck *check, ScBitSet *state, ScMirStmt *stmt, ScRegionView view, ScDiagEngine *diag) { "
        "uint32_t width = sc_region_width(view); if (!width) return; "
        "if (!view.slot || view.slot >= check->slot_count || width > check->slot_count - view.slot) abort(); "
        "const ScType *type = view.layout->type; bool coarse = view.layout->coarse; "
        "if (!coarse && type->kind == SC_TY_ARRAY) { "
        "sc_region_drop_reads(check, state, stmt, sc_region_child(view, SC_FIELD_ELEMENT), diag); return; } "
        "if (!coarse && type->kind != SC_TY_STRUCT) return; "
        "if (!coarse && type->record->drop_fn == SC_SYM_NONE) { if (!sc_struct_has_glue(type->record)) return; "
        "for (uint32_t i = view.layout->field_count; i-- > 0;) { "
        "if (sc_type_is_owned(type->record->fields[i].type)) "
        "sc_region_drop_reads(check, state, stmt, sc_region_child(view, i), diag); } return; } "
        "ScRegionCheck *body = coarse ? nullptr : sc_region_callee(check->program, type->record->drop_fn); "
        "const ScRegionSummary *summary = body ? &body->summary : nullptr; "
        "bool precise = summary && summary->output_count == 1 && summary->outputs[0].arg == 0 && "
        "summary->outputs[0].effect_count == width && body->fn->locals[0].type->kind == SC_TY_PTR && "
        "body->fn->locals[0].type->ptr.inner->kind == SC_TY_STRUCT && "
        "body->fn->locals[0].type->ptr.inner->record == type->record; "
        "check->used = precise ? summary : nullptr; "
        "if (precise) sc_drop_walk(check, state, stmt, view, body, diag); "
        "uint32_t first = precise ? body->locals[0].parameters[0].first_input : 0; "
        "if (precise && (first < SC_REGION_NULL + 1 || first > summary->reads.num_bits || "
        "width > summary->reads.num_bits - first)) abort(); "
        "if (!precise) sc_region_drop_below(check, state, stmt, view, 0, (4294967295U), true, diag); "
        "for (uint32_t j = 0; precise && j < summary->input_count; ++j) { "
        "const ScRegionInput *in = &summary->inputs[j]; "
        "bool writes = summary->mutates.words != nullptr && sc_bitset_test(&summary->mutates, SC_REGION_NULL + 1 + j); "
        "if (in->deep && (writes || sc_bitset_test(&summary->reads, SC_REGION_NULL + 1 + j))) "
        "sc_region_drop_below(check, state, stmt, view, in->member, in->end, writes, diag); } "
        "for (uint32_t i = 0; i < width; ++i) { "
        "bool writes = !precise || (summary->mutates.words && sc_bitset_test(&summary->mutates, first + i)); "
        "uint16_t field = precise && writes ? summary->written_fields[first + i - (SC_REGION_NULL + 1)] : 0; "
        "if (writes) sc_region_mutations(check, &state[view.slot + i], field); "
        "if (precise && !sc_bitset_test(&summary->reads, first + i) && !writes) continue; "
        "if (diag && check->export_fn) { "
        "sc_region_leaf_holder(check, &stmt->drop_reads, view.slot + i, false); "
        "stmt->drop_reads->writes_through = writes; stmt->drop_reads->written_field = field; } "
        "(void)sc_region_read_value(check, &state[view.slot + i], diag, stmt->span); } }");
}

/* Decode the planner's category permutation. A queried identity
 * occurs once at one rank, independently of the lengths of the runs. */
static bool destructor_order(const char *unit) {
    Source s={.next=strstr(unit,"static constexpr ScExitKind order[3]")};
    if(!s.next||!need(&s,"static constexpr ScExitKind order[3]={"))return false;
    unsigned rank[3]={3,3,3};
    for(unsigned i=0;i<3;i++){
        unsigned k;
        if(take(&s,"SC_EXIT_DROP"))k=1;
        else if(take(&s,"SC_EXIT_ARENA"))k=2;
        else if(take(&s,"SC_EXIT_DEFER"))k=0;
        else return false;
        if(rank[k]!=3||!need(&s,i==2?"};":","))return false;
        rank[k]=i;
    }
    for(unsigned a=0;a<3;a++)for(unsigned b=0;b<3;b++){
        /* a is the older registration. Compare same-scope pairs. */
        if((rank[a]<rank[b])!=(a<b))return false;
    }
    return cleanup_order_induction();
}

/* Compare production guards with a concrete owner at the dispatch
 * boundary. On overwrite the installed obligation may differ from
 * the captured one. Unknown is the legacy unconditional contract. */
static bool destructor_guard(const char *unit) {
    Source s={.next=strstr(unit,"if (action->returned || action->owns")};
    Source f={.next=strstr(unit,"plan.guard = action->overwrite")};
    if(!s.next||!f.next||!need(&s,"if(action->returned")||
       !need(&f,"plan.guard=action->overwrite?"))return false;
    bool both=borrow_choice(&s,"&&","||");
    bool swap=borrow_choice(&f,"SC_DROP_SCOPE_FLAG","SC_DROP_SAVED_FLAG");
    if(!need(&s,"action->owns==SC_OWNS_NO)")||!need(&f,":SC_DROP_SCOPE_FLAG;"))return false;
    for(unsigned m=0;m<64;m++){
        unsigned owns=m&3;
        bool returned=m&4,replacement=m&8,live=m&16,current=m&32;
        if(owns!=CLEAN_MAYBE&&live!=(owns!=CLEAN_NO))continue;
        bool skip=both ? returned&&owns==CLEAN_NO : returned||owns==CLEAN_NO;
        bool scope=replacement?current:live;
        bool saved=replacement?live:current;
        bool run=!skip&&(owns!=CLEAN_MAYBE||(replacement&&!swap?saved:scope));
        if(run!=(live&&!returned))return false;
    }
    return cleanup_ownership_induction();
}

/* One arbitrary dynamic token. Local, captured, parameter/return,
 * active invocation, completed. Each step acts on a token still at
 * the required location. Saturating the finite product proves the
 * conservation invariant for unbounded prefixes, including loops. */
static bool destructor_token(unsigned fault) {
    enum { LOCAL=1, SAVED=2, PARAM=4, RUNNING=8, DONE=16 };
    static const unsigned from[]={LOCAL,LOCAL,PARAM,LOCAL,SAVED,PARAM,RUNNING};
    static const unsigned to[]={SAVED,PARAM,LOCAL,RUNNING,RUNNING,RUNNING,DONE};
    unsigned facts=1u<<LOCAL,old;
    do {
        old=facts;
        for(unsigned state=0;state<32;state++)if(old&(1u<<state)){
            if(!state||(state&(state-1)))return false;
            for(unsigned k=0;k<sizeof from/sizeof *from;k++){
                if(!(state&from[k]))continue;
                unsigned next=state&~from[k];
                if(fault!=k+1)next|=to[k];
                if(fault==8&&k==1)next|=LOCAL;
                if(fault==9&&k==6)next|=SAVED;
                facts|=1u<<next;
            }
        }
    }while(facts!=old);
    /* Normal completion consumes every selected occurrence. A trap
     * freezes the prefix even if an invocation has already begun. */
    for(unsigned m=0;m<16;m++){
        bool terminal=m&1,selected=m&2,trap=m&4,prior=m&8;
        bool emit=selected&&(!terminal||fault==10);
        bool finish=emit&&!trap;
        bool trace=prior||emit;
        if(trace!=(prior||(!terminal&&selected)))return false;
        if(!terminal&&selected&&!trap&&!finish)return false;
        if(terminal&&finish)return false;
    }
    return (facts&(1u<<DONE))!=0;
}

/* Product of actual use and may-demand coordinates. Compute the
 * least paired invariant for structural recursion and call prefixes.
 * No body fact is seeded from the summary to be established. */
static bool destructor_demand(const char *r,unsigned fault) {
    Source s={.next=strstr(r,"if (precise && !sc_bitset_test(&summary->reads")};
    if(!s.next||!need(&s,"if(precise"))return false;
    bool either=borrow_choice(&s,"||","&&");
    if(!need(&s,"!sc_bitset_test(&summary->reads,first+i)&&!writes)continue;"))return false;
    unsigned pairs=1,prior;
    /* A checked local observation, or no observation. */
    for(unsigned m=0;m<4;m++){
        bool direct=m&1,other=m&2;
        pairs|=1u<<(2u*direct+((direct&&fault!=1)||other));
    }
    do{
        prior=pairs;
        for(unsigned x=0;x<4;x++)if(prior&(1u<<x))
        for(unsigned y=0;y<4;y++)if(prior&(1u<<y))
        for(unsigned m=0;m<64;m++){
            bool precise=m&1,normal=m&2,callee=m&4,compatible=m&8;
            bool required=m&16,extra=m&32;
            bool represented=required||extra;
            bool demanded=x&2,read=x&1,concrete=y&2,abstract=y&1;
            /* Guard or active field, child edge, else alternative. */
            bool visit=!(either ? precise||!read : precise&&!read);
            if(!precise&&fault==2)visit=false;
            bool before=required&&demanded;
            bool projected=represented&&visit&&fault!=3;
            pairs|=1u<<(2u*before+projected);
            /* Contraction of a caller origin with a selected formal.
             * Prefix effects flow even without a normal continuation. */
            bool effect=before&&concrete;
            bool image=projected&&abstract&&(normal||fault!=4);
            pairs|=1u<<(2u*effect+image);
            bool nested=callee?demanded:concrete;
            pairs|=1u<<(2u*nested+(read||(abstract&&fault!=5)));
            bool conflict=effect&&!compatible;
            bool report=image&&!compatible&&fault!=6;
            if(conflict&&!report)return false;
        }
    }while(prior!=pairs);
    return !(pairs&(1u<<2));
}

/* The least reachability relation for glue is a union over owned
 * child edges. Check one child extension against an arbitrary closed
 * invariant, with custom destruction as a stopping point. */
static bool destructor_types(const char *types) {
    Source s={.next=strstr(types,"if (sc_type_is_owned(r->fields[f].type) && sc_type_reaches_destructor")};
    if(!s.next||!need(&s,"if(sc_type_is_owned(r->fields[f].type)"))return false;
    bool either=borrow_choice(&s,"||","&&");
    if(!need(&s,"sc_type_reaches_destructor(r->fields[f].type))"))return false;
    for(unsigned m=0;m<256;m++){
        bool custom=m&1,glue=m&2,owned=m&4,child=m&8,old=m&16;
        bool upper=m&32,child_upper=m&64,prior_change=m&128;
        bool edge=either?owned||child:owned&&child;
        bool add=glue&&!old&&edge;
        bool changed=prior_change||add;
        bool next=old||add;
        if(changed!=(prior_change||(next!=old)))return false;
        if(!changed&&glue&&owned&&child&&!next)return false;
        if((custom||(glue&&next))!=(custom||(glue&&(old||(owned&&child)))))return false;
        if((!old||upper)&&(!child||child_upper)&&
           (!(glue&&owned&&child_upper)||upper)&&next&&!upper)return false;
    }
    return call_closure(0);
}

static int destructor_proof(char **paths) {
    static char units[5][2*1024*1024];
    for(unsigned i=0;i<5;i++)if(!read_preprocessed(paths[i],units[i],sizeof units[i]))return 2;
    char *e=units[0],*t=units[1],*r=units[2],*b=units[3],*l=units[4];
    if(!verify_cleanup_planner(e)||!verify_cleanup_guard(e)||!admit_destructor_selection(t)||
       !admit_origin_creation(r)||!admit_solver(b)||!block_word(b)||!verify_mir_arena(l)||
       !destructor_visitor(r)||!verify_region_arena(r)||
       !cleanup_body(l,".src = storage,\n                        .exit_action = e->binary.overwrite,",
           ".drop_phase = is_ref ? SC_MIR_DROP_CHECK_OLD : SC_MIR_DROP_COMPLETE, });")||
       !destructor_order(e)||!destructor_guard(e)||!destructor_types(t)||
       !destructor_token(0)||!destructor_demand(r,0)||!cleanup_leaf_induction()||
       !cleanup_replacement_induction()||!cleanup_region_order()||!flag_temporary_induction()||
       !flag_path_induction()||!origin_induction(ORIGIN_RULES,0)||!call_induction(CALL_STEPS+2))return 1;
    for(unsigned i=1;i<=10;i++)if(destructor_token(i))return 1;
    for(unsigned i=1;i<=6;i++)if(destructor_demand(r,i))return 1;
    if(!reject_cleanup_mutation(r,"first + i) && !writes) continue;",0,'X',destructor_visitor)||
       !reject_cleanup_mutation(e,"SC_EXIT_DEFER, SC_EXIT_DROP, SC_EXIT_ARENA };",8,'X',destructor_order)||
       !reject_cleanup_mutation(t,"sc_type_is_owned(r->fields[f].type) && sc_type_reaches_destructor",0,'X',destructor_types)||
       !reject_cleanup_mutation(b,"r = s->drop_reads",0,'X',admit_solver))return 1;
    puts("PASS destructor induction: token conservation, ordered guards, member demand, glue closure, 20 rejected mutations");
    return 0;
}
