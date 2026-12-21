/* Demand is derived from automatic objects at 589, not Frame33 or
   service registration. Keep a separate chain for suspended callers. */
typedef struct Activation35 {
    struct Activation35 *parent;
    const ScPpTokens *stack;
    size_t before;
    bool pending;
} Activation35;
static Activation35 *active35;
static size_t cuts35, misses35, pops35;
static bool minimal35;
static unsigned sites35[16];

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
static void cut35(unsigned site,const Graph34 *g,const Ref31 *refs,size_t n){
    CHECK(active35 && cuts35<16 && active35->before==active35->stack->len);
    sites35[cuts35]=site;
    for(size_t i=0;i<g->n;i++)CHECK(included35(refs,n,g->e[i].to));
    size_t depth=0,missing=0;
    for(Activation35 *a=active35;a;a=a->parent){
        depth++;
        const ScPpTokens *v=a->stack;
        for(Activation35 *q=a->parent;q;q=q->parent)CHECK(v!=q->stack);
        /* A frame with a pending macro call already popped its name.
           Even an empty remainder has a non-null backing at this point. */
        Back34 *b=back34(v);
        CHECK(b && b->base==v->data && v->len<=v->cap && v->cap==b->o.extent/sizeof *v->data);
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
        /* Only the three typed fields carry readable values. */
        #define FIELD35(f) CHECK(offsetof(ScPpTokens,f)<=extent.bytes-sizeof v->f)
        FIELD35(len); FIELD35(data); FIELD35(cap);
        #undef FIELD35
    }
    CHECK(!missing || missing==depth);
    if(missing)misses35++;
    if(minimal35)CHECK(g->n==41+depth-missing && site==3 && active35->before==1);
    if(!minimal35 && cuts35<4)CHECK(n==62-cuts35+depth-missing && depth==2);
    if(missing)fprintf(stderr,"pp.c:%u missing input.len [8,16) backing present\n",581+site);
    cuts35++;
}
