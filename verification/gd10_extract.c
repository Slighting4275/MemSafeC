#include "driver/frontend.h"
#include "check/regionck.c"
#include "check/borrowck.c"
#include <stdio.h>
#include "gd10_graph.h"
static ScFrontend fe;
static unsigned ids[4], task,seen;
static bool run(const ScMirFunc *f){return !strcmp(sc_intern_str(&fe.intern,f->name),"run");}
void gd9_regions(const ScRegionCheck *c){
    if(!run(c->fn))return;
    if(c->fn->local_count!=28||c->slot_count!=20)exit(2);
    unsigned n=0;
    for(unsigned i=0;i<28;i++){
        ScRegionView v=c->locals[i].view;
        if(c->fn->locals[i].is_temp||v.layout->type->kind!=SC_TY_STRUCT)continue;
        if(v.layout->slots==2&&n<4&&v.slot<19){
            ids[n++]=c->holders[v.slot];
            ids[n++]=c->holders[v.slot+1];
        }else if(v.layout->slots==1&&n==4&&v.slot<20)task=c->holders[v.slot];
        else exit(2);
    }
    if(n!=4||!task)exit(2);
}
static void dump(const ScBorrowState *s,unsigned h){
    for(unsigned i=0;i<4;i++){
        unsigned k=ids[i];
        if(k>=h)exit(2);
        printf(" %u:%llu:%d",k,(unsigned long long)s->loans[k].words[0],s->invalid[k]);
    }
    puts("");
}
static void sc_verify_dynamic(const ScMirFunc *f,ScLoan *loans,unsigned n,unsigned **maps,
                              ScBorrowState *in,ScBorrowState *end,ScBorrowState *tmp){
    if(!run(f))return;
    if(n!=6||f->local_count!=28||f->loan_slots!=10||task>=38)exit(2);
    puts("GD10 1");
    for(unsigned k=0;k<n;k++) printf("site %u %u %u\n",k,loans[k].place.local,loans[k].is_mut);
    for(unsigned b=0;b<f->block_count;b++){
        const ScMirBlock *block=f->blocks+b;
        sc_bstate_copy(tmp,in+b,38);
        for(size_t i=0;i<block->stmt_count;i++){
            ScMirStmt *s=block->stmts+i;
            if(s->kind==SC_MIR_DROP){
                /* The task pointer, and the four references of the cells that it can lead to. */
                unsigned reads=0,deeper=0;
                for(const ScLoanRange *r=s->drop_reads;r;r=r->next){
                    if(r->width!=1||r->weak)exit(1);
                    if(r->first==task){if(!r->writes_through||r->written_field!=1)exit(1);reads++;continue;}
                    unsigned cell=0;
                    while(cell<4&&ids[cell]!=r->first)cell++;
                    if(cell==4||deeper&(1u<<cell)||r->writes_through)exit(1);
                    deeper|=1u<<cell;
                }
                if(reads!=1||deeper!=15)exit(1);
                for (const ScDropTransfer *row=s->drop_transfers;row;row=row->next) printf("copy %u %u\n",row->from,row->to);
                printf("drop %u:%llu",task,(unsigned long long)tmp->loans[task].words[0]);
                dump(tmp,38);
                seen++;
            }
            ScMirBlock one={.stmts=s,.stmt_count=1};
            if(sc_transfer_borrow_block(f,&one,loans,n,maps[b]+i,tmp,nullptr))exit(1);
            if(s->kind==SC_MIR_DROP){printf("after");dump(tmp,38);}
            if(s->kind==SC_MIR_DEREF_READ&&s->src.local<38)
                printf("read %u:%llu\n",s->src.local,(unsigned long long)tmp->loans[s->src.local].words[0]);
        }
        if(!sc_bstate_equals(tmp,end+b,38))exit(1);
    }
}
int main(void){
    check_graphs();
    ScTargetInfo t;
    if(!sc_target_parse("x86_64-linux-gnu",&t))return 4;
    ScFrontendSource input={.path="verification/gd10_case.sc"};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    if(sc_frontend_run(&fe,SC_STAGE_CHECKED)!=SC_STAGE_CHECKED)return 2;
    sc_frontend_destroy(&fe);
    return seen!=1 || fflush(stdout)!=0;
}
