/* Source decisions and the observed safety-MIR projection are separate
 * obligations. Inspect the actual ordered events for each accepted read. */
static void storage_cases(void) {
    static const struct { const char *body; unsigned depth; } cases[]={
        {"int *a=&p->a; int y=p->b; return *a+y;",1},
        {"int *a=&p->a; int y=p->a; return *a+y;",0},
        {"int *a=&q->i.a; int y=q->i.b; return *a+y;",2},
        {"int *a=&q->i.a; int y=q->i.a; return *a+y;",0},
        {"u.i.a=3; return q->i.a;",0},
        {"u.i.a=3; return (*q).i.a;",0},
        {"int *a=&p->a; int y=(*p).b; return *a+y;",1},
        {"int *a=&p->a; int y=(*p).a; return *a+y;",0},
        {"if(n) u.i.a=9; return q->i.b;",0},
        {"while(n>0){ u.i.a=n; n=n-1; } return q->i.b;",0},
        {"int *a=&p->a; int y=*a; p->a=3; return p->b+y;",1},
        {"struct Outer other={{2,4}}; u.i.a=3; q=&other; return q->i.b;",2},
    };
    unsigned accept=0;
    for(size_t i=0;i<sizeof cases/sizeof cases[0];i++) {
        char source[1024],path[96];
        snprintf(path,sizeof path,"build/tests/storage-%zu.sc",i);
        int n=snprintf(source,sizeof source,
            "struct Pair { int a; int b; }; struct Outer { struct Pair i; };\n"
            "int probe(int n) { struct Pair v={1,2}; struct Pair *p=&v;"
            "struct Outer u={{1,2}}; struct Outer *q=&u; %s }\n"
            "int main(void) { return probe(1); }\n",cases[i].body);
        REQUIRE(n>0&&(size_t)n<sizeof source);
        write_file(path,source);
        Result r=run_command((const char *[]){"build/safec23","check",path,nullptr});
        bool ok=cases[i].depth?r.status==0:r.status==1&&strstr(r.err.data,"error[SC0401]");
        if (!ok) fprintf(stderr,"storage-%zu status %d %s\n",i,r.status,r.err.data);
        REQUIRE(ok);
        free_result(r);
        if (!cases[i].depth) continue;
        ScTargetInfo target;
        REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
        ScFrontend fe;
        ScFrontendSource input={.path=path};
        sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&target,.diagnostics=stderr});
        REQUIRE(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
        unsigned found=0;
        for(size_t f=0;f<fe.mir.func_count;f++){
            const ScMirFunc *fn=&fe.mir.funcs[f];
            for(uint32_t b=0;b<fn->block_count;b++){
                const ScMirBlock *bb=&fn->blocks[b];
                for(size_t j=0;j<bb->stmt_count;j++){
                    const ScMirStmt *s=&bb->stmts[j];
                    if(s->kind!=SC_MIR_DEREF_READ||s->src.field_depth!=cases[i].depth) continue;
                    if(s->src.fields[cases[i].depth-1]!=1) continue;
                    REQUIRE(s->src.has_deref && (cases[i].depth==1||s->src.fields[0]==0));
                    bool checked=false,read=false;
                    for(size_t k=0;k<j;k++){
                        const ScMirStmt *t=&bb->stmts[k];
                        if (t->src.local!=s->src.local) continue;
                        if (t->kind==SC_MIR_NULL_CHECK) checked=true;
                        if (checked && t->kind==SC_MIR_READ_PLACE &&
                            t->src.field_depth==s->src.field_depth &&
                            !memcmp(t->src.fields,s->src.fields,s->src.field_depth*sizeof(uint32_t))) read=true;
                    }
                    REQUIRE(read);
                    found++;
                }
            }
        }
        REQUIRE(found==1);
        sc_frontend_destroy(&fe);
        accept++;
    }
    REQUIRE(accept==5);
    puts("PASS storage frontend: 5 accepted MIR projections and 7 SC0401 decisions");
}
