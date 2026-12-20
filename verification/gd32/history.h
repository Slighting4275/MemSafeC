#define GD28_IMPORT_PASTE
#include "gd28/paste.c"
#include "gd30/scanner.h"
#include "gd31/resource.h"
#include "gd31/frames.h"
bool placement_source(void);
#define DEMAND(x) do{if(!(x)){fprintf(stderr,"GD32 judgment %d\n",__LINE__);exit(1);}}while(0)
/* Pointwise representation for an arbitrary slot u and positive ID k.
   Published prefix 1..p. Inverse(u,k) iff old bucket u names k.
   Barrier(k,u) iff u occurs strictly between the home and position
   of k in cyclic probe order, including home if it differs from position.
   The first-vacancy rule supplies the barrier for the next placement.
   Same insertion lemma applies at migration p=id-1 and at vacancy p=C. */
static bool place(unsigned fault,unsigned *count){
    unsigned seen=0;
    for(unsigned source=0;source<2;source++)
    for(unsigned relation=0;relation<3;relation++) /* old, new, later */
    for(unsigned b=0;b<128;b++){
        bool at=b&1,occupied=b&2,same=b&4,position=b&8;
        bool before=b&16,scanned=b&32,present=b&64;
        if(present!=(relation==0))continue;
        if(position!=same||(same&&(!occupied||!present)))continue;
        if(before&&(!present||position||!occupied))continue;
        if(at&&occupied)continue;
        if(scanned&&(!occupied||at))continue;
        bool named_after=at?(relation==(fault==1?0u:1u)):same;
        bool full_after=at||((fault!=2)&&occupied);
        bool installed=relation<=1;
        bool mapped=relation==0?position:relation==1&&at;
        bool required=relation==0?before:relation==1&&scanned;
        if(fault==3&&at&&relation==1)required=true;
        if(named_after!=(installed&&mapped)||(named_after&&!full_after)||
           (required&&(!installed||mapped||!full_after)))return false;
        if(!at&&named_after!=same)return false;
        seen|=1u<<(source*3+relation);(*count)++;
    }
    return seen==63;
}
/* Cyclic walk. For start position h and distance d<b, h+d<2b.
   The two branches of reduction are h+d and h+d-b. For d<e<b
   either both use the same branch, or h+d > h+e-b. Hence b
   visits are distinct. With p<b, p+1 occupied visits are impossible. */
static bool cycle(void){
    /* coordinates 1 h d e b. */
    if(!plus25(F(-2,-1,-1,0,2),F(-1,-1,0,0,1),F(-1,0,-1,0,1))||
       !plus25(F(-1,0,1,-1,1),F(-1,0,0,-1,1),F(0,0,1)))return false;
    for(uint64_t b=512;b<=UINT32_MAX;b*=2){
        if(2*b-2>UINT32_MAX||((uint32_t)b&((uint32_t)b-1)))return false;
        if(((2*b-2)&(b-1))!=b-2)return false;
    }
    return true;
}
/* Separate storage effects from logical placement. Earlier keys are
   projected at a free position. The inverse and barrier lemmas justify
   keeping their IDs even after the physical bucket object changes. */
static bool transfer(const Base26 *t,const Lexer26 *w,unsigned fault,unsigned *n){
    for(unsigned family=0;family<3;family++)for(unsigned oldbit=0;oldbit<2;oldbit++)
    for(unsigned grow=0;grow<2;grow++)for(unsigned m=0;m<3;m++){
        if(m==2&&grow)continue;
        Object31 b={1,1,2048,2048,4,4,Bucket31};
        Object31 e={2,1,6144,6144,24,8,Entry31};
        Ref31 independent[]={{3,1,0,1},{4,1,0,16}};
        unsigned source=family==0?Text30:family==1?Copy30:Decode30;
        Frame30 v={Durable30|source,Parent30|History30|Hides30,1,1,oldbit,1};
        if(query30(t,w,&v,source,grow,m,Clean30))return false;
        if(grow){
            /* The old table is retired after population of its successor.
               The allocation event is relative to this owner. */
            View31 all={{1,1,0,2048},{1,2}};
            if(fault==4)independent[0].owner=1;
            if(apply31(&b,(Action31){Drop31,all,true,0,0},nullptr,0,independent,2))return false;
            b=(Object31){1,2,4096,4096,4,4,Bucket31};
            if(access31(b,all,false)!=Stale31)return false;
        }
        if(m==2){
            View31 all={{2,1,0,6144},{2,2}};
            if(fault==5)independent[1].owner=2;
            if(apply31(&e,(Action31){Move31,all,true,2,12288},nullptr,0,independent,2))return false;
            if(access31(e,all,false)!=Stale31)return false;
        }
        if(fault==6&&grow)v.bucket=1;
        if(v.bucket!=b.event||v.entry!=e.event||v.old!=oldbit||retire30(&v,source))return false;
        (*n)++;
    }
    return true;
}
