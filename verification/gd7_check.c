/* Offline GD7 kernel. No compiler headers, solver, or extraction routines. */
#include "gd7_format.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define check(x) do { if(!(x)) return false; } while(0)
enum { Parent=1, Older=2, Latest=4, Scratch=8 };
enum { Header, Shift, Issue, Allocate, Store, Reset, Guard, Transfer, Update,
       ReadOld, ReadNew, Restore, Drop, Stop };
typedef struct { unsigned use,kill,next,alternative; } Rule;

/* Closed grammar. Each production emits one demand equation. A use is
 * required even when the value copied into its destination later dies. */
static bool derive(const char *source, unsigned *live) {
    const char *cursor=strstr(source,"int *p = &r.tag;");
    check(cursor);
    check(cursor==source+251);
    check(!strncmp(source,"struct Slot { int *_Owned _Nullable first; int *_Owned _Nullable other; };\n"
        "struct Record { int tag; struct Slot pair; };\n"
        "struct Links { const int *older; const int *latest; };\n"
        "int collect(struct Record r, uint64_t x, uint64_t end, uint64_t cut) {\n    ",251));
    Rule rule[Stop]={};
    unsigned pc=0;
#define parse(text,u,k,n,b) do { \
    cursor+=strspn(cursor," \t\n"); \
    check(!strncmp(cursor,text,sizeof(text)-1)); \
    cursor+=sizeof(text)-1; rule[pc++]=(Rule){u,k,n,b}; \
} while(0)
    cursor+=strlen("int *p = &r.tag;");
    cursor+=strspn(cursor," \t\n");
    const char *initial="struct Links h = {&*p,&*p};";
    check(!strncmp(cursor,initial,strlen(initial)));
    cursor+=strlen(initial);
    parse("while (x < end) {",0,0,Shift,ReadOld);
    parse("h.older = h.latest;",Latest,Older,Issue,Stop);
    parse("h.latest = &*p;",Parent,Latest,Allocate,Stop);
    parse("arena A {\n            int *scratch = arena_alloc(A, int);",0,Scratch,Store,Stop);
    parse("*scratch = *h.latest;",Scratch|Latest,0,Reset,Stop);
    parse("arena reset A;\n        }",0,Scratch,Guard,Stop);
    parse("if (x < cut) {",0,0,Transfer,Update);
    parse("int *_Owned _Nullable local = _Take(r.pair.first);\n            r.pair.first = local;\n        }",0,0,Update,Stop);
    parse("x = x + 1;\n    }",0,0,Header,Stop);
    parse("int a = *h.older;",Older,0,ReadNew,Stop);
    parse("int b = *h.latest;",Latest,0,Restore,Stop);
    parse("*p = a;",Parent,0,Drop,Stop);
    parse("return b;\n}",0,Parent|Older|Latest,Stop,Stop);
#undef parse
    check(pc==Stop);
    check(!strcmp(cursor,"\nint main(void) {\n    return collect((struct Record){3,{nullptr,nullptr}},0,4,3);\n}\n"));
    bool changed;
    do {
        changed=false;
        for(unsigned i=Stop;i--;){
            Rule q=rule[i];
            unsigned next=live[q.next]|live[q.alternative];
            unsigned v=q.use|(next&~q.kill);
            check(!(live[i]&~v));
            if(v!=live[i]) { live[i]=v; changed=true; }
        }
    } while(changed);
    /* Independent shortest witness characterization, by search over
       continuations with no intervening definition. */
    for(unsigned i=0;i<Stop;i++) for(unsigned bit=1;bit<=Scratch;bit*=2) {
        unsigned pending=1u<<i,seen=0;
        bool found=false;
        while(pending){
            unsigned j=0;
            while(!(pending&(1u<<j))) ++j;
            seen|=1u<<j;
            if(j!=Stop) {
                Rule q=rule[j];
                if(q.use&bit) {found=true;break;}
                if(!(q.kill&bit)) pending|=(1u<<q.next)|(1u<<q.alternative);
            }
            pending&=~seen;
        }
        check(found==!!(live[i]&bit));
    }
    return true;
}

typedef struct { uint8_t sites[Slots],invalid[Slots]; } State;
static void copy(State *s,unsigned to,unsigned from){
    s->sites[to]=s->sites[from];
    s->invalid[to]=s->invalid[from];
}
/* Normalize the administrative locals of the pinned lowering. */
static bool step(State *s,const Observation *r) {
    unsigned d=r->dst;
    if(r->kind==3){
        unsigned bit=d==5?1:d==9?2:d==11?4:d==15?8:d==17?16:0;
        check(bit);
        /* The object of the earlier run, 32, no longer is the one to be returned. */
        if(bit==16)for(unsigned j=0;j<Slots;j++)if(s->sites[j]&16)s->sites[j]=(s->sites[j]&~16)|32;
        s->sites[d]=bit;
        s->invalid[d]=0;
    } else if(r->kind==4) {
        check(d<Slots&&r->src<Slots);
        copy(s,d,r->src);
    } else if(r->kind==23){
        switch(d) {
        case 8: case 10: case 14: case 33: copy(s,d,4);break;
        case 7: if(r->src==9)copy(s,36,9);
                if(r->src==11)copy(s,37,11);
                break;
        case 6: if(r->src==7){copy(s,34,36);copy(s,35,37);}
                else if(r->src==13)copy(s,34,13);
                else if(r->src==15)copy(s,35,15);
                else return false;
                break;
        case 13: case 19: case 31: copy(s,d,35);break;
        case 28: copy(s,d,34);break;
        case 18: copy(s,d,16);break;
        }
    } else if(r->kind==16||(r->kind==8&&d==4)||(r->kind==21&&r->offset==727)){
        unsigned conflict=r->kind==16?16|32:r->kind==8?14:15;
        for(unsigned j=0;j<Slots;j++) if(s->sites[j]&conflict)s->invalid[j]=1;
    }
    return true;
}
static const unsigned start[]={0,32,36,76,102,109,110,116};
static bool solve(const Certificate *c) {
    const Origin root={0,1,0,0,1,0,0,0},child={4,0,0,1,0,1,1,0},arena={UINT32_MAX,0,0,0,1,0,0,1};
    check(c->count==116&&c->version==7);
    for(unsigned j=0;j<6;j++)check(!memcmp(c->origin+j,j==0?&root:j>=4?&arena:&child,sizeof root));
    const unsigned edges[][3]={{101,1,0},{102,2,3},{102,4,5},{103,0,0},{101,6,0},{101,6,0},{101,1,0}};
    State entry[Blocks]={};
    bool changed;
    do {
        changed=false;
        for(unsigned i=0;i<Blocks;i++){
            const Observation *b=c->rows+start[i];
            check(b->kind==edges[i][0]&&b->src==edges[i][1]&&b->dst==edges[i][2]);
            State s=entry[i];
            for(unsigned j=start[i]+1;j<start[i+1];j++)check(step(&s,c->rows+j));
            for(unsigned k=0;k<(b->kind==103?0u:b->kind==102?2u:1u);k++){
                State *t=entry+edges[i][k+1],old=*t;
                for(unsigned h=0;h<Slots;h++){
                    t->sites[h]|=s.sites[h];
                    t->invalid[h]|=s.invalid[h];
                }
                changed|=memcmp(&old,t,sizeof old)!=0;
            }
        }
    } while(changed);
    for(unsigned i=0;i<Blocks;i++){
        State s=entry[i];
        for(unsigned j=start[i];j<start[i+1];j++){
            const Observation *r=c->rows+j;
            check(r->block==i);
            if(j!=start[i])check(r->kind<=24&&step(&s,r));
            check(!memcmp(r->sites,s.sites,Slots)&&!memcmp(r->invalid,s.invalid,Slots));
        }
    }
    return true;
}

/* Abstract a finite collection at an arbitrary distinguished site.
 * left and right stand for existential summaries of entire subtrees.
 * A leaf can be one of many holders for the same dynamic instance. */
static bool multiplicity(void){
    for(unsigned m=0;m<256;m++){
        bool left=m&1,right=m&2,leaf=m&4,replacement=m&8;
        bool alias=m&16,future=m&32,valid=m&64,overlap=m&128;
        bool rest=left||right;
        bool before=left||(leaf||right);
        check(before==(rest||leaf));
        bool next=left||(replacement||right);
        check(next==(rest||replacement));
        check(!rest||next);
        check((!next)==(!left&&!replacement&&!right));
        bool copy=alias&&leaf;
        check((rest||leaf||copy)==before);
        /* A concretely conflicting demanded occurrence has a witness
           on the retained side or at the newly installed leaf. */
        if((copy||right)&&future&&valid&&overlap)check(before);
        if((left||right)&&future&&valid&&overlap)check(next);
    }
    return true;
}
static bool holds(const Observation *r,unsigned slot,unsigned site){
    return !r->invalid[slot]&&(r->sites[slot]&site)==site;
}
static unsigned take(unsigned *p){
    unsigned v=*p;
    *p=0;
    return v;
}
static bool induction(const Certificate *c,const unsigned *live){
    const Observation *r=c->rows;
    check(live[Header]==7&&live[Shift]==5&&live[Issue]==3&&live[Store]==15);
    check(live[ReadOld]==7&&live[ReadNew]==5&&live[Restore]==1&&!live[Drop]);
    const unsigned map[][5]={{6,260,3,0,5},{18,290,3,4,9},{26,294,3,4,11},{31,272,23,7,6},
        {39,340,23,6,13},{43,330,23,13,6},{48,369,3,4,15},{52,358,23,15,6},
        {54,419,3,UINT32_MAX,17},{64,464,23,6,19},{67,463,7,19,0},{70,452,8,18,16},
        {79,679,23,6,28},{82,678,7,28,0},{87,701,23,6,31},{90,700,7,31,0},
        {98,715,8,33,4},{101,727,21,0,0},{103,576,2,0,23},{107,609,6,24,0}};
    for(unsigned j=0;j<sizeof map/sizeof *map;j++){
        const Observation *o=r+map[j][0];
        check(o->offset==map[j][1]&&o->kind==map[j][2]&&o->src==map[j][3]&&o->dst==map[j][4]);
    }
    check(r[103].kind==2&&r[107].kind==6&&r[103].src==0&&r[107].dst==0);
    for(unsigned j=103;j<=107;j+=4)check(r[j].depth==2&&r[j].first==1&&!r[j].last);
    check(r[43].offset==330&&r[52].offset==358&&r[48].offset==369);
    check(r[67].kind==7&&r[70].kind==8&&r[71].kind==17&&r[72].kind==16);
    check(r[82].kind==7&&r[90].kind==7&&r[98].kind==8&&r[101].kind==21);
    /* Names 1,2,3 denote previous, current and fresh occurrences.
       Static projection forgets age after the first two iterations. */
    unsigned a=2,b=4;
    for(unsigned phase=0;phase<3;phase++){
        check(holds(r+32,34,a)&&holds(r+32,35,b)&&holds(r+32,4,1));
        if(!phase)check(holds(r+31,34,a)&&holds(r+31,35,b));
        for(unsigned owned=0;owned<4;owned++)for(unsigned path=0;path<3;path++){
            const uint32_t *w=c->edge[phase*12+owned*3+path];
            check(!w[0]&&!w[1]&&w[2]==phase&&w[3]==owned&&w[4]==path&&w[5]==a&&w[6]==b);
            unsigned first=owned&1,other=owned&2,older=1,latest=2,epoch=0,install=0;
            unsigned free1=0,free2=0;
            if(path){
                older=latest;
                check(holds(r+43,34,b)&&holds(r+43,35,b));
                latest=3;
                check(older!=latest&&holds(r+52,35,8)&&holds(r+67,19,8));
                check(holds(r+70,16,16)&&r[72].invalid[16]);
                ++epoch;
                if(path==2){
                    unsigned local=take(&first);
                    check(!(local&other)&&!first);
                    unsigned incoming=take(&local),previous=first;
                    first=take(&incoming);
                    check(!local&&!previous&&!incoming);
                    ++install;
                }
                check((first|other)==owned&&!(first&other));
                for(unsigned j=102;j<=115;j++){
                    check(holds(r+j,34,b)&&holds(r+j,35,8)&&holds(r+j,4,1));
                    check(r[j].invalid[16]);
                }
                check(holds(r+32,34,b)&&holds(r+32,35,8));
            } else {
                check(holds(r+82,28,a)&&holds(r+90,31,b));
                check(holds(r+98,4,1)&&r[98].invalid[34]&&r[98].invalid[35]);
                check(r[101].invalid[4]);
                older=latest=0;
                free1=take(&other);
                free2=take(&first);
                check((free1|free2)==owned&&!(free1&free2));
            }
            check(w[7]==older&&w[8]==latest&&w[9]==epoch&&w[10]==install);
            check(w[11]==(first|other)&&w[12]==free1&&w[13]==free2);
            check(w[14]==!!latest&&w[15]==!!older);
        }
        a=b;b=8;
    }
    return true;
}
#include "gd7_fragment.h"
static char emitted[8192];
static bool verify(const Certificate *c,const char *source){
    unsigned live[Stop+1]={};
    return derive(source,live)&&solve(c)&&multiplicity()&&induction(c,live)&&fragment(emitted,c);
}
static int replay(const char *file,const char *source,bool test){
    Certificate c;
    FILE *f=fopen(file,"rb");
    if(!f)return 4;
    size_t n=fread(&c,1,sizeof c,f);
    int tail=fgetc(f);
    if(ferror(f)||fclose(f))return 4;
    if(n!=sizeof c||tail!=EOF)return 1;
    if(c.version!=7)return 2;
    if(c.count>Capacity)return 3;
    if(!verify(&c,source))return 1;
    if(test){
        unsigned count=0;
#define mutate(field) do { c.field^=1; if(verify(&c,source))return 4; c.field^=1; count++; }while(0)
        mutate(count);
        for(unsigned j=0;j<36;j++)for(unsigned k=0;k<16;k++)mutate(edge[j][k]);
        for(unsigned j=0;j<c.count;j++){
            mutate(rows[j].sites[34]);
            mutate(rows[j].invalid[35]);
        }
        for(unsigned j=0;j<6;j++){
            mutate(origin[j].parents);
            mutate(origin[j].ancestors);
            mutate(origin[j].root);
        }
        mutate(rows[103].last);
        mutate(rows[107].first);
        mutate(rows[110].src);
        mutate(rows[32].dst);
        mutate(rows[48].offset);
        mutate(rows[101].kind);
        printf("PASS GD7 %u mutation rejections\n",count);
    }
    puts("PASS GD7 holder inclusion 116 boundaries, 36 header cases");
    return 0;
}
int main(int argc,char **argv){
    if(argc<3||argc>4)return 4;
    FILE *unit=fopen("build/tests/gd7.c","rb");
    if(!unit)return 4;
    size_t size=fread(emitted,1,sizeof emitted,unit);
    if(ferror(unit)||fclose(unit))return 4;
    if(size==sizeof emitted)return 3;
    if(memchr(emitted,0,size))return 1;
    FILE *f=fopen(argv[2],"rb");
    char source[4096]={};
    if(!f)return 4;
    size_t n=fread(source,1,sizeof source,f);
    if(ferror(f)||fclose(f))return 4;
    if(n==sizeof source)return 3;
    if(memchr(source,0,n))return 1;
    return replay(argv[1],source,argc==4);
}
