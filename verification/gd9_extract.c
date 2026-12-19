#include "driver/frontend.h"
#include "check/regionck.c"
#include "check/borrowck.c"
#include <stdio.h>

static ScFrontend fe;
static FILE *out;
static bool subject(const ScMirFunc *f) {
    return !strcmp(sc_intern_str(&fe.intern,f->name),"run");
}

static void layout(const ScRegionLayout *l,unsigned base) {
    if(l->coarse || l->array_view) exit(2);
    fprintf(out,"T %u %u %u %u\n",l->type->kind,base,l->slots,l->field_count);
    for(unsigned i=0;i<l->field_count;i++) {
        if(l->fields[i].slot>UINT32_MAX-base) exit(3);
        layout(l->fields[i].layout,base+l->fields[i].slot);
    }
}

void gd9_regions(const ScRegionCheck *c) {
    const ScMirFunc *f=c->fn;
    if(!subject(f)) return;
    fprintf(out,"GD9 %u %u %u\n",f->local_count,c->slot_count,f->loan_slots);
    for(unsigned i=0;i<f->local_count;i++) {
        ScRegionView v=c->locals[i].view;
        fprintf(out,"L %u %u %u %u\n",i,f->locals[i].span.offset,f->locals[i].is_temp,v.slot);
        layout(v.layout,v.slot);
    }
    for(unsigned i=1;i<c->slot_count;i++) fprintf(out,"H %u %u\n",i,c->holders[i]);
}

static void sc_verify_dynamic(const ScMirFunc *f,ScLoan *loans,unsigned n,unsigned **maps,
                              ScBorrowState *in,ScBorrowState *end,ScBorrowState *tmp) {
    if(!subject(f)) return;
    if(n>64||f->loan_slots>UINT32_MAX-f->local_count) exit(3);
    unsigned h=f->local_count+f->loan_slots;
    for(unsigned k=0;k<n;k++) fprintf(out,"B %u %u %u\n",k,loans[k].place.local,loans[k].is_mut);
    for(unsigned b=0;b<f->block_count;b++) {
        const ScMirBlock *block=f->blocks+b;
        sc_bstate_copy(tmp,in+b,h);
        for(size_t i=0;i<block->stmt_count;i++) {
            ScMirStmt *s=block->stmts+i;
            if(s->kind==SC_MIR_DROP) {
                fprintf(out,"D %u %u %u\n",b,s->dst.local,s->span.offset);
                for(const ScLoanRange *r=s->drop_reads;r;r=r->next) {
                    if(r->first>=h) exit(1);
                    fprintf(out,"U %u %u %u %u %u %llu %u\n",r->first,r->width,r->weak,
                        r->writes_through,r->written_field,(unsigned long long)tmp->loans[r->first].words[0],
                        tmp->invalid[r->first]);
                }
            }
            ScMirBlock one={.stmts=s,.stmt_count=1};
            if(sc_transfer_borrow_block(f,&one,loans,n,maps[b]+i,tmp,nullptr)) exit(1);
        }
        if(!sc_bstate_equals(tmp,end+b,h)) exit(1);
    }
}
int main(int argc,char **argv) {
    ScTargetInfo t;
    if(argc!=3||!sc_target_parse("x86_64-linux-gnu",&t)||!(out=fopen(argv[2],"wb")))return 4;
    ScFrontendSource input={.path=argv[1]};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    if(sc_frontend_run(&fe,SC_STAGE_CHECKED)!=SC_STAGE_CHECKED)return 2;
    sc_frontend_destroy(&fe);
    return ferror(out)||fclose(out)?4:0;
}
