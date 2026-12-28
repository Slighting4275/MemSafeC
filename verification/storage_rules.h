/* Local obligations of the storage simulation. The proof reader never
 * links the compiler. Each row is a nonnegative affine form. */
static bool storage_intervals(void) {
    /* Coordinates 1, left.hi, right.lo, x, left-child.hi,
     * right-child.lo. A common integer byte x in separated descendants
     * implies -1 >= 0. Require every premise of the contradiction. */
    const Form separated[]={
        {{0,-1,1,0,0,0}}, {{0,1,0,0,-1,0}}, {{0,0,-1,0,0,1}},
        {{-1,0,0,-1,1,0}}, {{0,0,0,1,0,-1}}
    };
    Form impossible={{-1,0,0,0,0,0}};
    unsigned weights[]={1,1,1,1,1};
    if (!consequence(impossible,separated,weights,5)) return false;
    for(unsigned i=0;i<5;i++) {
        weights[i]=0;
        if (consequence(impossible,separated,weights,5)) return false;
        weights[i]=1;
    }
    /* 1, parent start, child offset, child length, parent length, limit.
     * limit >= p+n and n >= off+len imply limit >= p+off+len.
     * Compose two projections by adding their nonnegative offsets. */
    Form bounds[]={{{0,-1,0,0,-1,1}},{{0,0,-1,-1,1,0}},{{0,0,0,1,0,0}}};
    if (!consequence((Form){{0,-1,-1,-1,0,1}},bounds,(unsigned[]){1,1},2) ||
        !consequence((Form){{0,-1,-1,0,0,1}},bounds,(unsigned[]){1,1,1},3)) return false;
    /* 1, a, b, c, d, e: a<=b<=c and c<=d<=e. */
    Form chain[]={{{0,-1,1,0,0,0}},{{0,0,-1,1,0,0}},
                  {{0,0,0,-1,1,0}},{{0,0,0,0,-1,1}}};
    return consequence((Form){{0,-1,0,1,0,0}},chain,(unsigned[]){1,1},2) &&
           consequence((Form){{0,0,0,-1,0,1}},chain+2,(unsigned[]){1,1},2);
}

/* Arbitrary concrete path fact and its may witness. No graph bound.
 * The two parent coordinates model a direct edge and the older prefix.
 * A fixed replacement must copy the pre-state source, even at self. */
static bool storage_simulation(bool weak_intersection,bool equal_only) {
    for (unsigned v=0;v<4096;v++) {
        bool old=v&1,src=v&2,parent=v&4,ancestor=v&8,live=v&16,bad=v&32;
        bool O=old||(v&64),S=src||(v&128),P=parent||(v&256),A=ancestor||(v&512);
        bool L=live||(v&1024),B=bad||(v&2048);
        bool inherited=parent&&ancestor, extension=O||P||(P&&A);
        if ((old||parent||inherited)&&!extension) return false;
        /* Concrete selection of a single backing address. Extra abstract
         * origins can add a witness and cannot cancel this one. */
        if (src&&inherited && !(S&&P&&A)) return false;
        for (unsigned op=0;op<4;op++) {
            bool force=op&1,coarse=op&2;
            bool weak=weak_intersection?(force&&coarse):(force||coarse);
            bool value=S||(weak&&O);
            if ((src||((force||coarse)&&old))&&!value) return false;
            if (!force&&!coarse&&value!=S) return false;
        }
        /* Induction on a path prefix. Common-byte implies the next
         * represented siblings cannot diverge by storage_intervals.
         * At exhaustion unequal lengths still denote containment. */
        bool prefix=old,matched=src,exhausted=parent;
        bool compare=prefix&&(exhausted?!equal_only:matched);
        if (prefix&&(exhausted||matched)&&!compare) return false;
        /* Invalidation and subsequent demand. A join must contain each
         * predecessor even when other states add spurious alarms. */
        bool conflict=parent&&ancestor&&src;
        bool concrete=bad||(old&&conflict);
        bool abstract=B||(O&&P&&A&&S);
        if ((concrete&&!abstract) || (live&&concrete&&!(L&&abstract))) return false;
        if ((bad||src)&&!(B||S)) return false;
        /* Backward demand through replacement: use now, or surviving
         * future demand, or future demand of a copy from this binding. */
        bool need=src||(!parent&&live)||(ancestor&&old);
        if (need&&!(S||(!parent&&L)||(A&&O))) return false;
    }
    return true;
}

static bool storage_authority(void) {
    for (unsigned v=0;v<2048;v++) {
        bool allocation=v&1,epoch=v&2,region=v&4,initialized=v&8,owner=v&16;
        bool permitted=v&32,invalid=v&64,rest=v&128,child=v&256,write=v&512,exclusive=v&1024;
        bool valid=allocation&&epoch&&region&&initialized&&owner&&permitted&&!invalid;
        bool blocked=rest||(child&&(write||exclusive));
        bool before=valid&&!blocked,after=valid&&!rest;
        if (before&&!after) return false;
        if ((after&&!before)!=(valid&&!rest&&child&&(write||exclusive))) return false;
        if ((!allocation||!epoch||!region||!owner||!initialized||invalid||rest)&&after) return false;
        /* One guarded cleanup step. The suffix obligation prevents
         * arena completion until the remaining dependents have run. */
        bool flag=initialized&&owner, pending=flag||rest;
        bool run=flag&&allocation&&epoch&&region&&!invalid&&permitted;
        bool complete=!rest&&(!flag||run);
        if (complete&&pending&&(!run||rest)) return false;
        if (run&&!rest&&!after) return false;
    }
    return true;
}

/* Decode operators separately from the complete bodies required by
 * admit_places / admit_aliases / admit_region_inputs. */
static bool view_steps(const char *unit) {
    Source child={.next=strstr(unit,".slot = view.slot + child.slot")};
    Source write={.next=strstr(unit,"if (weak || dst.weak)")};
    Source width={.next=strstr(unit,"static uint32_t sc_region_width(ScRegionView view) {")};
    Source copy={.next=strstr(unit,"static void sc_region_copy(ScBitSet *dst, const ScBitSet *src) {")};
    if (!child.next||!write.next||!width.next||!copy.next) return false;
    need(&child,".slot=view.slot+child.slot,.origin=view.origin");
    bool subtract=borrow_choice(&child,"-","+");
    need(&child,"child.origin,.weak=view.weak");
    bool lose=borrow_choice(&child,"&&","||");
    if (!need(&child,"element||(view.layout->type->kind==SC_TY_STRUCT&&view.layout->type->record->is_union),};}")) return false;
    need(&write,"if(weak");
    bool both=borrow_choice(&write,"&&","||");
    if (!need(&write,"dst.weak)(void)sc_bitset_union_with(&state[dst.slot+i],value);"
        "else sc_region_copy(&state[dst.slot+i],value);}}")) return false;
    need(&width,"static uint32_t sc_region_width(ScRegionView view){return view.layout");
    bool invert=borrow_choice(&width,"!=","==");
    if (!need(&width,"nullptr?0:view.layout->slots;}")) return false;
    need(&copy,"static void sc_region_copy(ScBitSet *dst,const ScBitSet *src){if(dst");
    bool same_only=borrow_choice(&copy,"==","!=");
    if (!need(&copy,"src)memcpy(dst->words,src->words,dst->num_words*sizeof(*dst->words));}")) return false;
    Form delta={{0,-1,subtract?-1:1,1,0,0}};
    if (!consequence((Form){{0,-1,1,1,0,0}},&delta,(unsigned[]){1},1)) return false;
    for(unsigned v=0;v<128;v++) {
        bool prior=v&1,element=v&2,variant=v&4,coarse=v&8,null=v&16,old=v&32,src=v&64;
        bool weak=coarse||(lose?(prior&&element):(prior||element))||variant;
        if (weak!=(prior||element||variant||coarse)) return false;
        if ((null!=invert)!=null || (same_only?old:src)!=src) return false;
    }
    return storage_simulation(both,false);
}

static bool projection_steps(const char *unit) {
    Source root={.next=strstr(unit,"static inline ScMirPlace sc_place_local(uint32_t local) {")};
    Source path={.next=strstr(unit,"place.has_index |= field == SC_FIELD_ELEMENT")};
    Source field={.next=strstr(unit,"static bool sc_named_field_read(")};
    Source event={.next=strstr(unit,"bool projected = sc_named_field_read(")};
    if (!root.next||!path.next||!field.next||!event.next) return false;
    if (!need(&root,"static inline ScMirPlace sc_place_local(uint32_t local){return (ScMirPlace){.local=local};}")) return false;
    need(&path,"place.has_index");
    bool overwrite=!take(&path,"|");
    if (!need(&path,"=field==SC_FIELD_ELEMENT;return place;}")) return false;
    need(&field,"static bool sc_named_field_read(const ScLowerCtx *lc,const ScExpr *e,ScMirPlace *out){"
        "const ScExpr *part=e;while(part->kind==SC_EXPR_MEMBER){const ScType *type=part->member.base->ty;"
        "if(part->member.is_arrow)type=type->ptr.inner;if(type->kind!=SC_TY_STRUCT||type->record->is_union");
    bool unsafe=borrow_choice(&field,"&&","||");
    if (!need(&field,"type->record->is_tagged_union)return false;if(part->member.is_arrow){"
        "return part->member.base->kind==SC_EXPR_IDENT&&sc_extract_place(lc,e,out)&&"
        "out->local<lc->fn->local_count&&out->field_depth!=0;}part=part->member.base;}return part->kind==SC_EXPR_UNARY&&part->unary.op==SC_TOK_STAR&&"
        "part->unary.operand->kind==SC_EXPR_IDENT&&sc_extract_place(lc,e,out)&&out->local<lc->fn->local_count&&out->field_depth!=0;}")) return false;
    if (!need(&event,"bool projected=sc_named_field_read(lc,e,&field);if(projected){"
        "sc_reject_move_behind_pointer(lc,e,ty,allow_move);storage=sc_ref_projected_place(lc,e,&field);"
        "sc_mir_emit(lc,(ScMirStmt){.kind=SC_MIR_DEREF_READ,.span=e->span,.src=field});}")) return false;
    for(unsigned v=0;v<64;v++) {
        bool prefix=v&1,element=v&2,overlap=v&4,tag=v&8,arrow=v&16,named=v&32;
        if ((overwrite?element:(prefix||element))!=(prefix||element)) return false;
        bool reject=unsafe?(overlap&&tag):(overlap||tag);
        bool found=prefix&&!reject&&arrow&&named,descend=prefix&&!reject&&!arrow;
        if (found!=(prefix&&!overlap&&!tag&&arrow&&named) ||
            descend!=(prefix&&!overlap&&!tag&&!arrow)) return false;
    }
    return true;
}

/* Indirect simulation obligations. */
/* Per-slot, per-origin induction for the indirect load. Initial dst is
 * empty. The prefix witness and the next selected backing may designate
 * the same storage. Neither may be overwritten by an additional origin. */
static bool load_steps(const char *unit) {
    const char *start=strstr(unit,"static void sc_region_load(");
    if (!start) return false;
    Source filter={.next=strstr(start,"if (id == SC_REGION_NULL")};
    Source merge={.next=strstr(start,"sc_region_write_values(check, check->call_entry, state, dst, backing,")};
    Source known={.next=strstr(start,"bool known = origin->kind")};
    if(!filter.next||!merge.next||!known.next) return false;
    need(&filter,"if(id==SC_REGION_NULL");
    bool wrong_skip=borrow_choice(&filter,"&&","||");
    if (!need(&filter,"!sc_bitset_test(address,id))continue;")) return false;
    need(&merge,"sc_region_write_values(check,check->call_entry,state,dst,backing,&check->unknown,");
    bool weak=loan_literal(&merge);
    if (!need(&merge,");")) return false;
    need(&known,"bool known=origin->kind==SC_REGION_PARAM");
    bool wrong_kind=borrow_choice(&known,"&&","||");
    if (!need(&known,"origin->kind==SC_REGION_STATIC;")) return false;
    for(unsigned v=0;v<1024;v++) {
        bool prefix=v&1,nil=v&2,address=v&4,backing=v&8,member=v&16;
        bool param=v&32,global=v&64,self=v&128,unknown=v&256,other_leaf=v&512;
        if (param&&global) continue;
        bool out=prefix,skip=wrong_skip?(nil&&!address):(nil||!address);
        bool fallback=(param||global)?self:unknown;
        for(unsigned mismatch=0;mismatch<2;mismatch++) {
            bool combined=member;
            if (mismatch) combined|=other_leaf;
            bool result=out;
            if (!skip) {
                if (backing) result=weak?(result||combined):combined;
                else if ((wrong_kind?(param&&global):(param||global))?self:unknown) result=true;
            }
            bool witness=backing?(member||(mismatch&&other_leaf)):fallback;
            if (result!=(prefix||(!nil&&address&&witness))) return false;
        }
    }
    return true;
}

/* Lift the physical prefix lemma through each alternative source of
 * conflict. A byte witness plus a successful split proof rules out
 * diverging represented fields. Different holders need a site witness,
 * or the origin relation cannot license the inference. */
static bool alias_bridge(bool drop_indirect,bool forget_other) {
    if (!storage_intervals()) return false;
    for(unsigned v=0;v<4096;v++){
        bool direct=v&1,root=v&2,parent=v&4,different=v&8,overlap=v&16;
        bool held=v&32,mut=v&64,write=v&128,reserved=v&256,prior=v&512,use=v&1024;
        if (!overlap || !(direct||root||parent)) continue;
        /* direct/root/parent are concrete witness classes. For the same
         * origin, field-prefix agreement follows by contradiction. */
        bool diverged=v&2048;
        if (diverged && overlap && (direct||root||!different)) continue;
        bool common=!diverged;
        bool hit=(direct&&common)||(root&&common)||
            (!drop_indirect&&parent&&((!forget_other&&different)||common));
        bool alarm=prior;
        if (hit && held && (write||(mut&&!reserved))) alarm=true;
        if (use && (prior||(held&&(write||(mut&&!reserved)))) && !alarm) return false;
    }
    return true;
}

static int storage_proof(const char *lower,const char *region,const char *borrow,const char *query) {
    static char l[1024*1024],r[1024*1024],b[1024*1024],q[1024*1024];
    if (!read_preprocessed(lower,l,sizeof l)||!read_preprocessed(region,r,sizeof r)||
        !read_preprocessed(borrow,b,sizeof b)||!read_preprocessed(query,q,sizeof q)||!admit_places(l)||!admit_aliases(r)||
        !admit_region_inputs(r)||!admit_solver(b)||!block_word(b)) return 1;
    if (!load_steps(r)||!alias_bridge(false,false)||alias_bridge(true,false)||alias_bridge(false,true)) return 1;
    if (!projection_steps(l)||!view_steps(r)||!storage_intervals()||!storage_authority()||
        storage_simulation(false,true)||storage_simulation(true,false)) return 1;
    if(!origin_proof(l,r,b)||!root_proof(r,b)||!call_proof(l,r,b,q))return 1;
    if (!reject_cleanup_mutation(l,"place.has_index |=",16,' ',projection_steps)||
        !reject_cleanup_mutation(l,".kind = SC_MIR_DEREF_READ, .span = e->span, .src = field",15,'X',projection_steps)||
        !reject_cleanup_mutation(r,"view.origin + child.origin",12,'-',view_steps)||
        !reject_cleanup_mutation(r,"if (weak || dst.weak)",9,'&',view_steps)) return 1;
    puts("PASS storage simulation: projection, epoch, overlap, origin and demand steps, 5 missing premises and 8 mutations rejected");
    return 0;
}
