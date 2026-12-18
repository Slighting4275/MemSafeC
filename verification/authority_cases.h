/* Check the frontend end to end, including region summary export. */
static void authority_cases(void) {
    static const struct { bool reject; const char *body; } cases[]={
        {true,"int *c=&*p; x=1; return *c;"},
        {true,"int *c=&*p; int *g=&*c; *p=1; return *g;"},
        {true,"const int *c=&*p; *p=1; return *c;"},
        {true,"int *c=&*p; update(p); return *c;"},
        {true,"int *c=same(p); *p=1; return *c;"},
        {true,"int *c=same(incoming); *incoming=1; return *c;"},
        {true,"int *c=same(p); int y=*p; return *c+y;"},
        {true,"x=1; int *c=&*p; return *c;"},
        {true,"int *c=&*p; if (n) *p=2; return *c;"},
        {true,"int *c=&*p; while(n>0) { *p=2; n=n-1; } return *c;"},
        {true,"int y=1; int *q=&y; int *c=n?same(p):same(q); *q=2; return *c;"},
        {false,"int *c=&*p; int y=*c; *p=y; return *p;"},
        {false,"int *c=same(p); int y=*c; update(p); return *p+y;"},
        {false,"const int *a=&*p; const int *b=&*p; return *p+*a+*b;"},
        {false,"int y=2; int *q=&y; int *c=&*p; *q=3; return *c+*q;"},
        {false,"struct Pair v={1,2}; struct Pair *r=&v; int *a=&r->a; int *b=&r->b; *b=3; return *a;"},
        {true,"struct Pair v={1,2}; struct Pair *r=&v; int *a=&r->a; int *b=&r->a; *b=3; return *a;"},
        {false,"int *c=&*p; int *g=&*c; int y=*g; *c=y; *p=y; return *p;"},
        {false,"while(n>0) { int *c=&*p; int y=*c; *p=y; n=n-1; } return *p;"},
    };
    for (size_t i=0;i<sizeof cases/sizeof cases[0];++i) {
        char input[1024],path[128];
        snprintf(path,sizeof path,"build/tests/authority-%zu.sc",i);
        int size=snprintf(input,sizeof input,
            "struct Pair { int a; int b; };\n"
            "static int *'a same(int *'a p) { return p; }\n"
            "static void update(int *p) { *p=1; }\n"
            "int probe(int n, int *incoming) { int x=0; int *p=&x; %s }\n"
            "int main(void) { int z=0; return probe(1,&z); }\n",cases[i].body);
        REQUIRE(size>0 && (size_t)size<sizeof input);
        write_file(path,input);
        Result r=run_command((const char *[]) {"build/safec23","check",path,nullptr});
        bool ok=cases[i].reject?(r.status==1 && strstr(r.err.data,"error[SC0401]")):r.status==0;
        if (!ok) fprintf(stderr,"authority %zu status %d\n%s\n",i,r.status,r.err.data);
        REQUIRE(ok);
        free_result(r);
    }
    puts("PASS frontend authority: 19 paths");
}
