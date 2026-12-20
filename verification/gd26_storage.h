/* Each transition is a schema over all initialized prefixes. A successful
   realloc consumes a generation even when the numerical address is equal.
   Pad bytes are never observed. A PP token additionally carries a borrow
   into the non-moving arena, not into the vector being relocated. */
typedef struct {
    ScToken tok; ScSpan origin; ScSymId spelling; const void *hide; bool paste;
} PpLayout26;
static bool vector26(const Vector26 *v,bool pp){
    size_t width=pp?sizeof(PpLayout26):sizeof(ScToken);
    size_t alignment=pp?alignof(PpLayout26):alignof(ScToken);
    if(v->width!=width||alignof(max_align_t)%alignment||width%alignment||
       sizeof(size_t)!=8||v->first!=(pp?16:128)||v->scale!=2||
       v->old_epoch!=1||v->next_epoch!=2||v->last_power>=63)return false;
    /* Base c=0,m=0, first allocation sufficient. For all subsequent
       full c, the division guard is exactly the mathematical test,
       including the first rejected step. No successful allocation is
       inferred. No subtraction of distant pointers is used. */
    size_t c=v->first,limit=SIZE_MAX/width;
    if(!c||c>limit)return false;
    for(;;){
        size_t bytes=c*width;
        if(bytes/width!=c||bytes-width!=(c-1)*width||c>=SIZE_MAX)return false;
        if(c>limit/2){
            if(c!=((size_t)1<<v->last_power)||limit-c>=c)return false;
            break;
        }
        if(c>SIZE_MAX/v->scale||c*v->scale>limit||c+1>c*v->scale)return false;
        c*=v->scale;
    }
    /* 1,m,c,j. j<m<=c. At full positive c, m+1<=2c. With spare
       space, m<c itself gives m+1<=c. No formation of m+1 on stop. */
    if(!plus25(F(-1,0,1,-1),F(-1,1,0,-1),F(0,-1,1))||
       !plus25(F(-1,-1,2),F(0,-1,1),F(-1,0,1))||
       !plus25(F(0,-1,1),F(-1,-1,1),F(1)))return false;
    for(unsigned k=0;k<3;k++){
        /* Outcomes: extent failure, null result, live fresh result.
           The first two do not retire the old allocation or publish. */
        bool publish=k==2;
        if(v->stop[k]!=!publish)return false;
        unsigned after=publish?v->next_epoch:v->old_epoch;
        if((after==v->old_epoch)==publish)return false;
    }
    for(unsigned grow=0;grow<2;grow++)for(unsigned bits=0;bits<4;bits++){
        unsigned old=bits>>1,argument=bits&1;
        unsigned kept=grow?v->retain[bits]:old;
        if(kept!=old)return false;
        for(unsigned alias=0;alias<2;alias++){
            /* Read the argument by value before the old vector dies.
               If it names this very position their bits must agree. */
            if(alias&&argument!=old)continue;
            unsigned saved=alias?old:argument;
            for(unsigned fresh=0;fresh<2;fresh++){
                unsigned result=fresh?saved:kept;
                if(result!=(fresh?argument:old))return false;
            }
        }
    }
    return true;
}
/* Interval domains from the actual post-builtin E,B pair. For each
   affine cell intersect both load arms, then split C+1>=EC separately.
   The rehash may precede a HIT. Keep all 32 T2 outcome valuations. */
static bool dynamic26(const Proof25 *p,const Lexer26 *w){
    const Context24 *c=&p->parent;
    unsigned seen=0;
    for(unsigned g=0;g<2;g++){
        const Edge24 *edge=c->arms+g;
        Lemma24 l={};
        if(w->branches[g]!=(g?80:78)||!edge24(&c->src,edge,g,&l)||
           !splice24(edge,&l.after)||!l.after.occupied_inverse||!l.after.vacant)return false;
        for(unsigned j=2;j<Domains;j++){
            uint64_t b=UINT64_C(128)<<j,limit=boundary24(edge->split[j]);
            for(uint64_t e=256;e<=UINT32_MAX;e*=2){
                uint64_t hi=e-1<limit?e-1:limit,lo=g?limit:5;
                if(!g&&hi==limit)--hi;
                if(lo>hi)continue;
                uint64_t bound[]={lo,hi};
                for(unsigned k=0;k<2;k++){
                    uint64_t n=bound[k]+1;
                    if(n>UINT32_MAX||((uint64_t)((uint32_t)(n-1)+1)*10>=7*b)!=g)return false;
                    if(g&&b>UINT32_MAX/2){seen|=64;continue;}
                    uint64_t postb=b*(1+g);
                    if(n*10>=postb*7||n>=postb||postb>UINT32_MAX)return false;
                    unsigned move=n>=e;
                    uint64_t poste=e*(1+move);
                    if(n>=poste||poste>UINT32_MAX||poste>SIZE_MAX/sizeof(ScInternEntry))return false;
                    seen|=(1u<<(3*g))|(1u<<(3*g+1+move));
                }
            }
        }
        for(unsigned path=0;path<3;path++){
            const U25 *post=p->join.continuation[g][path];
            if(!continuation24(edge,&l,post,path,path==0)||
               w->retained[g][path]!=post[1]||post[0]!=1+g)return false;
        }
    }
    /* Some combinations may be unreachable in the true joint orbit.
       This checks coverage of the containing invariant only. */
    if(!(seen&64)||!(seen&1)||!(seen&8))return false;
    for(unsigned valuation=0;valuation<32;valuation++){
        unsigned result=p->join.outcomes[valuation][1];
        if(result>2||w->probe[result]!=(unsigned)(result+1))return false;
        if(result==2&&(!(valuation&1)||w->probe[result]!=3))return false;
    }
    return composition24(c,&p->join);
}
/* Line offsets are low words. With adjacent full offsets A<=B<=F,
   a=A mod Q and D=(B-A) mod Q, the unsigned subtraction b-a gives D.
   Thus a+D<=A+(B-A)=B. Trimming when b>a can only reduce D. This
   does not assert sorted low words or accurate large-file locations. */
static bool render26(const Lexer26 *w){
    if(sizeof(uint32_t)!=4||SIZE_MAX/2<UINT32_MAX)return false;
    /* 1,a,A,D,B,F */
    Form rows[]={F(0,-1,1),F(0,0,-1,-1,1),F(0,0,0,0,-1,1)};
    unsigned scale[]={w->line[0],w->line[1],w->line[2]};
    if(!consequence(F(0,-1,0,-1,0,1),rows,scale,3))return false;
    /* hi-lo=2q+r >=2, q>=1. mid=lo+q. The next interval is q or q+r,
       positive and strictly smaller. lo+1<=hi<=line_count. */
    for(int r=0;r<=1;r++){
        if(!plus25(F(r-1,1),F(-1,1),F(r))||
           !plus25(F(r-2,2),F(-1,1),F(r-1,1)))return false;
    }
    /* line_text[i] only for i<line_len; uint32 loops use strict
       guards. Precision may be negative, content[F] terminates it. */
    return plus25(F(-1,-1,0,0,0,1),F(0,-1,0,-1,0,1),F(-1,0,0,1));
}
