#define GD28_IMPORT_PASTE
#include "gd28/paste.c"
#include "gd27_directive.h"
#include "gd27_wire.h"
#include "gd27_induction.h"
#include "gd30/scanner.h"
#include "gd30/frame.h"
#include "gd30/ownership.h"
#define Length Length29
#define Owner Owner29
#include "gd29/vector.h"
#undef Owner
#undef Length
#include "resource.h"
#include "frames.h"
#include "induction.h"
bool source31(void);
bool frames27(const Proof27 *);
#define ENSURE31(x) do{if(!(x)){fprintf(stderr,"GD31 failed line %d\n",__LINE__);exit(2);}}while(0)
#define BAD31(x,e) do{ENSURE31((x)==(e));puts("reject\t" #x "\t" #e);}while(0)
typedef struct {unsigned di,du,pi,pu,a,b,cut[5],origins[3];} Proposal31;
static Proposal31 read31(void){
    FILE *f=fopen("build/gd31/heap.cert","rb");
    ENSURE31(f);
    Proposal31 p;
    unsigned index;
    ENSURE31(fscanf(f,"fold %1u %1u %1u %1u %1u %1u\n",&p.di,&p.du,&p.pi,&p.pu,&p.a,&p.b)==6);
    for(unsigned i=0;i<5;i++)
        ENSURE31(fscanf(f,"cut %1u %1u\n",&index,&p.cut[i])==2&&index==i);
    for(unsigned i=0;i<3;i++)ENSURE31(fscanf(f,"origins %2u\n",&p.origins[i])==1);
    ENSURE31(fgetc(f)==EOF&&!ferror(f)&&!fclose(f));
    return p;
}
/* One arbitrary slot of the folded prefix has an origin tag. Interned
   includes stringification and previous pastes. An operator is a bit
   on a body token, separate from a placemarker. */
enum {File31=1,Decimal31=2,Empty31=4,Key31=8};
static unsigned product31(unsigned l,unsigned r){
    if(l==Empty31)return r;
    if(r==Empty31)return l;
    return Key31;
}
static enum Error31 verify31(Proposal31 p){
    for(unsigned i=0;i<5;i++)if(p.cut[i]!=1)return Path31;
    /* Independently interpret the two increments from source30.
       Invariant i = a*used + b*successful_pastes. Both counters
       start at zero. Base admits every length, including zero. */
    if(p.di!=1||p.du!=1||p.pi!=2||p.pu!=0)return BadFold31;
    if(!p.a||p.di!=p.a*p.du||p.pi!=p.a*p.pu+p.b)return Induction31;
    /* Coordinates 1, used, i, n. For a plain step the destination
       ends before i+1. For paste the right read is below n. The gap
       grows by two and n-i strictly decreases on both back edges. */
    if(!plus25(F(-1,-1,0,1),F(0,-1,1),F(-1,0,-1,1))||
       !plus25(F(-2,-1,0,1),F(0,-1,1),F(-2,0,-1,1))||
       !plus25(F(2,-1,1),F(0,-1,1),F(2)))return Range31;
    unsigned old=0;
    for(unsigned n=0;n<3;n++){
        unsigned image=File31|Decimal31|Empty31;
        for(unsigned l=1;l<=Key31;l*=2)if(old&l){
            image|=l|Key31; /* copy or stringize */
            for(unsigned r=1;r<=Key31;r*=2)if(old&r)image|=product31(l,r);
        }
        if(image!=p.origins[n]||(n==2&&old!=image))return Missing31;
        old=image;
    }
    return Good31;
}
/* Defunctionalized single-cell frame step. The five zones are the
   earlier prefix, left, dead gap, operator and right, with the untouched
   tail as a sixth zone. Omit empty zones. Both callers instantiate the
   very same quantified resource split. */
static enum Error31 folded31(const Base26 *t,const Lexer26 *w,unsigned token_set,
                             enum Error31 fault,unsigned *cases){
    if(fault==Effect31){
        Object31 unknown={};
        return apply31(&unknown,(Action31){.op=Unknown31},nullptr,0,nullptr,0);
    }
    for(unsigned caller=0;caller<2;caller++)
    for(unsigned l=1;l<=Key31;l*=2)for(unsigned r=1;r<=Key31;r*=2)
    for(unsigned membership=0;membership<4;membership++){
        if(!(l&token_set)||!(r&token_set))return Missing31;
        /* At one arbitrary coordinate join the two half views of
           the left capture. Other index classes are disjoint by the
           inequalities in verify31 and the permutation lemma. */
        size_t owner=caller+1;
        Object31 v={owner,3,88,88,88,8,Token31};
        Ref31 slot={owner,3,0,88};
        View31 half={slot,{l,1}},full={slot,{l,2}};
        View31 pieces[]={half,half};
        if(fault==Alias31)pieces[1].cell.value=l+1;
        if(combine31(v,pieces,2))return Alias31;
        Cell31 restored;
        if(!join31(half.cell,half.cell,&restored)||restored.share!=2)return Permission31;
        if(fault==NoWrite31)full=half;
        if(apply31(&v,(Action31){.op=Store31,.operand=full},nullptr,0,nullptr,0))return NoWrite31;
        bool left=membership&1,right=membership&2;
        unsigned produced=l==Empty31?r:r==Empty31?l:Key31;
        bool hide=l==Empty31?right:r==Empty31?left:left&&right;
        if(l!=Empty31&&r!=Empty31){
            /* Both text() calls can query in sequence. Transport the
               first borrowed key through the second lookup. On a
               successful scan the output retains a symbol, no table
               pointer. Scanner failures return without a fold edge. */
            for(unsigned grow=0;grow<2;grow++)for(unsigned move=0;move<3;move++)
            for(unsigned prior=0;prior<2;prior++){
                Frame30 h={Durable30|Text30,Parent30|History30|Hides30,1,1,prior,left};
                if(query30(t,w,&h,Text30,grow,move,Clean30))return Inverse31;
                if(h.old!=prior||h.bucket!=1+grow||h.entry!=1+(move==2))return Inverse31;
                if(fault==Inverse31&&grow)h.bucket=1;
                if(h.bucket!=1+grow)return Inverse31;
                if(fault==Escape31)h.borrow|=Text30;
                if(retire30(&h,Text30))return Escape31;
                if(h.live!=Durable30||(h.borrow&~h.live))return Escape31;
            }
            if(fault==WrongWord31)hide=false;
        }
        if(produced!=product31(l,r)||!(produced&token_set)||
           hide!=((l==Empty31||left)&&(r==Empty31||right)&&
                  (l!=Empty31||r!=Empty31||right)))return WrongWord31;
        (*cases)++;
    }
    return Good31;
}
/* Bounded work is a production counter, not a bound on proof search.
   Match the three publication sites to optional, argument and single
   source. For a batch use a free prefix and an arbitrary next element. */
static enum Error31 construction31(enum Error31 fault){
    if(!reason[Valid])return Missing31;
    if(!arithmetic((Plan){16,2,2},(Layout){88,8})){
        Step capture={1,1,1,true,true,true,true,false};
        if(single(capture))return BadFold31;
    }else return Range31;
    for(unsigned origin=0;origin<3;origin++)for(unsigned mask=0;mask<64;mask++){
        bool child=mask&1,charge=mask&2,grow=mask&4,allocated=mask&8,first=mask&16,lead=mask&32;
        bool active=origin==2||child;
        bool stop=active&&charge&&grow&&!allocated;
        bool append=active&&charge&&!stop;
        bool resume=append||(fault==Partial31&&!stop);
        if(resume&&!append)return Partial31;
        if(!resume)continue;
        Seq30 prefix=seq30(Prefix30),next=seq30(First30),unread=seq30(Rest30);
        Seq30 expected=concat30(prefix,concat30(next,unread));
        Seq30 actual=concat30(prefix,next);
        if(fault==WrongWord31)actual=concat30(next,prefix);
        if(!eq30(concat30(actual,unread),expected))return WrongWord31;
        /* First batch member overrides leading space, never changes
           origin. Untouched suffix stays under its own allocation. */
        for(unsigned previous=0;previous<2;previous++){
            bool gap=previous;
            if(first||origin==2)gap=lead;
            if(gap!=((origin==2||first)?lead:previous))return BadFold31;
        }
    }
    /* 1, first, i, count. Accepted VA_OPT close has first<=i<count.
       Thus i-first is a strict subproblem even for empty interiors. */
    if(!plus25(F(-1,1,-1,1),F(-1,0,-1,1),F(0,1)))return Induction31;
    return Good31;
}
/* First conditional frame for ifdef/ifndef. Comparison names are
   borrowed from the current immutable spelling store. No service
   mutates it on this branch. */
static bool first_directive31(const Base26 *t){
    for(unsigned order=0;order<6;order++){
        if(t->states[order].count!=5)return false;
        for(unsigned kind=0;kind<2;kind++)for(unsigned sym=0;sym<3;sym++)
        for(unsigned present=0;present<2;present++){
            const char *d=kind?"ifndef":"ifdef";
            bool found=false;
            if(present)for(unsigned j=1;j<=2;j++)if(sym==j){found=true;break;}
            bool stored=present&&(d[2]=='n'?!found:found);
            if(stored!=(present&&(kind?!sym:!!sym)))return false;
        }
    }
    /* 1,line_start,line_end,n. When the operand is fetched it is
       strictly inside the raw allocation. The empty stack has room. */
    return plus25(F(-2,-1,0,1),F(-2,-1,1),F(0,0,-1,1));
}
int main(void){
    Base26 t={};Lexer26 w;Route26 r;Proof27 h;
    binary24("build/tests/gd26_lexer.cert",&w,sizeof w);
    binary24("build/tests/gd26_route.cert",&r,sizeof r);
    binary24("build/tests/gd27_child.cert",&h,sizeof h);
    ENSURE31(source31()&&base26(&t)&&decode26(&w)&&!lexer26(&t,&w,w.writes));
    ENSURE31(!downstream26(&t,&w,&r)&&frames27(&h)&&!prove27(&h,&w,&r));
    ENSURE31(!replay_origins27(&t,&w)&&!replay_directive27(&t,&w,&r)&&refuse27(&h,&w,&r));
    ENSURE31(dynamic26(&t.p,&w)&&pasted(&t,&w,0)&&!scanner30(&t,&w,Clean30,false));
    ENSURE31(!frame30(&h,&w,Clean30,false)&&!rescan30(Clean30,false)&&!outcomes30(&h,Clean30,false));
    ENSURE31(first_directive31(&t)&&!ranges31()&&!cache31(&h));
    Proposal31 p=read31(),b=p;
    ENSURE31(!verify31(p)&&!construction31(Good31));
    unsigned n=0;
    ENSURE31(!folded31(&t,&w,p.origins[2],Good31,&n)&&n==128);
    printf("invariant\ti=%u*used+%u*pastes\torigins=%u\tjoins=%u\n",p.a,p.b,p.origins[2],n);
    puts("first ifdef/ifndef\t72 partitions\troot dictionary");
    b.a++;BAD31(verify31(b),Induction31);
    b=p;b.pu++;BAD31(verify31(b),BadFold31);
    b=p;b.cut[3]=0;BAD31(verify31(b),Path31);
    b=p;b.origins[1]&=7;BAD31(verify31(b),Missing31);
    BAD31(construction31(Partial31),Partial31);
    BAD31(construction31(WrongWord31),WrongWord31);
#define FOLD31(e) BAD31(folded31(&t,&w,15,e,&n),e)
    FOLD31(Alias31);FOLD31(NoWrite31);FOLD31(WrongWord31);
    FOLD31(Inverse31);FOLD31(Effect31);FOLD31(Escape31);
    puts("conditional\tactual recursive sources and shared histories required\tB=open\tC=open");
    return ferror(stdout);
}
