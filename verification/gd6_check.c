/* Closed-subject replay. The manifest authenticates the three inputs.
 * No compiler headers, solver or producer functions. LP64 little endian. */
#include "gd6_format.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define check(c) do{if(!(c))return __LINE__;}while(0)
static Header h;
static Block graph[3][MAXB];
typedef struct {
    unsigned mask,n,owner;
    bool again;
    char word[64];
} State;
static void event(State *s,char ch){
    size_t i=strlen(s->word);
    if(i>=sizeof s->word-1)exit(3);
    s->word[i]=ch;
}
static bool guard(State *s,unsigned site){
    event(s,"ABDE"[site]);
    return (s->mask>>site)&1;
}
static void output(State *s,unsigned v){event(s,'0'+v);}
static bool same(State a,State b){
    return a.again==b.again&&a.n==b.n&&a.owner==b.owner&&!strcmp(a.word,b.word);
}
/* Independent semantics of the pinned translation unit. A non-null child
 * names r.cell.n throughout. A fresh Token borrows through that child. */
static State source(State s){
    if(guard(&s,0)){
        event(&s,'Q');s.n=4;event(&s,'W');
        if(guard(&s,1)){
            s.n=2;event(&s,'T');output(&s,1);output(&s,2);
            output(&s,8);output(&s,s.owner);
            s.owner=5;event(&s,'R');
        }
        event(&s,'Z');
        if(!guard(&s,2)){
            if(!guard(&s,3)){s.n=3;event(&s,'V');}
            s.again=true;return s;
        }
    }
    event(&s,'P');event(&s,'F');output(&s,s.owner);s.owner=0;
    return s;
}
static int origins(void){
    const Guard guards[]={{566,110,0,1,1,2,3},{676,110,0,2,2,4,5},
        {900,109,0,3,6,7,8},{938,110,0,2,9,10,11}};
    /* Loan 3 stands for the arena object of an earlier loop run. */
    const Loan loans[]={{4,2,1,1,0,1,0,0,0},{10,0,0,0,1,1,1,1,0},
        {UINT32_MAX,0,0,0,0,1,0,0,1},{UINT32_MAX,0,0,0,0,1,0,0,1},
        {12,0,0,0,1,1,2,3,0}};
    check(h.locals==50&&h.loans==5&&!memcmp(guards,h.guard,sizeof guards));
    check(!memcmp(loans,h.loan,sizeof loans));
    for(unsigned i=0;i<4;i++){
        Guard t=guards[i];Block *b=&graph[0][t.block];
        check(b->end==2&&b->yes==t.yes&&b->no==t.no&&b->count>=3);
        Step *p=b->row+b->count-3;
        check(p->op==5&&p->a==t.left&&p->k==t.site);
        check(p[1].op==5&&p[1].a==t.right&&p[2].op==0&&p[2].k==t.site);
    }
    /* Least backward demand on parent, child, nested issue. Generate
     * uses only, kill at the unique corresponding definition. */
    unsigned need[13]={};
    bool change;
    do{
        change=false;
        for(unsigned i=13;i--;){
            Block *b=&graph[0][i];
            check(b->end>=1&&b->end<=3&&b->yes<13&&b->no<13);
            unsigned d=b->end==3?0:need[b->yes];
            if(b->end==2)d|=need[b->no];
            for(unsigned j=b->count;j--;){
                Step u=b->row[j];
                if(u.op==20&&u.width==1)d|=4;
                if(u.op==3&&u.d==31)d=(d&~4u)|2;
                if(u.op==4&&u.d==12)d=(d&~2u)|1;
                if(u.op==4&&u.d==10)d&=~1u;
                if(u.op==7||u.op==8){
                    W id=u.op==7?u.a:u.d;
                    if(id==10){check(!(d&6));d|=1;}
                    if(id==12){check(!(d&4));d|=2;}
                }
            }
            if(need[i]!=d){need[i]=d;change=true;}
        }
    }while(change);
    check(!need[0]);
    for(unsigned i=1;i<13;i++)check(need[i]==3);
    return 0;
}
static int safety(State s,State expected){
    unsigned pc=0;
    bool arena=false,q=false,desc=false,moved=false,read=false;
    for(unsigned fuel=0;fuel<20;fuel++){
        check(pc<13);
        Block *b=&graph[0][pc];
        for(unsigned j=0;j<b->count;j++){
            Step u=b->row[j];
            switch(u.op){
            case 15:check(!arena&&u.extra);arena=true;break;
            case 3:
                if(u.d==20){check(arena&&!q&&u.extra);q=true;event(&s,'Q');}
                if(u.d==31){check(!desc&&u.a==12);desc=true;}
                if(u.d==11)check(u.a==4&&u.b==2&&u.width==1&&u.arg==1);
                break;
            case 7:if(u.a==12)read=true;break;
            case 8:
                check(!desc);
                if(u.d==12){
                    if(pc==2){check(q);s.n=4;event(&s,'W');}
                    else{check(pc==12);s.n=3;event(&s,'V');}
                }else if(u.d==10){check(read&&!q);event(&s,'P');}
                else check(u.d==19&&q);
                break;
            case 20:
                if(u.width==1){
                    check(desc&&u.arg==34);desc=false;s.n=2;
                    event(&s,'T');output(&s,1);
                }else{
                    check(moved&&u.arg==36);output(&s,8);output(&s,s.owner);s.owner=0;
                }
                break;
            case 1:if(u.a==15){check(u.d==36&&!moved);moved=true;}break;
            case 6:if(u.d==15){check(moved&&!s.owner&&u.a==38);s.owner=5;moved=false;event(&s,'R');}break;
            case 17:check(q&&u.extra&&!desc&&!moved);q=false;event(&s,'Z');break;
            case 16:check(arena&&!q&&u.extra);arena=false;event(&s,'F');break;
            case 21:
                if(u.d==26){check(arena&&!desc&&!moved&&s.n==2&&u.arg==1);output(&s,2);}
                else if(u.arg){check(!arena&&u.d==15&&u.arg==1);output(&s,s.owner);s.owner=0;}
                else check(moved&&!s.owner);
                break;
            }
        }
        W mask=0x141fUL|(s.owner?1UL<<15:0);
        check((b->must&mask)==mask&&!(b->must&~b->may));
        check(b->parent==1&&b->child==2&&!(b->invalid&(1UL<<10)));
        check(!!(b->invalid&(1UL<<12))==(pc==3));
        if(b->end==3){check(!arena&&same(s,expected));return 0;}
        if(b->end==2){
            unsigned i=0;
            while(i<4&&h.guard[i].block!=pc)i++;
            check(i<4);pc=guard(&s,i)?b->yes:b->no;
        }else pc=b->yes;
        if(pc==1&&fuel){
            s.again=true;check(arena&&!q&&!desc&&!moved&&same(s,expected));return 0;
        }
    }
    return 1;
}
#include "gd6_native.h"
#include "gd6_c.h"
#include "gd6_substitution.h"
#include "gd6_tokens.h"
static int proof(void){
    int rc=origins();if(rc)return rc;
    check(!leaves());
    check(tokens(0));
    for(unsigned m=0;m<16;m++)for(unsigned prior=0;prior<7;prior++){
        State s={.mask=m,.n=prior?2+(prior-1)%3:0,.owner=prior>3?5:9};
        State expected=source(s);
        if((rc=substitute(&edges[m][prior],s,expected)))return rc;
        if((rc=safety(s,expected)))return rc;
        if((rc=generated(s,expected)))return rc;
        for(unsigned k=1;k<=2;k++)if((rc=native(s,expected,k,prior!=0)))return rc;
    }
    return 0;
}
int main(int argc,char **argv){
    if(argc<2)return 4;
    FILE *in=fopen(argv[1],"rb");
    if(!in)return 4;
    if(!fread(&h,sizeof h,1,in))return 1;
    if(h.version!=6)return 2;
    if(h.blocks[0]!=13||h.blocks[1]!=32||h.blocks[2]!=62)return 1;
    for(unsigned k=0;k<3;k++)for(unsigned i=0;i<h.blocks[k];i++){
        Block *b=&graph[k][i];
        if(!fread(b,offsetof(Block,row),1,in))return 1;
        if(b->count>MAXI)return 3;
        if(fread(b->row,sizeof(Step),b->count,in)!=b->count)return 1;
    }
    if(!fread(edges,sizeof edges,1,in))return 1;
    if(fgetc(in)!=EOF)return 1;
    if(ferror(in)||fclose(in))return 4;
    if(argc!=3)return 4;
    FILE *c=fopen(argv[2],"rb");
    if(!c)return 4;
    char data[16384]={};
    if(fread(data,1,sizeof data,c)==sizeof data)return 3;
    if(ferror(c)||fclose(c))return 4;
    if(decode(data))return 1;
    int rc=proof();
    if(rc){fprintf(stderr,"rule %d\n",rc);return 1;}
    unsigned rejected=0;
    for(unsigned i=1;i<=4;i++){if(tokens(i))return 1;rejected++;}
    Edge *e=&edges[11][0];
    W *changes[]={&e->activation,&e->iteration,&e->atoms,&e->n,&e->owner,&e->path,&e->parent,&e->child,
        &e->generation,&e->version,&e->taken,&e->retired,&e->after_n,&e->after_owner,&e->after_version,
        &e->after_loans,&e->after_epoch,&e->route,&edges[0][0].after_owner,&h.loan[0].root,&h.loan[0].last,
        &h.loan[4].ancestors,&h.loan[4].parents,&h.loan[2].arena,&h.loan[3].arena,&h.guard[0].op,&h.guard[2].site,
        &graph[0][1].child,&graph[0][10].must,&graph[0][6].row[0].extra,&graph[0][1].yes,
        &graph[1][3].test,&graph[2][3].test,&graph[1][10].row[3].a,&graph[2][10].row[3].a};
    for(unsigned j=0;j<sizeof changes/sizeof *changes;j++){
        *changes[j]^=1;
        if(!proof()){fprintf(stderr,"accepted change %u\n",j);return 1;}
        *changes[j]^=1;rejected++;
    }
    for(unsigned j=0;j<length;j++)if(code[j]==ISSUE||code[j]==PUT||code[j]==FREE||code[j]==RESTORE||code[j]==DROP){
        unsigned save=code[j];code[j]=OPEN;
        if(!proof())return 1;
        code[j]=save;rejected++;
    }
    printf("PASS GD6 substitution 112 cases, two native phases, generated C, %u rejected changes\n",rejected);
}
