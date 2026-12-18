/* Independent ground derivation. Single scalar root, two mutable issue
 * sites. The final parent write is after the last use of the child. */
static unsigned named(const ScMirFunc *f,const char *name){
    for(unsigned i=0;i<f->local_count;i++)
        if(!f->locals[i].is_temp&&!strcmp(sc_intern_str(&fe.intern,f->locals[i].name),name))return i;
    failure(1,__LINE__);return 0;
}
static void loan_subject(void){
    const char *path="verification/gd2_loan.sc";
    load(path);
    admit(!strcmp(source,"int main(void) {\n    int x=4;\n    int *p=&x;\n    int *c=&*p;\n    int y=*c;\n    *p=y;\n    return *p;\n}\n"));
    frontend(path);
    check(fe.mir.func_count==1);
    const ScMirFunc *f=fe.mir.funcs;
    room(f->block_count<LIMIT);
    unsigned x=named(f,"x"),p=named(f,"p"),c=named(f,"c"),n=f->local_count+f->loan_slots;
    ScArena arena;sc_arena_init(&arena,4096);
    ScLoan loans[2]={};
    unsigned *maps[LIMIT]={},issued=0;
    ScBorrowState in[LIMIT]={},out[LIMIT]={},tmp={};
    sc_bstate_alloc(&arena,&tmp,n+f->loan_scratch+1,2);
    for(unsigned b=0;b<f->block_count;b++){
        sc_bstate_alloc(&arena,in+b,n,2);sc_bstate_alloc(&arena,out+b,n,2);
        const ScMirBlock *bb=f->blocks+b;
        check(!b||!bb->stmt_count);
        if(!bb->stmt_count)continue;
        maps[b]=sc_arena_alloc_array(&arena,unsigned,bb->stmt_count);
        for(unsigned i=0;i<bb->stmt_count;i++){
            const ScMirStmt *s=bb->stmts+i;
            check(!s->return_sources);
            maps[b][i]=UINT32_MAX;
            if(s->kind!=SC_MIR_BORROW)continue;
            check(issued<2&&s->is_mut&&!s->is_two_phase&&!s->arena_region);
            check(s->src.local==(issued?p:x)&&s->src.has_deref==(issued==1)&&!s->src.field_depth&&!s->src.has_index);
            loans[issued]=(ScLoan){.id=issued,.place=s->src,.is_mut=true,.origin_span=s->span};
            if(issued){
                loans[1].parents=sc_bitset_new(&arena,2);
                loans[1].ancestors=sc_bitset_new(&arena,2);
            }
            maps[b][i]=issued++;
        }
    }
    check(issued==2);
    sc_solve_borrow_states(f,loans,2,maps,in,out,&tmp);
    check(sc_bitset_test(&loans[1].parents,0)&&sc_bitset_test(&loans[1].ancestors,0));
    check(!sc_bitset_test(&loans[1].parents,1)&&!sc_bitset_test(&loans[1].ancestors,1));
    sc_bstate_copy(&tmp,in,n);
    unsigned phase=0;
    for(unsigned i=0;i<f->blocks[0].stmt_count;i++){
        ScMirStmt *s=f->blocks[0].stmts+i;
        if(s->kind==SC_MIR_DEREF_READ||s->kind==SC_MIR_DEREF_WRITE){
            unsigned id=phase?p:c;
            check(phase<3&&(phase==1?s->kind==SC_MIR_DEREF_WRITE&&s->dst.local==p:
                        s->kind==SC_MIR_DEREF_READ&&s->src.local==id));
            check(!tmp.invalid[id]&&sc_bitset_test(tmp.loans+id,!phase)&&!sc_bitset_test(tmp.loans+id,!!phase));
            phase++;
        }
        ScMirBlock one={.stmts=s,.stmt_count=1};
        check(!sc_transfer_borrow_block(f,&one,loans,2,maps[0]+i,&tmp,nullptr));
        record("loan %u %u %u %u %u %u %u\n",i,s->kind,phase,sc_bitset_test(tmp.loans+p,0),
               sc_bitset_test(tmp.loans+c,1),tmp.invalid[p],tmp.invalid[c]);
        if(phase>=2)check(tmp.invalid[c]&&!tmp.invalid[p]);
    }
    check(phase==3&&sc_bstate_equals(&tmp,out,n));
    sc_arena_destroy(&arena);sc_frontend_destroy(&fe);
    if(compare_execution)backend(path,4,"");
}
