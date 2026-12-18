#include <time.h>
#include "primitive_source.h"
#include "primitive_witness.h"
#include "primitive_stop.h"
static const char *pr_input="build/tests/primitive.sc";
static const char *pr_file="build/tests/primitive.cert";
static void pr_generate(void){
    FILE *out=fopen(pr_input,"w");
    REQUIRE(out);
    fputs("int add(int a,int b){return a+b;}\n",out);
    for(unsigned k=0;k<8;k++){
        fprintf(out,"int sample%u(int x,int n){int i=0;while(i<n){int y=i+1;",k);
        if(k&1)fputs("defer{x+=y;}",out);
        if(k&2)fputs("arena A{arena B{arena reset B;}arena reset A;}",out);
        fputs("if(i==2){int y=3;x+=y;}else{",out);
        fputs(k&4?"x=add(add(x,1),y);":"x=x+y;",out);
        fputs("}i+=1;}return x;}\n",out);
    }
    fputs("int main(void){",out);
    for(unsigned k=0;k<8;k++)for(unsigned n=0;n<7;n++)
        fprintf(out,"sc_print_i64(sample%u(%u,%u));sc_print(\"|\");",k,k,n);
    fputs("return 0;}\n",out);
    REQUIRE(!fclose(out));
}
static void pr_benchmark(PrGraph *g,const ScDecl *d,const ScMirFunc *f,PrProof *w){
    const unsigned reps=1000;
    FILE *file=tmpfile();
    REQUIRE(file);
    clock_t begin=clock();
    for(unsigned i=0;i<reps;i++)pr_source(g,d);
    printf("source %.6f %u\n",1000.*(clock()-begin)/CLOCKS_PER_SEC,g->count);
    begin=clock();
    for(unsigned i=0;i<reps;i++)pr_propose(g,f,w);
    printf("proposal %.6f %u\n",1000.*(clock()-begin)/CLOCKS_PER_SEC,g->count);
    begin=clock();
    for(unsigned i=0;i<reps;i++)REQUIRE(pr_check(g,f,w));
    printf("verify %.6f %u\n",1000.*(clock()-begin)/CLOCKS_PER_SEC,g->count);
    begin=clock();
    for(unsigned i=0;i<reps;i++){rewind(file);REQUIRE(pr_certificate(file,true,g,f,w));}
    printf("encode %.6f %ld\n",1000.*(clock()-begin)/CLOCKS_PER_SEC,ftell(file));
    begin=clock();
    for(unsigned i=0;i<reps;i++){rewind(file);REQUIRE(pr_certificate(file,false,g,f,w));}
    printf("decode %.6f %ld\n",1000.*(clock()-begin)/CLOCKS_PER_SEC,ftell(file));
    REQUIRE(!fclose(file));
}
static void pr_run(const char *path,bool emit,bool bench){
    ScTargetInfo target;
    ScFrontend fe;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    front_open(&fe,&(ScFrontendSource){.path=pr_input},&target);
    FILE *io=bench?nullptr:fopen(path,emit?"wb":"rb");
    REQUIRE(bench||io);
    static PrGraph g;
    PrProof w={};
    unsigned bodies=0,nodes=0,edges=0,silent=0,branches=0,mutants=0;
    size_t events=0,steps=0,visits=0,at=0;
    char word[1024]={};
    for(size_t j=0;j<fe.tu.decl_count;j++){
        const ScDecl *d=fe.tu.decls[j];
        if(d->kind!=SC_DECL_FUNC||!d->func.body||!d->func.param_count)continue;
        pr_source(&g,d);
        const ScMirFunc *f=ex_mir(&fe,d);
        REQUIRE(f&&front_cfg(f));
        bodies++;
        if(bench){
            if(bodies==9)pr_benchmark(&g,d,f,&w);
            continue;
        }
        if(emit)pr_propose(&g,f,&w);
        REQUIRE(pr_certificate(io,emit,&g,f,&w));
        if(emit)continue;
        nodes+=g.count;
        for(unsigned i=0;i<g.count;i++){
            PrNode *a=&g.node[i];
            edges+=(a->rule!='x')+a->e.branch;
            silent+=pr_zero(a->rule);
            branches+=a->e.branch;
            PrPos saved=w.at[i];
            w.at[i].pc=UINT32_MAX;
            REQUIRE(!pr_check(&g,f,&w));
            w.at[i]=saved;
            mutants++;
            if(a->e.branch){
                unsigned old=a->other;
                a->other=a->next;
                REQUIRE(!pr_check(&g,f,&w));
                a->other=old;
                mutants++;
            }
            if(a->rule=='r'||a->rule=='t'||a->rule=='i'){
                PrNode old=*a;
                if(a->rule=='r')a->e.src=&g;
                else a->e.dst=&g;
                REQUIRE(!pr_check(&g,f,&w));
                *a=old;
                mutants++;
            }
        }
        if(bodies==1)continue;
        for(unsigned n=0;n<7;n++){
            FrontRun run={.fe=&fe};
            for(unsigned q=0;q<2;q++){
                const ScParam *p=d->func.params+q;
                front_push(&run,p->name,p,q?n:bodies-2);
                front_event(&run,(FrontEvent){.op=SC_MIR_INIT,.span=p->span,.dst=p});
            }
            REQUIRE(front_stmt(&run,d->func.body)==RETURNED);
            front_arrive(&run);
            steps+=pr_path(&g,&run);
            REQUIRE(front_match(f,&run,nullptr));
            events+=run.count;
            visits+=run.iterations;
            int len=snprintf(word+at,sizeof word-at,"%u|",run.result);
            REQUIRE(len>0&&(size_t)len<sizeof word-at);
            at+=(size_t)len;
            front_release(&run);
        }
    }
    REQUIRE(bodies==9);
    sc_frontend_destroy(&fe);
    if(bench)return;
    pr_stop(io,emit,&target,&g);
    REQUIRE(emit||(fgetc(io)==EOF&&!ferror(io)));
    REQUIRE(!fclose(io));
    if(!emit){
        ex_execute(pr_input,"primitive",0,word);
        printf("PASS primitive witnesses: %u CFGs, %u cuts, %u edges, %u silent, %u splits, "
               "56 paths, %zu visits, %zu steps, %zu observations, %u rejected\n",
               bodies,nodes,edges,silent,branches,visits,steps,events,mutants);
    }
}
static void pr_tests(void){
    pr_generate();
    pr_run(pr_file,true,false);
    pr_run(pr_file,false,false);
}
