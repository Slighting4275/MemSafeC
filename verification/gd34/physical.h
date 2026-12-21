/* Live instrumentation only. Register successful allocations, including
   optional and source vectors not present in the word projection. */
#include "retain.h"
typedef struct Back34 {
    struct Back34 *next;
    const ScPpTokens *v;
    const void *base;
    Object31 o;
} Back34;
static Back34 *live34;
static size_t serial34,steps34[8];
static Back34 *back34(const ScPpTokens *v){
    for(Back34 *b=live34;b;b=b->next)if(b->v==v)return b;
    return nullptr;
}
static void grown34(const ScPpTokens *v){
    Back34 *b=back34(v);
    if(!b){
        CHECK(v->cap==16&&!v->len);
        b=malloc(sizeof *b);CHECK(b);
        *b=(Back34){live34,v,v->data,{++serial34,1,88*v->cap,0,88,8,Token31}};
        live34=b;
    }else{
        CHECK(v->cap==2*v->len&&b->o.extent==88*v->len);
        b->o.extent=v->cap*88;
        b->o.event++;
        b->base=v->data;
    }
}
typedef struct Scope34 {
    struct Scope34 *up;
    ScMacroArg *args;
    size_t n,first,owner;
    const ScPpTokens *raw,*body;
    ScPpToken name;
} Scope34;
static Scope34 *scope34;
static void open34(Scope34 *s,ScMacroArg *a,size_t n,const ScPpTokens *r,
                   const ScPpTokens *b,ScPpToken name){
    CHECK(sizeof *a==48&&n<=SIZE_MAX/48);
    *s=(Scope34){scope34,a,n,0,++serial34,r,b,name};scope34=s;
}
/* The service objects are numbered afresh in each snapshot. Logical
   owners for arena subobjects do not confer another free capability. */
typedef struct Service34 {
    const void *p;
    size_t id;
    struct Service34 *next;
} Service34;
static Service34 *services34;
static size_t service34(Graph34 *g,size_t from,const void *p,size_t off,size_t n){
    CHECK(p&&off<=SIZE_MAX-n);
    Service34 *s=services34;
    while(s&&s->p!=p)s=s->next;
    if(!s){
        for(Back34 *b=live34;b;b=b->next)CHECK(b->base!=p);
        for(Scope34 *m=scope34;m;m=m->up)CHECK(m->args!=p);
        s=malloc(sizeof *s);CHECK(s);
        *s=(Service34){p,++serial34,services34};services34=s;
    }
    edge34(g,from,(Ref31){s->id,1,off,n});
    return s->id;
}
static void symbol34(Graph34 *g,size_t from,const ScInterner *in,ScSymId k){
    if(!k)return;
    CHECK(k<=in->count&&k<in->entry_cap);
    const ScInternEntry *e=in->entries+k;
    size_t owner=service34(g,from,in->entries,k*sizeof *e,sizeof *e);
    service34(g,owner,e->str,0,e->len+1);
}
static void payload34(Graph34 *g,size_t from,ScPpState *p,ScPpToken t){
    check_hide33(p->arena,t.hide);
    size_t prev=from;
    for(const ScPpHide *h=t.hide;h;h=h->next){
        prev=service34(g,prev,h,0,sizeof *h);
        symbol34(g,prev,p->intern,h->name);
    }
    symbol34(g,from,p->intern,t.token.sym);
    symbol34(g,from,p->intern,t.generated_spelling);
    if(!t.generated_spelling&&t.spelling.file_id){
        const ScSourceFile *f=sc_srcmgr_get(p->srcmgr,t.spelling.file_id);
        size_t off=((size_t)t.token.spelling_offset_hi<<32)|t.spelling.offset;
        size_t n=((size_t)t.token.spelling_len_hi<<32)|t.spelling.len;
        CHECK(f&&off<=f->len&&n<=f->len-off);
        service34(g,from,f->content,off,n);
    }
}
static void root34(Graph34 *g,const ScPpTokens *v,size_t from,size_t start,size_t n){
    CHECK(start<=v->len&&n<=v->len-start&&v->len<=v->cap);
    if(!v->cap){CHECK(!v->data);return;}
    Back34 *b=back34(v);
    CHECK(b&&v->data==b->base&&b->o.extent==88*v->cap);
    edge34(g,from,(Ref31){b->o.owner,b->o.event,88*start,88*n});
}
/* Read remaining allocations independently of descriptor traversal.
   In particular, taking the current cache out of the descriptor family
   must not take the same value out of a parent stack. */
static void retire34(ScPpState *p,const ScPpTokens *dead,unsigned site){
    steps34[site]++;
    Back34 *target=dead?back34(dead):nullptr;
    if(dead&&!target){CHECK(!dead->data&&!dead->len&&!dead->cap);return;}
    if(!dead&&!scope34->n){CHECK(!scope34->args);return;}
    Graph34 g={};
    CHECK(p->arena==p->intern->arena);
    for(ScArenaChunk *c=p->arena->head;c;c=c->next){
        CHECK(c->used<=c->cap);
        service34(&g,0,c->data,0,c->used);
    }
    service34(&g,0,p->intern->buckets,0,p->intern->bucket_cap*sizeof(ScSymId));
    for(unsigned i=1;i<=p->intern->count;i++)symbol34(&g,0,p->intern,i);
    for(unsigned i=1;i<=p->srcmgr->count;i++){
        ScSourceFile *f=p->srcmgr->files+i;
        service34(&g,0,f->content,0,f->len);
    }
    size_t dict=service34(&g,0,p->macros,0,p->macro_count*sizeof(ScMacro));
    for(size_t i=0;i<p->macro_count;i++){
        ScMacro m=p->macros[i];
        if(m.body_len)service34(&g,dict,m.body,0,m.body_len*sizeof(ScToken));
        if(m.param_count)service34(&g,dict,m.params,0,m.param_count*sizeof(ScSymId));
    }
    for(Back34 *b=live34;b;b=b->next){
        const ScPpTokens *v=b->v;
        CHECK(v->data==b->base&&v->cap*88==b->o.extent&&v->len<=v->cap);
        for(Back34 *q=b->next;q;q=q->next)CHECK(q->base!=b->base);
        if(b==target)continue;
        root34(&g,v,0,0,v->len);
        for(size_t j=0;j<v->len;j++)payload34(&g,b->o.owner,p,v->data[j]);
    }
    for(Frame33 *f=current33;f;f=f->up){
        const ScPpTokens *v=f->stack.v,*w=f->output.v;
        root34(&g,v,0,0,v->len);
        root34(&g,w,0,0,w->len);
        payload34(&g,0,p,f->selected.value);
    }
    for(Scope34 *s=scope34;s;s=s->up){
        payload34(&g,0,p,s->name);
        if(s!=scope34||site<2||site>3)root34(&g,s->raw,0,0,s->raw->len);
        if(s!=scope34||site!=3)root34(&g,s->body,0,0,s->body->len);
        if(!s->args||(!dead&&s==scope34))continue;
        edge34(&g,0,(Ref31){s->owner,1,0,48*s->n});
        for(size_t i=s->first;i<s->n;i++){
            ScMacroArg *a=s->args+i;
            if(a->count)root34(&g,s->raw,s->owner,a->start,a->count);
            root34(&g,&a->expansion,s->owner,0,a->expansion.len);
        }
    }
    Object31 o=target?target->o:(Object31){scope34->owner,1,48*scope34->n,48*scope34->n,48,8,Descriptor31};
    if(target)o.initialized=88*dead->len;
    Action31 drop={.op=Drop31,.operand={{o.owner,o.event,0,o.extent},{0,2}},.authority=true};
    CHECK(checked34(&o,drop,&g,nullptr,0)==Missing31);
    Ref31 *refs=calloc(g.n+1,sizeof *refs);
    CHECK(refs);
    size_t nrefs=collect34(&g,refs);
    CHECK(nrefs&&covers34(&g,refs,nrefs));
    for(size_t i=0;i<nrefs;i++){
        Ref31 old=refs[i];
        refs[i]=refs[nrefs-1];
        CHECK(checked34(&o,drop,&g,refs,nrefs-1)==Missing31);
        refs[i]=old;
    }
    free(refs);
    Object31 counterexample=o;
    edge34(&g,0,(Ref31){o.owner,o.event,8,1});
    CHECK(effect34(&counterexample,drop,&g)==Escape31&&counterexample.owner==o.owner);
    g.n--;
    CHECK(g.n&&effect34(&o,drop,&g)==Good31&&!o.owner);
    free(g.e);
    while(services34){
        Service34 *s=services34;services34=s->next;free(s);
    }
    if(target){
        Back34 **link=&live34;
        while(*link!=target)link=&(*link)->next;
        *link=target->next;free(target);
    }
}
