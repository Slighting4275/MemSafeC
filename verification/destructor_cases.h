/* Paired operations differ only in which cell is mutated. The final
 * semantic use is in cleanup, including callees which exit by dropping
 * their aggregate argument. */
static void destructor_cases(void) {
    static const char *const programs[]={
        "struct Watch a={&x,&y}; @=2;",
        "struct Watch a={&x,&y}; @=2; if(n)return 3;",
        "struct Wrap a={{&x,&y}}; @=2;",
        "struct Watch a[2]={{&x,&y},{&z,&v}}; @=2;",
        "struct Watch a={&x,&y}; @=2; a=(struct Watch){&z,&v};",
        "struct Watch a={&x,&y}; @=2; consume(a);",
        "struct Watch a={&x,&z}; @=2; forward(a,n);",
        "struct Watch a={&x,&y}; if(n)consume(a); @=2;",
        "struct Watch a={&x,&y}; @=2; goto finish;",
        "while(n){struct Watch a={&x,&y}; @=2; break;}",
        "while(n){struct Watch a={&x,&y}; @=2; --n; continue;}",
        "struct Watch a={n?&x:&z,&y}; @=2;",
        "struct Watch a={&x,&y}; defer { @=2; }",
        "int *p=&x; defer { observe(p); } @=2;",
        "struct Watch a={&x,&y}; { struct Watch b={&z,&v}; @=2; }",
        "struct Watch a={&x,&y}; if(n) { @=2; return 3; }",
    };
    enum { N=sizeof programs/sizeof *programs };
    REQUIRE(N==16);
    for(unsigned i=0;i<2*N;i++){
        char path[128],text[4096];
        snprintf(path,sizeof path,"build/tests/destructor-%u.sc",i);
        int size=snprintf(text,sizeof text,
            "[[sc::drop(clean)]] struct Watch {int *p;int *ignored;};\n"
            "struct Wrap {struct Watch item;};\n"
            "static void observe(int *p){*p=7;}\n"
            "static void clean(struct Watch *self){observe(self->p);}\n"
            "static void consume(struct Watch a){(void)0;}\n"
            "static void forward(struct Watch a,unsigned n){if(n)forward(a,n-1);}\n"
            "int run(unsigned n){int x=1;int y=2;int z=3;int v=4;{%s}%s return 0;}\n"
            "int main(void){return run(1);}\n",programs[i/2],i/2==8?"finish:":"");
        REQUIRE(size>0&&(size_t)size<sizeof text);
        char *target=strchr(text,'@');
        REQUIRE(target);
        *target=i%2?'x':'y';
        write_file(path,text);
        Result r=run_command((const char *[]){"build/safec23","check",path,nullptr});
        bool ok=i%2 ? r.status==1&&strstr(r.err.data,"error[SC0401]") : r.status==0;
        if(!ok)fprintf(stderr,"destructor case %u got %d %s\n",i,r.status,r.err.data);
        REQUIRE(ok);
        free_result(r);
    }
    for(unsigned i=0;i<4;i++){
        char path[128],text[1024];
        snprintf(path,sizeof path,"build/tests/destructor-%u.sc",2*N+i);
        const char *end=i<2?"arena reset A;":"arena free A;";
        int size=snprintf(text,sizeof text,
            "[[sc::drop(clean)]] struct Watch {int *p;};\n"
            "static void clean(struct Watch *self){*self->p=4;}\n"
            "int main(void){arena A {int *p=arena_alloc(A,int);"
            "{ struct Watch a={p}; %s } %s }return 0;}\n",i%2?end:"",i%2?"":end);
        REQUIRE(size>0&&(size_t)size<sizeof text);
        write_file(path,text);
        Result r=run_command((const char *[]){"build/safec23","check",path,nullptr});
        REQUIRE(i%2 ? r.status==1&&strstr(r.err.data,"error[SC0406]") : r.status==0);
        free_result(r);
    }
    puts("PASS destructor demand: 18 accepted, 16 SC0401, 2 SC0406");
}

#include <signal.h>
#include "sema/exits.h"

/* A token is indexed by birth, independently of the integer printed by
 * its destructor. Locals hold token numbers, zero denotes no obligation. */
typedef struct {
    unsigned born, discharged, pending, id[64], epoch, deferred;
    bool consumed[64], terminal;
    char word[512];
    size_t length;
} CleanupMachine;

static unsigned cleanup_birth(CleanupMachine *m,unsigned id) {
    REQUIRE(!m->terminal && m->born+1<64);
    m->id[++m->born]=id;
    ++m->pending;
    return m->born;
}
static void cleanup_note(CleanupMachine *m,unsigned id) {
    REQUIRE(!m->terminal);
    size_t left=sizeof m->word-m->length;
    int n=snprintf(m->word+m->length,left,"%u ",id);
    REQUIRE(n>0 && (size_t)n<left);
    m->length+=(size_t)n;
}
static void cleanup_defer(CleanupMachine *m,unsigned id) {
    cleanup_note(m,id);
    ++m->deferred;
}
static unsigned cleanup_move(unsigned *slot) {
    unsigned token=*slot;
    *slot=0;
    return token;
}
static void cleanup_consume(CleanupMachine *m,unsigned *slot) {
    unsigned token=cleanup_move(slot);
    if(!token)return;
    REQUIRE(token<=m->born && !m->consumed[token] && m->pending);
    m->consumed[token]=true;
    --m->pending;
    ++m->discharged;
    cleanup_note(m,m->id[token]);
    m->terminal=m->id[token]==90||m->id[token]>100;
}
static void cleanup_route(CleanupMachine *m,unsigned n) {
    unsigned a=cleanup_birth(m,1),marker=10;
    unsigned *late=&marker;
    marker=11;
    unsigned b=cleanup_birth(m,2);
    if(n==1){
        unsigned parameter=cleanup_move(&b);
        cleanup_note(m,30);
        cleanup_consume(m,&parameter);
    }
    unsigned rhs=cleanup_birth(m,3),old=cleanup_move(&b);
    b=cleanup_move(&rhs);
    cleanup_consume(m,&old);
    unsigned array[2]={};
    if(n<2)for(unsigned j=0;j<2;j++)array[j]=cleanup_birth(m,4+j);
    cleanup_defer(m,13);
    for(unsigned j=2;j--;)cleanup_consume(m,array+j);
    cleanup_consume(m,&b);
    if(n<2){
        unsigned left=cleanup_birth(m,7),right=cleanup_birth(m,8);
        unsigned part=cleanup_move(&left);
        cleanup_consume(m,&right);
        cleanup_consume(m,&left);
        cleanup_note(m,14);
        cleanup_consume(m,&part);
    }
    if(n!=2)cleanup_note(m,15);
    cleanup_defer(m,12);
    cleanup_defer(m,*late);
    cleanup_consume(m,&a);
    REQUIRE(!m->pending);
}
static CleanupMachine expected_cleanup(unsigned mode) {
    CleanupMachine m={};
    if(mode){
        unsigned reserve=cleanup_birth(&m,mode==1?91:mode==2?93:96);
        if(mode==2){
            cleanup_defer(&m,95);
            m.terminal=true;
        }else{
            unsigned stop=cleanup_birth(&m,mode==1?90:104);
            cleanup_defer(&m,mode==1?92:97);
            cleanup_consume(&m,&stop);
        }
        REQUIRE(m.terminal && m.pending==1 && !m.consumed[reserve]);
        return m;
    }
    for(unsigned i=0;i<4;i++)cleanup_route(&m,i);
    for(unsigned i=0;i<3;i++){
        unsigned step=cleanup_birth(&m,20+i);
        if(i==1){
            unsigned arm=cleanup_birth(&m,26);
            cleanup_consume(&m,&arm);
            cleanup_note(&m,27);
        }
        cleanup_defer(&m,25);
        cleanup_consume(&m,&step);
    }
    unsigned generation=++m.epoch;
    unsigned dependent=cleanup_birth(&m,29);
    REQUIRE(generation==m.epoch);
    cleanup_defer(&m,28);
    cleanup_consume(&m,&dependent);
    REQUIRE(!m.pending && m.discharged==m.born && m.deferred==16 && m.born==25);
    ++m.epoch;
    return m;
}

static void destructor_execution(void) {
    for(unsigned i=0;i<2;i++){
        const char *path=i?"build/tests/destructor-c":"build/tests/destructor-native";
        Result build=run_command((const char *[]){"build/safec23","build",
            i?"--backend=filcc":"--backend=native","verification/destructor_trace.sc","-o",path,nullptr});
        if(build.status)fprintf(stderr,"%s",build.err.data);
        REQUIRE(!build.status);
        free_result(build);
        for(unsigned j=0;j<4;j++){
            CleanupMachine model=expected_cleanup(j);
            const char *args[]={path,"1","2","3",nullptr};
            args[j+1]=nullptr;
            Result r=run_command(args);
#if defined(__aarch64__)
            int native_trap=-SIGTRAP;
#else
            int native_trap=-SIGILL;
#endif
            int status=j==0?0:j==1?23:j==2?24:i?-SIGTRAP:native_trap;
            REQUIRE(r.status==status && r.out.size==model.length && !memcmp(model.word,r.out.data,model.length));
            if(j==3&&i)REQUIRE(strstr(r.err.data,"llvm trap intrinsic"));
            else REQUIRE(!r.err.size);
            free_result(r);
        }
    }
    puts("PASS cleanup traces: 2 backends, 25 normal drops and 16 defers each, 6 terminal prefixes");
}
