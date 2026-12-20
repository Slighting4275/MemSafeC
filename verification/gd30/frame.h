/* Top-first logical input vs bottom-first allocation. A sequence
   variable can be any finite word. The first token is split off only
   for a nonempty sequence. */
typedef struct {int a[12];unsigned n;} Seq30;
enum { Rest30=1, Body30, Prefix30, First30=8, Next30, Gap30 };
static Seq30 seq30(int v){return (Seq30){{v},1};}
static Seq30 concat30(Seq30 x,Seq30 y){
    if(x.n+y.n>12)exit(3);
    for(unsigned j=0;j<y.n;j++)x.a[x.n++]=y.a[j];
    return x;
}
static Seq30 rev30(Seq30 x){
    Seq30 r={};
    while(x.n){
        int a=x.a[--x.n];
        r.a[r.n++]=a>=First30?a:-a;
    }
    return r;
}
static bool eq30(Seq30 a,Seq30 b){
    return a.n==b.n&&!memcmp(a.a,b.a,a.n*sizeof(int));
}
/* Independent single-element specification of compaction. Observe
   membership of arbitrary K, including shared lists and K=name. */
static enum Fault30 compact30(enum Fault30 fault){
    if(!lists(0))return Hide30;
    for(unsigned bits=0;bits<1024;bits++){
        bool marker=bits&1,first=bits&2,space=bits&4,gap=bits&8,lead=bits&16;
        bool fun=bits&32,name=bits&64,closing=bits&128,self=bits&256,sub=bits&512;
        bool carried=gap|space;
        bool base=fun?(name&&closing):name;
        bool pushed=base||self;
        bool result=pushed||(fault!=Hide30&&sub);
        if(marker){
            if(carried!=!!(space||gap))return Order30;
            continue;
        }
        if(result!=(sub||self||(name&&(!fun||closing))))return Hide30;
        if((first?lead:carried)!=((first&&lead)||(!first&&(space||gap))))return Order30;
    }
    /* 1,used,i,n. At a retained item the write to used is to
       an initialized slot at most i, after capture. A marker leaves
       used unchanged. For paste, i+1<n and 1<=used<=i. */
    if(!plus25(F(-1,-1,0,1),F(0,-1,1),F(-1,0,-1,1))||
       !plus25(F(1,-1,1),F(0,-1,1),F(1))||
       !plus25(F(-2,-1,0,1),F(0,-1,1),F(-2,0,-1,1)))return Order30;
    return Clean30;
}
static enum Fault30 rescan30(enum Fault30 fault,bool report){
    enum Fault30 e=compact30(fault);
    if(e)return e;
    /* Loop step. Before copying i-1, S holds rev(remainder) then
       rev(body[i..used)). Reverse append is injective on words. */
    Seq30 tail=seq30(Body30),rest=seq30(Rest30),one=seq30(First30);
    Seq30 old=concat30(rev30(rest),rev30(tail));
    Seq30 store=fault==Order30?concat30(one,old):concat30(old,one);
    if(!eq30(rev30(store),concat30(one,concat30(tail,rest))))return Order30;
    unsigned exits=0;
    for(unsigned bits=0;bits<64;bits++){
        bool ok=bits&1,body=bits&2,more=bits&4,lead=bits&8,space=bits&16,move=bits&32;
        Seq30 remaining=more?concat30(seq30(Next30),rest):(Seq30){};
        Seq30 physical=rev30(remaining);
        if(!ok){
            /* The right operand of && is false even if input.len is
               nonzero. No rollback is required or inferred. */
            exits|=1;continue;
        }
        if(!body&&more){
            bool edit=space|lead;
            if(edit)physical.a[physical.n-1]=Gap30;
            if(space||lead)remaining.a[0]=Gap30;
        }
        Seq30 expected=remaining;
        if(body){
            physical=concat30(physical,rev30(concat30(one,tail)));
            expected=concat30(concat30(one,tail),remaining);
        }
        unsigned current=1+(body&&move);
        unsigned read=fault==Generation30?1:current;
        if(read!=current)return Generation30;
        if(!eq30(rev30(physical),expected))return Order30;
        if(!physical.n){
            if(fault==Pop30)return Pop30;
            exits|=2;continue;
        }
        int popped=physical.a[--physical.n];
        if(popped!=expected.a[0])return Pop30;
        expected.n--;
        memmove(expected.a,expected.a+1,sizeof(int)*expected.n);
        if(!eq30(rev30(physical),expected))return Order30;
        exits|=body?4:8;
    }
    /* n>0 and n<=c imply n-1<c. Element extent then follows
       from X01's allocation bound. */
    if(exits!=15||!plus25(F(0,-1,1),F(0,-1,1),F(0)))return Pop30;
    if(report)puts("rescan\tcompaction=1024\tguard=64\tfailed,exit,scheduled,remainder\tconditional on inputs");
    return Clean30;
}
/* A path is a sequence of complete store events, followed by either
   a return or an interrupted operation. Compute its least abstraction
   from empty, including the distinction between a poisoned cache and
   a completed cache on subsequent calls. */
static enum Fault30 outcomes30(const Proof27 *p,enum Fault30 fault,bool report){
    enum { Vacant, Prefix, Complete, Failed, Denied, Terminal, Count };
    unsigned reachable=1u<<Vacant,previous;
    do{
        previous=reachable;
        for(int i=0;i<Count;i++)if(previous&(1u<<i)){
            if(i==Vacant)reachable|=1u<<Denied;
            if(i==Vacant||i==Prefix){
                reachable|=1u<<Terminal; /* input/output growth refusal */
                reachable|=1u<<Complete; /* guard false with ok */
                reachable|=1u<<Failed;   /* macro diagnostic */
                reachable|=1u<<Prefix;   /* ordinary append */
            }
        }
    }while(previous!=reachable);
    unsigned seen=0;
    for(int i=Complete;i<=Terminal;i++)if(reachable&(1u<<i)){
        bool enter=i!=Denied,returned=enter&&i!=Terminal,ok=i==Complete;
        if(i==Failed&&fault==Cache30)ok=true;
        Return27 q={0,enter,returned,ok,returned,ok,returned};
        for(unsigned j=0;j<5;j++)if(!memcmp(&p->path[j],&q,sizeof q))seen|=1u<<j;
        if(i==Failed&&q.resume)return Cache30;
        if(i==Complete){
            Return27 hit={1,0,0,1,1,1,0};
            if(!memcmp(p->path,&hit,sizeof hit))seen|=1;
        }
    }
    if(report)printf("cache\tstates=%x\treturns=%x\tconditional on child step relation\n",reachable,seen);
    return seen==31?Clean30:Cache30;
}
