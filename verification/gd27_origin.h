/* Review supplement. The original route claim remains unchanged.
   Free inductive variables are the invocation's incoming vector,
   its active ancestors, the current tables and the arena chain. */
/* Imported GD26 spelling algebra. */
enum O { Source, Decimal, Generated, Marker, Origins };
enum Action { Reverse, Pop, StoreArg, Substitute, Paste, Stringify, Rescan, Emit, Actions };
typedef struct {
    unsigned origins,retained,parent_writes,argument_index,commit,guard,rank;
} Transfer;
enum { ArgRaw=1,ArgResult=2,Body=4,Input26Stack=8,Out=16,Macro=32,Hide=64,PrivateFile=128 };
enum { S=1<<Source,D=1<<Decimal,G=1<<Generated,MarkerMask=1<<Marker,Values=S|D|G };
static bool slices(unsigned extra){
    /* 1,j,start,count,len. Current arg suffix initially empty,
       matching comma stores start'=len before next suffix.
       j<count gives start+j<len. Both lengths grow on push. */
    Form inside=F(-1,-1,0,1),extent=F(0,0,-1,-1,1);
    if(!plus25(F(-1-(int)extra,-1,-1,0,1),inside,extent))return false;
    /* 1,index,n. The separator guard for variadic permits index<n.
       Fixed check is after ++index and excludes the index n. Both
       imply the next write index is below n+variadic. n=0 fixed
       has no initial count write since the pointer is null. */
    for(int variadic=0;variadic<2;variadic++){
        Form index=variadic?F(-1,-1,1):F(-2,-1,1);
        if(!plus25(F(variadic-2,-1,1),index,F(0)))return false;
    }
    /* used<=i, ++i<len at paste, so used-1 and ++i distinct with
       prior left evaluated by value. Compaction never reaches an
       unread input. On copy the two prefix lengths advance together. */
    return plus25(F(-2,-1,0,1),F(0,-1,1),F(-2,0,-1,1))&&
           plus25(F(-1,-1,0,1),F(0,-1,1),F(-1,0,-1,1));
}
static bool transform(const Transfer *p,unsigned allowed){
    /* Local stacks disjoint by activation. Copies transport arena
       pointers and scalar IDs. No pointer to a stack is a field in
       any token. Argument expansion can only write ArgResult in
       the parent. Only success exposes that result to a later read. */
    if(p->parent_writes!=ArgResult||p->parent_writes&(ArgRaw|Input26Stack|Body|Macro|Hide))return false;
    if(!slices(p->argument_index)||!p->rank||p->rank!=1)return false;
    /* Work charged by 1 before the first recursive call. Nested
       substitution without a charge is restricted to the proper
       interior of VA_OPT. No matching nested VA_OPT is admitted.
       Lexicographic descent on remaining budget, then input length. */
    if(!plus25(F(-1,-1,1),F(-1,-1,1),F(0))||
       !plus25(F(-2,-1,0,1),F(-1,-1,1),F(-1,0,-1,1)))return false;
    /* Inductive generation of origins. Raw lines and builtins give
       S,D. Empty replacement produces MarkerMask; non-marker paste and
       successful stringify publish G. Everything else is transport.
       The fixed point is over sets, not a depth bound. */
    unsigned known=S|D,prior,actions=0;
    do{
        prior=known;
        for(unsigned a=0;a<Origins;a++)if(prior&(1u<<a)){
            unsigned x=1u<<a;
            for(unsigned j=0;j<Actions;j++){
                unsigned result=0;
                switch(j){
                case Reverse: case Pop: case StoreArg:case Emit:
                    if(x==MarkerMask)continue;
                    result=x;break;
                case Substitute:result=x|MarkerMask;break;
                case Paste:
                    for(unsigned b=0;b<Origins;b++)if(prior&(1u<<b)){
                        unsigned y=1u<<b;
                        if(x==MarkerMask)result|=y;
                        else if(y==MarkerMask)result|=x;
                        else result|=G;
                    }
                    break;
                case Stringify:result=G;break;
                case Rescan:result=x&Values;break;
                }
                if(result&~allowed)return false;
                known|=result;
                actions|=1u<<j;
            }
        }
    }while(known!=prior);
    if(p->origins!=known||actions!=(1u<<Actions)-1)return false;
    for(unsigned cached=0;cached<2;cached++)for(unsigned enter=0;enter<2;enter++)
    for(unsigned ok=0;ok<2;ok++){
        bool completed=cached||(enter&&ok);
        bool written=cached||enter; /* expanded=true even on a child failure */
        bool resume=cached||(written&&(ok||!p->guard));
        if(completed!=resume)return false;
    }
    return p->commit==G&&p->retained==Values;
}
static bool spelling_storage26(const Base26 *t,const Lexer26 *w,const Transfer *p){
    /* A formal old K may occur in raw argument, expansion result,
       definition, active input or output. Query inside S uses live
       file copy, G uses earlier arena bytes, D uses separated
       successful decimal prefix. No table address survives. */
    if(!text24(&t->p.parent,&t->p.join)||!step25(&t->p,&t->b)||
       !vector26(&w->pp,true)||!close26(&t->p,&t->b,w))return false;
    /* Two independent spelling observations need equal bytes even
       across decimal interning. A generated ID is already published.
       Replaceable array addresses never occur in either result. */
    for(unsigned o=0;o<3;o++){
        unsigned phases=0;
        for(unsigned g=0;g<2;g++)for(unsigned m=0;m<3;m++){
            const U25 *post=t->p.join.continuation[g][m];
            if(!continuation24(t->p.parent.arms+g,t->p.parent.lemma+g,post,m,!m))return false;
            for(unsigned bits=0;bits<4;bits++){
                unsigned key=bits>>1,other=bits&1;
                /* For S the bytes survive copying the file record.
                   G and D use stable arena backing after either arm. */
                unsigned next=o==Source?t->p.join.origin[4+2*other+key]:w->old_symbols[2*key+other];
                if(!(p->retained&(1u<<o))||next!=key)return false;
            }
            phases|=1u<<(3*g+m);
        }
        if(phases!=63)return false;
    }
    /* 1,used,size,n,spelled. For each unskipped token the first
       pass charges n+1; second uses <=n+1 and <=2n+1 after quote.
       MarkerMask is skipped in both. Free space before each write follows
       from that step's final bound by monotonicity. */
    Form u=F(0,-1,1),q=F(1,0,2,0,-1);
    if(!plus25(F(0,-1,1),u,F(0))||!plus25(F(2,0,2,0,-1),q,F(1)))return false;
    /* Check affine update by substitution for all combinations of
       space, copied byte and escape, plus both surrounding quotes. */
    for(int space=0;space<2;space++)for(int escape=0;escape<2;escape++){
        /* n bytes, k of them escaped, 0<=k<=n. */
        if(!plus25(F(1-space,-1,1),u,F(1-space))||
           !plus25(F(3-space,0,2,1,-1,-1),q,F(2-space,0,0,1,0,-1)))return false;
        if(1+escape>2)return false;
    }
    return (size_t)1048576*2+3<SIZE_MAX;
}
static int replay_origins27(const Base26 *t,const Lexer26 *w){
    Transfer a={Values|MarkerMask,Values,ArgResult,0,G,1,1};
    if(!transform(&a,Values|MarkerMask)||!spelling_storage26(t,w,&a))return 1;
    for(unsigned i=0;i<Origins;i++)if(transform(&a,(Values|MarkerMask)^(1u<<i)))return 1;
    Transfer bad=a;bad.parent_writes|=ArgRaw;
    if(transform(&bad,15))return 1;
    bad=a;bad.argument_index++;
    if(transform(&bad,15))return 1;
    bad=a;bad.guard=0;
    if(transform(&bad,15))return 1;
    bad=a;bad.commit=S;
    if(transform(&bad,15))return 1;
    puts("supplement\torigin closure under 8 operations\t4 origin classes\t8 refusals");
    puts("open\tmap every activating operand and intervening writer; decimal formatting; last use");
    return 0;
}
