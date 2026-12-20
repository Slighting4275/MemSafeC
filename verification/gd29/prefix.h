/* The stack is viewed top first. A word atom may stand for an arbitrary
   sequence. A reversal toggles direction on sequence atoms and reverses
   order. Singletons are fixed. Equal normal forms imply equal words for
   every substitution, including empty words. */
enum Atom {Old=1,Emitted,Suffix,Remaining,Replacement,One=10,Pop,Edited};
typedef struct {int v[12];unsigned n;} Word;
static Word unit29(int atom){return (Word){{atom},1};}
static Word cat29(Word x,Word y){
    NEED(x.n+y.n<=12);
    for(unsigned i=0;i<y.n;i++)x.v[x.n++]=y.v[i];
    return x;
}
static Word reverse29(Word w){
    Word a={};
    while(w.n){
        int i=w.v[--w.n];
        a.v[a.n++]=i>=One?i:-i;
    }
    return a;
}
static bool same29(Word a,Word b){
    return a.n==b.n&&!memcmp(a.v,b.v,sizeof *a.v*a.n);
}
static enum Reason stack29(unsigned initial,unsigned writes,bool rescan_forward,bool lose_pop){
    Word tail=unit29(Suffix),rest=unit29(Remaining),t=unit29(One);
    Word empty={},base=unit29(Old),emitted=unit29(Emitted);
    if(initial)empty=unit29(One);
    if(!same29(reverse29(empty),(Word){}))return History;
    /* count-i items copied. The next successful push copies exactly
       tokens[i-1], after all tokens[i..count). Same law for the
       rescan batch above the unconsumed portion of an older stack. */
    Word stock=cat29(reverse29(rest),reverse29(tail));
    Word pushed=rescan_forward?cat29(t,stock):cat29(stock,t);
    if(!same29(reverse29(pushed),cat29(t,cat29(tail,rest))))return Placement;
    Word top=unit29(Pop),old=cat29(base,emitted);
    /* The saved item is by value. Popping shortens the stack before
       the optional lookahead. On a classification failure append that
       value once. On a macro call no part of that call receives out. */
    for(unsigned mask=0;mask<64;mask++){
        bool id=mask&1,hit=mask&2,hidden=mask&4,fun=mask&8,more=mask&16,open=mask&32;
        bool macro=id&&hit&&!hidden&&(!fun||(more&&open));
        bool emit=!id||!hit||hidden||(fun&&(!more||!open));
        if(macro==emit)return Service;
        Word actual=old;
        if(!macro){
            if(writes>2)return Incomplete;
            for(unsigned i=0;i<writes;i++)actual=cat29(actual,lose_pop?unit29(Edited):top);
        }
        if(!same29(actual,emit?cat29(base,cat29(emitted,top)):old))
            return lose_pop?Placement:Incomplete;
    }
    return Valid;
}
/* Check the only outward pointer stores. Locals may contain a borrowed
   pointer. In particular substitution rebinds its data variable after
   the guarded expansion. Aggregate token stores carry only a hide link
   by the separate record check. */
static enum Reason pointer29(bool lose){
    int stores=0,returns=0;
    for(int i=0;i<total;i=tree[i].end){
        char name[64];
        NEED(sscanf(strstr(tree[i].row," sc_pp_")," %63s",name)==1);
        int a=lookup(name);
        if(a<0||a>=Internal)continue;
        for(int j=i+1;j<tree[i].end;j++){
            char ty[64];bool ret=node(j,"ReturnStmt ");
            if(!ret&&!(node(j,"BinaryOperator ")&&has29(j," '='")))continue;
            if(!quoted(tree[ret?j+1:j].row,ty)||!strchr(ty,'*'))continue;
            if(ret){
                returns++;
                if(a!=Find&&a!=Hide&&a!=Intersect&&a!=Union&&a!=Text&&a!=Slice)return Escape;
                continue;
            }
            unsigned r=region(a,j+1,true);
            if(r==Local)continue;
            int right=tree[j+1].end;
            if(a==Push&&r==1&&has29(j+1," ->data ")&&ref29(right,"'data'"))stores|=1;
            else if(a==Read&&r==64&&has29(j+1," '*'")&&ref29(j+2,"'closing_hide'")&&
                    has29(right+1," .hide ")&&!lose)stores|=2;
            else return Escape;
        }
    }
    printf("pointer\t%d returns\t%u outward store classes\n",returns,stores==3?2:0);
    return stores==3&&returns==10?Valid:Escape;
}
enum CacheState {Unused,Building,Ready,Poison,Stopped};
/* Reachable substitution heads, computed from calloc by closure under
   returning guarded calls. False paths propagate through the separately
   interpreted AST suffixes. No marked bit enters the initial set. */
static enum Reason cache29(const Proof27 *p,bool read_failed,bool discard_failed,
                          bool share,bool retire_early,bool report){
    unsigned heads=1u<<Unused,seen=0,prior;
    if(share||p->roots[1]==p->roots[0]||p->roots[1]==p->roots[2])return Owner;
    do{
        prior=heads;
        for(unsigned state=0;state<=Stopped;state++)if(prior&(1u<<state)){
            for(unsigned i=0;i<5;i++){
                Return27 q=p->path[i];
                if(q.hit!=(state==Ready))continue;
                unsigned k=q.hit?0:!q.entered?1:!q.returned?4:q.ok?2:3;
                enum CacheState current=state;
                if(q.entered){
                    if(current!=Unused)return FailedHit;
                    current=Building;
                    if(!q.returned)current=Stopped;
                    else current=q.ok?Ready:Poison;
                }
                bool live=current!=Stopped;
                if(q.leave!=q.returned||q.marked!=(current==Ready||current==Poison))return History;
                if(q.resume||(read_failed&&current==Poison)){
                    if(!live||retire_early)return Death;
                    if(current!=Ready)return FailedHit;
                    heads|=1u<<current;
                }else if(current==Poison&&!discard_failed)return Release;
                if(!(seen&(1u<<k))&&report)
                    printf("child\t%u\tstate %u\tmark %u\tconsume %u\treturn %u\n",
                           k,current,q.marked,q.resume,q.returned);
                seen|=1u<<k;
            }
        }
    }while(prior!=heads);
    return heads==((1u<<Unused)|(1u<<Ready))&&seen==31?Valid:History;
}
/* At an unpaid edge transfer only to a later point of the acyclic
   remainder. Macro -> Sub pays work before dispatch. Sub -> Sub pays
   a strict body interior. This check is separate from returning a
   well-formed replacement list. */
static enum Reason descent29(bool ignore_payment){
    unsigned edge[Internal]={};
    for(int i=0;i<ncall;i++){
        int a=calls[i].a,b=calls[i].b;
        if(b>=Internal||i==65||(i==81&&!ignore_payment))continue;
        edge[a]|=1u<<b;
    }
    for(int k=0;k<Internal;k++)for(int a=0;a<Internal;a++)
        if(edge[a]&(1u<<k))edge[a]|=edge[k];
    for(int a=0;a<Internal;a++)if(edge[a]&(1u<<a))return Circular;
    return Valid;
}
static void prefix29(const Proof27 *p){
    NEED(call(91,Expand,Push)&&call(96,Expand,Push)&&operand(96,"out. ")&&
         call(86,Macro,Push)&&call(53,Read,Push)&&call(65,Sub,Sub)&&call(81,Macro,Sub));
    int b=body29(" sc_pp_expand ");
    unsigned refs=0,sites=0;
    for(int i=b+1;i<tree[b].end;i++){
        if(node(i,"DeclRefExpr ")&&has29(i," 'out' "))refs++;
        if(node(i,"DeclRefExpr ")&&has29(i," 'sc_pp_push' "))sites++;
    }
    NEED(refs==1&&sites==2&&pointer29(false)==Valid&&descent29(false)==Valid);
    NEED(!stack29(0,1,false,false)&&!cache29(p,false,true,false,false,true));
    REJECT(stack29(1,1,false,false),History);
    REJECT(stack29(0,0,false,false),Incomplete);
    REJECT(stack29(0,2,false,false),Incomplete);
    REJECT(stack29(0,1,true,false),Placement);
    REJECT(stack29(0,1,false,true),Placement);
    REJECT(pointer29(true),Escape);
    REJECT(descent29(true),Circular);
    REJECT(cache29(p,true,true,false,false,false),FailedHit);
    REJECT(cache29(p,false,false,false,false,false),Release);
    REJECT(cache29(p,false,true,true,false,false),Owner);
    REJECT(cache29(p,false,true,false,true,false),Death);
}
