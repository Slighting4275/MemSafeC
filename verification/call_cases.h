/* Each valid call has a conflict control. Keep the old overlapping calls,
 * including the one that only writes an unrelated local after the call. */
static void call_cases(void) {
    static const char *const cases[]={
        "int *p=pick(&x,&y,n); z=2; return *p;",
        "int *p=pick(&x,&y,n); y=2; return *p;",
        "int *p=relay(&x,2); y=3; return *p;",
        "int *p=relay(&x,2); x=3; return *p;",
        "int *p=left(&x,&y,n); z=1; return *p;",
        "int *p=left(&x,&y,n); x=1; return *p;",
        "struct Box b={&x}; struct Box c=wrap(wrap(b)); y=3; return *c.p;",
        "struct Box b={&x}; struct Box c=wrap(wrap(b)); x=3; return *c.p;",
        "struct Box b={&x}; set(&b,&y); set(&b,&z); y=3; return *b.p;",
        "struct Box b={&x}; set(&b,&y); set(&b,&z); z=3; return *b.p;",
        "struct Box b={&x}; maybe(&b,&y,n); z=3; return *b.p;",
        "struct Box b={&x}; maybe(&b,&y,n); x=3; return *b.p;",
        "struct Box b={&x}; int *p=unwrap(b); int t=*p; x=7; return t;",
        "struct Box b={&x}; int *p=unwrap(b); x=7; return *p;",
        "struct Box b={&x}; y=1; return observe(b);",
        "struct Box b={&x}; x=1; return observe(b);",
        "struct Pair a={1,2}; int *p=relay(&a.x,n); a.y=4; return *p;",
        "struct Pair a={1,2}; int *p=relay(&a.x,n); a.x=4; return *p;",
        "struct Box a={&x}; struct Box b={&y}; set(n?&a:&b,&z); return *a.p;",
        "struct Box a={&x}; struct Box b={&y}; set(n?&a:&b,&z); z=4; return *a.p;",
        "int *p=&x; int *q=relay(p,1); int v=*q; *p=2; return v;",
        "int *p=&x; int *q=relay(p,1); *p=2; return *q;",
        "int *p=pick(&x,&y,n); p=relay(&z,1); x=4; return *p;",
        "int *p=pick(&x,&y,n); p=relay(&z,1); z=4; return *p;",
        "struct Box b={&x};struct Box c={&z};int *p=mix(&b,&c,&y);y=4;return *p;",
        "struct Box b={&x};struct Box *u=&b;struct Box *v=u;int *p=mix(u,v,&y);y=4;return *p;",
        "struct Box b={&x};int *p=replace(&b,&y);z=4;return *p;",
        "struct Box b={&x};struct Box c={&z};struct Box *u=&b;struct Box *v=n?u:&c;int *p=mix(u,v,&y);y=4;return *p;",
        "struct Box b={&x};struct Box c={&z};int *p=outer(&b,&c,&y);y=4;return *p;",
        "struct Box b={&x};struct Box *u=&b;struct Box *v=u;int *p=outer(u,v,&y);y=4;return *p;",
        "struct Box b={&x};int *p=replace(&b,&y);x=4;return *p;",
        "struct Box b={&x};int *p=replace(&b,&y);y=4;return *p;",
        "struct Box b={&x};struct Box c={&y};int *p=mix(&b,&c,&z);z=4;return *p;",
        "struct Box b={&x};struct Box *u=&b;struct Box *v=u;int *p=mix(u,v,&y);z=4;return *p;",
    };
    static_assert(sizeof cases/sizeof *cases==34);
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){
        char path[100],text[4096];
        snprintf(path,sizeof path,"build/tests/call-%u.sc",i);
        int size=snprintf(text,sizeof text,
            "struct Box {int *p;}; struct Pair {int x;int y;};\n"
            "static int *pick(int *a,int *b,unsigned n){if(n)return a;return b;}\n"
            "static int *relay(int *a,unsigned n){if(n)return relay(a,n-1);return a;}\n"
            "static int *right(int *a,int *b,unsigned n);\n"
            "static int *left(int *a,int *b,unsigned n){if(n)return right(b,a,n-1);return a;}\n"
            "static int *right(int *a,int *b,unsigned n){if(n)return left(b,a,n-1);return a;}\n"
            "static struct Box wrap(struct Box b){return b;}\n"
            "static void set(struct Box *b,int *p){b->p=p;}\n"
            "static void maybe(struct Box *b,int *p,unsigned n){if(n)set(b,p);}\n"
            "static int *unwrap(struct Box b){return b.p;}\n"
            "static int *mix(struct Box *a,struct Box *b,int *p){a->p=p;return b->p;}\n"
            "static int *replace(struct Box *a,int *p){a->p=p;return a->p;}\n"
            "static int *outer(struct Box *a,struct Box *b,int *p){return mix(a,b,p);}\n"
            "static int observe(struct Box b){return *b.p;}\n"
            "int run(unsigned n){int x=1;int y=2;int z=3;%s}\nint main(void){return run(1);}\n",cases[i]);
        REQUIRE(size>0&&(size_t)size<sizeof text);
        write_file(path,text);
        Result r=run_command((const char *[]){"build/safec23","check",path,nullptr});
        bool ok=(i&1)?r.status==1&&strstr(r.err.data,"error[SC0401]"):r.status==0;
        if(!ok)fprintf(stderr,"case %u got %d %s\n",i,r.status,r.err.data);
        REQUIRE(ok);
        free_result(r);
    }
    puts("PASS call frontend: 17 accepted and 17 SC0401 decisions");
}
