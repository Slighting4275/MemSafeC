/* Source decisions are computed before traversing the actual graph. */
static unsigned st_nodes(const ScStmt *s){
    if(!s)return 0;
    unsigned n=1;
    switch(s->kind){
    case SC_STMT_BLOCK:
        for(size_t i=0;i<s->block.count;i++)n+=st_nodes(s->block.stmts[i]);
        break;
    case SC_STMT_IF:n+=st_nodes(s->if_s.then_br)+st_nodes(s->if_s.else_br);break;
    case SC_STMT_WHILE:case SC_STMT_DO_WHILE:n+=st_nodes(s->while_s.body);break;
    case SC_STMT_FOR:n+=st_nodes(s->for_s.init)+st_nodes(s->for_s.body);break;
    case SC_STMT_ARENA:n+=st_nodes(s->arena_s.body);break;
    case SC_STMT_LABEL:n+=st_nodes(s->label_s.stmt);break;
    case SC_STMT_SWITCH:
        for(size_t i=0;i<s->switch_s.case_count;i++){
            const ScSwitchCase *c=s->switch_s.cases+i;
            for(size_t j=0;j<c->stmt_count;j++)n+=st_nodes(c->stmts[j]);
        }
        break;
    case SC_STMT_DEFER:n+=st_nodes(s->defer_s.body);break;
    default:break;
    }
    return n;
}
static void st_generate(const char *path){
    FILE *fp=fopen(path,"w");
    REQUIRE(fp);
    for(unsigned k=0;k<8;k++){
        fprintf(fp,"int path%u(int n,int x){static_assert(1);int j=0;",k);
        if(k&1)fputs("for(int i=0;i<4;++i){ j+=1;",fp);
        else fputs("while(j<4){j+=1;",fp);
        fputs("defer { x+=j; } if(n==j)continue; switch((n+j)&3){",fp);
        if(k&2)fputs("default:x+=7;break;",fp);
        fputs("case 1:x+=2;[[fallthrough]];case 2:if(j==2)continue;x^=3;break;"
              "case 3:{int a=0;do {++a;if(a==1)continue;break;}while(a<3);x+=a;}break;",fp);
        fputs("}if(n==5)break;if(n==6)return x;}",fp);
        fputs("again: x+=1; if(j<6){defer{x+=2;} ++j;goto again;}",fp);
        if(k&4)fputs("arena A { defer{x+=3;} arena B {arena reset B;"
                     "if(n==7)goto finish;arena free B;} x^=5;}",fp);
        else fputs("for(;;){if(n==7)goto finish; x^=4;break;}",fp);
        fputs("x+=9;finish:return x;}\n",fp);
    }
    fputs("int main(void){",fp);
    for(unsigned k=0;k<8;k++)for(unsigned i=0;i<8;i++)
        fprintf(fp,"sc_print_i64(path%u(%u,%u));sc_print(\"|\");",k,i,k);
    fputs("return 0;}\n",fp);
    REQUIRE(!fclose(fp));
}
static void st_paths(ScTargetInfo *target,FILE *log){
    const char *path="build/tests/statement-generated.sc";
    st_generate(path);
    ScFrontend fe;
    front_open(&fe,&(ScFrontendSource){.path=path},target);
    char word[1024]={};
    size_t used=0,events=0,branches=0;
    unsigned bodies=0,nodes=0,visits=0,loops=0,sw=0,falls=0,jumps=0,clean=0,blocks=0,mutants=0;
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *d=fe.tu.decls[i];
        if(d->kind!=SC_DECL_FUNC||!d->func.body||!d->func.param_count)continue;
        REQUIRE(d->func.param_count==2&&bodies<8);
        const ScMirFunc *f=ex_mir(&fe,d);
        REQUIRE(f&&front_cfg(f));
        nodes+=st_nodes(d->func.body);
        blocks+=f->block_count;
        for(unsigned n=0;n<8;n++){
            FrontRun r={.fe=&fe};
            for(unsigned j=0;j<2;j++){
                const ScParam *p=d->func.params+j;
                front_push(&r,p->name,p,j?bodies:n);
                front_event(&r,(FrontEvent){.op=SC_MIR_INIT,.span=p->span,.dst=p});
            }
            REQUIRE(front_stmt(&r,d->func.body)==RETURNED);
            front_arrive(&r);
            fprintf(log,"body %u input %u result %u\n",bodies,n,r.result);
            REQUIRE(front_match(f,&r,log));
            for(size_t j=0;j<r.count;j++){
                if(r.trace[j].branch)branches++;
                else events++;
            }
            visits+=r.executions;loops+=r.iterations;sw+=r.switches;falls+=r.falls;
            jumps+=r.jumps;clean+=r.deferred;
            int len=snprintf(word+used,sizeof word-used,"%u|",r.result);
            REQUIRE(len>0&&(size_t)len<sizeof word-used);
            used+=(size_t)len;
            if(!n){
                /* Swap a reachable decision's arms. Inversion still holds. */
                bool swapped=false,removed=false;
                for(unsigned j=0;j<f->block_count;j++){
                    ScMirBlock *b=f->blocks+j;
                    if(!swapped&&b->term.kind==SC_TERM_BRANCH){
                        ScMirTerm t=b->term;
                        b->term.target=t.false_target;b->term.false_target=t.target;
                        REQUIRE(front_cfg(f)&&!front_match(f,&r,nullptr));
                        b->term=t;swapped=true;mutants++;
                    }
                    if(!removed&&b->pred_count){
                        b->pred_count--;
                        REQUIRE(!front_cfg(f));
                        b->pred_count++;removed=true;mutants++;
                    }
                }
                REQUIRE(swapped&&removed);
            }
            front_release(&r);
        }
        bodies++;
    }
    REQUIRE(bodies==8&&falls&&jumps&&clean&&mutants==16);
    ex_execute(path,"statement-generated",0,word);
    sc_frontend_destroy(&fe);
    printf("PASS statement paths: 64 returns, %u nodes, %u visits, %zu events, %zu branches, %u iterations, "
           "%u switches, %u falls, %u jumps, %u defers, %u blocks, %u mutations\n",
           nodes,visits,events,branches,loops,sw,falls,jumps,clean,blocks,mutants);
}
static void st_effects(ScTargetInfo *target){
    ScFrontend fe;
    front_open(&fe,&(ScFrontendSource){.path="verification/statement.sc"},target);
    unsigned edges=0;
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *d=fe.tu.decls[i];
        if(d->kind!=SC_DECL_FUNC||!d->func.body||d->func.param_count!=1)continue;
        const ScStmt *a=d->func.body->block.stmts[0];
        if(a->kind!=SC_STMT_ARENA)continue;
        const ScMirFunc *f=ex_mir(&fe,d);
        REQUIRE(f&&front_cfg(f));
        const ScStmt *outer=a->arena_s.body;
        const ScStmt *loop=outer->block.stmts[2];
        REQUIRE(loop->kind==SC_STMT_FOR);
        const ScStmt *b=loop->for_s.body->block.stmts[0];
        REQUIRE(b->kind==SC_STMT_ARENA);
        const ScStmt *inner=b->arena_s.body;
        for(unsigned k=0;k<4;k++){
            const ScStmt *edge=inner->block.stmts[k+2]->if_s.then_br;
            const ScExitPlan *p=&edge->exit;
            REQUIRE(p->count==(k<2?3:6));
            size_t at=0;
            for(unsigned j=0;j<p->count/3;j++){
                const ScStmt *body=j?outer:inner;
                front_action(p,&at,SC_EXIT_DEFER,body->block.stmts[1]->defer_s.body);
                const ScExitAction *drop=p->actions+at++;
                REQUIRE(drop->kind==SC_EXIT_DROP&&drop->decl==body->block.stmts[0]&&!drop->returned);
                front_action(p,&at,SC_EXIT_ARENA,j?a:b);
                unsigned found=0;
                for(unsigned z=0;z<f->block_count;z++){
                    const ScMirBlock *bb=f->blocks+z;
                    for(size_t h=0;h<bb->stmt_count;h++){
                        const ScMirStmt *m=bb->stmts+h;
                        if(m->kind!=SC_MIR_DROP||m->exit_action!=drop)continue;
                        REQUIRE(m->dst.local<f->local_count&&f->locals[m->dst.local].decl==drop->decl&&
                            h+1<bb->stmt_count&&m[1].kind==SC_MIR_ARENA_EXIT&&m[1].arena_region==(j?a:b));
                        found++;
                    }
                }
                REQUIRE(found==1);
            }
            edges++;
        }
    }
    REQUIRE(edges==4);
    sc_frontend_destroy(&fe);
    ex_execute("verification/statement.sc","statement-effects",0,"344343435210");
    for(unsigned n=1;n<=4;n++)for(unsigned i=0;i<2;i++){
        const char *args[]={i?"build/tests/statement-effects-c":"build/tests/statement-effects-native",
                            "x","x","x","x",nullptr};
        args[n+1]=nullptr;
        Result r=run_command(args);
        const char *word=n==1?"3443435211":n==2?"344343212":n==3?"344343211":"3443";
        REQUIRE(r.status==(n==4?37:0)&&!r.err.size&&r.out.size==strlen(word)&&!memcmp(r.out.data,word,r.out.size));
        free_result(r);
    }
}
static void st_cases(ScTargetInfo *target){
    static const char *cases[]={
        "{defer {sc_print_i64(1);} goto out;} {out:return 0;}",
        "goto gone;","a:return 0; a:return 1;","static_assert(0);",
        "switch(1){case 1:sc_print_i64(1);case 2:break;}",
        "goto ok;ok:return 0;", "switch(2){case 1:case 2:break;}", "switch(0){}"
    };
    static const char *codes[]={"SC0221","SC0222","SC0227","SC0220","SC0124"};
    for(unsigned k=0;k<sizeof cases/sizeof *cases;k++){
        char path[80];
        snprintf(path,sizeof path,"build/tests/statement-case-%u.sc",k);
        FILE *fp=fopen(path,"w");
        REQUIRE(fp);
        fprintf(fp,"int main(void){%s return 0;}\n",cases[k]);
        REQUIRE(!fclose(fp));
        Result r=run_command((const char *[]){"build/safec23","check",path,nullptr});
        if(k<5)REQUIRE(r.status==1&&strstr(r.err.data,codes[k]));
        else REQUIRE(!r.status);
        free_result(r);
    }
    const char *path="build/tests/statement-tag.sc";
    FILE *fp=fopen(path,"w");
    REQUIRE(fp);
    fputs("enum Kind {A=0,B=1}; [[sc::tagged_by(tag)]] struct V {enum Kind tag; union{"
          "[[sc::when(A)]] int a;[[sc::when(B)]] int b;};};"
          "int test(const struct V *p){switch(p->tag){case A:sc_print_i64(7);[[fallthrough]];"
          "case B:return 1;default:return 0;}} int main(void){return 0;}\n",fp);
    REQUIRE(!fclose(fp));
    ScFrontend fe;
    front_open(&fe,&(ScFrontendSource){.path=path},target);
    unsigned checks=0;
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *d=fe.tu.decls[i];
        if(d->kind!=SC_DECL_FUNC||!d->func.body||!d->func.param_count)continue;
        const ScStmt *s=d->func.body->block.stmts[0];
        REQUIRE(s->kind==SC_STMT_SWITCH&&s->switch_s.case_count==3);
        const ScMirFunc *f=ex_mir(&fe,d);
        REQUIRE(f&&front_cfg(f));
        unsigned z=0,prev=0;
        for(unsigned j=0;j<2;j++){
            const ScSwitchCase *c=s->switch_s.cases+j;
            const ScMirTerm t=f->blocks[z].term;
            REQUIRE(t.kind==SC_TERM_BRANCH&&t.span.offset==c->span.offset);
            const ScMirBlock *hit=f->blocks+t.target;
            REQUIRE(hit->pred_count==1&&hit->stmt_count==1&&hit->stmts->kind==SC_MIR_ASSUME_TAG&&
                    hit->stmts->tag_val==c->value&&hit->stmts->src.local<f->local_count&&
                    f->locals[hit->stmts->src.local].decl==d->func.params&&hit->term.kind==SC_TERM_GOTO);
            unsigned body=hit->term.target;
            if(j)REQUIRE(f->blocks[prev].term.kind==SC_TERM_GOTO&&f->blocks[prev].term.target==body);
            for(size_t h=0;h<f->blocks[body].stmt_count;h++)REQUIRE(f->blocks[body].stmts[h].kind!=SC_MIR_ASSUME_TAG);
            prev=body;z=t.false_target;checks++;
        }
    }
    REQUIRE(checks==2);
    sc_frontend_destroy(&fe);
    puts("PASS statement targets: 4 exit plans, 2 tag matches, 8 diagnostic cases, 5 paths per backend including exit 37");
}
static void statement_tests(void){
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    FILE *fp=fopen("build/tests/statement.trace","w");
    REQUIRE(fp);
    st_paths(&target,fp);
    REQUIRE(!fclose(fp));
    st_effects(&target);
    st_cases(&target);
}
