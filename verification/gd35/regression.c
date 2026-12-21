#include "test_process.h"
#include <string.h>
#include <stdlib.h>
#include <time.h>
static void equal(Blob a,Blob b){
    REQUIRE(a.size==b.size && !memcmp(a.data,b.data,a.size));
}
static void exact(Blob actual,const char *expected){
    REQUIRE(actual.size==strlen(expected) && !memcmp(actual.data,expected,actual.size));
}
static Result observe(const char *name,const char *arg){
    return run_command((const char *[]){name,arg,nullptr});
}
static void reject(const char *fault,int status,const char *message){
    Result r=observe("build/tests/gd35_observe",fault);
    REQUIRE(r.status==status);
    exact(r.err,message);
    free_result(r);
}
/* The inner failed expansion has no body allocation at 584. Its caller
   still reaches all four cuts. Match SC0029 at its actual position. */
static void omissions(Blob actual,bool small,const char *field,Blob diagnostic){
    const unsigned sites[]={581,582,583,584,581,582,583,584,581,582,583,581,582,583,584};
    char text[2048];
    size_t n=0;
    for(size_t i=small?14:0;i<15;i++){
        if(i==8){
            REQUIRE(diagnostic.size<sizeof text-n);
            memcpy(text+n,diagnostic.data,diagnostic.size);
            n+=diagnostic.size;
        }
        int k=snprintf(text+n,sizeof text-n,"pp.c:%u missing %s\n",sites[i],field);
        REQUIRE(k>0 && (size_t)k<sizeof text-n);
        n+=(size_t)k;
    }
    equal(actual,(Blob){text,n});
}
static void compare(bool small){
    const char *arg=small?"min":nullptr;
    Result before=observe("build/tests/gd35_control",arg);
    Result after=observe("build/tests/gd35_observe",arg);
    REQUIRE(before.status==74);
    equal(before.out,after.out);
    if(after.status)fputs(after.err.data,stderr);
    REQUIRE(!after.status);
    Result missing=run_command((const char *[]){"build/tests/gd35_observe","--omit-output",arg,nullptr});
    REQUIRE(missing.status==76);
    equal(missing.out,after.out);
    omissions(before.err,small,"input.len [8,16) backing present",after.err);
    omissions(missing.err,small,"expanded.len [8,16)",after.err);
    free_result(missing);
    Result cli=run_command((const char *[]){"build/safec23","bindgen",
        small?"verification/gd35/min.h":"verification/gd32/selected.h",nullptr});
    REQUIRE(!cli.status && !cli.err.size && cli.out.size);
    char *draft=strstr(after.out.data,"draft\n");
    REQUIRE(draft && !strncmp(draft+6,cli.out.data,cli.out.size));
    if(small){
        REQUIRE(!after.err.size && !strcmp(draft+6,cli.out.data));
        puts("minimal 584: 41 original edges plus input and output, zero lost, one pop and append");
    }else{
        Result bad=run_command((const char *[]){"build/safec23","bindgen","verification/gd32/partial.h",nullptr});
        REQUIRE(bad.status==1 && !bad.out.size);
        Blob diagnostic=read_file("build/gd34/word.cert.err");
        equal(bad.err,diagnostic);
        free(diagnostic.data);
        equal(bad.err,after.err);
        Blob old=read_file("build/gd34/word.cert");
        equal(old,after.out);
        free(old.data);
        free_result(bad);
        puts("input and output: selected 8/8, two pops, J 65 64 63 62, partial 7/7, embedded 7/7");
    }
    free_result(cli);free_result(before);free_result(after);
}
/* Change one field or event at a time. Check the first rejected operation
   and row, including mutations that leave the GD34 word unchanged. */
typedef struct {const char *before,*after;} Change;
static void trial(Blob trace,const char *mode,const Change *changes,size_t row,const char *operation){
    char path[160],error[120];
    struct timespec ts;
    REQUIRE(timespec_get(&ts,TIME_UTC)==TIME_UTC);
    int n=snprintf(path,sizeof path,"build/gd35/test-%lld-%ld.live",(long long)ts.tv_sec,ts.tv_nsec);
    REQUIRE(n>0 && (size_t)n<sizeof path);
    FILE *f=fopen(path,"wbx");
    REQUIRE(f);
    const char *next=trace.data;
    bool ok=true;
    for(const Change *c=changes;c->before;c++){
        const char *at=strstr(next,c->before);
        if(!at || !strcmp(c->before,c->after)){ok=false;break;}
        size_t prefix=(size_t)(at-next);
        if(fwrite(next,1,prefix,f)!=prefix || fputs(c->after,f)<0){ok=false;break;}
        next=at+strlen(c->before);
    }
    if(ok)ok=fputs(next,f)>=0;
    if(fclose(f) || !ok){
        REQUIRE(remove(path)==0);
        REQUIRE(false);
    }
    Result r=run_command((const char *[]){"build/tests/gd35_replay","--live",mode,path,nullptr});
    REQUIRE(remove(path)==0);
    if(!row){
        REQUIRE(!r.status && !r.err.size);
        exact(r.out,!strcmp(mode,"min")?"GD35 live min: 1 cleanups, 1 occurrences, 0 pastes\n":
                                      "GD35 live pair: 15 cleanups, 19 occurrences, 3 pastes\n");
        free_result(r);
        return;
    }
    n=snprintf(error,sizeof error,"GD35 live rejected row %zu (%s)\n",row,operation);
    REQUIRE(n>0 && (size_t)n<sizeof error);
    if(r.status!=84 || strcmp(r.err.data,error))fprintf(stderr,"unexpected replay for %s: %d %s",changes->before,r.status,r.err.data);
    REQUIRE(r.status==84 && !r.out.size);
    exact(r.err,error);
    free_result(r);
}
static void altered(Blob trace,const char *needle,const char *replacement,
                    size_t row,const char *operation){
    trial(trace,"pair",(Change[]){{needle,replacement},{}},row,operation);
}
static void lifecycle(Blob pair){
    Blob small=read_file("build/gd35/min.live");
    REQUIRE(small.size==strlen(small.data));
    Change wrong={"cut 583 112 63 8 ","cut 583 112 63 777 "};
    Change loan={"edge 0 129 1 0 2048","edge 0 8 1 8 1"};
    Change keep={"keep 129 1 0 2048","keep 8 1 8 1"};
    trial(pair,"pair",(Change[]){wrong,{}},415,"cut");
    trial(pair,"pair",(Change[]){loan,keep,{}},594,"closure");
    trial(pair,"pair",(Change[]){wrong,loan,keep,{}},415,"cut");
    altered(pair,"cut 583 158 64 4 ","cut 583 158 64 777 ",1262,"cut");
    altered(pair,"cut 583 98 57 435 ","cut 583 98 57 777 ",2029,"cut");
    altered(pair,"cut 583 68 52 430 ","cut 583 68 52 777 ",2470,"cut");
    altered(pair,"edge 3 4 1 0 528","edge 0 4 1 0 528",225,"lifetime");
    altered(pair,"edge 0 69 1 0 2048","edge 2 69 1 0 2048",225,"lifetime");
    altered(pair,"edge 0 69 1 0 2048","edge 3 69 1 0 2048",225,"lifetime");
    Change root={"edge 0 8 ","edge 0 777 "},payload={"edge 8 ","edge 777 "};
    Change retained={"keep 8 ","keep 777 "};
    trial(pair,"pair",(Change[]){
        root,payload,payload,payload,payload,root,retained,
        root,payload,payload,payload,payload,root,retained,wrong,{}},0,nullptr);
    trial(small,"min",(Change[]){{"append 1 1 16 1 24","append 1 1 16 1 1"},{}},83,"append");
    trial(small,"min",(Change[]){{"append 1 1 16 1 24","append 1 1 16 1 5"},{}},83,"append");
    trial(small,"min",(Change[]){{"edge 0 22 1 0 24\nedge 0 2 1 0 88",
                                  "edge 0 22 1 0 24\nedge 999 4 1 8 1"},{}},81,"lifetime");
    trial(small,"min",(Change[]){{"cut 584 43 32","cut 584 43 33"},
                                 {"edge 0 22 1 0 24\nedge 0 2 1 0 88",
                                  "edge 0 22 1 0 24\nedge 0 2 2 0 88"},
                                 {"keep 16 1 10 1\n","keep 16 1 10 1\nkeep 2 2 0 88\n"},{}},40,"edge");
    trial(small,"min",(Change[]){{"edge 0 6 1 0 2048","edge 0 1024 1 0 2048"},
                                 {"keep 6 1 0 2048","keep 1024 1 0 2048"},{}},6,"edge");
    trial(small,"min",(Change[]){{"edge 0 6 1 0 2048","edge 0 1023 1 0 2048"},
                                 {"keep 6 1 0 2048","keep 1023 1 0 2048"},{}},0,nullptr);
    free(small.data);
    puts("GD35 lifetime: 14 exact rejections, 2 consistent renamings accepted");
}
static void replay_controls(void){
    Blob t=read_file("build/gd35/pair.live");
    REQUIRE(t.size==strlen(t.data));
    altered(t,"enter 1 3","enter 1 1",4,"enter");
    altered(t,"176 2 2 2 0","176 1 2 2 0",14,"store");
    altered(t,"176 2 2 2 0","176 2 2 2 1",14,"store");
    altered(t,"residual 88 88","residual 0 88",15,"residual");
    altered(t,"query 0 1 82","query 0 2 82",17,"query");
    altered(t,"source 38 1 1 0 5","source 38 1 1 0 1",21,"source");
    altered(t,"source 38 1 1 0 5 1\n","",21,"source");
    altered(t,"508 6 5","508 6 1",22,"slot");
    altered(t,"store 39 1 6 7 8 5","store 39 1 6 7 8 1",28,"store");
    altered(t,"edge 0 97 1 0 24","edge 0 97 1 0 16",224,"out");
    altered(t,"keep 97 1 0 24","keep 97 1 0 16",225,"closure");
    altered(t,"out 3 3 48 16","out 3 3 48 24",222,"out");
    altered(t,"append 9 1 16 1","append 9 1 16 2",1678,"append");
    altered(t,"out 9 429 48 16 433 1","out 9 429 48 16 433 2",1858,"out");
    altered(t,"end 15 2 3\n","end 15 2 3\nextra\n",2710,"end");
    puts("GD35 live: 15 altered certificates rejected at the expected rows");
    lifecycle(t);
    free(t.data);
}
int main(void){
    compare(true);compare(false);
    reject("--duplicate-output",77,"duplicate embedded output identity\n");
    reject("--loan",78,"pp.c:462 retained left interior\n");
    reject("--readonly",79,"pp.c:462 missing write permission\n");
    reject("--stale",80,"pp.c:462 stale spelling event\n");
    reject("--stale-copy",81,"pp.c:508 stale optional spelling event\n");
    reject("--wrong-parent",82,"pp.c:508 wrong source occurrence\n");
    reject("--late-parent",82,"pp.c:508 wrong source occurrence\n");
    reject("--wrong-source",82,"pp.c:508 wrong source occurrence\n");
    Result demand=observe("build/tests/gd35_replay","--demand");
    REQUIRE(demand.status==75 && !demand.out.size);
    exact(demand.err,"OPEN pp.c:462 from 536/546 [12b,05c,06a]: readable slots do not entail exclusive left or current spelling event\n");
    free_result(demand);
    Result gen=observe("build/tests/gd35_observe","--false-growth");
    REQUIRE(gen.status==83);
    Blob diag=read_file("build/gd34/word.cert.err");
    const char suffix[]="pp.c:581 output generation mismatch\n";
    REQUIRE(gen.err.size==diag.size+sizeof suffix-1);
    REQUIRE(!memcmp(gen.err.data,diag.data,diag.size) && !memcmp(gen.err.data+diag.size,suffix,sizeof suffix-1));
    free(diag.data);free_result(gen);
    Result proof=run_command((const char *[]){"build/tests/gd35_replay","--resources","build/gd35/fold.cert",nullptr});
    REQUIRE(!proof.status && !proof.err.size);
    Blob expected=read_file("build/gd35/resources.tsv");
    equal(proof.out,expected);free(expected.data);
    free_result(proof);
    replay_controls();
    return 0;
}
