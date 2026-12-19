#include "driver/frontend.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) {fprintf(stderr,"GD18 event rejected at %d\n",__LINE__); exit(1);} } while(0)

static void ranges(const ScLoanRange *r,uint32_t height) {
    for (; r; r=r->next) CHECK(r->first<height && r->width && r->width<=height-r->first);
}

int main(int argc,char **argv) {
    ScTargetInfo target;
    CHECK(argc==3 && sc_target_parse(argv[1],&target));
    ScFrontendSource input={.path=argv[2]};
    ScFrontend frontend;
    sc_frontend_init(&frontend,&(ScFrontendOptions){
        .sources=&input,.source_count=1,.target=&target,.diagnostics=stderr,
    });
    CHECK(sc_frontend_run(&frontend,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    /* The region scratch arena has already been destroyed. Traverse the
     * actual published records, including indirect list and array views. */
    unsigned transfers=0,reads=0,returns=0;
    for(size_t f=0;f<frontend.mir.func_count;f++){
        const ScMirFunc *fn=&frontend.mir.funcs[f];
        uint32_t height=fn->local_count+fn->loan_slots;
        ranges(fn->incoming,height);
        for(uint32_t b=0;b<fn->block_count;b++){
            const ScMirBlock *block=&fn->blocks[b];
            for(size_t i=0;i<block->stmt_count;i++){
                const ScMirStmt *s=&block->stmts[i];
                if(s->kind==SC_MIR_CALL){
                    if(s->return_sources && s->call_arg_count==1){
                        CHECK(s->return_sources[0]);
                        returns++;
                    }
                    if(!s->loan_call)continue;
                    for(size_t k=0;k<s->call_arg_count;k++)ranges(s->loan_call->reads[k],height);
                    for(const ScLoanEffect *e=s->loan_call->effects;e;e=e->next){
                        ranges(e->sources,height);
                        ranges(e->destinations,height);
                    }
                }else if(s->kind==SC_MIR_DROP){
                    ranges(s->drop_reads,height);
                    if(s->drop_phase!=SC_MIR_DROP_CAPTURED)continue;
                    for(const ScLoanRange *r=s->drop_reads;r;r=r->next)reads++;
                    for(const ScDropTransfer *r=s->drop_transfers;r;r=r->next){
                        printf("copy %u -> %u of %u\n",r->from,r->to,height);
                        CHECK(r->from<height && r->to<height && r->from==r->to+1);
                        if(strstr(argv[2],"gd19")){
                            bool outer=strstr(argv[2],"outer")!=nullptr;
                            CHECK(height==(outer?55u:50u)&&r->from==(outer?37u:34u));
                        }else CHECK(height==45&&r->from==31);
                        transfers++;
                    }
                }
            }
        }
    }
    printf("%s %s %s captured copies %u reads %u returned aliases %u\n",strstr(argv[2],"gd19")?"GD19":"GD18",argv[1],argv[2],transfers,reads,returns);
    sc_frontend_destroy(&frontend);
    CHECK(transfers==1 && reads==2 && returns==1);
}
