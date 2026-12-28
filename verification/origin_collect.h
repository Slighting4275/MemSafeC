/* Two heap generations at the same numerical base. Branches replace
 * a field, reload it and derive a child. Exit or take another iteration.
 * Older child instances are overwritten before use on a back edge. */
static void collect_origins(ScArena *arena) {
    unsigned points=0,bindings=0,ancestors=0,bad=0,extra=0;
    unsigned back=0,both=0,path=0,used=0,actual=0;
    for(unsigned epoch=1;epoch<=2;epoch++) {
        ScLoan loans[3]={};
        ScMirStmt init[2]={},store[2]={};
        ScLoanRange field={.first=7,.width=1},loaded={.first=5,.width=1},source[2]={};
        ScLoanFlow write[2]={},load={.inputs=&field,.outputs=&loaded,.width=1};
        for(unsigned i=0;i<2;i++) {
            loans[i]=(ScLoan){.id=i,.place.local=i+1};
            init[i]=(ScMirStmt){.kind=SC_MIR_BORROW,.src.local=i+1,.dst.local=i+3};
            source[i]=(ScLoanRange){.first=i+3,.width=1};
            write[i]=(ScLoanFlow){.inputs=source+i,.outputs=&field,.width=1};
            store[i]=(ScMirStmt){.kind=SC_MIR_REF,.ref_kind=SC_REF_STORE,.loan_flow=write+i};
        }
        ScMirPlace ref={.local=5,.has_deref=true};
        loans[2]=(ScLoan){.id=2,.place=ref,.ancestors=sc_bitset_new(arena,3)};
        ScMirStmt derive[]={{.kind=SC_MIR_REF,.ref_kind=SC_REF_LOAD,.loan_flow=&load},
                            {.kind=SC_MIR_BORROW,.src=ref,.dst.local=6}};
        ScMirStmt access={.kind=SC_MIR_WRITE_PLACE,.src.local=1,.dst.local=1};
        uint32_t loop[]={0,4},join[]={1,2},use=3,end=4,ids[]={0,1,2},*maps[]={ids,nullptr,nullptr,ids+1,nullptr,nullptr};
        ScMirBlock blocks[]={
            {.stmts=init,.stmt_count=2},
            {.id=1,.preds=loop,.pred_count=2,.stmts=store,.stmt_count=1},
            {.id=2,.preds=loop,.pred_count=2,.stmts=store+1,.stmt_count=1},
            {.id=3,.preds=join,.pred_count=2,.stmts=derive,.stmt_count=2},
            {.id=4,.preds=&use,.pred_count=1,.stmts=&access,.stmt_count=1},
            {.id=5,.preds=&end,.pred_count=1}
        };
        ScMirFunc fn={.blocks=blocks,.block_count=6,.local_count=7,.loan_slots=1,.loan_scratch=1};
        ScBorrowState in[6]={},out[6]={},tmp={};
        sc_bstate_alloc(arena,&tmp,10,3);
        tmp.types=sc_arena_alloc_array(arena,const ScType *,10);
        for(unsigned i=0;i<6;i++){
            sc_bstate_alloc(arena,&in[i],8,3);
            sc_bstate_alloc(arena,&out[i],8,3);
        }
        sc_solve_borrow_states(&fn,loans,3,maps,in,out,&tmp);
        ScSourceManager sources;
        sc_srcmgr_init(&sources);
        ScFileId file=sc_srcmgr_add_buffer(&sources,"collector.sc","a",1);
        FILE *sink=tmpfile();
        CHECK(sink);
        ScDiagEngine diag={.srcmgr=&sources,.out=sink};
        for(unsigned pc=0;pc<6;pc++){
            for(size_t j=0;j<blocks[pc].stmt_count;j++) blocks[pc].stmts[j].span=sc_span_make(file,0,1);
            sc_bstate_copy(&tmp,&in[pc],8);
            CHECK(!sc_transfer_borrow_block(&fn,&blocks[pc],loans,3,maps[pc],&tmp,&diag));
            CHECK(sc_bstate_equals(&tmp,&out[pc],8));
            CHECK(diag.error_count==(pc>=3));
        }
        char log[4096]={};
        CHECK(fflush(sink)==0 && fseek(sink,0,SEEK_SET)==0);
        CHECK(fread(log,1,sizeof log-1,sink)>0 && strstr(log,"error[SC0401]"));
        CHECK(fclose(sink)==0);
        sc_srcmgr_destroy(&sources);
        /* Concrete state uses 0 for absent and 1,2 for distinct roots.
         * Merge only identical states, independent of production joins. */
        bool seen[6][3][3][2]={};
        seen[0][0][0][0]=true;
        ByteView first={1,epoch,100,104},second={2,epoch,104,108},prior={1,epoch-1,100,104};
        CHECK(!byte_overlap(prior,first));
        bool change=true;
        while(change) {
            change=false;
            for(unsigned pc=0;pc<6;pc++)for(unsigned f=0;f<3;f++)
            for(unsigned child=0;child<3;child++)for(unsigned written=0;written<2;written++) {
                if(!seen[pc][f][child][written])continue;
                for(unsigned branch=0;branch<2;branch++) {
                    unsigned next=0,g=f,c=child,w=written;
                    switch(pc){
                    case 0: next=1+branch;break;
                    case 1:case 2:g=pc;next=3;break;
                    case 3:c=f;next=4;break;
                    case 4:w=1;next=branch?5:1;break;
                    case 5:continue;
                    }
                    if(!seen[next][g][c][w])change=seen[next][g][c][w]=true;
                    if(pc==4&&!seen[2][g][c][w])change=seen[2][g][c][w]=true;
                }
            }
        }
        for(unsigned pc=0;pc<6;pc++)for(unsigned f=0;f<3;f++)
        for(unsigned c=0;c<3;c++)for(unsigned w=0;w<2;w++) {
            if(!seen[pc][f][c][w])continue;
            ++points;
            if(!pc)continue;
            ScBorrowState *s=&in[pc];
            unsigned roots[]={1,2,c,f},holders[]={3,4,5,7};
            for(unsigned i=0;i<4;i++)if(roots[i]){
                unsigned root=roots[i],h=holders[i];
                CHECK(sc_bitset_test(&s->loans[h],root-1));
                bool conflict=w&&byte_overlap(first,root==1?first:second);
                CHECK(!conflict||s->invalid[h]);
                if(!conflict&&s->invalid[h]){
                    if(!w&&root==1)back++; else if(!w)both++; else path++;
                    used+=pc==3&&h==7;
                }
                actual+=pc==3&&h==7&&conflict;
                bad+=conflict; extra+=!conflict&&s->invalid[h]; ++bindings;
            }
            if(c) {
                CHECK(sc_bitset_test(&s->loans[6],2)&&sc_bitset_test(&loans[2].ancestors,c-1));
                if(pc==5&&c==1)CHECK(s->invalid[6]);
                ++ancestors;
            }
        }
    }
    CHECK(back==18&&both==6&&path==24&&used==8&&actual==4);
    printf("PASS root precision: %u loop, %u combined, %u alternative, %u extra uses, %u necessary uses\n",back,both,path,used,actual);
    printf("PASS origin collector: %u points, %u bindings, %u ancestors, %u invalid obligations, %u extra invalid facts\n",
           points,bindings,ancestors,bad,extra);
    /* A right shift would overwrite the second input without gather. */
    ScBorrowState st={};
    sc_bstate_alloc(arena,&st,7,70);
    st.types=sc_arena_alloc_array(arena,const ScType *,7);
    sc_bitset_set(&st.loans[1],65);
    sc_bitset_set(&st.loans[2],69);
    st.invalid[2]=true;
    ScLoanRange from={.first=1,.width=2},to={.first=2,.width=2};
    ScLoanFlow shift={.inputs=&from,.outputs=&to,.width=2};
    sc_apply_loan_flow(&st,4,&shift);
    CHECK(!st.invalid[2]&&st.invalid[3]&&sc_bitset_test(&st.loans[2],65)&&sc_bitset_test(&st.loans[3],69));
    to.weak=true;
    from.width=1;
    sc_apply_loan_flow(&st,4,&shift);
    CHECK(st.invalid[3]&&sc_bitset_test(&st.loans[3],65)&&sc_bitset_test(&st.loans[3],69));

    /* A synthetic shared target starts one leaf later than its source.
     * Exercise the actual region store independently of loan transfer. */
    ScRegionLayout pair={.slots=2},single={.slots=1};
    ScType type={.kind=SC_TY_STRUCT};
    ScMirLocal locals[2]={{.type=&type},{.type=&type}};
    ScMirFunc fn={.local_count=2,.locals=locals};
    ScRegionLocal views[2]={{.view={.layout=&pair,.slot=1}},{.view={.layout=&single,.slot=4}}};
    ScRegionOrigin origins[8]={};
    origins[3].view=(ScRegionView){.layout=&pair,.slot=2};
    origins[4].view=(ScRegionView){.layout=&pair,.slot=1};
    ScBitSet state[5],entry[5];
    for(unsigned i=0;i<5;i++){
        state[i]=sc_bitset_new(arena,8);
        entry[i]=sc_bitset_new(arena,8);
    }
    ScRegionCheck ck={.fn=&fn,.locals=views,.origin_count=8,.origins=origins,
                      .call_entry=entry,.targets=sc_bitset_new(arena,8)};
    ScMirStmt stmt={.src.local=0,.dst={.local=1,.has_deref=true}};
    for(unsigned weak=0;weak<2;weak++){
        state[1].words[0]=32;state[2].words[0]=64;state[3].words[0]=128;
        state[4].words[0]=weak?24:8;
        CHECK(sc_region_store(&ck,state,&stmt,nullptr));
        CHECK(state[1].words[0]==32&&state[2].words[0]==(weak?96:32)&&state[3].words[0]==(weak?192:64));
    }
}
