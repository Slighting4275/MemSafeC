#include "driver/frontend.h"
#include "check/borrowck.c"
#include "gd8_wire.h"
#include <stdlib.h>
#include <string.h>

static ScFrontend fe;
static Image8 image={.version=8};
static unsigned mask(ScBitSet b){return b.words?b.words[0]:0;}
static void ranges(Range8 *out,const ScLoanRange *r){
    for(unsigned i=0;r;r=r->next,i++){
        if(i==Fan)exit(3);
        out[i]=(Range8){r->first,r->width,r->weak,r->writes_through};
    }
}
static Cut8 *save(unsigned b,const ScBorrowState *s){
    if(image.count==Limit)exit(3);
    Cut8 *r=image.row+image.count++;
    r->block=b;
    for(unsigned j=0;j<image.locals+image.slots;j++){
        r->origins[j]=mask(s->loans[j]);
        r->invalid[j]=s->invalid[j];
    }
    return r;
}
static void sc_verify_dynamic(const ScMirFunc *f,ScLoan *loans,unsigned n,unsigned **maps,
                              ScBorrowState *in,ScBorrowState *out,ScBorrowState *tmp){
    if(strcmp(sc_intern_str(&fe.intern,f->name),"visit"))return;
    image.locals=f->local_count;
    image.slots=f->loan_slots;
    image.blocks=f->block_count;
    image.sites=n;
    if(n>Sites||image.locals+image.slots>Lanes)exit(3);
    for(unsigned i=0;i<n;i++){
        image.root[i]=loans[i].place.local;
        image.parent[i]=mask(loans[i].parents);
        image.ancestor[i]=mask(loans[i].ancestors);
    }
    for(unsigned b=0;b<f->block_count;b++){
        ScMirBlock block=f->blocks[b];
        Cut8 *r=save(b,in+b);
        r->kind=100+block.term.kind;
        r->src=block.term.target;
        r->dst=block.term.false_target;
        sc_bstate_copy(tmp,in+b,image.locals+image.slots);
        for(unsigned i=0;i<block.stmt_count;i++){
            ScMirStmt *s=block.stmts+i;
            ScMirBlock piece={.stmts=s,.stmt_count=1};
            if(sc_transfer_borrow_block(f,&piece,loans,n,maps[b]+i,tmp,nullptr))exit(1);
            r=save(b,tmp);
            r->kind=s->kind;r->offset=s->span.offset;
            r->src=s->src.local;r->dst=s->dst.local;
            ScMirPlace p=s->dst.field_depth?s->dst:s->src;
            r->depth=p.field_depth;
            if(r->depth)r->first=p.fields[0];
            if(r->depth>1)r->last=p.fields[1];
            if(s->loan_flow){
                r->width=s->loan_flow->width;
                ranges(r->input,s->loan_flow->inputs);
                ranges(r->output,s->loan_flow->outputs);
            }
            if(s->kind==SC_MIR_DROP)ranges(r->drop,s->drop_reads);
        }
        if(!sc_bstate_equals(tmp,out+b,image.locals+image.slots))exit(1);
    }
}
int main(int argc,char **argv){
    ScTargetInfo t;
    if(argc!=3||!sc_target_parse("x86_64-linux-gnu",&t))return 4;
    ScFrontendSource input={.path=argv[1]};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    if(sc_frontend_run(&fe,SC_STAGE_CHECKED)!=SC_STAGE_CHECKED||!image.count)return 2;
    FILE *f=fopen(argv[2],"wb");
    return !f||fwrite(&image,sizeof image,1,f)!=1||fclose(f)?4:0;
}
