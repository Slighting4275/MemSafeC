#define GD25_DRIVER driver25
#include "gd25_check.c"
#include "gd26_wire.h"
#include "gd26_consumer.h"
#include "gd26_scan.h"
#include "gd26_storage.h"
#include "gd26_lexer.h"
#include "gd26_route.h"
bool decode26(const Lexer26 *);
typedef struct {
    Proof25 p;
    Prefix25 a;
    Lifetime25 b;
    State25 states[6];
    U25 life[32];
} Base26;

static bool base26(Base26 *t){
    Proof25 *p=&t->p;
    if(!import25(p)||!cuts25())return false;
    binary24("build/tests/gd25_prefix.cert",&t->a,sizeof t->a);
    binary24("build/tests/gd25_lifetime.cert",&t->b,sizeof t->b);
    sc_sha256((U25*)&t->a,sizeof t->a,p->left);
    sc_sha256((U25*)&t->b,sizeof t->b,t->life);
    Prefix25 a;Lifetime25 b;
    binary24("verification/gd26-base/gd25_prefix.cert",&a,sizeof a);
    binary24("verification/gd26-base/gd25_lifetime.cert",&b,sizeof b);
    U25 left[32];sc_sha256((U25*)&a,sizeof a,left);
    if(memcmp(b.left,left,32)||memcmp(a.input,b.input,32))return false;
    memcpy(a.input,p->digest,32);memcpy(b.input,p->digest,32);memcpy(b.left,p->left,32);
    if(memcmp(&a,&t->a,sizeof a)||memcmp(&b,&t->b,sizeof b))return false;
    if(!orders25(p,&t->a,t->states,false)||!frontend25(p,&t->a)||
       !lifetime_proof25(p,t->states,&t->b,false))return false;
    for(unsigned i=0;i<6;i++)for(unsigned j=3;j<5;j++)
        if(!builtin25(p,t->states+i,t->b.order[i].builtin+j-3,j))return false;
    return true;
}
enum Verdict26 {
    Valid26,Input26,Extent26,Source26,Induction26,Body26,Table26,Frame26,
    Promotion26,Connection26,File26,Argument26,Release26
};
static enum Verdict26 lexer26(const Base26 *t,const Lexer26 *w,const U25 *writes){
    if(memcmp(w->prefix,t->p.left,32)||memcmp(w->life,t->life,32))return Input26;
    if(!vector26(&w->raw,false)||!vector26(&w->pp,true))return Extent26;
    if(memcmp(w->writes,writes,7))return Source26;
    if(!loops26(w))return Induction26;
    unsigned seen=0;
    for(unsigned i=0;i<Cases26;i++){
        const Edge26 *e=w->path+i;
        if(!step26(w,e)||(seen&(1u<<e->rule)))return Body26;
        seen|=1u<<e->rule;
    }
    if(seen!=(1u<<Cases26)-1)return Body26;
    if(!dynamic26(&t->p,w)||memcmp(w->old_symbols,t->b.retain,4))return Table26;
    for(unsigned i=0;i<6;i++)if(!lift26(&t->p,t->states+i,w,i))return Frame26;
    if(!close26(&t->p,&t->b,w))return Table26;
    return w->claim==1?Valid26:Promotion26;
}
static enum Verdict26 downstream26(const Base26 *t,const Lexer26 *w,const Route26 *r){
    U25 expected[32];sc_sha256((const U25*)w,sizeof *w,expected);
    if(memcmp(expected,r->lexer,32)||memcmp(w->fields,r->fields,sizeof w->fields))return Connection26;
    if(!cleanup26(&t->b,w,r))return Release26;
    if(!files26(&t->p,r))return File26;
    if(!arguments26(r))return Argument26;
    if(!parse26(w)||!emit26(r))return Frame26;
    return r->claims[0]==t->b.gaps&&!r->claims[1]&&!r->claims[2]&&!r->claims[3]?Valid26:Promotion26;
}
#define BAD26(part,change,why,label) do { \
    Lexer26 l=*w;Route26 x=*r;change; \
    enum Verdict26 actual=(part)?downstream26(t,&l,&x):lexer26(t,&l,w->writes); \
    if(actual!=(why)){fprintf(stderr,"unexpected verdict %d at %d\n",actual,__LINE__);return false;} \
    printf("reject\t%s\trule=%s\n",label,#why); \
}while(0)
static bool reject26(const Base26 *t,const Lexer26 *w,const Route26 *r){
    BAD26(0,l.fields[1][2]=1,Frame26,"wrong earlier ID");
    BAD26(0,memcpy(l.fields[1],l.fields[0],5),Frame26,"missing order, duplicated predecessor");
    BAD26(0,l.owner++,Frame26,"wrong owner");
    BAD26(0,l.raw.width--,Extent26,"element width");
    BAD26(0,l.raw.last_power++,Extent26,"overflowing growth");
    BAD26(0,l.pp.stop[0]=0,Extent26,"missing extent stop");
    BAD26(0,l.raw.next_epoch=1,Extent26,"stale epoch");
    BAD26(0,l.raw.retain[2]=0,Extent26,"lost by-value alias");
    BAD26(0,l.writes[1]--,Source26,"omitted assignment");
    BAD26(0,l.path[Tick26].look--,Body26,"missing lookahead");
    BAD26(0,l.path[Float26]=l.path[Integer26],Body26,"missing branch");
    BAD26(0,l.path[Name26].offset++,Body26,"changed query");
    BAD26(0,l.temporary[2]=0,Induction26,"uninitialized decoded byte");
    BAD26(0,l.loop[6]=0,Induction26,"zero progress");
    BAD26(0,l.rank[0]=0,Body26,"missing induction premise");
    BAD26(0,l.branches[1]=78,Table26,"excluded growth");
    BAD26(0,l.probe[2]=0,Table26,"skipped mismatch");
    BAD26(0,l.retained[1][2]=1,Table26,"lost entry at rehash plus realloc");
    BAD26(0,l.old_symbols[3]=0,Table26,"changed prefix");
    BAD26(1,x.recursive[2]=0,File26,"missing depth restoration");
    BAD26(1,x.arg[2]=0,Argument26,"missing child effect");
    BAD26(1,x.release[0]=7,Release26,"premature retirement");
    BAD26(1,x.release[6]=6,Release26,"double destroy");
    BAD26(1,x.failure[3]=0,Release26,"omitted false arm");
    BAD26(1,x.claims[1]=1,Promotion26,"lexer as B");
    BAD26(1,x.claims[2]=1,Promotion26,"private as C");
    BAD26(1,x.claims[3]=1,Promotion26,"executable correspondence");
    BAD26(1,memcpy(x.lexer,w->prefix,32),Connection26,"prefix as lifetime");
    /* Each order has a valid predecessor and continuation in the
       original pair. Cross only the connection. */
    for(unsigned i=0;i<6;i++)for(unsigned j=0;j<6;j++)if(i!=j){
        Route26 x=*r;memcpy(x.fields[i],r->fields[j],5);
        if(downstream26(t,w,&x)!=Connection26)return false;
    }
    puts("reject\tcrossed valid order boundaries\t30/30");
    return true;
}
#ifndef GD26_DRIVER
#define GD26_DRIVER main
#endif
int GD26_DRIVER(int argc,char **argv){
    if(argc!=2)return 4;
    Base26 t={};Lexer26 w;Route26 r;
    if(!base26(&t))return 2;
    binary24("build/tests/gd26_lexer.cert",&w,sizeof w);
    if(!decode26(&w))return 2;
    enum Verdict26 result=lexer26(&t,&w,w.writes);
    if(result){fprintf(stderr,"lexer rule %d\n",result);return 2;}
    for(unsigned i=0;i<6;i++)printf("lexer\t%u\t%u,%u,%u,4,5\tentry=168\tkeep,grow\n",
        i,w.fields[i][0],w.fields[i][1],w.fields[i][2]);
    for(unsigned i=0;i<Cases26;i++){
        Edge26 e=w.path[i];
        printf("step\t%u\tmin=%u\tlook=%u\tquery=%u\tpush=%u\tdiag=%u\texit=%u\n",
            e.rule,e.minimum,e.look,e.query,e.append,e.diagnostic,e.successor);
    }
    puts("lexer\t20 path schemas\t13 inner ranks\t431 AST effects\thost service contracts");
    if(!strcmp(argv[1],"lexer"))return ferror(stdout)?4:0;
    if(strcmp(argv[1],"route"))return 4;
    binary24("build/tests/gd26_route.cert",&r,sizeof r);
    result=downstream26(&t,&w,&r);
    if(result){fprintf(stderr,"route rule %d\n",result);return 2;}
    if(!reject26(&t,&w,&r)||!run25(&t.p)||consumer26(&t.p))return 1;
    puts("B\topen\texternal-writers,caller-inputs,last-uses\tC=0/40\tshared=0/52\tclass6=0\tclass7=0");
    return ferror(stdout)?4:0;
}
