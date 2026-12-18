/* Each negative has a conflicting access followed by a demanded
 * descriptor. Positive controls change storage, order or projection. */
static void origin_cases(void) {
    static const struct {bool reject; const char *body;} cases[]={
        {true,"struct Box a={&x}; x=4; return *a.p;"},
        {false,"struct Box a={&x}; y=4; return *a.p;"},
        {true,"struct Box a={&x}; struct Box b=a; x=4; return *b.p;"},
        {false,"struct Box a={&x}; struct Box b=a; b.p=&y; x=4; return *b.p;"},
        {true,"struct Box a={&x}; struct Box b=a; b.p=&y; x=4; return *a.p;"},
        {true,"struct Nest a={{&x},&y}; x=4; return *a.b.p;"},
        {false,"struct Nest a={{&x},&y}; x=4; return *a.q;"},
        {true,"struct Box a={&x}; if(n) a.p=&y; x=5; return *a.p;"},
        {false,"struct Box a={&x}; if(n) a.p=&y; else a.p=&z; x=5; return *a.p;"},
        {true,"struct Box a={&y}; while(n>0){a.p=&x; n=n-1;} x=3; return *a.p;"},
        {true,"struct Box a={&y}; struct Box *p=&a; p->p=&x; x=3; return *a.p;"},
        {false,"struct Box a={&y}; struct Box *p=&a; p->p=&x; y=3; return *a.p;"},
        {true,"struct Box a={&x}; struct Box *p=&a; x=4; return *p->p;"},
        {true,"int *p=&x; int **q=&p; *q=&y; y=5; return *p;"},
        {false,"int *p=&x; int **q=&p; *q=&y; x=5; return *p;"},
        {true,"int *p=&x; int *q=p; struct Box a={&*q}; *p=2; return *a.p;"},
        {false,"int *p=&x; int *q=p; struct Box a={&*q}; int t=*a.p; *p=2; return t;"},
        {true,"struct Box a={&x}; int *p=a.p; int *q=&*p; x=5; return *q;"},
        {true,"struct Box a[2]={{&x},{&y}}; x=3; return *a[0].p;"},
        {false,"struct Box a[2]={{&x},{&y}}; z=3; return *a[1].p;"},
        {true,"int *a[2]={&x,&y}; y=4; return *a[n];"},
        {true,"struct Box a={&x}; struct Box b=pass(a); x=4; return *b.p;"},
        {true,"struct Box a={&x}; int *p=get(a); x=4; return *p;"},
        {true,"struct Box a={&x}; x=4; return read(a);"},
        {true,"struct Box a={&x}; struct Box b={&y}; struct Box *p=n?&a:&b; p->p=&z; z=4; return *a.p;"},
        {true,"struct Box a={&x}; struct Box b={&y}; struct Box *p=n?&a:&b; p->p=&z; x=4; return *a.p;"},
        {false,"struct Box a={&x}; struct Box b={&y}; a=b; x=4; return *a.p;"},
        {true,"struct Box a={&x}; struct Box b={&y}; a=b; y=4; return *a.p;"},
        {true,"int a[4]={1,2,3,4}; int[_Slice] s=a[1..4]; int[_Slice] t=s[1..3]; a[2]=0; return t[0];"},
        {false,"int a[4]={1,2,3,4}; int[_Slice] s=a[1..4]; int[_Slice] t=s[1..3]; int v=t[0]; a[2]=0; return v;"},
        {true,"int a[3]={1,2,3}; int[_Slice] s=a[1..3]; a[1]=0; s[0]=1; return 0;"},
        {false,"int a[3]={1,2,3}; int[_Slice] s=a[0..3]; s=s[1..3]; return s[0];"},
        {true,"struct Box a={&y}; put(&a,&x); x=4; return *a.p;"},
        {false,"struct Box a={&y}; put(&a,&x); y=4; return *a.p;"},
        {true,"struct Box a={&x}; struct Box b=pass(pass(a)); x=4; return *b.p;"},
        {false,"struct Box a={&x}; struct Box b=pass(a); y=5; return *b.p;"},
        {true,"struct Box a={&x}; struct Box b={&y}; struct Box *p=n?&a:&b; int *q=p->p; y=5; return *q;"},
        {false,"struct Box a={&x}; struct Box b={&y}; struct Box *p=n?&a:&b; int *q=p->p; z=5; return *q;"},
    };
    unsigned rejected=0;
    REQUIRE(sizeof cases/sizeof cases[0]==38);
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){
        char path[80],text[2048];
        snprintf(path,sizeof path,"build/tests/origin-%u.sc",i);
        int size=snprintf(text,sizeof text,
            "struct Box {int *p;}; struct Nest {struct Box b; int *q;};\n"
            "static struct Box pass(struct Box a){return a;}\n"
            "static int *get(struct Box a){return a.p;}\n"
            "static void put(struct Box *b,int *p){b->p=p;}\n"
            "static int read(struct Box a){return *a.p;}\n"
            "int run(unsigned n){int x=1; int y=2; int z=3; %s}\nint main(void){return run(1);}\n",cases[i].body);
        REQUIRE(size>0&&(size_t)size<sizeof text);
        write_file(path,text);
        Result r=run_command((const char *[]){"build/safec23","check",path,nullptr});
        bool ok=cases[i].reject?r.status==1&&strstr(r.err.data,"error[SC0401]"):r.status==0;
        if(!ok)fprintf(stderr,"origin-%u expected %u got %d %s\n",i,cases[i].reject,r.status,r.err.data);
        REQUIRE(ok);
        rejected+=cases[i].reject;
        free_result(r);
    }
    REQUIRE(rejected==24);
    puts("PASS origin frontend: 14 accepted and 24 SC0401 decisions");
}
