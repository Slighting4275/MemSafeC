#include <stddef.h>
#define GD28_IMPORT_PASTE
#include "gd28/paste.c"
#include "gd27_directive.h"
#include "gd27_wire.h"
#include "gd27_induction.h"
#include "scanner.h"
#include "frame.h"
#include "ownership.h"
#include "first.h"
bool source30(unsigned *);
bool frames27(const Proof27 *);
#define MUST(x) do{if(!(x)){fprintf(stderr,"GD30 replay rule %d\n",__LINE__);return 2;}}while(0)
#define REJECT30(x,e) do{MUST((x)==(e));puts("reject\t" #e);}while(0)
int main(void){
    Base26 t={};Lexer26 w;Route26 r;Proof27 p;
    binary24("build/tests/gd26_lexer.cert",&w,sizeof w);
    binary24("build/tests/gd26_route.cert",&r,sizeof r);
    binary24("build/tests/gd27_child.cert",&p,sizeof p);
    unsigned values[2];
    MUST(source30(values)&&base26(&t)&&decode26(&w)&&!lexer26(&t,&w,w.writes));
    MUST(!downstream26(&t,&w,&r)&&frames27(&p)&&!prove27(&p,&w,&r));
    MUST(!replay_directive27(&t,&w,&r)&&refuse27(&p,&w,&r));
    MUST(!replay_origins27(&t,&w)&&dynamic26(&t.p,&w)&&pasted(&t,&w,0));
    MUST(!scanner30(&t,&w,Clean30,true)&&!rescan30(Clean30,true)&&!outcomes30(&p,Clean30,true));
    MUST(!first30(&t,&w,&r,values,Clean30,true));
    MUST(!frame30(&p,&w,Clean30,true));
    REJECT30(frame30(&p,&w,Escape30,false),Escape30);
    REJECT30(frame30(&p,&w,Join30,false),Join30);
    REJECT30(frame30(&p,&w,Lifetime30,false),Lifetime30);
    REJECT30(first30(&t,&w,&r,values,Cycle30,false),Cycle30);
    REJECT30(first30(&t,&w,&r,values,Escape30,false),Escape30);
    REJECT30(scanner30(&t,&w,Fresh30,false),Fresh30);
    REJECT30(scanner30(&t,&w,OldKey30,false),OldKey30);
    REJECT30(scanner30(&t,&w,Generation30,false),Generation30);
    REJECT30(scanner30(&t,&w,Borrow30,false),Borrow30);
    REJECT30(scanner30(&t,&w,Pair30,false),Pair30);
    REJECT30(scanner30(&t,&w,Fail30,false),Fail30);
    REJECT30(rescan30(Hide30,false),Hide30);
    REJECT30(rescan30(Order30,false),Order30);
    REJECT30(rescan30(Pop30,false),Pop30);
    REJECT30(rescan30(Generation30,false),Generation30);
    REJECT30(outcomes30(&p,Cache30,false),Cache30);
    puts("GD30\tpopulated scanner transfer\tconditional rescan\tB=open\tC=open");
    return ferror(stdout);
}
