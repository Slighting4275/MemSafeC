/* Reuse on the first file of a fresh, noninteractive driver frontend.
   The options and unit array are independent roots. The same empty
   manager load proof applies to the file (text == nullptr) branch.
   Do not re-use this specialization for a second translation unit. */
static bool frontend25(const Proof25 *p,const Prefix25 *a){
    State25 t={};
    if(!entry25(a,&p->source,&t,0))return false;
    Heap25 *g=&t.graph;
    if(!fresh25(g,RUnits)||!fresh25(g,ROptions))return false;
    g->edge[ROptions]=R25(RService)|R25(RPath);
    g->edge[RPP]|=R25(ROptions);
    if(!separate25(g,R25(RUnits)|R25(ROptions),R25(RUnits),R25(ROwner)))return false;
    for(unsigned i=0;i<6;i++){
        State25 st=t;
        for(unsigned j=0;j<3;j++){
            const Call25 *c=&a->order[i].call[j];
            if(!call25(p,&st,c,c->key))return false;
        }
        if(!boundary25(&st,&a->order[i].exit))return false;
    }
    return true;
}
/* Two reusable lexer transfer lemmas. Coordinates 1,a,i,F,j.
   For identifier / lifetime, d=0/1; j < i-a-d gives a+d+j<F.
   For a quoted string one iteration consumes >=1 source byte for
   each appended byte. With an opening quote and i<F, slen+1<F.
   Even if F=LONG_MAX a doubling at 2^63 is impossible. */
static bool lex25(int bias){
    unsigned one[]={1,1};
    for(int d=0;d<=1;d++){
        Form bound=F(-1-d,-1,1,0,-1),extent=F(0,0,-1,1);
        if(!consequence(F(-1-d-bias,-1,0,1,-1),(Form[]){bound,extent},one,2))return false;
    }
    /* 1,slen,i,F; slen<=i-1. */
    Form shorter=F(-1,-1,1),more=F(-1,0,-1,1);
    if(!consequence(F(-2,-1,0,1),(Form[]){shorter,more},one,2))return false;
    for(unsigned e=6;e<64;e++){
        uint64_t cap=UINT64_C(1)<<e;
        if(cap>=LONG_MAX)continue;
        if(2*cap<=cap || 2*cap>SIZE_MAX)return false;
    }
    /* A successful realloc transports all slen bits of the initialized
       byte prefix. In the new prefix any non-old index j must be slen. */
    /* j < slen+1 gives slen-j >= 0. If j is not below slen,
       the opposite inequality forces equality. A free old byte
       and the appended byte can vary independently. */
    for(unsigned bits=0;bits<4;bits++)for(unsigned old=0;old<2;old++){
        unsigned copied=bits>>1,append=bits&1;
        unsigned observed=old?copied:append;
        if(observed!=((bits>>old)&1))return false;
    }
    return true;
}
/* The arbitrary-length whitespace path is a partial result within B.
   A newline can already have stopped at registration. All six bytes
   in this class take their respective continue edge; no other byte is
   classified here. The variant F-i decreases. */
static bool whitespace25(const Proof25 *p,State25 t,const Lifetime25 *w){
    if(!represented25(&p->source,&t)||t.macro_count!=2 || t.count!=5 ||
       SC_TOK_EOF==SC_TOK_IDENT || SC_TOK_EOF==SC_TOK_KW_UNSAFE)return false;
    for(unsigned c=0;c<=UCHAR_MAX;c++){
        bool first=c==' '||c=='\t'||c=='\r'||c=='\f'||c=='\v';
        if(!first && c!='\n')continue;
        Form loop=F(-1,-1,1);
        if(!consequence(F(0,-1,1),(Form[]){loop,F(1)},(unsigned[]){1,1},2))return false;
    }
    if(128>SIZE_MAX/sizeof(ScToken) || alignof(max_align_t)%alignof(ScToken))return false;
    for(unsigned failures=0;failures<3;failures++){
        Heap25 g=t.graph;
        if(failures==1)continue; /* raw EOF realloc failure -> abort */
        if(!fresh25(&g,RRaw))return false;
        unsigned raw_len=1,depth=0;
        ScTokKind kind=SC_TOK_EOF;
        bool process=0<raw_len && kind!=SC_TOK_EOF;
        if(process || depth || !drop25(&g,RRaw) || !drop25(&g,RMacro))return false;
        g.edge[RPP]&=~R25(RMacro);
        if(failures==2)continue; /* output EOF realloc failure -> abort */
        if(!fresh25(&g,ROut)||!drop25(&g,RPP))return false;
        g.edge[RVec]=R25(ROut);
        /* Only token is EOF. Both the unsafe and name paths are
           bypassed. Empty parser lists entail no tag/input reads. */
        unsigned pos=0,len=1,decls=0,tags=0;
        if(kind==SC_TOK_KW_UNSAFE || kind==SC_TOK_IDENT || pos>=len ||
           kind!=SC_TOK_EOF || tags>SIZE_MAX-decls || decls+tags>0 || w->exits[3]!=1)return false;
        unsigned retiring[]={ROut,RManager,RE,RB,RArena};
        for(unsigned i=0;i<5;i++){
            if(w->retire[i]!=i+1 || !(g.live&R25(retiring[i])))return false;
            switch(retiring[i]){
            case ROut: if(!drop25(&g,ROut))return false;g.edge[RVec]=0;break;
            case RManager:
                if(!drop25(&g,RName)||!drop25(&g,RCopy)||!drop25(&g,RLines)||
                   !drop25(&g,RFiles))return false;
                g.edge[RManager]=0;
                break;
            case RArena:
                if(g.edge[RArena]!=R25(RChunk) || g.edge[RChunk]!=R25(RData) ||
                   !drop25(&g,RData) || !drop25(&g,RChunk))return false;
                g.edge[RArena]=0;
                break;
            default:
                if(!drop25(&g,retiring[i]))return false;
                g.edge[ROwner]&=~R25(retiring[i]);
            }
        }
        unsigned autos=R25(ROwner)|R25(RArena)|R25(RManager)|R25(RDiag)|R25(RVec);
        if(g.live!=(autos|R25(RPath)|R25(RService)))return false;
    }
    return true;
}
