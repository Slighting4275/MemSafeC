#define GD26_DRIVER driver26
#include "gd26_check.c"
#include "gd27_origin.h"
#include "gd27_directive.h"
bool cuts27(void);
#include "gd27_wire.h"
bool frames27(const Proof27 *);
#include "gd27_induction.h"
int main(void){
    Base26 t={};Lexer26 w;Route26 r;
    binary24("build/tests/gd26_lexer.cert",&w,sizeof w);
    binary24("build/tests/gd26_route.cert",&r,sizeof r);
    if(!base26(&t)||!decode26(&w)||lexer26(&t,&w,w.writes)||downstream26(&t,&w,&r))return 2;
    Proof27 p;
    binary24("build/tests/gd27_child.cert",&p,sizeof p);
    if(!cuts27()||!frames27(&p)||replay_directive27(&t,&w,&r)||replay_origins27(&t,&w))return 1;
    enum Rule27 code=prove27(&p,&w,&r);
    if(code){fprintf(stderr,"child rule %u\n",code);return 1;}
    if(!refuse27(&p,&w,&r))return 1;
    for(unsigned i=0;i<6;i++)printf("join\t%u,%u,%u\tchild substitution under frame\tlast use open\n",
        p.fields[i][0],p.fields[i][1],p.fields[i][2]);
    puts("GD27\t5 cache outcomes\t14 processing classes\tconditional services and TU\tB=open\tC=open");
    return ferror(stdout)?4:0;
}
