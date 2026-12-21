/* Demand is derived from automatic objects at 589, not Frame33 or
   service registration. Keep a separate chain for suspended callers. */
static FILE *evidence35;
#define TRACE35(...) do{if(evidence35)CHECK(fprintf(evidence35,__VA_ARGS__)>=0);}while(0)
typedef struct Activation35 {
    struct Activation35 *parent;
    const ScPpTokens *stack,*out;
    size_t before;
    size_t id,output_len,output_cap,output_event,family,slot,input_owner,output_owner;
    bool pending;
} Activation35;
static Activation35 *active35;
static size_t cuts35, misses35, pops35;
static bool minimal35;
static unsigned sites35[16];
enum Fault35 {Normal35,OmitOutput35,DuplicateOutput35,Loan35,ReadOnly35,StaleText35,StaleCopy35,
              WrongParent35,LateParent35,WrongSource35,FalseGrowth35};
static enum Fault35 fault35;
static const ScPpTokens *line35;
static size_t outer35,embedded35,withBacking35,resumed35,lineEvent35;
static bool awaiting35;
/* These fixtures start every expansion with a fresh empty destination.
   The family and slot are fixed on entry, before any cleanup traversal. */
static void entered35(Activation35 *a,size_t count){
    CHECK(!a->out->data && !a->out->len && !a->out->cap);
    a->id=current33->stack.id;
    if(a->parent){
        CHECK(scope34 && scope34->args);
        for(size_t j=0;j<scope34->n;j++)if(&scope34->args[j].expansion==a->out){
            CHECK(!a->family);
            a->family=scope34->owner;
            a->slot=j;
        }
        CHECK(a->family);
    }else CHECK(a->out==line35);
    Back34 *input=back34(a->stack);
    CHECK(input && input->o.event==current33->stack.event && a->stack->len==count);
    a->input_owner=input->o.owner;
    TRACE35("enter %zu %zu %zu %zu %zu %zu\n",lineEvent35,a->id,count,a->family,a->slot,a->input_owner);
}
static void enterLine35(const ScPpTokens *d){
    CHECK(!active35 && !line35 && !d->data && !d->len && !d->cap);
    CHECK(lineEvent35<SIZE_MAX);
    lineEvent35++;
    line35=d;
}
static void leaveLine35(const ScPpTokens *d){
    CHECK(!active35 && d==line35);
    line35=nullptr;
    awaiting35=false;
}
static void appended35(const ScPpTokens *d,size_t before){
    CHECK(active35 && active35->out==d && d->len==before+1);
    Activation35 *a=active35;
    CHECK(before==a->output_len);
    if(before==a->output_cap){
        CHECK(before<=SIZE_MAX/sizeof *d->data/2);
        a->output_cap=before?2*before:16;
        a->output_event++;
    }
    a->output_len++;
    CHECK(d->cap==a->output_cap && d->data);
    Back34 *b=back34(d);
    CHECK(b && b->base==d->data && b->o.event==a->output_event);
    if(!before)a->output_owner=b->o.owner;
    CHECK(b->o.owner==a->output_owner);
    TRACE35("append %zu %zu %zu %zu %zu\n",a->id,d->len,d->cap,a->output_event,a->output_owner);
    if(!active35->parent){
        CHECK(d==line35);
        if(awaiting35)resumed35++;
        awaiting35=false;
    }
}

static void begin35(const ScPpTokens *v){
    CHECK(active35 && active35->stack==v && !active35->pending);
    active35->before=v->len;
}
static void return35(const ScPpTokens *v,bool ok){
    CHECK(active35 && active35->stack==v && v->len==active35->before);
    active35->pending=ok && v->len;
}
static void pop35(const ScPpTokens *v){
    CHECK(active35 && v==active35->stack);
    if(active35->pending){
        CHECK(active35->before==v->len+1);
        pops35++;
        TRACE35("resume %zu %zu\n",active35->id,v->len);
        active35->pending=false;
    }
}
static bool included35(const Ref31 *refs,size_t n,Ref31 r){
    for(size_t i=0;i<n;i++)if(same34(refs[i],r))return true;
    return false;
}
static size_t direct35(const Graph34 *g,Ref31 r){
    size_t hits=0;
    for(size_t i=0;i<g->n;i++)
        if(!g->e[i].from && same34(g->e[i].to,r))hits++;
    return hits;
}
/* Derive the destination from sc_pp_expand's own parameter. A child
   writes an embedded descriptor. Its only identity is an interval in
   the still-live argument allocation of a suspended caller. */
static bool destination35(const Activation35 *a,const Graph34 *g,const Ref31 *refs,size_t n,unsigned site){
    const ScPpTokens *d=a->out;
    CHECK(line35 && d && d!=a->stack && d->len<=d->cap);
    Back34 *b=back34(d);
    CHECK(d->len==a->output_len && d->cap==a->output_cap);
    if((b?b->o.event:0)!=a->output_event){
        fprintf(stderr,"pp.c:%u output generation mismatch\n",581+site);
        exit(83);
    }
    if(!d->cap)CHECK(!b && !d->data);
    else{
        CHECK(b && b->o.owner==a->output_owner && b->base==d->data && b->o.extent/sizeof *d->data==d->cap);
        Ref31 prefix={b->o.owner,b->o.event,0,d->len*sizeof *d->data};
        CHECK(direct35(g,prefix) && included35(refs,n,prefix));
    }
    Ref31 owner={};
    size_t offset=0;
    for(Scope34 *s=scope34;s;s=s->up)if(s->args){
        for(size_t i=s->first;i<s->n;i++)if(&s->args[i].expansion==d){
            CHECK(!owner.owner && a->parent && d!=line35 && s!=scope34);
            CHECK(s->owner==a->family && i==a->slot);
            owner=(Ref31){s->owner,1,0,s->n*sizeof *s->args};
            offset=i*sizeof *s->args+offsetof(ScMacroArg,expansion);
        }
    }
    for(Service34 *s=services34;s;s=s->next)if(s->p==d){
        if(a->parent){
            fputs("duplicate embedded output identity\n",stderr);
            exit(77);
        }
        CHECK(!owner.owner && d==line35);
        owner=(Ref31){s->id,1,0,sizeof *d};
    }
    if(a->parent){
        CHECK(owner.owner && offset);
        embedded35++;
        if(b)withBacking35++;
    }else{
        CHECK(d==line35 && !offset);
        awaiting35=true;
        if(!owner.owner)return false;
        outer35++;
    }
    CHECK(!b || b->o.owner!=owner.owner);
    CHECK(offset<=owner.bytes && sizeof *d<=owner.bytes-offset);
    CHECK(direct35(g,owner)==1 && included35(refs,n,owner));
    TRACE35("out %zu %zu %zu %zu %zu %zu %zu %zu\n",a->id,owner.owner,owner.bytes,offset,
            b?b->o.owner:0,b?b->o.event:0,d->len,d->cap);
    return true;
}
static void cut35(unsigned site,const Graph34 *g,const Ref31 *refs,size_t n,Object31 dead){
    CHECK(active35 && cuts35<16 && active35->before==active35->stack->len);
    sites35[cuts35]=site;
    TRACE35("cut %u %zu %zu %zu %zu %zu %zu %zu\n",581+site,g->n,n,dead.owner,
            dead.event,dead.extent,dead.initialized,dead.stride);
    if(evidence35){
        for(size_t i=0;i<g->n;i++){
            Ref31 t=g->e[i].to;
            TRACE35("edge %zu %zu %zu %zu %zu\n",g->e[i].from,t.owner,t.event,t.start,t.bytes);
        }
        for(size_t i=0;i<n;i++){
            Ref31 t=refs[i];
            TRACE35("keep %zu %zu %zu %zu\n",t.owner,t.event,t.start,t.bytes);
        }
    }
    for(size_t i=0;i<g->n;i++)CHECK(included35(refs,n,g->e[i].to));
    size_t depth=0,missing=0,outer=0;
    Frame33 *f=current33;
    for(Activation35 *a=active35;a;a=a->parent,f=f->up){
        CHECK(f && f->stack.id==a->id && f->stack.v==a->stack && f->output.v==a->out);
        depth++;
        bool covered=destination35(a,g,refs,n,site);
        if(!a->parent){
            outer=covered;
            if(!covered)fprintf(stderr,"pp.c:%u missing expanded.len [8,16)\n",581+site);
        }
        const ScPpTokens *v=a->stack;
        for(Activation35 *q=a->parent;q;q=q->parent)CHECK(v!=q->stack);
        /* A frame with a pending macro call already popped its name.
           Even an empty remainder has a non-null backing at this point. */
        Back34 *b=back34(v);
        CHECK(b && b->base==v->data && v->len<=v->cap && v->cap==b->o.extent/sizeof *v->data);
        CHECK(b->o.owner==a->input_owner && f->stack.event==b->o.event && f->stack.n==v->len && f->stack.cap==v->cap);
        Ref31 data={b->o.owner,b->o.event,0,v->len*sizeof *v->data};
        CHECK(direct35(g,data) && included35(refs,n,data));
        size_t id=0;
        for(Service34 *s=services34;s;s=s->next)if(s->p==v){
            CHECK(!id && s->id && s->id!=data.owner);
            id=s->id;
        }
        if(!id){missing++;continue;}
        Ref31 extent={id,1,0,sizeof *v};
        CHECK(direct35(g,extent)==1 && included35(refs,n,extent));
        TRACE35("in %zu %zu %zu %zu %zu %zu\n",a->id,id,b->o.owner,b->o.event,v->len,v->cap);
        /* Only the three typed fields carry readable values. */
        #define FIELD35(f) CHECK(offsetof(ScPpTokens,f)<=extent.bytes-sizeof v->f)
        FIELD35(len); FIELD35(data); FIELD35(cap);
        #undef FIELD35
    }
    CHECK(!f && (!missing || missing==depth));
    if(missing)misses35++;
    if(minimal35)CHECK(g->n==41+depth-missing+outer && site==3 && active35->before==1);
    if(!minimal35 && cuts35<4)CHECK(n==62-cuts35+depth-missing+outer && depth==2);
    if(missing)fprintf(stderr,"pp.c:%u missing input.len [8,16) backing present\n",581+site);
    cuts35++;
}
