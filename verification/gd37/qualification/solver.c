#include "driver/frontend.h"
#define SC_VERIFY_DYNAMIC
#include "check/borrowck.c"

static void row(const ScBitSet *s) {
    printf(" %u",s->num_bits);
    for (uint32_t i=0;i<s->num_words;i++) printf(" %llx",(unsigned long long)s->words[i]);
}
static void state(const ScBorrowState *s,unsigned h) {
    for (unsigned i=0;i<h;i++) {
        row(s->loans+i);
        if (s->invalid[i]) {
            ScSpan t=s->invalid_span[i];
            printf(" !%u %u %u %u %u %s",s->invalid_is_arena[i],t.file_id,t.offset,t.len,t.macro_origin,
                   s->invalid_msg[i]?s->invalid_msg[i]:"-");
        }
        putchar('\n');
    }
}
static void sc_verify_dynamic(const ScMirFunc *f,ScLoan *loans,unsigned n,unsigned **maps,
                              ScBorrowState *in,ScBorrowState *end,ScBorrowState *tmp) {
    unsigned h=f->local_count+f->loan_slots;
    printf("function %u %u %u\n",h,f->block_count,n);
    for(unsigned k=0;k<n;k++) {
        const ScLoan *l=loans+k;
        printf("loan %u %u %u %u %u %u",l->id,l->place.local,l->is_mut,l->is_two_phase,
            l->arena_region!=nullptr,l->origin_span.offset);
        row(&l->parents); row(&l->ancestors); putchar('\n');
    }
    for(unsigned b=0;b<f->block_count;b++) {
        const ScMirBlock *block=f->blocks+b;
        printf("entry %u\n",b);
        state(in+b,h);
        sc_bstate_copy(tmp,in+b,h);
        for(size_t i=0;i<block->stmt_count;i++) {
            ScMirStmt *s=block->stmts+i;
            ScMirBlock one={.stmts=s,.stmt_count=1};
            if(sc_transfer_borrow_block(f,&one,loans,n,maps[b]+i,tmp,nullptr)) exit(1);
            printf("statement %d %u\n",s->kind,s->span.offset);
            state(tmp,h);
        }
        if(!sc_bstate_equals(tmp,end+b,h)) exit(1);
        printf("exit %u\n",b);
        state(end+b,h);
    }
}
int main(int argc,char **argv) {
    ScTargetInfo t;
    if(argc<2 || !sc_target_parse("x86_64-linux-gnu",&t)) return 4;
    for(int i=1;i<argc;i++) {
        ScFrontendSource source={.path=argv[i]};
        ScFrontend fe;
        sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&source,.source_count=1,.target=&t,.diagnostics=stderr});
        printf("subject %s\n",argv[i]);
        ScFrontendStage stop=sc_frontend_run(&fe,SC_STAGE_CHECKED);
        printf("stage %d\n",stop);
        sc_frontend_destroy(&fe);
    }
    return fflush(stdout)!=0;
}
