/* Supplement only. Inductive test of the frame substitution for
   pattern X( ^ d [ int *f(); | empty ] ) ^ d LF. The depth is a free
   natural. All proof branches are conditioned on the production flags. */
#define GD26_DRIVER driver26
#include "gd26_check.c"
#include "gd27_wire.h"
#include "gd27_origin.h"
#include "gd27_directive.h"
#include "gd27_induction.h"
bool cuts27(void);
bool frames27(const Proof27 *);
bool trace27(void);
enum {Outer=1,Raw=2,Args=4,Cache=8,Body27=16,Optional=32,Temp=64,Parent=128};
typedef struct {unsigned live,loans,done;} Own;
static bool create(Own *a,unsigned bit){
    if((a->live|a->loans)&bit)return false;
    a->live|=bit;
    return true;
}
static bool dispose(Own *a,unsigned bit){
    if(!(a->live&bit)||(a->loans&bit))return false;
    a->live^=bit;
    return true;
}
/* Indexed family of disjoint capabilities. Within one call, the
   output is originally empty. Every earlier ancestor is folded into
   Parent. Child borrows Raw and receives only Cache for mutation.
   The reverse stack and all temporary generations are fresh. */
static bool child(const Proof27 *p,unsigned outcome,unsigned empty,unsigned mutation){
    Return27 q=p->path[outcome];
    if(q.hit)return false;
    Own a={.live=Parent|Outer,.loans=Parent};
    if(!create(&a,Args)||!create(&a,Raw)||!create(&a,Body27))return false;
    a.loans|=Raw;
    if(q.entered){
        if(!create(&a,Temp))return false;
        if(!empty&&!create(&a,mutation==1?Raw:Cache))return false;
        if(!q.returned)return !q.leave&&!q.resume&&!q.marked&&outcome==4;
        if(!dispose(&a,Temp)||!q.leave||!q.marked)return false;
        if(q.ok)a.done|=Cache;
    }
    if(q.resume||mutation==2){
        if(!(a.done&Cache))return false;
        if(!empty){
            /* Proper VA_OPT interior. The hit acquires the same
               backing generation before copying. Build a separate
               result for the inner substitution. No paste operator. */
            Return27 hit=p->path[0];
            if(!hit.hit||!hit.resume||hit.entered||!(a.live&Cache))return false;
            a.loans|=Cache;
            if(!create(&a,mutation==3?Cache:Optional))return false;
            a.loans&=~Cache;
            if(!(a.live&Body27)||!dispose(&a,Optional))return false;
        }
    }
    a.loans&=~Raw;
    if(a.live&Cache)if(!dispose(&a,Cache))return false;
    if(!dispose(&a,Args)||!dispose(&a,Raw)||!dispose(&a,Body27)||!dispose(&a,Outer))return false;
    return a.live==Parent&&a.loans==Parent;
}
static bool repeat(const Lexer26 *w,const Proof27 *p,unsigned mutation){
    /* Body of the wrapper maps T to X ( T ). 1, t, i. Both
       opening tokens are consumed before read_args. The balanced
       interior has t tokens, then a unique unpaired close.
       reverse(t+3)[t+2-(i+2)] == T[i] for i<t. */
    Form inside=F(-1,1,-1),positive=F(0,0,1);
    if(!plus25(F(0,1),inside,F(1,0,1))||
       !plus25(F(-1,1,-1),F(-1,1,-1),F(0))||
       !plus25(F(1,1),inside,F(2,0,1)))return false;
    if(!plus25(F(0,1,-1),inside,F(1))||!plus25(F(2,0,1),positive,F(2)))return false;
    /* Paren height over any prefix of T never dips below zero
       and ends at zero. One wrapping increments every intermediate
       height. Upper bound is the consumed prefix length. */
    for(int token=0;token<3;token++){
        int delta=token-1;
        if(!plus25(F(1-delta,1,-1),F(0,1,-1),F(1-delta)))return false;
    }
    if(!vector26(&w->pp,true)||!vector26(&w->raw,false))return false;
    if(!p->path[0].hit||p->path[1].entered||!p->path[2].ok||p->path[3].ok||p->path[4].returned)return false;
    for(unsigned outcome=1;outcome<=4;outcome++)for(unsigned e=0;e<2;e++)
        if(!child(p,outcome,e,mutation))return false;
    /* No unrolling. Every prefix of successful guarded entries has
       depth d<=128. At most one extra macro is charged before denial.
       Body produces one marker or two passes of six replacements.
       No work is charged during passthrough or a cache hit. */
    if(129+128*12>1000000||p->charge!=1)return false;
    for(int count=0;count<=6;count+=6){
        for(int i=0;i<count;i++){
            int at=count-1-i;
            int popped=count-1-at;
            if(at<0||at>=count||popped!=i)return false;
            for(unsigned bit=0;bit<2;bit++){
                unsigned once=w->pp.retain[bit*2],twice=w->pp.retain[once*2+1];
                if(twice!=bit||w->raw.retain[2*twice]!=bit)return false;
            }
        }
    }
    return true;
}
/* Two new identifiers following GD25's concrete definition. Use
   the inherited fold, occupied table and first-vacancy rule. */
static bool distinct(const Proof25 *p,const State25 *s,unsigned mutation){
    Table a={.c=s->count,.used=s->cursor};
    if(a.used!=168||s->ec!=256||s->bc!=512||s->count!=5)return false;
    memcpy(a.slots,s->occupied,sizeof a.slots);
    memcpy(a.copy,s->data,a.used);
    for(unsigned i=0;i<5;i++){
        unsigned id=a.id[i]=s->fields[i];
        if(!id||id>5)return false;
        a.off[id]=s->entries[id].begin;a.len[id]=(unsigned)s->entries[id].n;
    }
    Tok t[10];
    if(!line25(p,&a,t,true)||a.c!=7||!consume25(s,&a,t,0))return false;
    Table fixed=a;
    if(!query25(p,&fixed,"X",1,6)||memcmp(&a,&fixed,sizeof a))return false;
    /* Tok is by value. At VA_OPT the variadic index is zero,
       the interior is a single VA_ARGS. Neither token is pasted. */
    if(t[6].id!=s->fields[2]||t[8].id!=s->fields[1]||t[6].id==t[8].id)return false;
    const char *names[10]={};
    for(unsigned i=0;i<7;i++)names[a.id[i]]=spell[i];
    const char *word[]={"int","f"};
    for(unsigned i=0;i<2;i++){
        const char *q=word[i];
        size_t n=strlen(q);
        if((a.c+1)*10>=7*512||a.c+1>=256||a.used+n+1>=256)return false;
        uint64_t hash=fold25((const unsigned char*)q,n);
        unsigned slot=hash&511;
        for(unsigned j=0;j<=a.c;j++){
            unsigned id=a.slots[slot];
            if(!id)break;
            if(id>a.c||!names[id])return false;
            size_t len=strlen(names[id]);
            bool equal=hash==fold25((const unsigned char*)names[id],len)&&len==n&&
                !memcmp(names[id],q,n);
            if(equal)return false;
            slot=(slot+1)&511;
        }
        if(a.slots[slot]||!continuation24(p->parent.arms,p->parent.lemma,p->join.continuation[0][1],1,false))return false;
        memcpy(a.copy+a.used,q,n+1);
        names[++a.c]=(char*)a.copy+a.used;
        a.used+=(unsigned)n+1;
        a.slots[slot]=a.c;
    }
    if(a.c!=9||strcmp(names[9],"f")||strcmp(names[8],"int"))return false;
    for(unsigned i=0;i<5;i++)if(strcmp(names[s->fields[i]],spell[i]))return false;
    /* No input token below is X or a builtin. The replacement
       adds X to the empty hide set, and subsequent steps union
       singleton X with itself. The only escaping borrow is arena. */
    unsigned sym[]={8,0,9,0,0,0};
    ScTokKind kind[]={SC_TOK_KW_INT,SC_TOK_STAR,SC_TOK_IDENT,SC_TOK_LPAREN,SC_TOK_RPAREN,SC_TOK_SEMI};
    int depth=0;
    for(unsigned i=0;i<6;i++){
        if(sym[i]==a.id[6]||sym[i]==4||sym[i]==5)return false;
        if(kind[i]==SC_TOK_LPAREN)depth++;
        if(kind[i]==SC_TOK_RPAREN)depth--;
        if(depth<0||kind[i]==SC_TOK_HASH2||kind[i]==SC_TOK_PP_NUMBER)return false;
    }
    if(depth)return false;
    for(unsigned present=0;present<2;present++){
        /* successful parse. Each token is consumed once.
           No params, locals, typedefs or tags. */
        unsigned pos=0,limit=present?6:0;
        if(pos<limit){
            if(kind[pos++]!=SC_TOK_KW_INT||kind[pos++]!=SC_TOK_STAR)return false;
            if(kind[pos]!=SC_TOK_IDENT)return false;
            unsigned declared=sym[pos++];
            if(kind[pos++]!=SC_TOK_LPAREN||kind[pos++]!=SC_TOK_RPAREN||kind[pos++]!=SC_TOK_SEMI)return false;
            unsigned copied=mutation?8:declared;
            if(copied!=9||strcmp(names[copied],"f"))return false;
        }
        if(pos!=limit)return false;
    }
    return true;
}
int main(void){
    Base26 t={};Lexer26 w;Route26 r;Proof27 p;
    binary24("build/tests/gd26_lexer.cert",&w,sizeof w);
    binary24("build/tests/gd26_route.cert",&r,sizeof r);
    binary24("build/tests/gd27_child.cert",&p,sizeof p);
    if(!base26(&t)||!decode26(&w)||lexer26(&t,&w,w.writes)||downstream26(&t,&w,&r))return 2;
    if(!cuts27()||!trace27()||!frames27(&p)||replay_directive27(&t,&w,&r)||replay_origins27(&t,&w))return 3;
    if(prove27(&p,&w,&r)||!refuse27(&p,&w,&r)||!repeat(&w,&p,0))return 4;
    for(unsigned i=1;i<=3;i++)if(repeat(&w,&p,i))return 5;
    for(unsigned i=0;i<6;i++){
        if(!distinct(&t.p,t.states+i,0)||distinct(&t.p,t.states+i,1))return 6;
        printf("family\t%u\tX=7 int=8 f=9\toptional hit or marker\tprotected through name read\n",i);
    }
    if(!final25(&t.b))return 7;
    puts("supplement only\tbalanced variadic substitution\tconditional parser and host rules\tB open");
    return ferror(stdout)?4:0;
}
