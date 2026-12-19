/* Import GD3's standalone kernel, never the proposal code. */
#define main replay_base
#include "gd3_check.c"
#undef main
#include "gd4_format.h"

static struct { Proof p; Step trace[7]; } cert;
static const char source[]=
    "int climb(uint64_t x, uint64_t y) { while (x < y) { x = x + 1; } return 17; }\n"
    "int mix(int32_t x, int64_t y) { if (x < y) { return 17; } else { return 29; } }\n"
    "int main(void) { return climb(1,4); }\n";

static bool provenance(const Subject *f,Origin o,bool loop){
    guard(f->count==4&&o.block==(Word)loop);
    const Block *b=f->mir+o.block;
    guard(o.name==f->name&&o.op==f->op&&o.site==f->operands[0]);
    guard(o.left==0&&o.right==1&&o.result==2&&o.statements==b->n);
    guard(o.must==7&&o.may==(loop?31u:7u));
    return b->kind==SC_TERM_BRANCH&&b->cond==o.site&&b->t==o.yes&&b->f==o.no;
}

static bool safety(const Subject *f){
    const Block *b=f->mir;
    guard(f->name==0x636c696d62&&f->params[0]==SC_PRIM_U64&&f->params[1]==SC_PRIM_U64);
    guard(f->positions[0]==10&&f->positions[1]==22&&f->operands[0]==43&&f->operands[1]==47);
    guard(f->x=='x'&&f->y=='y'&&f->op==SC_TOK_LT&&f->values[0]==17);
    guard(b->kind==SC_TERM_GOTO&&b->t==1&&b->n==2&&b->cond==36);
    for(unsigned i=0;i<2;i++){
        guard(event(b->code[i],SC_MIR_INIT,f->positions[i],SC_LOCAL_NONE,i));
        guard(event(b[1].code[i],SC_MIR_READ_PLACE,f->operands[i],i,0));
    }
    guard(b[1].n==3&&b[1].t==2&&b[1].f==3);
    guard(event(b[1].code[2],SC_MIR_INIT,43,SC_LOCAL_NONE,2));
    guard(b[2].kind==SC_TERM_GOTO&&b[2].t==1&&b[2].n==5&&b[2].cond==36);
    const Ins *s=b[2].code;
    guard(event(s[0],SC_MIR_READ_PLACE,56,0,0));
    guard(event(s[1],SC_MIR_INIT,60,SC_LOCAL_NONE,3));
    guard(event(s[2],SC_MIR_INIT,56,SC_LOCAL_NONE,4));
    guard(event(s[3],SC_MIR_WRITE_PLACE,52,4,0));
    guard(event(s[4],SC_MIR_RESET_TAG,52,0,0));
    guard(f->returns[0]==65&&f->literals[0]==72);
    guard(b[3].kind==SC_TERM_RETURN&&b[3].cond==65&&b[3].n==2);
    return event(b[3].code[0],SC_MIR_INIT,72,SC_LOCAL_NONE,5)&&
           event(b[3].code[1],SC_MIR_RETURN_VAL,65,5,0);
}

/* Abstract values in a single activation. Narrow denotes the as-yet
 * uncanonicalized low 32 argument bits. Only signed loads/extends recover X. */
typedef enum { Unknown,Narrow,Current,Limit,AddrX,AddrY,One,Next,Test,Yes,No } Term;
typedef struct { Term r[REGS],x,y; } State;
static bool execute(const Program *p,unsigned index,State *m,bool mixed,bool body){
    const Block *b=p->bb+index;
    guard(b->n<=OPS);
    for(unsigned i=0;i<b->n;i++){
        Ins s=b->code[i];
        Term a=s.a<p->regs?m->r[s.a]:Unknown,v=s.b<p->regs?m->r[s.b]:Unknown,z=Unknown;
        guard(!s.trap);
        switch(s.op){
        case LIR_NOP:continue;
        case LIR_ARG:
            guard(index==0&&s.bytes==8&&(s.imm==6||s.imm==7));
            z=s.imm==6?Limit:mixed?Narrow:Current;break;
        case LIR_ALLOCA:
            guard(index==0&&s.imm==8&&(i==2||i==4));
            z=i==2?AddrX:AddrY;
            guard(s.bytes==(mixed&&z==AddrX?4u:8u));break;
        case LIR_STORE:
            guard(!s.imm&&(a==AddrX||a==AddrY)&&v!=Unknown);
            guard(s.bytes==(mixed&&a==AddrX?4u:8u));
            if(a==AddrX)m->x=v;else m->y=v;
            continue;
        case LIR_LOAD:
            guard(!s.imm&&(a==AddrX||a==AddrY));
            z=a==AddrX?m->x:m->y;
            if(mixed&&a==AddrX){
                guard(s.bytes==4&&!s.uns&&z==Narrow);z=Current;
            }else guard(s.bytes==8);
            break;
        case LIR_EXTEND:guard(mixed&&a==Narrow&&!s.uns&&s.bytes==4);z=Current;break;
        case LIR_COPY:z=a;break;
        case LIR_CONST:
            z=s.imm==1?One:s.imm==17?Yes:s.imm==29?No:Unknown;break;
        case LIR_ADD:
            /* body precondition Current < Limit <= UINT64_MAX */
            guard(body&&!mixed&&a==Current&&v==One&&!s.bytes);z=Next;break;
        case LIR_CMP_LT:case LIR_UCMP_LT:
            guard(s.op==(mixed?LIR_CMP_LT:LIR_UCMP_LT)&&!s.bytes);
            guard(a==(body?Next:Current)&&v==Limit);z=Test;break;
        default:return false;
        }
        guard(z!=Unknown&&s.dst<p->regs);
        m->r[s.dst]=z;
    }
    return true;
}
static bool result(const Program *p,unsigned index,Term value){
    State m={};
    const Block *b=p->bb+index;
    return execute(p,index,&m,false,false)&&b->kind==LIR_TERM_RET&&
           b->ret<p->regs&&m.r[b->ret]==value;
}
static bool branch(const Program *p,unsigned i,const State *m,unsigned yes,unsigned no){
    const Block *b=p->bb+i;
    return b->kind==LIR_TERM_JNZ&&b->cond<p->regs&&m->r[b->cond]==Test&&b->t==yes&&b->f==no;
}
static bool invariant(const State *m,bool optimized,Term x){
    return optimized?(m->r[12]==x&&m->r[1]==Limit):
        (m->r[2]==AddrX&&m->r[3]==AddrY&&m->x==x&&m->y==Limit);
}
static bool induction(const Program *p,bool optimized){
    guard(p->count==4&&p->regs<=REGS);
    State entry={};
    guard(execute(p,0,&entry,false,false)&&p->bb->kind==LIR_TERM_JMP&&p->bb->t==1);
    guard(execute(p,1,&entry,false,false)&&branch(p,1,&entry,2,3));
    guard(invariant(&entry,optimized,Current)&&result(p,3,Yes));
    /* Forget every non-invariant fact. Re-enter the body at arbitrary k
     * under the true guard, never with registers left over from entry. */
    State step={};
    if(optimized){step.r[12]=Current;step.r[1]=Limit;}
    else{step.r[2]=AddrX;step.r[3]=AddrY;step.x=Current;step.y=Limit;}
    guard(execute(p,2,&step,false,true));
    unsigned test=2;
    if(!optimized){
        guard(p->bb[2].kind==LIR_TERM_JMP&&p->bb[2].t==1);
        guard(execute(p,1,&step,false,true));test=1;
    }
    return branch(p,test,&step,2,3)&&invariant(&step,optimized,Next);
}
static bool extra(const char *c){
    Proof *p=&cert.p;
    guard(p->version==4);
    for(unsigned i=0;i<FUNCTIONS;i++)guard(provenance(image.fn+i,p->origin[i],false));
    const Subject *f=&p->mixed;
    guard(provenance(f,p->origin[13],false)&&mir(f)&&f->name==0x6d6978);
    guard(f->params[0]==SC_PRIM_I32&&f->params[1]==SC_PRIM_I64&&f->op==SC_TOK_LT);
    guard(f->positions[0]==86&&f->positions[1]==97&&f->x=='x'&&f->y=='y');
    guard(f->operands[0]==114&&f->operands[1]==118&&f->returns[0]==123&&f->returns[1]==143);
    guard(f->literals[0]==130&&f->literals[1]==150&&f->values[0]==17&&f->values[1]==29);
    guard(provenance(&p->loop,p->origin[12],true)&&safety(&p->loop));
    for(unsigned pass=0;pass<2;pass++){
        const Program *q=f->native+pass;
        State m={};
        guard(q->count==4&&q->regs<=REGS&&execute(q,0,&m,true,false));
        guard(branch(q,0,&m,1,2)&&result(q,1,Yes)&&result(q,2,No));
        guard(induction(p->loop.native+pass,pass));
    }
    const char *start=strstr(generated,"int32_t ");
    guard(start&&!strncmp(c,generated,(size_t)(start-generated)));
    c+=start-generated;
    const char *lt="((({ auto _sc_cmp_a = +(x); auto _sc_cmp_b = +(y); typeof(_sc_cmp_a + _sc_cmp_b) _sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; _sc_cmp_x < _sc_cmp_y; })) != 0)\n";
    guard(take(&c,"int32_t climb([[maybe_unused]] uint64_t x, [[maybe_unused]] uint64_t y)\n{\n    while ")&&take(&c,lt));
    guard(take(&c,"    {\n        (void)((x = (x + 1)));\n    }\n    return 17;\n}\n\n"));
    guard(take(&c,"int32_t mix([[maybe_unused]] int32_t x, [[maybe_unused]] int64_t y)\n{\n    if ")&&take(&c,lt));
    guard(take(&c,"    {\n        return 17;\n    }\n    else\n    {\n        return 29;\n    }\n}\n\nint32_t main(void)\n{\n    return climb(1, 4);\n}\n\n")&&!*c);
    unsigned a=1,k=0,x=1;
    for(unsigned i=0;i<7;i++){
        Step t=cert.trace[i];
        guard(t.activation==a&&t.visit==k&&t.site==43&&t.x==x&&t.y==4);
        guard(t.live==3&&!t.loans&&!t.drops);
        if(x==4){guard(t.successor==3&&t.after==x);x=++a;k=0;}
        else{guard(t.successor==2&&t.after==x+1);x++;k++;}
    }
    return a==3&&!k;
}
int main(int argc,char **argv){
    if(argc!=7)return 4;
    int base=replay_base(4,argv);
    if(base)return base;
    static char text[8192],c[16384];
    if(load(argv[4],text,sizeof text)!=sizeof source-1||memcmp(text,source,sizeof source-1))return 2;
    size_t n=load(argv[5],c,sizeof c-1);
    if(memchr(c,0,n)||load(argv[6],&cert,sizeof cert)!=sizeof cert||!extra(c))return 1;
    Origin *o=cert.p.origin;
    Step *t=cert.trace+1;
    Subject *l=&cert.p.loop;
    Word *bad[]={&cert.p.version,&o->site,&o->left,&o->right,&o->op,&o->name,&o->result,
        &o->must,&o->may,&o->yes,&o->no,&o->statements,&t->activation,&t->visit,&t->x,
        &t->live,&t->loans,&t->drops,&t->after,&t->successor,&l->mir[2].t,&l->mir[2].code[3].a,
        &l->native[1].bb[2].t,&l->native[0].bb[2].code[1].imm,&l->native[1].bb[2].code[3].dst,
        &cert.p.mixed.native[1].bb[0].code[3].uns,&cert.p.mixed.native[0].bb[0].code[6].bytes,
        &l->native[1].bb[3].code[0].imm};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        *bad[i]^=1;
        if(extra(c)){fprintf(stderr,"accepted mutation %u\n",i);return 1;}
        *bad[i]^=1;
    }
    printf("PASS GD4 %zu bytes, 14 condition origins, signed widening, loop entry and inductive step x2, 7 visits, %zu rejections\n",sizeof cert,sizeof bad/sizeof *bad);
}
