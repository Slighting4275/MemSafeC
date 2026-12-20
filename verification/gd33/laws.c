/* Free monoid with involutive reversal. Negative names reverse whole
   arbitrary words. Positive singleton names carry occurrence, token fields
   and retained dependencies, even when their spellings coincide. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gd29/vector.h"
#include "gd31/resource.h"
#include "gd31/frames.h"
#include "gd32/relation.h"
#define REQUIRE33(x) do{if(!(x)){fprintf(stderr,"law %d\n",__LINE__);exit(1);}}while(0)
enum Name {Tail=1,Segment,Consumed,Before,Emitted,Child,After,Head=16,Edited};
typedef struct {int s[16];unsigned n;} W;
static W one(int v){return (W){{v},1};}
static W cat(W a,W b){
    REQUIRE33(a.n+b.n<=16);
    for(unsigned i=0;i<b.n;i++)a.s[a.n++]=b.s[i];
    return a;
}
static W rev(W x){
    W y={};
    while(x.n){int t=x.s[--x.n];y.s[y.n++]=t>=Head?t:-t;}
    return y;
}
static bool same(W x,W y){return x.n==y.n&&!memcmp(x.s,y.s,x.n*sizeof(int));}
/* Physical array at a reverse push loop with suffix Z already processed
   is reverse(R) ++ reverse(Z). Next source position is immediately
   before Z. Covers both the seed R=epsilon and scheduling. */
static bool induction(bool swap,bool leak,bool repeat,bool edit){
    W t=one(Head),z=one(Segment),o=one(Before),e=one(Emitted);
    for(int remainder=0;remainder<2;remainder++){
        W r=remainder?one(Tail):(W){};
        W physical=rev(r);
        if(!same(rev(physical),r))return false;
        W partial=cat(physical,rev(z));
        W pushed=swap?cat(t,partial):cat(partial,t);
        if(!same(rev(pushed),cat(t,cat(z,r))))return false;
        W after=rev(cat(z,r));
        if(!same(pushed,cat(after,t)))return false;
        /* A consumed argument prefix is absent from the resumed
           physical word. A nested expansion writes only its cache. */
        W invocation=cat(one(Consumed),r);
        if(!same(rev(invocation),cat(physical,rev(one(Consumed)))))return false;
        W parent=cat(o,e),cache=cat(one(Child),one(After));
        if(leak)parent=cat(parent,cache);
        if(!same(parent,cat(o,e)))return false;
        if(!same(cat(parent,t),cat(o,cat(e,t))))return false;
        /* Empty compacted body edits only the new top, if any. */
        if(remainder){
            W updated=cat(physical,edit?t:one(Edited));
            if(!same(rev(updated),cat(one(Edited),r)))return false;
        }
        /* Fold one arbitrary batch position, including a nonempty O0.
           Values at j>0 are captured unchanged, j=0 takes a space edit. */
        for(unsigned first=0;first<2;first++){
            W done=first?(W){}:one(Consumed),captured=first?one(Edited):t;
            W prefix=cat(parent,done);
            W store=cat(prefix,captured);
            if(repeat)store=cat(store,captured);
            if(!same(cat(store,z),cat(parent,cat(done,cat(captured,z)))))return false;
        }
    }
    return true;
}
/* Partition the guarded pop by presence, lookup, hide, arity and
   lookahead. Evaluate the actual short circuit path before comparing
   with disjoint semantic cases. No peek is enabled on an empty tail. */
static void paths(void){
    unsigned all=0;
    for(unsigned b=0;b<256;b++){
        bool ok=b&1,nonempty=b&2,identifier=b&4,found=b&8,hidden=b&16,
             function=b&32,rest=b&64,paren=b&128;
        unsigned op=0;
        if(nonempty&&ok){
            bool m=identifier&&found;
            op=m&&!hidden&&(!function||(rest&&paren))?2:1;
        }
        unsigned want=!ok||!nonempty?0:!identifier||!found||hidden?1:
            !function?2:!rest||!paren?1:2;
        REQUIRE33(op==want);all|=1u<<op;
    }
    REQUIRE33(all==7);
    /* 0<k<=floor(SIZE_MAX/88). Monotone positive product, so the
       maximum upper endpoint suffices for every pop, capture and peek. */
    size_t q=SIZE_MAX/88,end;
    REQUIRE33(q&& !ckd_mul(&end,q,88)&&end-88==(q-1)*88);
    REQUIRE33(arithmetic((Plan){16,2,2},(Layout){88,8})==Valid&&reason[Valid]);
    REQUIRE33(single((Step){1,1,1,true,true,true,true,false})==Valid);
}
/* Lift earlier projections for returning X. The descriptor carries the
   entry prefix, the bit records only this fresh child's additions. */
static void project(void){
    FILE *f=fopen("build/gd32/joint.cert","r");REQUIRE33(f);
    bool known[Limit+1]={};known[Limit]=true;
    unsigned a,b,c,line,n=0,failed=0,seed=0,classes=0;
    while(fscanf(f,"%u%u%u%u",&a,&b,&c,&line)==4){
        REQUIRE33(a<=Limit&&b<=Limit&&c<Limit&&known[a]&&known[b]&&!known[c]);
        State z=decode(c);REQUIRE33(key(z)==c);
        if(a==Limit){REQUIRE33(b==Limit&&z.q==Start&&!z.w&&!line);seed++;}
        if(z.c>=BadEmpty){REQUIRE33(z.q==No);failed++;}
        if(z.f==X&&a!=Limit){
            State x=decode(a);REQUIRE33(x.f==X);
            if(b!=Limit){
                State y=decode(b);
                REQUIRE33(y.f==M&&y.q>=Yes&&x.q==Loop&&z.w==x.w);
                REQUIRE33(z.q==(y.q==Yes?Loop:y.q));
            }else if(line==600&&z.q==Loop)REQUIRE33(z.w);
            else REQUIRE33(z.w==x.w);
        }
        if(z.f==Arg&&z.q>=Yes){
            if(z.in){REQUIRE33(z.q==Yes&&z.c==z.in);classes|=1;}
            else if(z.q==Stop)classes|=16;
            else if(z.c==Virgin){REQUIRE33(z.q==No&&line==413);classes|=2;}
            else{
                REQUIRE33(b<Limit&&line==416);
                State x=decode(b);
                REQUIRE33(x.f==X&&x.q==z.q&&z.c==(z.q==Yes?Empty:BadEmpty)+x.w);
                classes|=z.q==Yes?4:8;
            }
        }
        known[c]=true;n++;
    }
    REQUIRE33(feof(f)&&!ferror(f)&&!fclose(f)&&seed==11&&n==127&&failed==6&&classes==31);
    /* Validate all enabled instances as well as the chosen witnesses. */
    void checkprojection33(Clause);
    clauses(checkprojection33,Clean);
}
void checkprojection33(Clause c){
    if(c.x==Limit)return;
    State x=decode(c.x),z=decode(c.z);
    if(x.f==X){
        REQUIRE33(z.w==(x.w||(c.line==600&&z.q==Loop)));
        if(c.y!=Limit){
            State m=decode(c.y);
            REQUIRE33(m.f==M&&z.q==(m.q==Yes?Loop:m.q));
        }
    }
    if(x.f==Arg&&c.y!=Limit){
        State y=decode(c.y);
        REQUIRE33(y.f==X&&z.q==y.q);
        if(y.q!=Stop)REQUIRE33(z.c==(y.q==Yes?Empty:BadEmpty)+y.w);
    }
}
static void ownership(void){
    /* One point in a popped element. Return its loan before any
       replacement. One arbitrary surviving observer can be a file,
       symbol, hide, descriptor, or a forbidden vector interior. */
    for(size_t k=1;k<=6;k++){
        Object31 o={1,1,176,176,88,8,Token31};
        View31 slot={{1,1,88,88},{Head,1}},other=slot;
        REQUIRE33(!apply31(&o,(Action31){.op=Read31,.operand=slot},&other,1,nullptr,0));
        Cell31 sum;
        REQUIRE33(join31(other.cell,slot.cell,&sum)&&sum.share==2&&!join31(sum,slot.cell,&sum));
        View31 all={{1,1,0,176},{Head,2}};
        Ref31 ref={k,1,0,1};
        Action31 move={Move31,all,true,2,352};
        REQUIRE33(apply31(&o,move,&other,1,&ref,1)==Retire31);
        enum Error31 got=apply31(&o,move,nullptr,0,&ref,1);
        if(k==1){REQUIRE33(got==Escape31);continue;}
        REQUIRE33(!got&&access31(o,slot,false)==Stale31);
        slot.range.event=2;REQUIRE33(!access31(o,slot,false));
        all.range.event=2;all.range.bytes=352;
        Action31 drop={.op=Drop31,.operand=all,.authority=true};
        REQUIRE33(!apply31(&o,drop,nullptr,0,&ref,1)&&!o.owner);
        REQUIRE33(apply31(&o,drop,nullptr,0,&ref,1)==Stale31);
    }
}
#include "source.h"
void laws33(void){
    bind33();
    project();paths();ownership();
    REQUIRE33(induction(false,false,false,false));
    REQUIRE33(!induction(true,false,false,false)&&!induction(false,true,false,false)&&
              !induction(false,false,true,false)&&!induction(false,false,false,true));
    puts("projection\t127 facts\t11 starts\t6 failures\t5 outcomes");
    puts("conditional\treverse pushes, pop and ordered emission under represented macro and lifetime premises");
}
