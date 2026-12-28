/* Independent activations. A tail call rotates aggregate arguments and
 * preserves the destination capability. The base consumes the first
 * argument's leaves, stores them through every output and returns them. */
typedef struct {
    unsigned function, parent, rotation;
} CallFrame;

typedef struct {
    unsigned prefixes, returns, writes, exits, reads, extra, rounds;
    size_t persistent, temporary;
} CallCounts;

static unsigned concrete_rotation(unsigned f,unsigned functions,unsigned depth,unsigned args) {
    CallFrame frames[65]={{f,0,0}};
    CHECK(depth<65);
    for(unsigned i=1;i<=depth;i++){
        CallFrame prev=frames[i-1];
        frames[i]=(CallFrame){(prev.function+1)%functions,i-1,(prev.rotation+1)%args};
    }
    unsigned result=frames[depth].rotation;
    while(depth)depth=frames[depth].parent;
    return result;
}

/* Vary the number of functions, value and output parameters, and leaf
 * count independently. All arguments are initialized at activation. */
static CallCounts call_ring(unsigned n,unsigned width,unsigned args,unsigned outs,bool base) {
    CHECK(n&&n<=32&&width&&width<=16&&args&&args<=8&&outs&&outs<=4);
    ScArena arena;
    sc_arena_init(&arena,65536);
    ScType integer={.kind=SC_TY_PRIM,.prim=SC_PRIM_I32},ref={.kind=SC_TY_PTR,.ptr.inner=&integer};
    ScStructField fields[16]={};
    for(unsigned i=0;i<width;i++)fields[i].type=&ref;
    ScStructInfo info={.fields=fields,.field_count=width,.has_reference_fields=true};
    ScType box={.kind=SC_TY_STRUCT,.record=&info},address={.kind=SC_TY_PTR,.ptr.inner=&box};
    ScRegionCheck checks[32]={};
    ScRegionProgram program={.functions=checks,.count=n};
    ScMirFunc functions[32]={};
    ScMirLocal locals[13]={};
    ScMirBlock blocks[32][3]={};
    ScMirStmt init[13]={},finish[5]={},call[32][2]={};
    uint32_t actual[12]={},entry=0,total=args+outs;
    for(unsigned i=0;i<=total;i++){
        locals[i]=(ScMirLocal){.id=i,.is_param=i<total,.is_temp=i==total,.type=i<outs?&address:&box};
        if(i==total)break;
        init[i]=(ScMirStmt){.kind=SC_MIR_INIT,.dst.local=i};
        actual[i]=i<outs?i:outs+(i-outs+1)%args;
    }
    init[total]=(ScMirStmt){.kind=SC_MIR_REF,.ref_kind=SC_REF_USE,.src.local=outs};
    for(unsigned i=0;i<outs;i++)
        finish[i]=(ScMirStmt){.kind=SC_MIR_REF,.ref_kind=SC_REF_STORE,.src.local=outs,
                              .dst={.local=i,.has_deref=true}};
    finish[outs]=(ScMirStmt){.kind=SC_MIR_RETURN_VAL,.src.local=outs};
    CallCounts count={};
    for(unsigned f=0;f<n;f++){
        call[f][0]=(ScMirStmt){.kind=SC_MIR_CALL,.callee_name=1+(f+1)%n,.dst.local=total,
                               .call_arg_count=total,.call_args=actual,.ref_args=actual};
        call[f][1]=(ScMirStmt){.kind=SC_MIR_RETURN_VAL,.src.local=total};
        blocks[f][0]=(ScMirBlock){.stmts=init,.stmt_count=total+1,
            .term={.kind=base?SC_TERM_BRANCH:SC_TERM_GOTO,.target=base?1:2,.false_target=2}};
        blocks[f][1]=(ScMirBlock){.id=1,.preds=&entry,.pred_count=base,.stmts=finish,
            .stmt_count=outs+1,.term.kind=SC_TERM_RETURN};
        blocks[f][2]=(ScMirBlock){.id=2,.preds=&entry,.pred_count=1,.stmts=call[f],
            .stmt_count=2,.term.kind=SC_TERM_RETURN};
        functions[f]=(ScMirFunc){.name=f+1,.locals=locals,.local_count=total+1,.ret_type=&box,
                                  .blocks=blocks[f],.block_count=3,.is_static=true};
        ScRegionCheck *ck=checks+f;
        *ck=(ScRegionCheck){.fn=functions+f,.scratch=&arena,.program=&program,.infer_outlives=true};
        sc_region_collect(ck);
        sc_region_allocate_solver(ck);
        count.persistent+=(1+width+2*outs*width)*ck->summary.reads.num_words*8;
        count.temporary+=5*ck->slot_count*ck->summary.reads.num_words*8;
    }
    bool changed;
    do{
        changed=false;
        for(unsigned f=0;f<n;f++)changed|=sc_region_solve(checks+f,nullptr);
        CHECK(++count.rounds<=256);
    }while(changed);
    for(unsigned f=0;f<n;f++){
        ScRegionCheck *ck=checks+f;
        const ScRegionSummary *s=&ck->summary;
        CHECK(!sc_region_solve(ck,nullptr));
        CHECK(s->may_return==base&&s->return_count==width&&s->effect_count==outs*width);
        for(unsigned depth=0;depth<=2*n;depth++){
            unsigned source=outs+concrete_rotation(f,n,depth,args);
            ++count.prefixes;
            for(unsigned leaf=0;leaf<width;leaf++){
                unsigned id=ck->locals[source].parameters[leaf].origin;
                CHECK(sc_bitset_test(&s->reads,id));
                ++count.reads;
                const ScBitSet *ret=s->returns+leaf;
                if(!base){CHECK(!sc_bitset_count(ret));continue;}
                CHECK(sc_bitset_test(ret,id));
                ++count.returns;
                count.extra+=sc_bitset_count(ret)-1;
                for(unsigned o=0;o<outs;o++){
                    const ScRegionEffect *e=s->effects+o*width+leaf;
                    CHECK(sc_bitset_test(&e->writes,id));
                    CHECK(sc_bitset_test(&e->exit,id));
                    ++count.writes;++count.exits;
                    count.extra+=sc_bitset_count(&e->writes)+sc_bitset_count(&e->exit)-2;
                }
            }
        }
        free(ck->origins);
    }
    sc_arena_destroy(&arena);
    return count;
}

/* Simultaneous return into its own actual. Then model independent
 * imported members by executing store followed by load, once for each
 * concrete choice allowed by a target mask. */
static void call_collect(ScArena *arena) {
    CallCounts a=call_ring(1,1,2,1,true),b=call_ring(2,2,2,2,true);
    CallCounts c=call_ring(4,16,4,2,true),d=call_ring(3,2,2,1,false);
    CHECK(a.returns==3&&b.returns==20&&c.returns==576&&!d.returns);
    CHECK(a.extra+b.extra+c.extra==8749);
    printf("PASS activation paths: %u prefixes, %u returns, %u writes, %u exits, %u demands, %u alternate facts\n",
        a.prefixes+b.prefixes+c.prefixes+d.prefixes,a.returns+b.returns+c.returns,
        a.writes+b.writes+c.writes,a.exits+b.exits+c.exits,a.reads+b.reads+c.reads+d.reads,a.extra+b.extra+c.extra);
    ScRegionLayout pair={.slots=2},one={.slots=1};
    ScRegionLocal views[3]={{.view={.layout=&pair}},{.view={.layout=&one,.slot=1}},
                            {.view={.layout=&one,.slot=2}}};
    ScMirFunc fn={.local_count=3},body={.name=1};
    ScRegionOrigin origins[8]={};
    ScBitSet state[6],scratch[6],returns[2];
    for(unsigned i=0;i<6;i++){
        state[i]=sc_bitset_new(arena,8);
        scratch[i]=sc_bitset_new(arena,8);
        if(i<2)returns[i]=sc_bitset_new(arena,8);
    }
    ScRegionInput input[3]={{.member=SC_LOCAL_NONE},{.leaf=1,.member=SC_LOCAL_NONE},
                            {.arg=2,.member=SC_LOCAL_NONE}};
    ScRegionCheck callee={.fn=&body,.summary={.inputs=input,.input_count=3,.returns=returns,
        .return_count=2,.may_return=true}};
    ScRegionProgram program={.functions=&callee,.count=1};
    ScRegionCheck ck={.scratch=arena,.fn=&fn,.locals=views,.origins=origins,.origin_count=8,
        .slot_count=6,.program=&program,.call_entry=scratch,.unknown_memory={.slot=5,.layout=&one,.weak=true}};
    uint32_t args[]={0,1,2};
    ScMirStmt call={.callee_name=1,.ref_args=args,.call_arg_count=3};
    state[0].words[0]=8;state[1].words[0]=16;
    returns[0].words[0]=16;returns[1].words[0]=8;
    CHECK(sc_region_call(&ck,state,&call,nullptr));
    CHECK(state[0].words[0]==16&&state[1].words[0]==8);

    views[0].view.layout=&one;
    origins[3].view=(ScRegionView){.slot=3,.layout=&one};
    origins[4].view=(ScRegionView){.slot=4,.layout=&one};
    state[2].words[0]=128;
    state[3].words[0]=32;state[4].words[0]=64;
    input[0]=(ScRegionInput){.arg=0,.member=0,.end=1};
    input[1]=(ScRegionInput){.arg=1,.member=0,.end=1};
    ScRegionOutput out[]={{.arg=0,.layout=&one,.effect_count=1},{.arg=1,.layout=&one,.effect_count=1,.first_effect=1}};
    ScRegionEffect effects[2]={{.writes=sc_bitset_new(arena,8)},{.writes=sc_bitset_new(arena,8)}};
    effects[0].writes.words[0]=32;
    ScRegionSummary *summary=&callee.summary;
    summary->outputs=out;summary->output_count=2;summary->effects=effects;
    unsigned paths=0,extra=0;
    ScBitSet mapped=sc_bitset_new(arena,8);
    for(unsigned first=1;first<4;first++)for(unsigned second=1;second<4;second++){
        state[0].words[0]=first<<3;state[1].words[0]=second<<3;
        sc_region_substitute(&ck,state,&call,summary,returns,(ScRegionWant){},&mapped);
        unsigned possible=0;
        for(unsigned x=0;x<2;x++)for(unsigned y=0;y<2;y++){
            if(!(first&(1u<<x))||!(second&(1u<<y)))continue;
            unsigned storage[]={5,6};
            storage[x]=7;
            possible|=1u<<storage[y];
            CHECK(sc_bitset_test(&mapped,storage[y]));
            ++paths;
        }
        extra+=mapped.words[0]!=possible;
        CHECK(mapped.words[0]==((second<<5)|((first&second)?128u:0u)));
    }
    CHECK(paths==16&&extra==4);
    state[0].words[0]=1;
    sc_region_substitute(&ck,state,&call,summary,returns,(ScRegionWant){},&mapped);
    CHECK(sc_bitset_test(&mapped,7));
    sc_region_apply_effect(&ck,state,state,1,2,state+2,false);
    state[1].words[0]=1;
    sc_region_substitute(&ck,state,&call,summary,returns,(ScRegionWant){},&mapped);
    CHECK(mapped.words[0]==129);
    /* Conflict scans cross zero words and an incomplete tail word. */
    ScLoan loans[130]={};
    ScBorrowState st={};
    sc_bstate_alloc(arena,&st,2,130);
    st.types=sc_arena_alloc_array(arena,const ScType *,2);
    ScLoan *child=loans+129;
    child->ancestors=sc_bitset_new(arena,130);
    child->parents=sc_bitset_new(arena,130);
    for(unsigned k=0;k<129;k++){
        loans[k].place.local=1;
        sc_bitset_clear_all(&child->ancestors);
        sc_bitset_set(&child->ancestors,k);
        CHECK(sc_ancestor_conflict(loans,child,&st,2,sc_place_local(1)));
        loans[k].place.local=0;
        CHECK(!sc_ancestor_conflict(loans,child,&st,2,sc_place_local(1)));
    }
    printf("PASS call mapping: %u concrete aliases, %u conservative sets, simultaneous swap, unresolved member, 129 scan positions\n",paths,extra);
}
