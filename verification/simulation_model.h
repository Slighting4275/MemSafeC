/* The independent evaluator chooses the path and computes the word. */
static void sim_paths(ScTargetInfo *target){
    const char *source="build/tests/joint-generated.sc";
    FILE *fp=fopen(source,"w");
    REQUIRE(fp);
    fputs("int add(int a,int b){return a+b;}\n",fp);
    for(unsigned k=0;k<4;k++){
        fprintf(fp,"int probe%u(int n,int x){int i=0;while(add(i,0)<add(n,1)){"
                "int y=add(i,x);defer{x+=y;}++i;",k);
        if(k&1)fputs("if(i==2)continue;",fp);
        if(k&2)fputs("arena A {arena reset A;if(i==4)return x;}",fp);
        fputs("if(i==3){int y=add(1,i);x+=y;}else{x+=1;}}return x;}\n",fp);
    }
    fputs("int main(void){",fp);
    for(unsigned k=0;k<4;k++)for(unsigned n=0;n<6;n++)
        fprintf(fp,"sc_print_i64(probe%u(%u,%u));sc_print(\"|\");",k,n,k);
    fputs("return 0;}\n",fp);
    REQUIRE(!fclose(fp));
    ScFrontend fe;
    front_open(&fe,&(ScFrontendSource){.path=source},target);
    FILE *log=fopen("build/tests/joint.trace","w");
    REQUIRE(log);
    unsigned bodies=0,decisions=0,defers=0,mutants=0;
    size_t events=0,bindings=0,constructions=0;
    char word[512]={};
    size_t used=0;
    unsigned calls=ex_calls,steps=ex_steps;
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *d=fe.tu.decls[i];
        if(d->kind!=SC_DECL_FUNC||!d->func.body||d->func.param_count!=2||
           d->func.body->block.stmts[0]->kind!=SC_STMT_VAR)continue;
        const ScMirFunc *f=ex_mir(&fe,d);
        REQUIRE(f&&front_cfg(f));
        for(unsigned n=0;n<6;n++){
            FrontRun r={.fe=&fe,.audit=log};
            for(unsigned j=0;j<2;j++){
                const ScParam *p=d->func.params+j;
                front_push(&r,p->name,p,j?bodies:n);
                front_event(&r,(FrontEvent){.op=SC_MIR_INIT,.span=p->span,.dst=p});
            }
            REQUIRE(front_stmt(&r,d->func.body)==RETURNED);
            front_arrive(&r);
            REQUIRE(front_match(f,&r,log));
            int len=snprintf(word+used,sizeof word-used,"%u|",r.result);
            REQUIRE(len>0&&(size_t)len<sizeof word-used);
            used+=(size_t)len;
            defers+=r.deferred;
            constructions+=r.constructions;
            bool changed=false;
            for(size_t j=0;j<r.count;j++){
                FrontEvent *e=r.trace+j;
                if(e->branch)decisions++;else events++;
                bindings+=(e->source_instance!=0)+(e->dest_instance!=0);
                fprintf(log,"witness %u %u %zu %zu %zu\n",bodies,n,j,e->source_instance,e->dest_instance);
                if(!changed&&e->source_instance>3){
                    e->source_instance--;
                    REQUIRE(!front_match(f,&r,nullptr));
                    e->source_instance++;
                    changed=true;mutants++;
                }
            }
            front_release(&r);
        }
        bodies++;
    }
    REQUIRE(bodies==4&&mutants==24&&ex_calls>calls);
    REQUIRE(!fclose(log));
    sc_frontend_destroy(&fe);
    ex_execute(source,"joint-generated",0,word);
    printf("PASS joint paths: 24 returns, %zu constructions, %zu binding checks, %zu events, "
           "%u branches, %u defers, %u calls, %u callee steps, %u rejected instances\n",
           constructions,bindings,events,decisions,defers,ex_calls-calls,ex_steps-steps,mutants);
}
static void simulation_tests(void){
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    ex_execute("verification/deferred_return.sc","joint-constant",0,"3");
    ex_execute("verification/deferred_nested.sc","joint-nested",0,"78645436");
    sim_paths(&target);
    ex_execute("verification/joint_cleanup.sc","joint-clean",0,"27324855631");
    for(unsigned i=0;i<2;i++){
        Result r=run_command((const char *[]){i?"build/tests/joint-clean-c":"build/tests/joint-clean-native","stop",nullptr});
        REQUIRE(r.status==37&&!r.err.size&&r.out.size==9&&!memcmp(r.out.data,"273248556",9));
        free_result(r);
    }
    const char *subjects[]={"verification/joint_conflict.sc","verification/joint_fall.sc","verification/joint_match.sc"};
    for(unsigned i=0;i<3;i++){
        Result r=run_command((const char *[]){"build/safec23","check",subjects[i],nullptr});
        if(i<2)REQUIRE(r.status==1&&strstr(r.err.data,i?"SC0504":"SC0401"));
        else REQUIRE(!r.status);
        free_result(r);
    }
    puts("PASS correlated cleanup: 27324855631, terminal 273248556 exit 37, SC0401 and SC0504");
    puts("PASS deferred binding: constant 3, nested 78645436 on both backends");
}
