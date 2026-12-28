/* The same holder first loses an arena loan, then receives an unrelated
 * binding. An ordinary conflict must not reuse arena provenance. */
static void borrow_decisions(ScArena *arena) {
    ScSourceManager sources;
    sc_srcmgr_init(&sources);
    ScFileId file=sc_srcmgr_add_buffer(&sources,"rebind.sc","use\nnext\n",9);
    ScStmt region={};
    ScMirStmt statements[]={
        {.kind=SC_MIR_BORROW,.src.local=0,.dst.local=1,.arena_region=&region},
        {.kind=SC_MIR_ARENA_EXIT,.arena_region=&region},
        {.kind=SC_MIR_DEREF_READ,.src.local=1,.span=sc_span_make(file,0,3)},
        {.kind=SC_MIR_BORROW,.src.local=2,.dst.local=1},
        {.kind=SC_MIR_WRITE_PLACE,.dst.local=2},
        {.kind=SC_MIR_RETURN_VAL,.src.local=1,.span=sc_span_make(file,4,8)}
    };
    ScMirBlock block={.stmts=statements,.stmt_count=6};
    ScType plain={},holder={.kind=SC_TY_PTR,.ptr.inner=&plain};
    ScMirLocal locals[]={{.type=&plain},{.type=&holder},{.type=&plain}};
    ScMirFunc fn={.locals=locals,.local_count=3,.blocks=&block,.block_count=1};
    char logs[2][4096]={};
    for (unsigned i=0;i<2;i++) {
        FILE *out=tmpfile();
        CHECK(out);
        ScDiagEngine diag={.srcmgr=&sources,.out=out};
        sc_check_borrows_func(arena,&diag,&fn);
        CHECK(diag.error_count==2 && fflush(out)==0 && fseek(out,0,SEEK_SET)==0);
        CHECK(fread(logs[i],1,sizeof logs[i]-1,out)<sizeof logs[i]-1 && feof(out));
        CHECK(fclose(out)==0);
        char *first=strstr(logs[i],"error[SC0403]"),*second=strstr(logs[i],"error[SC0401]");
        if (!first || !second) fprintf(stderr,"%s",logs[i]);
        CHECK(first && second && first<second);
        char *location=strstr(first,"rebind.sc:1:1");
        CHECK(location && location<second && strstr(second,"rebind.sc:2:1"));
    }
    CHECK(!strcmp(logs[0],logs[1]));
    sc_srcmgr_destroy(&sources);
    puts("PASS rebound diagnostic provenance: SC0403 then SC0401, stable replay");
}

/* An entry seed and a loop-carried alternative both reach the same
 * derivation. Holder 2 receives 0 or 2, 3 receives 1, 4 receives 2.
 * Static 1 <-> 2 is a cycle even though every dynamic parent is older. */
static void borrow_cycle(ScArena *arena) {
    ScStmt region={};
    ScLoan loans[3]={
        {.place={.local=0},.arena_region=&region},
        {.id=1,.place={.local=2,.has_deref=true},.ancestors=sc_bitset_new(arena,3)},
        {.id=2,.place={.local=3,.has_deref=true},.ancestors=sc_bitset_new(arena,3)}
    };
    ScMirStmt entry={.kind=SC_MIR_BORROW,.src=loans[0].place,.dst.local=2};
    ScMirStmt body[]={
        {.kind=SC_MIR_BORROW,.src=loans[1].place,.dst.local=3},
        {.kind=SC_MIR_BORROW,.src=loans[2].place,.dst.local=4},
        {.kind=SC_MIR_COPY_BORROW,.src.local=4,.dst.local=2}
    };
    ScMirStmt leave={.kind=SC_MIR_ARENA_EXIT,.arena_region=&region};
    uint32_t incoming[]={0,1},back=1,ids[]={0,1,2,0},*maps[]={ids,ids+1,ids};
    ScMirBlock blocks[]={
        {.stmt_count=1,.stmts=&entry},
        {.id=1,.stmt_count=3,.stmts=body,.preds=incoming,.pred_count=2},
        {.id=2,.stmt_count=1,.stmts=&leave,.preds=&back,.pred_count=1}
    };
    ScMirFunc fn={.local_count=5,.blocks=blocks,.block_count=3};
    ScBorrowState in[3]={},out[3]={},tmp={};
    sc_bstate_alloc(arena,&tmp,5,3);
    tmp.types=sc_arena_alloc_array(arena,const ScType *,5);
    for (unsigned b=0;b<3;b++) {
        sc_bstate_alloc(arena,&in[b],5,3);
        sc_bstate_alloc(arena,&out[b],5,3);
    }
    sc_solve_borrow_states(&fn,loans,3,maps,in,out,&tmp);
    CHECK(in[1].loans[2].words[0]==5 && out[1].loans[3].words[0]==2 && out[1].loans[4].words[0]==4);
    CHECK(loans[1].ancestors.words[0]==7 && loans[2].ancestors.words[0]==7);
    for (unsigned h=2;h<=4;h++)
        CHECK(!in[2].invalid[h] && out[2].invalid[h] && out[2].invalid_is_arena[h]);
    for (unsigned b=0;b<3;b++) {
        sc_bstate_copy(&tmp,&in[b],5);
        CHECK(!sc_transfer_borrow_block(&fn,&blocks[b],loans,3,maps[b],&tmp,nullptr));
        CHECK(sc_bstate_equals(&tmp,&out[b],5));
    }
    puts("PASS cyclic production ancestry: joined parents, closure, arena exit and stable sweep");
}

/* Two arguments alias. Explicit activation invalidates the second
 * before observation. Implicit mutation affects only the continuation.
 * Return overwrites argument 0 after collecting both origin rows. */
static void borrow_call_order(ScArena *arena) {
    ScSourceManager sources;
    sc_srcmgr_init(&sources);
    ScFileId file=sc_srcmgr_add_buffer(&sources,"order.sc","call\n",5);
    ScType elem={},ptr={.kind=SC_TY_PTR,.ptr.inner=&elem},*params[]={&ptr,&ptr};
    ScType callee={.kind=SC_TY_FUNC,.func={.params=params,.param_count=2}};
    uint32_t args[]={1,2},map[]={65};
    bool mask[]={true,true};
    ScMirStmt call={.kind=SC_MIR_CALL,.span=sc_span_make(file,0,4),.dst.local=1,
        .call_arg_count=2,.call_args=args,.ref_args=args,.return_sources=mask,.callee_type=&callee};
    ScMirBlock bb={.stmts=&call,.stmt_count=1};
    ScMirFunc fn={.local_count=3,.blocks=&bb,.block_count=1};
    for (unsigned explicit=0;explicit<2;explicit++) {
        ScLoan loans[66]={};
        loans[0]=(ScLoan){.place.local=0,.is_two_phase=explicit,.is_mut=true,.origin_span=call.span};
        loans[64]=(ScLoan){.id=64,.place.local=explicit?0:1,.origin_span=call.span};
        loans[65]=(ScLoan){.id=65,.ancestors=sc_bitset_new(arena,66),.place.local=SC_LOCAL_NONE};
        ScBorrowState seed={},silent={},observed={};
        sc_bstate_alloc(arena,&seed,3,66);
        sc_bstate_alloc(arena,&silent,3,66);
        sc_bstate_alloc(arena,&observed,3,66);
        silent.types=observed.types=sc_arena_alloc_array(arena,const ScType *,3);
        sc_bitset_set(&seed.loans[1],0);
        sc_bitset_set(&seed.loans[2],64);
        sc_bstate_copy(&silent,&seed,3);
        sc_bstate_copy(&observed,&seed,3);
        CHECK(sc_transfer_borrow_block(&fn,&bb,loans,66,map,&silent,nullptr));
        CHECK(loans[65].ancestors.words[0]==1 && loans[65].ancestors.words[1]==1);
        CHECK(silent.loans[1].words[0]==0 && silent.loans[1].words[1]==2);
        CHECK(silent.invalid[2] && !silent.invalid[1]);
        FILE *sink=tmpfile();
        CHECK(sink);
        ScDiagEngine diag={.srcmgr=&sources,.out=sink};
        CHECK(!sc_transfer_borrow_block(&fn,&bb,loans,66,map,&observed,&diag));
        CHECK(sc_bstate_equals(&silent,&observed,3) && diag.error_count==explicit);
        CHECK(fclose(sink)==0);
    }
    sc_srcmgr_destroy(&sources);
    puts("PASS ordered activation, implicit continuation, overlapping return and stable diagnostic replay");
}
