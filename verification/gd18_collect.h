/* Grammar for the block of consecutive collector definitions. Operands
 * are decoded independently from their semantic obligations. */
typedef struct {
    bool path_and,tail,member,leaf,seed,again,load,store,call;
    bool actual,target,append,ret,write,any_return,any_write,all_paths;
} Collector;

static Collector decode18(const char *p){
    Collector c={};
    EXPECT(static bool sc_drop_path_add(ScArena *arena, ScDropPath **set, uint32_t member, uint32_t leaf) {
        for (ScDropPath *p = *set; p; p = p->next)
    ); match(&p,"if (p->member == member");
    c.path_and=choice(&p,"&&","||");
    match(&p,"p->leaf == leaf) return false;"); EXPECT(
        ScDropPath *p = ((ScDropPath *)sc_arena_calloc_aligned((arena),1,sizeof(ScDropPath),alignof(ScDropPath)));
        *p = (ScDropPath){member,leaf,);
    c.tail=choice(&p,"*set","nullptr");
    EXPECT(}; *set = p; return true; }
        static void sc_drop_copy_add(ScRegionCheck *body,uint32_t destination,uint32_t source,
                                     const ScDropPath *value) {
        if (value->member == SC_LOCAL_NONE) return;
        for (struct ScDropCopy *p=body->summary.copies; p; p=p->next)
            if(p->destination==destination && p->source==source &&
               p->value.member==value->member && p->value.leaf==value->leaf) return;
        struct ScDropCopy *p=((struct ScDropCopy *)sc_arena_calloc_aligned((body->scratch),1,sizeof(struct ScDropCopy),alignof(struct ScDropCopy)));
        *p=(struct ScDropCopy){destination,source,{);
    c.member=choice(&p,"value->member","value->leaf");
    EXPECT(,);
    c.leaf=choice(&p,"value->leaf","value->member");
    EXPECT(,nullptr},body->summary.copies}; body->summary.copies=p; }
        static bool sc_drop_collect_call(ScRegionCheck *body, ScDropPath **paths, const ScMirStmt *s){
        const ScRegionCheck *callee=sc_region_callee(body->program,s->callee_name);
        if(!callee||!s->call_arg_count)return false;
        const ScRegionSummary *summary=&callee->summary;
        ScRegionView dst=sc_region_local_view(body,s->dst);
        bool changed=false;
        for(uint32_t j=0;j<summary->input_count;++j){
            const ScRegionInput *in=&summary->inputs[j];
            if(in->arg>=s->call_arg_count||in->deep)continue;);
    match(&p,"ScRegionView arg=sc_region_local_view(body,sc_place_local(s->ref_args[");
    c.actual=choice(&p,"in->arg","0");
    match(&p,"]));");
    EXPECT(if(in->leaf>=sc_region_width(arg))continue;
        uint32_t bit=SC_REGION_NULL+1+j;
        for(ScDropPath *p=paths[arg.slot+in->leaf];p;p=p->next){
            ScDropPath value={p->member,p->leaf,nullptr};
            if(in->member!=SC_LOCAL_NONE){
                if(p->leaf!=SC_LOCAL_NONE)continue;
                if(p->member==SC_LOCAL_NONE)value.member=in->member;
                else value.);
    c.append=choice(&p,"leaf","member");
    EXPECT(=in->member;}
        for(uint32_t i=0;i<summary->return_count&&i<sc_region_width(dst);++i){);
    match(&p,"if(sc_bitset_test(&summary->returns[i],bit)");
    c.any_return=choice(&p,"||","&&");
    match(&p,"sc_bitset_test(&summary->returns[i],SC_REGION_UNKNOWN)) changed");
    c.ret=choice(&p,"|=","=");
    EXPECT(sc_drop_path_add(body->scratch,&paths[dst.slot+i],value.member,value.leaf);}
        for(uint32_t o=0;o<summary->output_count;++o){
            const ScRegionOutput *out=&summary->outputs[o];
            if(out->arg>=s->call_arg_count)continue;);
    match(&p,"ScRegionView target=sc_region_local_view(body,sc_place_local(s->ref_args[");
    c.target=choice(&p,"out->arg","in->arg");
    match(&p,"]));");
    EXPECT(if(out->leaf>=sc_region_width(target))continue;
        for(ScDropPath *q=paths[target.slot+out->leaf];q;q=q->next){
            if(q->member==SC_LOCAL_NONE||q->leaf!=SC_LOCAL_NONE)continue;
            for(uint32_t i=0;i<out->effect_count;++i){
                const ScRegionEffect *effect=&summary->effects[out->first_effect+i];);
    match(&p,"if(sc_bitset_test(&effect->writes,bit)");
    c.any_write=choice(&p,"||","&&");
    match(&p,"sc_bitset_test(&effect->writes,SC_REGION_UNKNOWN)) sc_drop_copy_add(body,");
    c.write=choice(&p,"q->member","p->member");
    match(&p,",i,&value);");
    EXPECT(}}}}}return changed;}
        static bool sc_drop_collect_stmt(ScRegionCheck *body,ScDropPath **paths,const ScMirStmt *s){
        if(s->kind==SC_MIR_CALL)return);
    c.call=choice(&p,"sc_drop_collect_call(body,paths,s)","false");
    EXPECT(;if(s->kind!=SC_MIR_MOVE&&s->kind!=SC_MIR_REF)return false;
        if(s->kind==SC_MIR_REF&&s->ref_kind!=SC_REF_COPY&&s->ref_kind!=SC_REF_LOAD&&s->ref_kind!=SC_REF_STORE)return false;
        ScMirPlace indirect=s->dst.has_deref?s->dst:s->src;
        ScRegionView src=sc_region_local_view(body,s->src);
        ScRegionView dst=sc_region_local_view(body,s->dst);
        bool changed=false;
        if(!indirect.has_deref){
            for(uint32_t i=0;i<sc_region_width(dst)&&i<sc_region_width(src);++i)
                for(ScDropPath *p=paths[src.slot+i];p;p=p->next)changed);
    c.all_paths=choice(&p,"|=","=");
    EXPECT(sc_drop_path_add(body->scratch,&paths[dst.slot+i],p->member,p->leaf);
        return changed;}
        if(indirect.local>=body->fn->local_count)return false;
        const ScType *ptr=body->fn->locals[indirect.local].type;
        if(ptr->kind!=SC_TY_PTR)return false;
        ScRegionView base={.layout=sc_region_layout(body,ptr->ptr.inner,false)};
        ScRegionView part=sc_region_project(base,indirect.ref_path);
        for(ScDropPath *p=paths[body->locals[indirect.local].view.slot];p;p=p->next){
            if(p->leaf!=SC_LOCAL_NONE)continue;
            for(uint32_t i=0;i<sc_region_width(part);++i){
                uint32_t offset=part.slot+i;
                if(s->dst.has_deref){
                    if(p->member==SC_LOCAL_NONE||i>=sc_region_width(src))continue;
                    for(ScDropPath *q=paths[src.slot+i];q;q=q->next));
    c.store=choice(&p,"sc_drop_copy_add(body,p->member,offset,q)","sc_drop_copy_add(body,offset,p->member,q)");
    EXPECT(;}else if(i<sc_region_width(dst)){
        bool self=p->member==SC_LOCAL_NONE;);
    match(&p,"changed|=sc_drop_path_add(body->scratch,&paths[dst.slot+i],");
    c.load=choice(&p,"self?offset:p->member","p->member");
    match(&p,",self?SC_LOCAL_NONE:offset);");
    EXPECT(}}}return changed;}
        static void sc_drop_collect(ScRegionCheck *body){
        if(!body->summary.drop_paths){
            body->summary.drop_paths=((ScDropPath * *)sc_arena_calloc_aligned((body->scratch),(body->slot_count),sizeof(ScDropPath *),alignof(ScDropPath *))););
    match(&p,"sc_drop_path_add(body->scratch,&body->summary.drop_paths[");
    c.seed=choice(&p,"body->locals[0].view.slot","0");
    match(&p,"],SC_LOCAL_NONE,SC_LOCAL_NONE);");
    EXPECT(}ScDropPath **paths=body->summary.drop_paths;
        bool changed; do{changed=false;
        for(uint32_t b=0;b<body->fn->block_count;++b){
            const ScMirBlock *block=body->fn->blocks+b;
            for(size_t i=0;i<block->stmt_count;++i)changed);
    c.again=choice(&p,"|=","=");
    EXPECT(sc_drop_collect_stmt(body,paths,block->stmts+i);}}while(changed);});
    return c;
}

/* Structural induction for set insertion. For a fixed arbitrary query,
 * either head matches all keys or the induction hypothesis applies to
 * the suffix. The empty suffix never contains an element. */
static bool collect18(Collector c,const unsigned char *cert){
    for(unsigned i=0;i<256;i++){
        bool nonempty=i&1,x=i&2,y=i&4,tail=i&8,query=i&16,prior=i&32;
        bool earlier=i&64,different=i&128;
        bool hit=nonempty&&((x&&y)||tail);
        bool found=nonempty&&((c.path_and?(x&&y):(x||y))||tail);
        if(found!=hit)return false;
        if(query)prior=hit;
        if((found?prior:(query||(c.tail&&prior)))!=(prior||query))return false;
        bool changed=earlier||!hit;
        if(((c.all_paths&&earlier)||!found)!=changed ||
           ((c.again&&earlier)||!found)!=changed || ((c.ret&&earlier)||!found)!=changed)return false;
        if(different&&(!c.member||!c.leaf||!c.store||!c.seed))return false;
    }
    /* Three path constructors: self, member, member plus backing leaf.
     * Preserve symbolic names independently of numeric rank equality. */
    for(unsigned depth=0;depth<3;depth++)for(unsigned indirect=0;indirect<2;indirect++){
        unsigned length=depth;
        if(indirect)length=depth==2?3:depth==1?(c.append?2:1):(c.load?1:0);
        if(length!=cert[12+2*depth+indirect])return false;
        if(length==3)continue; /* residual in strict graph */
        for(unsigned mask=0;mask<128;mask++){
            bool actual=mask&1,other=mask&2,ret=mask&4,unknown=mask&8;
            bool writes=mask&16,dest=mask&32,old=mask&64;
            bool selected=c.call&&(c.actual?actual:other);
            bool returned=selected&&(c.any_return?(ret||unknown):(ret&&unknown));
            bool write=selected&&(c.target?dest:other)&&(c.write||!other)&&length&&
                (c.any_write?(writes||unknown):(writes&&unknown));
            if((old||returned)!=(old||(actual&&(ret||unknown))))return false;
            if(write!=(actual&&dest&&length&&(writes||unknown)))return false;
        }
    }
    return true;
}
