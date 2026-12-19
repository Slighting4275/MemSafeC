/* Standalone GD5 kernel. No production or proposal routines. The replay
 * target also pins the closed source, emitted translation and wire image. */
#include "gd5_format.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define test(x) do { if(!(x))return __LINE__; }while(0)
static Graph g;
static Visit visits[10];
enum { X=100,END,CUT,STOP,NEXT };
typedef struct {
    unsigned mask,route;
    char events[64];
    size_t size;
} Path;
static void emit(Path *p,char e){
    if(p->size>=sizeof p->events-1)exit(3);
    p->events[p->size++]=e;
}
static bool atom(Path *p,unsigned i){return (p->mask>>i)&1;}
/* A bit denotes the value of one term, never an independent second
 * decision by a backend. Even inconsistent valuations are checked. */
static void source(Path *p){
    emit(p,'A');
    if(!atom(p,0)){emit(p,'9');return;}
    emit(p,'I');
    emit(p,'B');
    bool live=true,second=false;
    if(atom(p,1)){
        emit(p,'3');emit(p,'M');live=false;
        emit(p,'C');
        if(atom(p,2)){emit(p,'R');live=second=true;}
    }
    emit(p,'4');emit(p,'D');
    if(atom(p,3))p->route=1;
    else{
        emit(p,'E');
        if(atom(p,4))p->route=2;
        else{
            emit(p,'F');
            p->route=atom(p,5)?3:4;
            if(p->route==4)emit(p,'7');
        }
    }
    if(live)emit(p,second?'6':'2');
    if(p->route<3)emit(p,'9');
}
static const Origin5 terms[]={
    {405,110,0,1,11,1,2,3},{514,110,0,2,22,2,4,5},
    {689,109,0,33,34,4,7,8},{789,109,0,3,44,6,10,11},
    {823,109,0,45,46,12,13,14},{858,110,0,2,48,15,16,17}
};
static int origins(void){
    test(g.locals==52&&g.parent==7&&g.child==9&&g.ancestor==3);
    for(unsigned i=0;i<6;i++){
        Origin5 o=g.origin[i];
        test(!memcmp(&o,terms+i,sizeof o));
        Block5 *b=g.cfg[0]+o.block;
        test(b->term==2&&b->yes==o.yes&&b->no==o.no&&b->count>=3);
        Op *s=b->row+b->count-3;
        test(s->op==5&&s->a==o.l&&s->k==o.site);
        test(i==2||i==4?s[1].op==0&&s[1].d==o.r:s[1].op==5&&s[1].a==o.r);
        test(s[2].op==0&&s[2].d==o.d&&s[2].k==o.site);
    }
    /* Backward may-demand. Parent/child slots are bits 0/1. Kill at
     * binding, generate at dereference. No child may cross a parent write. */
    unsigned demand[19]={};
    bool change;
    do{
        change=false;
        for(unsigned i=19;i--;){
            Block5 *b=g.cfg[0]+i;
            test(b->term>=1&&b->term<=3&&b->yes<19&&b->no<19);
            unsigned d=b->term==3?0:demand[b->yes];
            if(b->term==2)d|=demand[b->no];
            for(unsigned j=b->count;j--;){
                Op r=b->row[j];
                if(r.op==4||r.op==0){
                    if(r.d==23)d&=~2u;
                    if(r.d==9)d&=~1u;
                }
                if(r.op==8&&r.d==9)test(!(d&2));
                if(r.op==8)d|=r.d==23?2:1;
                if(r.op==7||r.op==3)d|=r.a==9?1:0;
            }
            if(d!=demand[i]){test(!(demand[i]&~d));demand[i]=d;change=true;}
        }
    }while(change);
    test(!demand[0]&&demand[1]==1&&demand[6]==1&&demand[16]==1&&demand[18]==1);
    return 0;
}
static int mir(const Path *expected){
    Path p={.mask=expected->mask};
    unsigned item=0,outer=0,slots=0,child=0,t=0,taken=0,updated=0;
    bool flag=false;
    unsigned pc=0;
    for(unsigned fuel=0;fuel<19;fuel++){
        test(pc<19);
        Block5 *b=g.cfg[0]+pc;
        for(unsigned j=0;j<b->count;j++){
            Op r=b->row[j];
            if(r.op==1&&r.d==4){test(!outer&&r.a==5);outer=1;}
            if(r.op==1&&r.d==12){test(!item&&r.a==13);item=1;flag=true;emit(&p,'I');}
            if(r.op==1&&r.d==18){test(!slots&&r.a==19);slots=1;}
            if(r.op==4&&r.d==9)test(r.a==10&&r.arg==1);
            if(r.op==4&&r.d==23){test(!child&&r.arg==3&&r.a==25);child=1;}
            if(r.op==8){
                if(r.d==23){test(child&&r.arg==3);child=0;emit(&p,'3');}
                else{test(!child&&r.d==9&&r.arg==11);emit(&p,'4');}
            }
            if(r.op==2){test(slots&&!taken&&r.a==18&&r.d==29&&r.b==1&&!r.uns);taken=1;}
            if(r.op==1&&r.d==28){test(taken&&r.a==29);t=1;}
            if(r.op==1&&r.a==12){test(item==1&&flag&&r.width==1&&r.d==31&&t);item=0;flag=false;}
            if(r.op==20){
                if(r.b==31){test(!item&&!flag&&taken);emit(&p,'M');}
                else{test(r.b==49);emit(&p,'7');}
            }
            if(r.op==6&&r.d==12){test(!item&&!flag&&r.width==2&&r.a==35);item=2;flag=true;emit(&p,'R');}
            if(r.op==6&&r.d==0){test(!updated&&r.a==43);updated=1;}
            if(r.op!=21)continue;
            if(r.d==28){test(t&&r.width==1);t=0;}
            else if(r.d==18){test(slots&&!t&&!child&&r.width==1);slots=0;}
            else if(r.d==12){
                if(!r.width){test(!item&&!flag&&pc==7);continue;}
                test(!slots&&r.width==2&&r.uns==1&&flag==!!item);
                if(flag)emit(&p,item==2?'6':'2');
                item=0;flag=false;
            }else{test(r.d==4&&outer&&!item&&!slots&&r.width==1);outer=0;emit(&p,'9');}
        }
        U roots=(U)outer<<4|(U)!!item<<12|(U)slots<<18|(U)t<<28;
        U mask=1UL<<4|1UL<<12|1UL<<18|1UL<<28;
        test(!(b->must&mask&~roots)&&!(roots&~b->may));
        test((b->must&0x28f)==0x28f);
        if(b->term==2){
            unsigned i=0;
            while(i<6&&terms[i].block!=pc)i++;
            test(i<6&&updated==(i>=3));
            emit(&p,'A'+i);
            pc=atom(&p,i)?b->yes:b->no;
        }else if(b->term==1)pc=b->yes;
        else pc=19;
        if((pc==1&&fuel)||pc==19){
            test(!item&&!slots&&!child&&!t&&outer==(expected->route>=3));
            test((pc==1)==(expected->route>=3)&&updated==atom(&p,0));
            test(!strcmp(p.events,expected->events));
            return 0;
        }
    }
    return 1;
}
/* Symbolic word interpreter for the two actual walk graphs. Arithmetic
 * involving X is restricted to the guarded successor and six predicates.
 * Private slots are indexed by allocating vreg, byte offsets below 64. */
enum { Base=512, Limit=Base+256*64 };
static int native(const Path *expected,unsigned phase,unsigned prior){
    Path p={.mask=expected->mask};
    U v[256]={},mem[Limit]={};
    unsigned pc=0;
    bool entered=false;
    for(unsigned fuel=0;fuel<64;fuel++){
        test(pc<Blocks);
        Block5 *q=g.cfg[phase]+pc;
        if(pc==1){
            if(entered){
                test(expected->route>=3&&mem[Base+10*64]==4&&mem[Base+8*64]==9);
                test((phase==1?mem[Base+4*64]:v[114])==NEXT);
                test((phase==1?mem[Base+12*64]:v[118])==Base+10*64);
                if(phase==1)test(mem[Base+5*64]==END&&mem[Base+6*64]==CUT&&mem[Base+7*64]==STOP);
                test(v[1]==END&&v[2]==CUT&&v[3]==STOP);
                test(!strcmp(p.events,expected->events));return 0;
            }
            test(!mem[Base+10*64]);mem[Base+10*64]=prior;
            entered=true;
        }
        for(unsigned j=0;j<q->count;j++){
            Op r=q->row[j];
            U a=r.a<256?v[r.a]:0,b=r.b<256?v[r.b]:0,z=0;
            switch(r.op){
            case 1:test(r.k<100);z=r.k;break;
            case 2:{
                const unsigned abi[]={7,6,2,1};
                test(r.d<4&&abi[r.d]==r.k);z=X+r.d;break;
            }
            case 3:z=a;break;
            case 5:
                if(a==X){test(b==1&&atom(&p,0));z=NEXT;}
                else{test(a<Limit&&b<64);z=a+b;}
                break;
            case 6:test(a>=b&&a<64);z=a-b;break;
            case 10:case 11:test(b==10&&a<=9);z=r.op==10?a/b:a%b;break;
            case 22:test(a<=9&&!b);z=0;break;
            case 20:case 26:{
                unsigned id=6;
                if(r.op==26){
                    if(a==X&&b==END)id=0;
                    if(a==X&&b==CUT)id=1;
                    if(a==NEXT&&b==CUT)id=5;
                }else{
                    if(a==X&&!b)id=2;
                    if(a==NEXT&&b==STOP)id=3;
                    if(a==NEXT&&b==5)id=4;
                }
                test(id<6);emit(&p,'A'+id);z=atom(&p,id);break;
            }
            case 45:
                test(r.d<256&&r.k&&r.k<=64);
                z=Base+64*r.d;
                if(r.d==16)emit(&p,'I');
                if(r.d==17)mem[z]=2; /* neither valid flag value */
                break;
            case 46:
                test(a>=Base&&a<Limit-4);z=mem[a];
                if(a==Base+17*64)test(r.width==1&&z<=1);
                if(r.width==8&&a>=Base&&(a==Base+16*64||a==Base+46*64))
                    z|=mem[a+4]<<32;
                break;
            case 47:
                test(a>=Base&&a<Limit-4);
                if(a==Base+10*64&&entered){test(b==3||b==4);emit(&p,'0'+b);}
                if(a==Base+17*64){
                    test(r.width==1&&b<=1);
                    if(b&&mem[a]==0)emit(&p,'R');
                }
                if(r.width==8&&(a==Base+16*64||a==Base+39*64)){
                    mem[a+4]=b>>32;b=(uint32_t)b;
                }
                mem[a]=b;continue;
            case 48:{
                test(r.arg<256);
                U addr=v[r.arg];
                test(addr>=Base&&addr<Limit-4);
                if(r.k==1){test(addr==Base+8*64&&mem[addr]==9);emit(&p,'9');}
                else if(r.k==2){
                    test(addr==Base+39*64&&mem[addr]==1&&mem[addr+4]==2&&!mem[Base+17*64]);
                    emit(&p,'M');
                }else{
                    test(!r.k&&addr==Base+16*64&&mem[Base+17*64]==1);
                    test((mem[addr]==1||mem[addr]==5)&&mem[addr+4]==mem[addr]+1);
                    emit(&p,'0'+mem[addr+4]);
                }
                break;
            }
            case 53:test(a>=Base&&a<Limit&&b==1&&r.k==1&&mem[a]>=48&&mem[a]<=57);
                emit(&p,mem[a]);break;
            default:return __LINE__;
            }
            test(r.d<256);v[r.d]=z;
        }
        if(q->term==3){
            test(expected->route<3&&q->ret<256&&v[q->ret]==(atom(&p,0)?4:prior));
            test(!strcmp(p.events,expected->events));return 0;
        }
        test(q->term==1||(q->term==2&&q->test<256&&v[q->test]<=1));
        pc=q->term==1||v[q->test]?q->yes:q->no;
    }
    return 1;
}
static int traces(void){
    const unsigned initial[]={4,0,0,0,0},end[]={6,0,4,4,4},cut[]={6,1,2,3,0},stop[]={0,0,0,1,2};
    unsigned frame=0,index=0;
    U x=initial[0];
    for(unsigned i=0;i<10;i++){
        Visit v=visits[i];
        test(frame<5&&v.frame==frame+1&&v.iteration==index&&v.x==x);
        test(v.end==end[frame]&&v.cut==cut[frame]&&v.stop==stop[frame]);
        bool body=x<v.end;
        U y=x+body;
        Path p={.mask=body|((x<v.cut)<<1)|((x==0)<<2)|((y==v.stop)<<3)|((y==5)<<4)|((y<v.cut)<<5)};
        source(&p);
        test(v.move==!!strchr(p.events,'M')&&v.reinit==!!strchr(p.events,'R'));
        test(v.live==!!(strchr(p.events,'2')||strchr(p.events,'6'))&&v.next==y&&v.route==p.route);
        if(p.route>=3){x=y;index++;}
        else if(++frame<5){index=0;x=initial[frame];}
    }
    test(frame==5);return 0;
}
/* One arbitrary leaf in a finite ordered product. A path prefix
 * either contains the leaf or frames it out. Aggregate formation is
 * concatenation of disjoint tagged child products. */
static int product(void){
    for(unsigned state=0;state<8;state++)for(unsigned inside=0;inside<2;inside++){
        bool owner=state&1,loan=state&2,flag=state&4;
        if(owner!=flag||(loan&&!owner))continue;
        for(unsigned op=0;op<6;op++){
            bool dest=false,drop=false;
            bool active=owner,guard=flag,borrow=loan;
            if(inside)switch(op){
            case 0:if(!active||loan)continue;
                active=false;guard=false;dest=true;break;
            case 1:if(active)continue;
                active=true;guard=true;break;
            case 2:if(loan)continue;
                drop=guard;active=guard=false;break;
            case 3:if(!active||loan)continue;
                borrow=true;break;
            case 4:if(!loan)continue;
                borrow=false;break;
            case 5:if(!active||loan)continue;
                /* Capture, install, then discharge captured version. */
                dest=true;active=guard=true;drop=dest;dest=false;break;
            }
            test(active==guard&&(!borrow||active));
            test((unsigned)active+dest+drop==(unsigned)owner+(inside&&(op==1||op==5)));
            if(!inside)test(owner==active&&borrow==loan&&!dest&&!drop);
        }
    }
    return 0;
}
/* Responsibility automaton over the shared path. Each I opens a fresh
 * iteration scope, each R a distinct installation within it. No transition
 * can refer to a retired version. Outer is in the caller frame throughout. */
static int discharge(const Path *p){
    unsigned live=0,issued=0,retired=0,outer=1,writes=0;
    for(const char *s=p->events;*s;s++){
        switch(*s){
        case 'I':test(!issued);live=issued=1;break;
        case '3':test(live==1&&!writes);writes=1;break;
        case 'M':test(live==1&&writes==1);retired|=live;live=0;break;
        case 'R':test(!live&&retired==1);issued|=2;live=2;break;
        case '4':test(issued&&writes<=1);writes=2;break;
        case '6':case '2':
            test(writes==2&&live==(*s=='2'?1u:2u)&&!(live&retired));
            retired|=live;live=0;break;
        case '9':test(!live&&outer&&!s[1]);outer=0;break;
        default:test(*s=='7'||(*s>='A'&&*s<='F'));
        }
        test(!(live&retired)&&(live|retired)==issued);
    }
    test(!live&&retired==issued&&outer==(p->route>=3)&&writes==(p->route?2u:0u));
    return 0;
}
static int prove(void){
    int err=origins();
    test(!product());
    if(err)return err;
    for(unsigned m=0;m<64;m++){
        Path p={.mask=m};source(&p);
        test(!discharge(&p));
        if((err=mir(&p)))return err;
        for(unsigned k=1;k<=2;k++)for(unsigned n=0;n<=4;n+=4)
            if((err=native(&p,k,n)))return err;
    }
    return traces();
}
static int replay(FILE *f){
    if(!f)return 4;
    if(fread(&g,1,offsetof(Graph,cfg),f)!=offsetof(Graph,cfg))return 1;
    if(g.version!=5)return 2;
    for(unsigned k=0;k<3;k++)for(unsigned i=0;i<Blocks;i++){
        Block5 *b=&g.cfg[k][i];
        if(!fread(b,offsetof(Block5,row),1,f))return 1;
        if(b->count>Rows)return 3;
        if(fread(b->row,sizeof(Op),b->count,f)!=b->count)return 1;
    }
    if(!fread(visits,sizeof visits,1,f)||fgetc(f)!=EOF)return 1;
    if(ferror(f))return 4;
    int err=prove();
    if(err)fprintf(stderr,"GD5 failed rule at %d\n",err);
    return !!err;
}
int main(int argc,char **argv){
    if(argc!=2)return 4;
    FILE *f=fopen(argv[1],"rb");
    int status=replay(f);
    if(f&&fclose(f))return 4;
    if(status)return status;
    Block5 *b=g.cfg[0];
    U *changes[]={&g.child,&g.parent,&g.ancestor,&g.origin[1].op,&g.origin[0].site,
        &g.origin[2].l,&g.origin[3].no,&g.origin[4].yes,&g.origin[5].d,
        &b[1].must,&b[4].row[15].arg,&b[4].row[16].uns,&b[4].row[20].width,
        &b[7].row[6].width,&b[10].row[1].uns,&b[13].row[8].d,&b[16].yes,
        &b[18].row[2].d,&b[1].yes,&b[6].row[5].arg,&b[2].may,
        &g.cfg[1][1].row[2].op,&g.cfg[2][1].row[2].b,&g.cfg[1][13].row[0].arg,
        &g.cfg[2][24].yes,&g.cfg[2][20].row[0].k,&g.cfg[1][3].ret,
        &visits[1].frame,&visits[3].iteration,&visits[2].move,&visits[2].reinit,
        &visits[2].live,&visits[2].route,&visits[4].next,&visits[3].x};
    for(unsigned i=0;i<sizeof changes/sizeof *changes;i++){
        U bit=changes[i]==&b[2].may?4096:1;
        *changes[i]^=bit;
        if(!prove()){fprintf(stderr,"accepted mutation %u\n",i);return 1;}
        *changes[i]^=bit;
    }
    printf("PASS GD5 ownership loop, 64 predicate valuations, 10 visits, %zu rejected mutations\n",sizeof changes/sizeof *changes);
}
