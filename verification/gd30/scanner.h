/* The cut between two queries keeps a logical key sequence, the
   current table owners and the immutable allocated arena prefix.
   Arbitrary prefix positions are universally quantified, including
   keys introduced by a previous, subsequently failing scanner. */
enum Fault30 {
    Clean30, Fresh30, OldKey30, Generation30, Borrow30, Hide30, Pair30, Fail30,
    Order30, Pop30, Escape30, Cycle30, Cache30, Lifetime30, Join30, Promote30
};
enum Region30 {
    Parent30=1, Arena30=2, Map30=4, History30=8, Hides30=16,
    Text30=32, Copy30=64, Lines30=128, Vector30=256, Decode30=512,
    Durable30=Parent30|Arena30|Map30|History30|Hides30
};
static bool thresholds30(void){
    /* All power pairs in the containing invariant. Partition C at
       both affine guard discontinuities, including growth on a hit.
       The first unrepresentable doubling stops before any migration. */
    unsigned mask=0;
    for(uint64_t b=512;b<=UINT32_MAX;b*=2)
    for(uint64_t e=256;e<=UINT32_MAX;e*=2){
        uint64_t top=(7*b-1)/10;
        if(e-1<top)top=e-1;
        for(unsigned boundary=0;boundary<2;boundary++){
            uint64_t lo=boundary?top:5,hi=boundary?top:top-1;
            if(lo>hi)continue;
            if((10*(lo+1)>=7*b)!=(10*(hi+1)>=7*b)||(lo+1>=e)!=(hi+1>=e))return false;
            for(unsigned k=0;k<2;k++){
                uint64_t c=k?hi:lo;
                if(c>=UINT32_MAX||c>=e||10*c>=7*b)return false;
                bool grow=10*(uint64_t)((uint32_t)c+1)>=7*b;
                if(grow&&b>UINT32_MAX/2){mask|=64;continue;}
                uint64_t d=grow?2*b:b;
                if(d>UINT32_MAX||d>SIZE_MAX/sizeof(ScSymId)||d<=c)return false;
                for(unsigned vacancy=0;vacancy<=1;vacancy++){
                    bool move=vacancy&&c+1>=e;
                    uint64_t n=c+vacancy,u=move?2*e:e;
                    if(n>=u||u>UINT32_MAX||u>SIZE_MAX/sizeof(ScInternEntry)||10*n>=7*d)return false;
                    mask|=1u<<(3*grow+vacancy+move);
                }
            }
        }
    }
    /* The prospective entry threshold is a power of two. The
       bucket threshold ceil(7b/10) lies strictly between b/2 and b.
       Both cannot be crossed by one step in this invariant. */
    return mask==(127u&~(1u<<5));
}
typedef struct {
    unsigned live,borrow; /* retained by caller-visible token values */
    unsigned bucket,entry; /* names relative to current step */
    unsigned old,head;
} Frame30;
static enum Fault30 query30(const Base26 *t,const Lexer26 *w,Frame30 *h,
                            unsigned source,unsigned g,unsigned m,enum Fault30 fault){
    if(!(h->live&source)||(source!=Copy30&&source!=Text30&&source!=Decode30))return Borrow30;
    if((h->live&Durable30)!=Durable30)return Lifetime30;
    const U25 *post=t->p.join.continuation[g][m];
    if(!continuation24(t->p.parent.arms+g,t->p.parent.lemma+g,post,m,!m))return Join30;
    /* A publication writes C+1, not an earlier entry. Even on an
       unsuccessful later scan there is no rollback of earlier writes. */
    if(post[2]!=(m!=0)||post[3]!=(m?2:1))return OldKey30;
    unsigned prior=h->old;
    for(unsigned bit=0;bit<2;bit++){
        unsigned transported=m==2?w->old_symbols[2*prior+bit]:prior;
        if(fault==OldKey30&&m==2)transported=bit;
        if(transported!=prior)return OldKey30;
        /* A hit compares equal, a miss takes its data from the
           initialized query, never from padding or a spare slot. */
        for(unsigned existing=0;existing<2;existing++){
            if(!m&&existing!=bit)continue;
            if((m?bit:existing)!=bit)return OldKey30;
        }
    }
    h->bucket=post[0];h->entry=fault==Generation30?1:post[1];
    if(h->bucket!=1+g||h->entry!=1+(m==2))return Generation30;
    h->borrow|=Map30|History30;
    return Clean30;
}
static enum Fault30 retire30(Frame30 *h,unsigned region){
    if(!(h->live&region)||(h->borrow&region))return Borrow30;
    h->live^=region;
    return Clean30;
}
/* Quotient of the actual lexical trace. Tokens exclude the final EOF.
   n=2 represents >=2. A skipped prefix or suffix prevents a sole
   token from occupying the full interval. A diagnostic is sticky in
   this manager: the bound is F+1, strictly below UINT32_MAX. */
typedef struct {unsigned n,slack,error,query;} Scan30;
static unsigned index30(Scan30 s){return ((s.n*2+s.slack)*2+s.error)*2+s.query;}
static enum Fault30 publish30(const Base26 *t,const Lexer26 *w,Frame30 h,Scan30 s,
                              bool eof,enum Fault30 fault,unsigned *seen){
    bool pair=eof&&s.n==1;
    bool inspect=eof&&!s.error&&(fault==Pair30||pair);
    if(inspect&&!pair)return Pair30;
    bool ok=inspect&&!s.slack;
    if(ok!=(eof&&!s.error&&s.n==1&&!s.slack))return Pair30;
    for(int number=0;number<2;number++){
        bool success=ok||number;
        if(!success&&fault==Fail30)return Fail30;
        *seen|=ok?1:number?2:4;
        if(!success&&s.query)*seen|=8;
        if(!success&&s.error&&eof)*seen|=16;
        for(unsigned order=0;order<2;order++)
        for(unsigned g=0;g<2;g++)for(unsigned m=0;m<3;m++){
            Frame30 next=h;
            if(success){
                for(unsigned j=0;j<2;j++){
                    if(j==order){
                        enum Fault30 why=query30(t,w,&next,Text30,g,m,fault);
                        if(why)return why;
                        if(fault==Borrow30)next.borrow|=Copy30;
                    }else{
                        if(!(next.live&Hides30))return Hide30;
                        next.borrow|=Hides30;
                    }
                }
                /* The name is a symbol, the spelling is a generated
                   key and both diagnostic coordinates come from the
                   parent. None retains a pointer to the temporary. */
                next.borrow|=Parent30;
            }
            if(retire30(&next,Text30)||retire30(&next,Copy30)||retire30(&next,Lines30)||
               retire30(&next,Vector30)||next.live!=Durable30||(next.borrow&~next.live))return Borrow30;
            if(next.head!=h.head||next.old!=h.old)return OldKey30;
        }
    }
    return Clean30;
}
static enum Fault30 scanner30(const Base26 *t,const Lexer26 *w,enum Fault30 fault,bool report){
    if(fault==Fresh30){
        for(unsigned j=0;j<6;j++)if(t->states[j].count)return Fresh30;
    }
    /* F=a+b. Before forming either end address a,b satisfy the
       generated spelling guard. At exit i=F and sum(token lengths)
       plus skipped bytes equals F. The two copies cover adjacent
       disjoint intervals [0,a) and [a,F) and reserve byte F. */
    if(!plus25(F(1048575,-1,0,-1),F(1048576,-1,-1),F(-1,0,1,-1))||
       !plus25(F(1048575,0,-1,-1),F(1048576,-1,-1),F(-1,1,0,-1))||
       !plus25(F(0,0,-1,1),F(0,-1,-1,1),F(0,1)))return Join30;
    if(!thresholds30()||!loops26(w)||!vector26(&w->raw,false)||!lists(0))return Join30;
    unsigned reachable=1,done=0,edge=0,seen=0,transitions=0;
    while(reachable!=done){
        unsigned at=0;
        while(!((reachable&~done)&(1u<<at)))at++;
        done|=1u<<at;
        Scan30 s={at/8,(at>>2)&1,(at>>1)&1,at&1};
        for(unsigned i=0;i<Cases26;i++){
            const Edge26 *e=&w->path[i];
            if(!step26(w,e)||e->rule!=i)return Join30;
            edge|=1u<<i;
            Scan30 v=s;
            if(e->diagnostic)v.error=1;
            if(e->query)v.query=1;
            if(e->successor==1){
                if(!e->minimum)return Cycle30;
                if(!e->append)v.slack=1;
                else if(v.n<2)v.n++;
                reachable|=1u<<index30(v);
            }
            transitions++;
            /* Product with each possible current key bit and earlier
               hide observation. Successor generations become the next
               step's formal parameters. No address equality is used. */
            for(unsigned obs=0;obs<4;obs++){
                Frame30 h={Durable30|Text30|Copy30|Lines30|Vector30,
                           Parent30|History30|Hides30,1,1,obs&1,obs>>1};
                if(e->query){
                    bool decoded=e->query==11;
                    if(decoded)h.live|=Decode30;
                    for(unsigned g=0;g<2;g++)for(unsigned m=0;m<3;m++){
                        Frame30 after=h;
                        enum Fault30 why=query30(t,w,&after,decoded?Decode30:Copy30,g,m,fault);
                        if(why)return why;
                        if(decoded&&retire30(&after,Decode30))return Borrow30;
                        if(after.old!=h.old||after.head!=h.head||(after.borrow&~after.live)||
                           after.live!=(h.live&~Decode30))return Lifetime30;
                    }
                }
                if(e->successor!=1){
                    enum Fault30 why=publish30(t,w,h,v,e->successor==3,fault,&seen);
                    if(why)return why;
                }
            }
        }
    }
    if(report)printf("scanner\t%u transitions\tstates=%x\texits=%x\t20 schemas\t13 ranks\n",transitions,done,seen);
    return edge==(1u<<Cases26)-1&&seen==31?Clean30:Join30;
}
