/* Each pair varies the first divergent field, use order or incoming
 * binding. A concrete conflicting path suffices for rejection. */
static void root_cases(void) {
    static const struct {bool reject;const char *body;} cases[]={
        {false,"int *a=&p->a; q->b=7; return *a;"},
        {true, "int *a=&p->a; q->a=7; return *a;"},
        {false,"int *a=&p->a; int *b=&q->b; *b=7; return *a;"},
        {true, "int *a=&p->a; int *b=&q->a; *b=7; return *a;"},
        {false,"int *a=&u->l.a; v->r.a=7; return *a;"},
        {true, "int *a=&u->l.a; v->l.a=7; return *a;"},
        {false,"struct Pair *a=&u->l; int *b=&a->a; v->r.a=7; return *b;"},
        {true, "struct Pair *a=&u->l; int *b=&a->b; v->l.b=7; return *b;"},
        {false,"int *a=&p->a; struct Pair *r=n?q:&y; r->b=7; return *a;"},
        {true, "int *a=&p->a; struct Pair *r=n?q:&y; r->a=7; return *a;"},
        {false,"int *a=&p->a; while(n>0){q->b=2; n=n-1;} return *a;"},
        {true, "int *a=&p->a; while(n>0){q->a=2; n=n-1;} return *a;"},
        {false,"int *a=&p->a; int t=*a; q->a=2; return t;"},
        {true, "int *a=&p->a; *q=y; return *a;"},
        {false,"int *i=arg.p; int *j=arg.p; int *a=&*i; int t=*a; *j=2; return t;"},
        {true, "int *i=arg.p; int *j=arg.p; int *a=&*i; *j=2; return *a;"},
        {false,"int *i=ptr->p; int *j=ptr->p; int *a=&*i; int t=*a; *j=2; return t;"},
        {true, "int *i=ptr->p; int *j=ptr->p; int *a=&*i; *j=2; return *a;"},
        {false,"struct Pair *i=box.p; struct Pair *j=box.p; int *a=&i->a; j->b=2; return *a;"},
        {true, "struct Pair *i=box.p; struct Pair *j=box.p; int *a=&i->a; j->a=2; return *a;"},
        {false,"struct Pair *i=box.p; struct Pair *j=box.p; int *a=&i->a; int *b=&*a; j->b=2; return *b;"},
        {true, "struct Pair *i=box.p; struct Pair *j=box.p; int *a=&i->a; int *b=&*a; j->a=2; return *b;"},
    };
    unsigned rejected=0;
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){
        char path[128],text[2048];
        snprintf(path,sizeof path,"build/tests/root-%u.sc",i);
        int size=snprintf(text,sizeof text,
            "struct Pair {int a; int b;}; struct Nest {struct Pair l; struct Pair r;};\n"
            "struct Box {int *p;}; struct Ref {struct Pair *p;};\n"
            "int run(unsigned n,struct Box arg,struct Box *ptr,struct Ref box){\n"
            "struct Pair x={1,2}; struct Pair y={3,4}; struct Pair *p=&x; struct Pair *q=p;\n"
            "struct Nest w={{1,2},{3,4}}; struct Nest *u=&w; struct Nest *v=u;\n"
            "%s}\nint main(void){return 0;}\n",cases[i].body);
        REQUIRE(size>0&&(size_t)size<sizeof text);
        write_file(path,text);
        Result r=run_command((const char *[]){"build/safec23","check",path,nullptr});
        bool ok=cases[i].reject?r.status==1&&strstr(r.err.data,"error[SC0401]"):r.status==0;
        if(!ok)fprintf(stderr,"root-%u expected %u got %d %s\n",i,cases[i].reject,r.status,r.err.data);
        REQUIRE(ok); rejected+=cases[i].reject;
        free_result(r);
    }
    REQUIRE(rejected==11 && sizeof cases/sizeof cases[0]==22);
    puts("PASS root frontend: 11 accepted and 11 SC0401 decisions");
}
