/* Live specialization of the resource rule. The residual here includes
   every other initialized cell of this vector. Separation of unobserved
   service effects remains a premise, not an inference from the census. */
static struct {
    Word35 *word;
    size_t left,right;
    Keys30 meanings;
    bool queried;
} call35;

static View31 cell35(const Word35 *w,size_t index){
    Object31 o=w->storage;
    CHECK(index<w->length && index<SIZE_MAX/o.stride);
    return (View31){{o.owner,o.event,index*o.stride,o.stride},{0,2}};
}
static void guard35(ScPpState *p,Word35 *w,size_t left,size_t right){
    CHECK(!call35.word && left<right-1 && right<w->length);
    CHECK(w->slots[left].atom.value.token.kind!=SC_TOK_EOF &&
          w->slots[right].atom.value.token.kind!=SC_TOK_EOF);
    Object31 o=w->storage;
    View31 x=cell35(w,left),y=cell35(w,right);
    if(fault35==ReadOnly35)x.cell.share=1;
    CHECK(access31(o,x,false)==Good31 && access31(o,y,false)==Good31);
    View31 *rest=calloc(w->length,sizeof *rest);
    CHECK(rest);
    size_t n=0;
    for(size_t k=0;k<w->length;k++)if(k!=left)rest[n++]=cell35(w,k);
    Ref31 interior={o.owner,o.event,x.range.start+8,1};
    enum Error31 e=apply31(&o,(Action31){.op=Store31,.operand=x},rest,n,
                            &interior,fault35==Loan35);
    TRACE35("store %zu %zu %zu %zu %zu %zu %zu %zu %u %u %zu %u\n",
            o.owner,o.event,w->slots[left].atom.occurrence,w->slots[right-1].atom.occurrence,
            w->slots[right].atom.occurrence,w->slots[left].copied_from,x.range.start,y.range.start,
            x.cell.share,y.cell.share,n,(unsigned)(fault35==Loan35));
    if(evidence35)for(size_t j=0;j<n;j++)
        TRACE35("residual %zu %zu %u\n",rest[j].range.start,rest[j].range.bytes,rest[j].cell.share);
    free(rest);
    if(e==Escape31){fputs("pp.c:462 retained left interior\n",stderr);exit(78);}
    if(e==NoWrite31){fputs("pp.c:462 missing write permission\n",stderr);exit(79);}
    CHECK(e==Good31 && o.initialized==w->storage.initialized);
    call35.word=w;
    call35.left=left;
    call35.right=right;
    call35.meanings=keys30(p->intern);
}
static void query35(ScPpState *p,ScPpToken left,ScPpToken right,ScPpToken *out,
                    const char *first,size_t a,const char *second,size_t b){
    Word35 *w=call35.word;
    CHECK(w && !call35.queried && out==w->v->data+call35.left);
    Slot35 x=w->slots[call35.left],y=w->slots[call35.right];
    compare33(p,x.atom,left);
    compare33(p,y.atom,right);
    if(fault35==StaleText35)x.spelling.line--;
    current35(p,x.atom,x.spelling);
    current35(p,y.atom,y.spelling);
    CHECK(first==x.spelling.base+x.spelling.start && a==x.spelling.length);
    CHECK(second==y.spelling.base+y.spelling.start && b==y.spelling.length);
    TRACE35("query %zu %zu %zu %zu %zu %zu %zu\n",call35.left,x.spelling.line,
            x.spelling.start,a,y.spelling.line,y.spelling.start,b);
    call35.queried=true;
}
static void result35(ScPpState *p,bool ok){
    Word35 *w=call35.word;
    CHECK(w && call35.queried);
    backing35(w);
    stable30(p,call35.meanings);
    Slot35 x=w->slots[call35.left],y=w->slots[call35.right];
    current35(p,x.atom,x.spelling);
    current35(p,y.atom,y.spelling);
    compare33(p,y.atom,w->v->data[call35.right]);
    if(!ok)verify35(p,w);
    TRACE35("result %zu %zu %u\n",w->storage.owner,w->storage.event,(unsigned)ok);
    call35.word=nullptr;
    call35.queried=false;
}
