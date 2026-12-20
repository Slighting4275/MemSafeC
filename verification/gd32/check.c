#include "history.h"
#include "gd27_wire.h"
#include "gd30/frame.h"
#define Owner Owner29
#define Length Length29
#include "gd29/vector.h"
#undef Owner
#undef Length
bool cache32(void);
bool boundary32(void);
#include "word.h"
#include "replay.h"
#include "lifetime.h"

int main(void){
    Base26 t={};Lexer26 w;unsigned p=0,n=0;
    binary24("build/tests/gd26_lexer.cert",&w,sizeof w);
    DEMAND(boundary32()&&base26(&t)&&decode26(&w)&&!lexer26(&t,&w,w.writes));
    for(int j=0;j<6;j++)DEMAND(represented25(&t.p.source,t.states+j));
    DEMAND(!replay_origins27(&t,&w));
    DEMAND(!scanner30(&t,&w,Clean30,false)&&pasted(&t,&w,0)&&cycle()&&thresholds30());
    DEMAND(place(0,&p)&&transfer(&t,&w,0,&n)&&n==30);
    printf("inverse\t6 roots\t%u point classes\t%u storage classes\n",p,n);
    for(unsigned j=1;j<=6;j++){
        unsigned a=0;
        DEMAND(!(j<=3?place(j,&a):transfer(&t,&w,j,&a)));
        printf("reject\thistory %u\tafter %u cases\n",j,a);
    }
    DEMAND(cache32()&&observed32());
    DEMAND(!arithmetic((Plan){16,2,2},(Layout){88,8})&&reason[Valid]);
    DEMAND(!single((Step){1,1,1,true,true,true,true,false}));
    DEMAND(slices32()&&words32()&&lifetimes32());
    DEMAND(progress32(false)&&!progress32(true));
    puts("reject\tuncharged recursive ascent");
    Proof27 h;
    binary24("build/tests/gd27_child.cert",&h,sizeof h);
    DEMAND(!outcomes30(&h,Clean30,false)&&!rescan30(Clean30,false));
    puts("conditional\trepresented entries and service effects required\tP03 P05 P06 P09 P12 open");
    return ferror(stdout);
}
