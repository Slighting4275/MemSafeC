/* This interpreter observes actual cell values. Token identity is distinct
 * from the destination, so replacing a job cannot retarget its old write. */
typedef struct { unsigned id, epoch, value; bool live; } Survivor;
typedef struct { Survivor *cell; unsigned epoch, digit; bool owned; } JobToken;

static void survivor_write(CleanupMachine *m, Survivor *p, unsigned epoch, unsigned digit) {
    REQUIRE(p->id && p->live && epoch==p->epoch && !m->terminal);
    p->value=10*p->value+digit;
    cleanup_note(m,p->value);
}
static void survivor_run(CleanupMachine *m, JobToken *job) {
    if(!job->owned)return;
    job->owned=false;
    if(job->digit)survivor_write(m,job->cell,job->epoch,job->digit);
    if(job->digit==9)m->terminal=true;
}
static CleanupMachine survivor_model(bool trap) {
    CleanupMachine m={};
    for(unsigned n=0;n<2;n++){
        Survivor a={1,n,1,true},b={2,n,2,true};
        JobToken job={&a,n,3,true};
        if(trap){
            Survivor c={3,n,4,true};
            JobToken first={&b,n,9,true};
            survivor_write(&m,&c,n,1);
            survivor_run(&m,&first);
            REQUIRE(m.terminal && job.owned && a.value==1);
            return m;
        }
        JobToken captured=job;
        job=(JobToken){&b,n,4,true};
        survivor_run(&m,&captured);
        if(n)survivor_run(&m,&job);
        JobToken inner={&a,n,7,true};
        survivor_run(&m,&inner);
        survivor_write(&m,&a,n,6);
        survivor_write(&m,&a,n,5);
        survivor_run(&m,&job);
        cleanup_note(&m,a.value);
        cleanup_note(&m,b.value);
        JobToken temp={&b,n,8,true};
        survivor_run(&m,&temp);
        cleanup_note(&m,b.value);
        REQUIRE(!temp.owned && !inner.owned && !job.owned && !captured.owned);
    }
    Survivor arena={4,3,5,true};
    JobToken dep={&arena,arena.epoch,6,true};
    survivor_run(&m,&dep);
    cleanup_note(&m,arena.value);
    arena.live=false;
    ++arena.epoch;
    return m;
}
static void survivor_trace(void) {
    for(unsigned i=0;i<2;i++){
        const char *path=i?"build/tests/surviving-c":"build/tests/surviving-native";
        Result build=run_command((const char *[]){"build/safec23","build",
            i?"--backend=filcc":"--backend=native","--no-review","verification/surviving_trace.sc","-o",path,nullptr});
        REQUIRE(!build.status);
        free_result(build);
        for(unsigned t=0;t<2;t++){
            CleanupMachine model=survivor_model(t);
            Result r=run_command((const char *[]){path,t?"terminal":nullptr,nullptr});
            REQUIRE(r.status==(model.terminal?37:0)&&!r.err.size&&r.out.size==model.length&&
                    !memcmp(model.word,r.out.data,model.length));
            free_result(r);
        }
    }
    puts("PASS surviving traces: 2 backends, 13 normal writes and 2 terminal writes each");
}

static void survivor_cases(void) {
    static const char *const bodies[]={
        "a->p=p;return b->p;",
        "if(n)a->p=p;else a->p=p;return b->p;",
        "if(n)a->p=p;return b->p;",
        "if(n)return b->p;a->p=p;return b->p;",
        "while(n){a->p=p;--n;}return b->p;",
        "int *saved=b->p;a->p=p;return saved;",
        "a->p=p;b->p=r;return a->p;",
        "a->p=p;return b->p;"
    };
    static const char *const actions[]={
        "self->p->x=8;", "self->p->x+=2;", "change(self->p,2);",
        "if(self->flag)self->p->x=6;", "defer {self->p->x=2;}",
        "self->p->x=2;self->p->x=3;", "self->p->x=1;", "self->p->x=4;"
    };
    static_assert(sizeof bodies/sizeof *bodies==8 && sizeof actions/sizeof *actions==8);
    for(unsigned i=0;i<48;i++){
        unsigned k=(i/2)%8;
        char path[128],text[4096];
        snprintf(path,sizeof path,"build/tests/surviving-%u.sc",i);
        bool bypass=k>=2&&k<=5;
        const char *cell=k==7?(i%2?"v":"z"):i%2?(bypass||k>=6?"x":"y"):(bypass||k>=6?"z":"x");
        int len;
        if(i<16)len=snprintf(text,sizeof text,
            "struct Box{int *p;};static int *mix(struct Box *a,struct Box *b,int *p,int *r,unsigned n){%s}\n"
            "int run(unsigned n){int x=1;int y=2;int z=3;int v=4;struct Box a={&x};struct Box c={&v};"
            "struct Box *u=&a;struct Box *b=%s;int *p=mix(u,b,&y,%s,n);%s=5;return *p;}int main(void){return run(1);}\n",
            bodies[k],k==7?"n?u:&c":"u",k==6?"&x":k==7?"&z":"&v",cell);
        /* The first 16 calls pass overlapping mutable arguments. Also test
         * their original overwrite/retain question with the alias created
         * inside the function, so it can actually reach the return. */
        else if(i>=32)len=snprintf(text,sizeof text,
            "struct Box{int *p;};static int *mix(struct Box *a,struct Box *c,int *p,int *r,unsigned n){"
            "struct Box *b=%s;%s}\n"
            "int run(unsigned n){int x=1;int y=2;int z=3;int v=4;struct Box a={&x};struct Box c={&v};"
            "int *p=mix(&a,&c,&y,&z,n);%s=5;return *p;}int main(void){return run(1);}\n",
            k==7?"n?a:c":"a",bodies[k],k==6?(i%2?"z":"v"):cell);
        else len=snprintf(text,sizeof text,
            "struct Pair{int x;int y;};[[sc::drop(clean)]] struct W{struct Pair *p;unsigned flag;};struct B{struct W w;};"
            "static void change(struct Pair *p,unsigned n){if(n)change(p,n-1);else p->x=3;}"
            "static void clean(struct W *self){%s}\n"
            "int run(unsigned n){struct Pair a={1,2};struct Pair *p=&a;int *q;{%sq=&p->%s;%s}return *q;}"
            "int main(void){return run(1);}\n",actions[k],
            k==6?"struct B group={{p,n}};":"struct W w={p,n};",i%2?"x":"y",
            k==7?"if(n)return *q;":"");
        REQUIRE(len>0&&(size_t)len<sizeof text);
        write_file(path,text);
        Result r=run_command((const char *[]){"build/safec23","check",path,nullptr});
        bool ok=i<16 ? r.status==1&&strstr(r.err.data,"error[SC0401]: cannot pass aliasing borrows")
                     : (i&1)?r.status==1&&strstr(r.err.data,"error[SC0401]"):r.status==0;
        if(!ok)fprintf(stderr,"surviving %u got %d %s\n",i,r.status,r.err.data);
        REQUIRE(ok);
        free_result(r);
    }
    puts("PASS surviving frontend: 16 accepted and 32 SC0401 decisions");
}
