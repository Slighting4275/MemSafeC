/* The arrays here represent only the reachable prefix. Prove the
   representation by decoding the complete inverse at each boundary.
   All unrepresented positive entries are unread. */
typedef struct {
    Subject25 source;
    Context24 parent;
    Join24 join;
    U25 digest[32],left[32];
} Proof25;
static unsigned get25(const U25 *p){return p[0]+256u*p[1];}
static uint64_t fold25(const unsigned char *bytes,size_t n){
    uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<n;i++){
        h^=bytes[i];
        h*=UINT64_C(1099511628211);
    }
    return h;
}
static bool represented25(const Subject25 *s,const State25 *t){
    if(t->owner!=ROwner || t->entry!=RE || t->bucket!=RB ||
       t->count!=t->initialized || t->count!=t->placed || t->count>5 ||
       t->count>=t->ec || 10*(uint64_t)t->count>=7*(uint64_t)t->bc ||
       t->cursor>sizeof t->data || t->cursor>t->capacity)return false;
    const Heap25 *g=&t->graph;
    unsigned required=R25(ROwner)|R25(RArena)|R25(RE)|R25(RB);
    if(t->count)required|=R25(RChunk)|R25(RData);
    if(reach25(g,R25(ROwner))!=required || (required&~g->live) ||
       (reach25(g,R25(RPP))&required)!=required)return false;
    unsigned inverse=0,last=0;
    for(unsigned x=0;x<t->bc;x++){
        unsigned id=t->occupied[x];
        if(!id)continue;
        if(id>t->count || (inverse&(1u<<id)))return false;
        inverse|=1u<<id;
    }
    if(inverse!=(2u<<t->count)-2)return false;
    for(unsigned id=1;id<=t->count;id++){
        unsigned k=t->entries[id].key,begin=t->entries[id].begin;
        size_t len=t->entries[id].n;
        if(k>=5 || t->fields[k]!=id || len!=s->length[k] ||
           begin<last || begin+len>=t->cursor || t->data[begin+len] ||
           memcmp(t->data+begin,s->spelling[k],len) ||
           fold25(t->data+begin,len)!=t->entries[id].hash)return false;
        last=begin+len+1;
        unsigned start=(uint32_t)t->entries[id].hash&(t->bc-1);
        for(unsigned d=0;;d++){
            if(d>=t->bc)return false;
            unsigned prior=t->occupied[(start+d)&(t->bc-1)];
            if(!prior)return false;
            if(prior==id)break;
        }
    }
    return true;
}
static bool splice25(const Proof25 *p,const State25 *t,const Call25 *c,
                     size_t length,uint64_t hash){
    const Edge24 *edge=p->parent.arms;
    const Cut24 *cut=&p->parent.lemma[0].after;
    if(!splice24(edge,cut) || cut->written || !represented25(&p->source,t))return false;
    uint64_t actual[Variables]={t->owner,t->count,t->ec,t->entry,t->bc,t->bucket,
        RB,RE,RArena,10u+c->key,10u+c->key,length,hash,t->initialized};
    uint64_t formal[Variables]={c->owner,c->count,256,c->entries,512,c->buckets,
        c->buckets,c->entries,RArena,c->query,c->query,c->extent-1u,0,t->placed};
    for(int j=7;j>=0;--j)formal[Digest24]=256*formal[Digest24]+c->digest[j];
    for(unsigned i=0;i<Variables;i++){
        unsigned variable=cut->term[i];
        if(variable!=i+1 || formal[i]!=actual[variable-1])return false;
    }
    return true;
}
static bool reserve25(State25 *t,const Call25 *c,size_t n){
    Heap25 *g=&t->graph;
    if(n==SIZE_MAX || !reservation24() || get25(c->offset)!=t->cursor)return false;
    size_t size=n+1;
    bool new_head=!g->edge[RArena] || size>t->capacity-t->cursor;
    unsigned failures=0;
    if(new_head){
        if(t->cursor || t->count!=1 || t->placed || t->initialized)return false;
        /* malloc(header) fails, or malloc(data) fails after a header.
           Neither branch links the chunk, initializes E or fills B. */
        failures|=1;
        if(!fresh25(g,RChunk))return false;
        Heap25 failed=*g;
        if(!drop25(&failed,RChunk)||failed.edge[RArena])return false;
        failures|=2;
        if(!fresh25(g,RData))return false;
        g->edge[RChunk]=R25(RData);
        g->edge[RArena]=R25(RChunk);
    }
    if(c->key==3 && !t->macro_count)failures|=4; /* later realloc of pp.macros */
    if(c->failure!=failures || size>sizeof t->data-t->cursor ||
       size>t->capacity-t->cursor || get25(c->end)!=t->cursor+size)return false;
    t->cursor+=size;
    return true;
}
/* Implicit zero-fill and pure pointer initializers cannot read these
   destinations. Record a returned value as a pending member binding,
   without requiring an immediate physical store to the aggregate. */
static bool call25(const Proof25 *p,State25 *t,const Call25 *c,unsigned k){
    if(k>=5 || c->key!=k || c->destination!=k || t->fields[k] ||
       !represented25(&p->source,t))return false;
    const Subject25 *s=&p->source;
    const unsigned char *bytes=(const unsigned char *)s->spelling[k];
    size_t n=s->length[k];
    if(!n || n>=sizeof s->spelling[k] || bytes[n] || memchr(bytes,0,n) ||
       n!=strlen(s->spelling[k]) || c->extent!=n+1 || c->query!=10+k)return false;
    uint64_t h=fold25(bytes,n);
    /* The actual unsigned addition precedes the widening cast. */
    if(t->count==UINT32_MAX || t->bc!=512 || c->edge!=78 ||
       (uint64_t)(t->count+1)*p->parent.src.scale >= (uint64_t)t->bc*p->parent.src.load ||
       t->count+1>=t->ec || !splice25(p,t,c,n,h))return false;
    unsigned mask=t->bc-1,x=(uint32_t)h&mask;
    for(unsigned steps=0;;steps++){
        if(steps>t->count)return false;
        unsigned id=t->occupied[x],bits=0;
        if(id){
            if(id>t->initialized)return false;
            bits=1;
            if(t->entries[id].hash==h){
                bits|=2;
                if(t->entries[id].n==n){
                    bits|=4;
                    if(!memcmp(t->data+t->entries[id].begin,bytes,n))bits|=16;
                }
            }
        }
        /* Consume GD23's evaluated path, including the first vacancy.
           Distinct keys are proved by length or byte difference. */
        unsigned result=p->join.outcomes[bits][1];
        if(!id){
            if(result || get25(c->slot)!=x ||
               !continuation24(p->parent.arms,p->parent.lemma,p->join.continuation[0][1],1,result))
                return false;
            break;
        }
        if(result!=2)return false;
        x=(x+p->parent.src.step)&mask;
    }
    if(c->stores[0]!=1 || ++t->count!=c->id)return false;
    unsigned id=t->count,begin=t->cursor;
    if(t->placed+1!=id || t->initialized!=t->placed || t->occupied[x])return false;
    if(c->stores[1]!=2 || !reserve25(t,c,n))return false;
    for(size_t j=0;j<n;j++)t->data[begin+j]=bytes[j];
    t->data[begin+n]=0;
    if(c->stores[2]!=3 || t->occupied[x])return false;
    t->entries[id].key=k;
    t->entries[id].n=n;
    t->entries[id].hash=h;
    t->entries[id].begin=begin;
    if(++t->initialized!=id || c->stores[3]!=4)return false;
    t->occupied[x]=id;
    if(++t->placed!=id || c->stores[4]!=5)return false;
    t->fields[k]=id;
    return represented25(s,t);
}
static bool boundary25(const State25 *t,const Boundary25 *b){
    if(t->owner!=b->owner || t->entry!=b->entries || t->bucket!=b->buckets ||
       t->graph.edge[RArena]!=R25(RChunk) || b->chunk!=RChunk ||
       t->count!=b->count || t->cursor!=get25(b->used))return false;
    for(unsigned k=0;k<3;k++)if(!b->binding[k] || t->fields[k]!=b->binding[k])return false;
    return true;
}
static bool orders25(const Proof25 *p,const Prefix25 *w,State25 *states,bool report){
    State25 base={},bad={};
    if(memcmp(w->input,p->digest,32) || !entry25(w,&p->source,&base,0) ||
       entry25(w,&p->source,&bad,R25(ROwner)))return false;
    unsigned orders=0;
    for(unsigned i=0;i<6;i++){
        State25 t=base;
        unsigned selected=0,code=0;
        const Order25 *row=&w->order[i];
        char seq[4]={};
        for(unsigned j=0;j<3;j++){
            const Call25 *c=&row->call[j];
            unsigned k=c->key;
            if(k>=3 || (selected&(1u<<k)) || p->join.permutations[i][j]!=k ||
               !call25(p,&t,c,k))return false;
            selected|=1u<<k;
            code=3*code+k;
            seq[j]='A'+k;
        }
        if(selected!=7 || (orders&(1u<<code)) || !boundary25(&t,&row->exit))return false;
        orders|=1u<<code;
        states[i]=t;
        if(report)printf("order\t%s\tC=0,1,2\tEC=%u\tb=%u\tA=%u\tB=%u\tC=%u\t"
            "slots=%u,%u,%u\tedges=78,78,78\tused=%u\tfirst-failures=header,data\n",
            seq,t.ec,t.bc,t.fields[0],t.fields[1],t.fields[2],get25(row->call[0].slot),
            get25(row->call[1].slot),get25(row->call[2].slot),t.cursor);
    }
    /* Independently enumerate the possible next member from every subset. */
    for(unsigned x=0;x<27;x++){
        unsigned a=x/9,b=x/3%3,c=x%3;
        if(((orders>>x)&1)!=(a!=b && b!=c && a!=c))return false;
    }
    return true;
}
