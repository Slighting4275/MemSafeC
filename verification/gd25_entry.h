/* Roots name distinct live C objects per activation. Edges model the
   retained pointer fields. malloc identities are event names even when
   their physical addresses are reused. Only allocated live roots may be
   dereferenced. Read-only service inputs can overlap one another. */
enum Root25 { ROwner=1, RE, RB, RChunk, RData, RArena, RManager, RFiles,
    RDiag, RVec, RPath, RTemp, RName, RCopy, RLines, RPP, RMacro, RService, RRaw, ROut, RUnits, ROptions, REnd };
#define R25(i) (1u<<(i))
typedef struct { unsigned live, edge[REnd]; } Heap25;
typedef struct {
    Heap25 graph;
    unsigned owner, entry, bucket, ec, bc, capacity, cursor, count;
    unsigned initialized, placed, fields[5], occupied[512], macro_count;
    struct { size_t n; unsigned begin,key; uint64_t hash; } entries[6];
    unsigned char data[512];
} State25;
static bool fresh25(Heap25 *g,unsigned o){
    if(!o || o>=REnd || (g->live&R25(o)))return false;
    g->live|=R25(o);
    return true;
}
static unsigned reach25(const Heap25 *g,unsigned roots){
    unsigned last;
    do{
        last=roots;
        for(unsigned i=1;i<REnd;i++)if(roots&R25(i))roots|=g->edge[i];
    }while(last!=roots);
    return roots;
}
static bool separate25(const Heap25 *g,unsigned inputs,unsigned writes,unsigned protect){
    unsigned accessible=reach25(g,inputs),frozen=reach25(g,protect);
    return !((accessible|frozen)&~g->live) && !(writes&~accessible) && !(writes&frozen);
}
static bool drop25(Heap25 *g,unsigned o){
    if(!(g->live&R25(o)))return false;
    g->live&=~R25(o);
    g->edge[o]=0;
    return true;
}
/* Initial writes are those of the closed bindgen, arena, interner, diag,
   token and manager grammars. At the empty manager the duplicate loop
   cannot iterate. No successful registration reallocates. */
static unsigned cap25(unsigned request){
    if(request<=16)return 16;
    unsigned v=request-1;
    for(unsigned shift=1;shift<=16;shift*=2)v|=v>>shift;
    return v+1;
}
static bool tables25(State25 *t,const Subject25 *s,unsigned result){
    Heap25 *g=&t->graph;
    if(!fresh25(g,RArena)||!fresh25(g,ROwner))return false;
    t->owner=ROwner;
    t->capacity=s->arena>=4096?s->arena:4096;
    g->edge[ROwner]=R25(RArena);
    t->ec=cap25(s->request);
    if(t->ec>UINT32_MAX/2)return false;
    t->bc=t->ec*2;
    if(t->ec!=256 || t->bc!=512 || t->capacity!=65536 ||
       SIZE_MAX/sizeof(ScInternEntry)<UINT32_MAX || SIZE_MAX/sizeof(ScSymId)<UINT32_MAX ||
       alignof(max_align_t)%alignof(ScInternEntry) || alignof(max_align_t)%alignof(ScSymId))
        return false;
    if(result&1){
        if(!fresh25(g,RE))return false;
        t->entry=RE;
        g->edge[ROwner]|=R25(RE);
    }
    if(result&2){
        if(!fresh25(g,RB))return false;
        t->bucket=RB;
        g->edge[ROwner]|=R25(RB);
        /* unsigned all-zero representations from calloc. No entry
           pointer (including E[0].str) is evaluated in the base. */
        for(unsigned j=0;j<t->bc;j++)t->occupied[j]=SC_SYM_NONE;
    }
    return !t->count&&!t->cursor&&!g->edge[RArena]&&!t->initialized&&!t->placed;
}

/* At cursor i, k is the number of newlines in [0,i). If 1+k=M,
   the next newline stops. Otherwise k+2 <= M, M=UINT32_MAX.
   Both scans see the same copied bytes. GD23 line_rank checks the
   second scan store at 1+k when k < total. We also check the transition
   for hypothetical counts greater than M via the first-excess cut. */
static bool scans25(const Prefix25 *w,unsigned guarded){
    unsigned m[]={w->rank[0],w->rank[1]},n[]={w->rank[2],w->rank[3]};
    if(guarded!=UINT32_MAX || LONG_MAX>=SIZE_MAX || UINT32_MAX>SIZE_MAX/sizeof(uint32_t))return false;
    /* 1, i, read, size, LONG_MAX. */
    if(!consequence(F(-1,-1,0,1),(Form[]){F(-1,-1,1),F(0,0,-1,1)},m,2) ||
       !consequence(F(0,0,-1,0,1),(Form[]){F(0,0,-1,1),F(0,0,0,-1,1)},n,2))return false;
    /* 1,k,M,l. l=k+1 and l<M imply M-k-2 >= 0. */
    if(!consequence(F(-2,-1,1),(Form[]){F(-1,0,1,-1),F(-1,-1,0,1)},m,2))return false;
    uint32_t old=UINT32_MAX;
    if((uint32_t)(old+1)!=0 || old-1+1!=UINT32_MAX)return false;
    for(unsigned i=0;i<3;i++){
        bool terminal=i==0 || i==2; /* excess, normal, null allocation */
        if(w->line[i]!=terminal)return false;
    }
    return true;
}
static bool empty_return25(Heap25 g){
    /* SC0005 on FILE_NONE, initialized diag, no labels, callbacks or
       source dereference. The vector is empty and the arena has no head. */
    unsigned d=R25(RDiag),owner=R25(ROwner);
    if(!separate25(&g,d,d|R25(RService),owner) || g.edge[RVec] || g.edge[RArena] ||
       g.edge[RFiles] || !drop25(&g,RFiles) || !drop25(&g,RE) || !drop25(&g,RB))return false;
    g.edge[RManager]=0;
    g.edge[ROwner]=R25(RArena);
    return !(g.live & (R25(RE)|R25(RB)|R25(RFiles)|R25(RTemp)|R25(RChunk)));
}
static bool entry25(const Prefix25 *w,const Subject25 *s,State25 *t,unsigned leak){
    const unsigned owner=R25(ROwner),manager=R25(RManager),svc=R25(RService);
    if(!scans25(w,s->guard)||scans25(w,0)||scans25(w,UINT32_MAX-1))return false;
    for(unsigned result=0;result<4;result++){
        State25 q={};
        if(!tables25(&q,s,result))return false;
        bool stop=!q.entry||!q.bucket;
        if(w->init[result]!=stop)return false;
        if(!stop)*t=q;
    }
    Heap25 *g=&t->graph;
    if(!fresh25(g,RManager)||sizeof(ScSourceFile)>SIZE_MAX/8)return false;
    /* Null manager allocation calls sc_span_oom immediately. */
    for(unsigned j=0;j<4;j++){
        Heap25 partial=*g;
        bool returned=j&1;
        unsigned object=j<2?RFiles:RTemp;
        if(j>=2&&!fresh25(&partial,RFiles))return false;
        if(returned&&!fresh25(&partial,object))return false;
        if(w->single[j]!=!(partial.live&R25(object)))return false;
    }
    if(!fresh25(g,RFiles)||!fresh25(g,RService)||!fresh25(g,RPath))return false;
    g->edge[RManager]=R25(RFiles)|leak;
    if(!fresh25(g,RDiag)||!fresh25(g,RVec))return false;
    g->edge[RDiag]=manager|svc;
    unsigned roots=manager|R25(RPath)|svc|R25(RDiag)|R25(RVec);
    unsigned reachable=reach25(g,roots);
    if((reachable&reach25(g,owner)) || !separate25(g,roots,reachable&~R25(RPath),owner))return false;
    for(unsigned services=0;services<8;services++){
        unsigned failed=!(services&1)?1:!(services&2)?2:!(services&4)?3:0;
        if(w->file[services]!=failed || (failed&&!empty_return25(*g)))return false;
    }
    /* fread writes precisely nread bytes. Its buffer and both copies
       have space for the final zero by scans25 and the path's C extent.
       Failure of the temporary allocation closes fp and stops. */
    if(!fresh25(g,RTemp))return false;
    unsigned count=0,cap=8;
    if(1<=count||count+1>=cap||++count!=1)return false;
    for(unsigned copies=0;copies<4;copies++){
        Heap25 h=*g;
        if((copies&1)&&!fresh25(&h,RName))return false;
        if((copies&2)&&!fresh25(&h,RCopy))return false;
        bool stop=!(h.live&R25(RName))||!(h.live&R25(RCopy));
        if(w->copies[copies]!=stop)return false;
        if(stop){
            if(((copies&1)&&!drop25(&h,RName))||((copies&2)&&!drop25(&h,RCopy)))return false;
        }else *g=h;
    }
    g->edge[RFiles]=R25(RName)|R25(RCopy);
    if(!fresh25(g,RLines))return false;
    g->edge[RFiles]|=R25(RLines);
    if(!separate25(g,manager|R25(RTemp),reach25(g,manager)|R25(RTemp),owner)||
       !drop25(g,RTemp)||!fresh25(g,RPP))return false;
    /* These five pointer member initializations commute with the calls.
       Until the aggregate completes the callee has no pointer to pp. */
    g->edge[RPP]=R25(RArena)|manager|owner|R25(RDiag);
    return !(reach25(g,owner)&R25(RPP)) && !(reach25(g,roots)&reach25(g,owner));
}
