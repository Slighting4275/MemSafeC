/* Characteristic function at an arbitrary query. Interpret the
 * parsed branch operands instead of trusting a claimed relation. */
typedef struct {bool both,keep,member,relative,join,revisit;} Walk19;
static Walk19 walk19(const char *s){
    Walk19 r={};
    const char *p=locate(s,"static void sc_walk_insert(",1);
    EXPECT(static void sc_walk_insert(ScDropWalk *w,uint32_t local,uint32_t slot,unsigned depth){
        if(!local||local>=w->body->slot_count||slot>=w->caller->slot_count||(!depth!=!slot))abort();
        for(ScWalkFact *p=w->facts[local];p;p=p->next));
    match(&p,"if(p->slot==slot");
    r.both=choice(&p,"&&","||");
    match(&p,"p->depth==depth)return;");
    EXPECT(ScWalkFact *p=((ScWalkFact *)sc_arena_calloc_aligned((&w->pool),1,sizeof(ScWalkFact),alignof(ScWalkFact)));
        *p=(ScWalkFact){slot,depth,);
    r.keep=choice(&p,"w->facts[local]","nullptr");
    EXPECT(};w->facts[local]=p;w->changed=true;}
        static uint32_t sc_walk_select(ScDropWalk *w,const ScWalkFact *base,uint32_t id,uint32_t rank){
        ScRegionCheck *c=w->caller;ScRegionView view=w->self;if(base->slot){);
    match(&p,"if(");
    r.member=choice(&p,"!sc_bitset_test","sc_bitset_test");
    match(&p,"(&w->state[base->slot],id))return 0;");
    EXPECT(view=id==SC_REGION_UNKNOWN?c->unknown_memory:c->origins[id].view;}
        uint32_t width=sc_region_width(view);if(!width)return 0;
        if(!view.slot||view.slot>=c->slot_count||width>c->slot_count-view.slot)abort();
        if(view.layout->coarse)rank=0;return rank<width?view.slot);
    r.relative=choice(&p,"+","-");
    EXPECT(rank:0;}
        static void sc_walk_store(ScDropWalk *w,const ScWalkFact *base,uint32_t rank,ScWalkFact value){
        if(!base->slot||!value.slot||(base->depth==1&&value.depth<=2))return;
        for(uint32_t id=0;id<w->caller->origin_count;++id){
            uint32_t dst=sc_walk_select(w,base,id,rank);if(dst)w->changed);
    r.join=choice(&p,"|=","=");
    EXPECT(sc_drop_union(w->caller,w->state,w->event,id,dst,value.slot,w->diag);}});
    p=locate(s,"static void sc_drop_walk(",1);
    EXPECT(static void sc_drop_walk(ScRegionCheck *check,ScBitSet *state,ScMirStmt *stmt,
            ScRegionView view,ScRegionCheck *body,ScDiagEngine *diag){
        ScDropWalk w={.caller=check,.body=body,.self=view,.state=state,.event=stmt,.diag=diag};
        sc_arena_init(&w.pool,4096);
        w.facts=((ScWalkFact **)sc_arena_calloc_aligned((&w.pool),(body->slot_count),sizeof(ScWalkFact *),alignof(ScWalkFact *)));
        sc_walk_insert(&w,body->locals[0].view.slot,0,0);
        do{w.changed=false;sc_drop_instantiate(check,state,stmt,view,body,diag);
        for(uint32_t b=0;b<body->fn->block_count;++b){
            const ScMirBlock *block=body->fn->blocks+b;
            for(size_t i=0;i<block->stmt_count;++i)sc_walk_stmt(&w,block->stmts+i);}});
    r.revisit=choice(&p,"while(w.changed)","while(!w.changed)");
    EXPECT(;sc_arena_destroy(&w.pool);});
    locate(s,"slot, p->depth < 3 ? p->depth + 1 : 3);",1);
    locate(s,"sc_walk_add_value(w, values, next, 3);",1);
    locate(s,"sc_walk_add_value(w, &values, slot, base->depth < 3 ? base->depth + 1 : 3);",1);
    return r;
}

static bool closure19(Walk19 r){
    for(unsigned m=0;m<128;m++){
        bool slot=m&1,depth=m&2,old=m&4,key=m&8,dirty=m&16,delta=m&32,coarse=m&64;
        /* Fold on list: nil misses. Head versus key, arbitrary tail. */
        bool found=r.both?(slot&&depth):(slot||depth);
        if(found!=(slot&&depth))return false;
        if(found&&key&&!old)continue;
        bool after=found?old:key||(old&&r.keep);
        if(after!=(old||key))return false;
        bool selected=r.member?slot:!slot;
        if(selected!=slot)return false;
        /* In a selected nonempty view, let rank'=0 or rank and write
         * width=rank'+1+a, count=base+width+b. Compare coefficients
         * of rank' in count-1-result; constant and slacks cancel. */
        int coeff=coarse?0:1;
        if(coeff-(r.relative?coeff:-coeff)!=0)return false;
        bool next=(r.join&&dirty)||delta;
        if(next!=(dirty||delta)||(r.revisit?next:!next)!=next)return false;
    }
    return true;
}
