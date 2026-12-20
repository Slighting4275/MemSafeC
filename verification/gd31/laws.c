#include "resource.h"
#include "frames.h"
#include <stdio.h>
#include <stdlib.h>
#define REQUIRE31(x) do{if(!(x)){fprintf(stderr,"resource law %d\n",__LINE__);exit(1);}}while(0)
/* Independent denotation. An assertion demands zero, one or both of two
   indistinguishable tickets at this point. Enumerate concrete assignments
   of tickets and the current value, without using the join algorithm. */
static unsigned bits(unsigned m){return (m&1)+(m>>1);}
static bool accepts(Cell31 v,unsigned m,unsigned value){
    return bits(m)==v.share&&(!m||value==v.value);
}
static bool models(Cell31 a,Cell31 b,Cell31 c,Cell31 *z){
    for(unsigned m=0;m<4;m++)for(unsigned n=0;n<4;n++)for(unsigned p=0;p<4;p++){
        if((m&n)||(m&p)||(n&p))continue;
        for(unsigned key=0;key<3;key++){
            if(accepts(a,m,key)&&accepts(b,n,key)&&accepts(c,p,key)){
                *z=(Cell31){key,bits(m|n|p)};
                return true;
            }
        }
    }
    return false;
}
static bool equal(Cell31 a,Cell31 b){
    return a.share==b.share&&(!a.share||a.value==b.value);
}
int main(void){
    Cell31 d[7]={};
    for(int k=0;k<6;k++)d[k+1]=(Cell31){k%3,1+k/3};
    unsigned triples=0,frames=0;
    for(int i=0;i<7;i++)for(int j=0;j<7;j++)for(int k=0;k<7;k++){
        Cell31 a=d[i],b=d[j],c=d[k],x,y,z,t;
        REQUIRE31(join31(a,d[0],&t)&&equal(a,t));
        bool ab=join31(a,b,&x);
        REQUIRE31(ab==join31(b,a,&y)&&(!ab||equal(x,y)));
        bool ok=models(a,b,c,&z);
        REQUIRE31(ok==(ab&&join31(x,c,&t))&&(!ok||equal(z,t)));
        REQUIRE31(ok==(join31(b,c,&y)&&join31(a,y,&t))&&(!ok||equal(z,t)));
        triples++;
        if(!ab)continue;
        /* Independent machine action at one location. A read observes
           the old value. A store replaces it and preserves the frame. */
        if(a.share)REQUIRE31(x.value==a.value);
        if(a.share==2){
            Cell31 after={c.value,2};
            REQUIRE31(!b.share&&models(after,b,d[0],&t)&&equal(t,after));
            REQUIRE31(join31(after,b,&z)&&equal(t,z));
        }
        frames++;
    }
    /* Independent linear retirement authority. */
    for(unsigned a=0;a<2;a++)for(unsigned b=0;b<2;b++)for(unsigned c=0;c<2;c++){
        bool left=a+b<=1&&(a+b)+c<=1,right=b+c<=1&&a+(b+c)<=1;
        REQUIRE31(left==right&&left==(!(a&&b)&&!(b&&c)&&!(a&&c)));
    }
    Object31 v={1,3,176,176,88,8,Token31};
    View31 a={{1,3,0,88},{5,1}},b={{1,3,88,88},{6,2}};
    Action31 op={.op=Read31,.operand=a};
    REQUIRE31(!apply31(&v,op,&a,1,nullptr,0));
    REQUIRE31(apply31(&v,op,(View31[]){a,a},2,nullptr,0)==Overlap31);
    op.op=Store31;
    REQUIRE31(apply31(&v,op,&b,1,nullptr,0)==NoWrite31);
    op.operand.cell.share=2;
    REQUIRE31(!apply31(&v,op,&b,1,nullptr,0));
    REQUIRE31(apply31(&v,op,&a,1,nullptr,0)==Overlap31);
    REQUIRE31(apply31(&v,op,&b,1,&a.range,1)==Escape31);
    op.op=Move31;op.authority=true;op.next=4;op.size=352;
    REQUIRE31(apply31(&v,op,nullptr,0,nullptr,0)==Retire31);
    op.operand.range.bytes=176;
    REQUIRE31(apply31(&v,op,&b,1,nullptr,0)==Retire31);
    REQUIRE31(apply31(&v,op,nullptr,0,&a.range,1)==Escape31);
    REQUIRE31(!apply31(&v,op,nullptr,0,nullptr,0)&&v.initialized==176);
    REQUIRE31(access31(v,b,false)==Stale31);
    b.range.event=4;
    REQUIRE31(!access31(v,b,false));
    b.range.start=176;
    REQUIRE31(access31(v,b,false)==Uninit31);
    op.operand.range=(Ref31){1,4,0,352};op.op=Drop31;
    op.authority=false;
    REQUIRE31(apply31(&v,op,nullptr,0,nullptr,0)==Retire31);
    op.authority=true;
    REQUIRE31(!apply31(&v,op,nullptr,0,nullptr,0));
    REQUIRE31(apply31(&v,op,nullptr,0,nullptr,0)==Stale31);
    puts("model witness\t[0,88) + [0,88) after full store conflicts\ttwo half reads permitted");
    puts("model witness\tsame owner, event 3 after move to 4 refused\tretained interior blocks retirement");
    printf("pointwise\ttriples=%u\tframes=%u\tretirement=8\n",triples,frames);
    return ferror(stdout);
}
