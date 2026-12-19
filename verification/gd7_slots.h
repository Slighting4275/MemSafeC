#include <stdio.h>
#define expect(x) do{if(!(x)){fprintf(stderr,"slot check %d\n",__LINE__);exit(1);}}while(0)
/* Structural count from type children. Arrays share a lane per
 * reference-bearing element path. No coarse layouts in this test. */
static unsigned inspect(const ScType *t,const ScRegionLayout *l){
    expect(t&&l&&t==l->type&&!l->coarse&&!l->array_view);
    unsigned width=0;
    if(t->kind==SC_TY_PTR)width=!t->ptr.is_owned;
    else if(t->kind==SC_TY_SLICE)width=!t->slice.is_owned;
    else if(t->kind==SC_TY_STRUCT||t->kind==SC_TY_ARRAY){
        bool array=t->kind==SC_TY_ARRAY;
        unsigned n=array?1:t->record->field_count;
        expect(l->field_count==n);
        for(unsigned i=0;i<n;i++){
            const ScType *child=array?t->array.elem:t->record->fields[i].type;
            expect(l->fields[i].slot==width);
            width+=inspect(child,l->fields[i].layout);
        }
    }
    expect(width==l->slots);
    return width;
}
static void mapping(const ScRegionCheck *c){
    const ScMirFunc *f=c->fn;
    unsigned cursor=1,next=f->local_count;
    for(unsigned i=0;i<f->local_count;i++){
        const ScType *t=f->locals[i].type;
        ScRegionView v=c->locals[i].view;
        expect(v.slot==cursor);
        unsigned width=inspect(t,v.layout);
        for(unsigned k=0;k<width;k++){
            bool direct=t->kind==SC_TY_PTR||t->kind==SC_TY_SLICE;
            unsigned id=direct?i:next++;
            expect(c->holders[cursor+k]==id);
            printf("local %u leaf %u slot %u holder %u\n",i,k,cursor+k,id);
        }
        cursor+=width;
    }
    expect(cursor<=c->slot_count);
    for(;cursor<c->slot_count;cursor++)expect(c->holders[cursor]==next++);
    expect(next==f->loan_slots+f->local_count);
    /* Exact closed expression map, in evaluation order. A zero input
       denotes the cleared aggregate construction temporary. */
    const unsigned map[][4]={
        {289,2,0,36},{290,1,9,36},{294,1,11,37},{272,2,36,34},
        {340,1,35,13},{330,1,13,34},{358,1,15,35},
        {464,1,35,19},{679,1,34,28},{701,1,35,31}
    };
    unsigned used=0;
    for(unsigned b=0;b<f->block_count;b++)for(unsigned j=0;j<f->blocks[b].stmt_count;j++){
        ScMirStmt *s=f->blocks[b].stmts+j;
        const ScLoanFlow *flow=s->loan_flow;
        if(!flow)continue;
        expect(used<10);
        const unsigned *row=map[used++];
        expect(row[0]==s->span.offset&&row[1]==flow->width);
        expect(!!row[2]==!!flow->inputs&&flow->outputs);
        printf("flow %u width %u",s->span.offset,flow->width);
        const ScLoanRange *ranges[]={flow->inputs,flow->outputs};
        for(unsigned k=0;k<2;k++){
            printf(k?" dst":" src");
            for(const ScLoanRange *r=ranges[k];r;r=r->next){
                expect(r->first<next&&r->width<=next-r->first);
                expect(!r->next&&!r->weak&&r->width==row[1]&&r->first==row[2+k]);
                printf(" %u/%u/%u",r->first,r->width,r->weak);
            }
        }
        puts("");
    }
    expect(used==(f->local_count==34?10u:0u));
}
