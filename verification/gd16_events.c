#include "driver/frontend.h"
#include "check/borrowck.c"
#include <stdio.h>
#include <stdlib.h>

#define check(e) do { if (!(e)) {fprintf(stderr,"GD16 occurrence check failed at %d\n",__LINE__); exit(1);} } while(0)
static unsigned observed;
static void sc_verify_dynamic(const ScMirFunc *fn, ScLoan *loans, uint32_t n, uint32_t **maps,
                              ScBorrowState *in, ScBorrowState *out, ScBorrowState *tmp) {
    (void)loans;(void)maps;(void)tmp;
    const ScLoanFlow *move=nullptr;
    unsigned base=fn->local_count+fn->loan_slots;
    for(uint32_t b=0;b<fn->block_count;b++){
        const ScMirBlock *bb=&fn->blocks[b];
        for(size_t j=0;j<bb->stmt_count;j++){
            const ScMirStmt *s=&bb->stmts[j];
            if(s->kind==SC_MIR_BORROW&&s->arena_region){
                check(!move);
                move=s->loan_flow;
                fprintf(stderr,"arena allocation flow %s\n",move?"present":"absent");
            }
        }
    }
    if(!move)return;
    check(move->inputs&&move->outputs&&!move->inputs->next&&!move->outputs->next);
    const ScLoanRange *a=move->inputs,*z=move->outputs;
    check(move->width==2&&a->width==2&&z->width==2&&z->weak&&base>=2);
    check(a->first<=base-2&&z->first<=base-2&&a->first+2<=z->first);
    bool loaded=false;
    for(uint32_t b=0;b<fn->block_count;b++){
        const ScMirBlock *bb=&fn->blocks[b];
        for(size_t j=0;j<bb->stmt_count;j++){
            const ScMirStmt *s=&bb->stmts[j];
            if(s->kind!=SC_MIR_REF||s->ref_kind!=SC_REF_LOAD||!s->loan_flow)continue;
            const ScLoanFlow *f=s->loan_flow;
            for(const ScLoanRange *r=f->inputs;r;r=r->next){
                if(r->first!=z->first)continue;
                check(f->outputs&&f->outputs->first<base);
                for(unsigned k=0;k<n;k++)if(sc_bitset_test(&in[b].loans[r->first],k)){
                    check(sc_bitset_test(&out[b].loans[f->outputs->first],k));
                    loaded=true;
                }
            }
        }
    }
    check(loaded);
    ScArena arena;
    sc_arena_init(&arena,4096);
    ScBorrowState state;
    sc_bstate_alloc(&arena,&state,base+3,130);
    state.types=sc_arena_alloc_array(&arena,const ScType *,base+3);
    sc_bitset_set(&state.loans[a->first],64);
    sc_bitset_set(&state.loans[a->first+1],129);
    sc_bitset_set(&state.loans[z->first],0);
    state.invalid[a->first+1]=true;
    sc_apply_loan_flow(&state,base,move);
    check(sc_bitset_test(&state.loans[z->first],0)&&sc_bitset_test(&state.loans[z->first],64));
    check(sc_bitset_count(&state.loans[z->first])==2&&sc_bitset_count(&state.loans[z->first+1])==1);
    check(sc_bitset_test(&state.loans[z->first+1],129)&&state.invalid[z->first+1]);
    for(unsigned i=0;i<2;i++)check(!sc_bitset_count(&state.loans[a->first+i])&&!state.invalid[a->first+i]);
    sc_arena_destroy(&arena);
    observed++;
}
int main(int argc,char **argv){
    ScTargetInfo target;
    check(argc==2&&sc_target_parse(argv[1],&target));
    ScFrontendSource input={.path="verification/gd16.sc"};
    ScFrontend fe;
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&target,.diagnostics=stderr});
    check(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    check(observed==1);
    printf("GD16 %s older load preserved across allocation\n",argv[1]);
    sc_frontend_destroy(&fe);
}
