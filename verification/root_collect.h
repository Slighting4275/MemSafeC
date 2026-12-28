/* Physical oracle: successive halves of a 256-byte allocation. A variant
 * selector instead chooses the same first half for either arm. */
static void collect_roots(ScArena *arena) {
    unsigned exact=0,extra=0;
    ScStmt region={};
    for(unsigned d=1;d<=8;d++) for(unsigned split=0;split<=d;split++)
    for(unsigned kind=0;kind<4;kind++){
        ScLoan loans[3]={{.arena_region=&region},{.place={.local=2,.has_deref=true,.field_depth=d}},
                         {.place={.local=5,.has_deref=true}}};
        ScBorrowState s={};
        sc_bstate_alloc(arena,&s,6,3);
        s.types=sc_arena_alloc_array(arena,const ScType *,6);
        sc_bitset_set(&s.loans[3],0);
        for(unsigned i=1;i<=2;i++){
            loans[i].parents=sc_bitset_new(arena,3);
            loans[i].ancestors=sc_bitset_new(arena,3);
            CHECK(sc_extend_ancestry(loans,i,&s.loans[i==1?3:5]));
            sc_bitset_set(&s.loans[i==1?5:4],i);
        }
        CHECK(sc_ancestor_in_region(loans,loans+2,&region));
        ScMirPlace access={.local=3,.has_deref=true,.field_depth=d};
        ByteView x={7,2,0,256},y=x;
        for(unsigned j=0;j<d;j++){
            unsigned half=128u>>j;
            CHECK(project_view(x,0,half,1,&x));
            if(kind==3 && j>=split){access.field_depth=j;break;}
            CHECK(project_view(y,j==split&&kind!=1?half:0,half,1,&y));
            if(j==split){
                access.fields[j]=1;
                if(kind==1)access.overlap_at=j+1;
                if(kind==2){
                    access.field_depth=loans[1].place.field_depth=j;
                    access.has_index=loans[1].place.has_index=true;
                }
            }
        }
        bool physical=byte_overlap(x,y);
        bool hit=sc_ancestor_conflict(loans,loans+2,&s,6,access);
        CHECK(hit||!physical);
        CHECK(hit==physical||(kind==2&&split<d));
        exact+=hit==physical;extra+=hit!=physical;
        sc_invalidate_conflicting(&s,6,loans,3,access,false,3,(ScSpan){},"read");
        CHECK(!s.invalid[4]);
        sc_invalidate_conflicting(&s,6,loans,3,access,true,3,(ScSpan){},"write");
        CHECK(s.invalid[4]==hit);
    }
    CHECK(exact==140&&extra==36);
    ScType integer={.kind=SC_TY_PRIM,.prim=SC_PRIM_I32};
    ScType ptr={.kind=SC_TY_PTR,.ptr.inner=&integer};
    ScStructField fields[]={{.type=&ptr},{.type=&ptr}};
    ScStructInfo info={.fields=fields,.field_count=2,.has_reference_fields=true};
    ScType pair={.kind=SC_TY_STRUCT,.record=&info},pp={.kind=SC_TY_PTR,.ptr.inner=&pair};
    ScMirLocal locals[]={{.type=&pair,.is_param=true},{.type=&pp,.is_param=true}};
    ScMirPlace p={.local=1,.has_deref=true};
    ScMirStmt ops[]={{.kind=SC_MIR_REF,.ref_kind=SC_REF_STORE,.dst=p,.src.local=0},
                     {.kind=SC_MIR_REF,.ref_kind=SC_REF_LOAD,.src=p,.dst.local=0}};
    ScMirBlock block={.stmts=ops,.stmt_count=2};
    ScMirFunc fn={.ret_type=&integer,.locals=locals,.local_count=2,.blocks=&block,.block_count=1};
    ScRegionCheck ck={.scratch=arena,.fn=&fn};
    sc_region_collect(&ck);
    sc_region_allocate_solver(&ck);
    sc_region_bind_holders(&ck,arena,&fn);
    unsigned leaves=0;
    for(ScLoanRange *r=fn.incoming;r;r=r->next)leaves+=r->width;
    CHECK(leaves==4 && ck.unknown_memory.weak);
    ScBitSet *state=ck.state;
    for(unsigned i=0;i<2;i++)sc_region_seed_arguments(&ck,state,i);
    ScRegionParameter arg=ck.locals[1].parameters[0];
    unsigned addr=ck.locals[1].view.slot,base=ck.locals[0].view.slot;
    CHECK(sc_region_storage(&ck,sc_place_local(SC_LOCAL_NONE))==SC_REGION_STATIC);
    CHECK(sc_region_storage(&ck,sc_place_local(2))==SC_REGION_UNKNOWN);
    sc_region_address(&ck,state,&(ScMirStmt){.src=p,.dst.local=1});
    CHECK(sc_bitset_test(state+addr,arg.origin));
    sc_bitset_set(state+addr,SC_REGION_UNKNOWN);
    unsigned n=2+fn.loan_slots;
    ScBorrowState s={};
    sc_bstate_alloc(arena,&s,n+3,2);
    s.types=sc_arena_alloc_array(arena,const ScType *,n+3);
    for(unsigned i=0;i<2;i++){
        CHECK(sc_bitset_test(state+arg.pointee.slot+i,arg.first_input+i));
        sc_bitset_set(&s.loans[ck.holders[base+i]],i);
    }
    for(unsigned i=0;i<2;i++){
        sc_region_export_flow(&ck,state,ops+i);
        CHECK(ops[i].loan_flow);
        sc_apply_loan_flow(&s,n,ops[i].loan_flow);
        if(!i)CHECK(sc_region_store(&ck,state,ops,nullptr));
        else sc_region_load(&ck,state,ops+1);
    }
    for(unsigned i=0;i<2;i++){
        CHECK(sc_bitset_test(state+base+i,SC_REGION_UNKNOWN));
        for(unsigned j=0;j<2;j++){
            CHECK(sc_bitset_test(state+base+i,ck.locals[0].parameters[j].origin));
            CHECK(sc_bitset_test(&s.loans[ck.holders[base+i]],j));
        }
    }
    free(ck.origins);
    printf("PASS root collector: %u exact, %u conservative, %u incoming leaves\n",exact,extra,leaves);
}
