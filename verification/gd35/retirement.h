/* Finite GD35 replay only. Labels span both fixtures and are never
 * recycled. All represented backings fit their first allocation. */
enum {OwnerLimit=1024, TokenBytes=88, ArgumentBytes=48, DescriptorBytes=24};
static enum {Unseen35, Claimed35, Retired35} claims[OwnerLimit];

static size_t unique(size_t owner){
    require(owner && owner<OwnerLimit && claims[owner]==Unseen35);
    claims[owner]=Claimed35;
    return owner;
}

static void descriptor(const Graph34 *g,Ref31 r){
    size_t hits=0;
    for(size_t i=0;i<g->n;i++)if(!g->e[i].from && same34(g->e[i].to,r))hits++;
    require(hits==1);
}
typedef struct {size_t owner,tokens;} Prefix;
typedef struct {
    Prefix source,outer_raw,inner_raw;
    const Word *outer_body;
} Line;

typedef struct {
    Line *line;
    Activation active,child;
    const Activation *parent;
    const Word *body;
    size_t pending,site;
} Retirement;

static Prefix *raw_prefix(Retirement r){
    return r.parent?&r.line->inner_raw:&r.line->outer_raw;
}

/* Read the target from the preceding history, before decoding any
 * proposed owner. The raw binding becomes available during 581. */
static Object31 target(Retirement r){
    size_t owner=0,length=0,stride=TokenBytes;
    switch(r.site){
    case 581:
        owner=r.child.output;
        length=r.child.len;
        require(r.child.event==1 && r.child.cap==16);
        break;
    case 582:
        owner=r.child.family;
        length=r.child.slot+1;
        stride=ArgumentBytes;
        break;
    case 583:
        owner=raw_prefix(r)->owner;
        length=raw_prefix(r)->tokens;
        break;
    case 584:
        owner=r.body->owner;
        length=r.body->len;
        break;
    default: require(false);
    }
    require(owner && owner<OwnerLimit && claims[owner]==Claimed35);
    size_t extent=(r.site==582?length:16)*stride;
    return (Object31){owner,1,extent,length*stride,stride,8,r.site==582?Descriptor31:Token31};
}

/* The source and raw vectors have no explicit allocation row. Identify
   them by unique unclaimed full-prefix roots, before reading any raw drop.
   The registry roots each once and each open raw scope adds a second root. */
static void bind_prefix(const Graph34 *g,Prefix *p){
    if(p->owner || !p->tokens)return;
    size_t candidate=0;
    for(size_t i=0;i<g->n;i++){
        Edge34 e=g->e[i];
        if(e.from || e.to.start || e.to.bytes!=p->tokens*TokenBytes || claims[e.to.owner]!=Unseen35)continue;
        require(!candidate || candidate==e.to.owner);
        candidate=e.to.owner;
    }
    p->owner=unique(candidate);
}

/* Every edge to a persistent object has a known role. The graph can
   report multiple roots of one allocation, never extra disposal rights. */
typedef enum {ServiceLinks,FamilyLinks,NoLinks} Outgoing;
typedef struct {
    size_t bytes,roots,via;
    Outgoing outgoing;
} Demand;
static void need(Demand *d,size_t id,size_t bytes,size_t roots,size_t via,Outgoing outgoing){
    require(id && id<OwnerLimit && claims[id]==Claimed35 && !d[id].roots);
    d[id]=(Demand){bytes,roots,via,outgoing};
}
static void vector(Demand *d,size_t id,size_t tokens,size_t roots,size_t via){
    need(d,id,tokens*TokenBytes,roots,via,tokens?ServiceLinks:NoLinks);
}
typedef struct {
    size_t owner,bytes,offset;
} Descriptor;

static void output_root(const Graph34 *g,Demand *d,Activation a,Descriptor desc){
    if(a.family){
        require(desc.owner==a.family && a.slot==0);
        require(desc.bytes==ArgumentBytes && desc.offset==a.slot*ArgumentBytes+16);
        descriptor(g,(Ref31){a.family,1,0,ArgumentBytes});
        need(d,desc.owner,ArgumentBytes,1,0,FamilyLinks);
    }else{
        unique(desc.owner);
        require(desc.bytes==DescriptorBytes && !desc.offset);
        descriptor(g,(Ref31){desc.owner,1,0,DescriptorBytes});
        need(d,desc.owner,DescriptorBytes,1,0,NoLinks);
    }
    if(a.output)vector(d,a.output,a.len,2,a.family);
}

static void input_root(const Graph34 *g,Demand *d,Activation a,size_t id,size_t pending){
    unique(id);
    descriptor(g,(Ref31){id,1,0,DescriptorBytes});
    need(d,id,DescriptorBytes,1,0,NoLinks);
    vector(d,a.input,pending,2,0);
}

typedef struct {
    const Graph34 *graph;
    const Ref31 *refs;
    size_t count;
} Retained;

static void lifetime(Retained kept,Demand *d){
    const Graph34 *g=kept.graph;
    bool reached[OwnerLimit]={true}; /* environment */
    for(size_t i=0;i<kept.count;i++)reached[kept.refs[i].owner]=true;
    for(size_t i=0;i<g->n;i++){
        Edge34 e=g->e[i];
        require(reached[e.from]);
        require(claims[e.to.owner]!=Retired35);
        if(claims[e.to.owner]==Unseen35){
            /* Only environment, services and populated token vectors
               can supply payloads. A family has just its typed links. */
            require(d[e.from].outgoing==ServiceLinks);
            continue;
        }
        Demand *p=&d[e.to.owner];
        require(!e.to.start && e.to.bytes==p->bytes);
        if(e.from){
            require(d[e.from].outgoing==FamilyLinks && p->via==e.from);
            p->via=0;
        }else{
            require(p->roots);
            p->roots--;
        }
    }
    for(size_t id=1;id<OwnerLimit;id++){
        require(!d[id].roots && !d[id].via);
        if(reached[id])claims[id]=Claimed35;
    }
}

static void check_release(Object31 o,Retained kept){
    Action31 drop={.op=Drop31,.operand={{o.owner,o.event,0,o.extent},{0,2}},.authority=true};
    Object31 check=o;
    require(checked34(&check,drop,kept.graph,kept.refs,kept.count)==Good31 && !check.owner);
    require(effect34(&o,drop,kept.graph)==Good31 && !o.owner);
}

/* Commit one release only after both graph checks and every demand.
 * The last slot is absent on failure before any body allocation. */
static void survivors(Retirement *r,Retained kept,Demand *d){
    const Graph34 *g=kept.graph;
    Line *state=r->line;
    bind_prefix(g,&state->source);
    vector(d,state->source.owner,state->source.tokens,1,0);
    if(r->site==581)need(d,r->child.family,(r->child.slot+1)*ArgumentBytes,1,0,NoLinks);
    if(r->parent){
        bind_prefix(g,&state->outer_raw);
        vector(d,state->outer_raw.owner,state->outer_raw.tokens,2,r->active.family);
        vector(d,state->outer_body->owner,state->outer_body->len,2,0);
    }
    if(r->site<583){
        Prefix *raw=raw_prefix(*r);
        bind_prefix(g,raw);
        vector(d,raw->owner,raw->tokens,2,0);
    }
    if(r->site<584 && r->body->owner)vector(d,r->body->owner,r->body->len,2,0);
    lifetime(kept,d);
    claims[target(*r).owner]=Retired35;
    r->site++;
    if(r->site==584 && !r->body->owner)r->site++;
}
