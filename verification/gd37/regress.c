#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>

static const char reader[]="build/tests/gd37_check", proof[]="build/gd37/argument.cert";
typedef struct { const char *old,*replacement,*rule; } Mutation;

static void reject37(Blob original,Mutation m) {
    const char *at=strstr(original.data,m.old);
    REQUIRE(at && !strstr(at+1,m.old));
    unsigned record=1;
    for (const char *p=original.data;p<at;p++) record+=*p=='\n';
    char path[]="build/gd37/rejected-XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0);
    FILE *f=fdopen(fd,"wb");
    size_t before=(size_t)(at-original.data);
    REQUIRE(f && fwrite(original.data,1,before,f)==before);
    REQUIRE(fputs(m.replacement,f)>=0 && fputs(at+strlen(m.old),f)>=0 && !fclose(f));
    Result r=run_command((const char *[]){reader,"--production",path,nullptr});
    REQUIRE(!remove(path));
    char expected[128];
    int n=snprintf(expected,sizeof expected,"reject\t%u\t%s\n",record,m.rule);
    REQUIRE(n>0 && (size_t)n<sizeof expected);
    if (r.status!=1 || r.out.size || r.err.size!=(size_t)n || memcmp(expected,r.err.data,(size_t)n)) {
        fprintf(stderr,"expected %sreceived %d %s%s",expected,r.status,r.err.data,r.out.data);
        exit(1);
    }
    free_result(r);
}

int main(void) {
    static const Mutation tests[]={
        {"collect 4 0 8","collect 4 0 16","metadata-write"},
        {"collect 4 0 8","collect 2 0 8","family-loan"},
        {"sealed 21 4","sealed 21 5","port-type"},
        {"slot 1 1","slot 0 1","constructor-index"},
        {"end 1 1 1 1","end 1 1 1 0","committed-prefix"},
        {"borrow 1 1 0","borrow 1 1 1","read-split"},
        {"append 445 425","append 445 593","capture-source"},
        {"append 445 425 1 1","append 445 425 1 2","capture-occurrence"},
        {"append 600 593 1 1","append 600 593 2 1","capture-occurrence"},
        {"retain 1 2 1 1","retain 1 1 1 1","current-event"},
        {"retain 0 1 1 1","retain 0 1 1 2","prefix-occurrence"},
        {"resume 1 1 2 1","resume 2 1 2 1","return-identity"},
        {"last-use 0","last-use 1","retirement"},
        {"resume 1 1 2 1","resume 1 1 1 1","return-event"},
        {"capture 2 425","capture 1 425","capture-event"},
        {"capture 2 425","capture 2 593","capture-ancestry"},
        {"child 3 3 3","child 3 3 1","failed-prefix"},
        {"cleanup 581 16","cleanup 581 4","release-owner"},
        {"425 24567","425 24566","slot-witness"},
        {"2064384 524288","2064384 131072","current-inverse"},
        {"GD37/1","GD37/2","record"}
    };
    Result io=run_command((const char *[]){reader,"--check","build/gd37",nullptr});
    REQUIRE(io.status==2 && !io.out.size && !strcmp(io.err.data,"GD37 proof I/O failure\n"));
    free_result(io);
    Blob original=read_file(proof);
    for (size_t i=0;i<sizeof tests/sizeof *tests;i++) reject37(original,tests[i]);
    free(original.data);
    Blob status=read_file("build/gd37/status.tsv");
    Result demand=run_command((const char *[]){reader,"--production",proof,nullptr});
    REQUIRE(demand.status==86 && !demand.err.size && demand.out.size==status.size &&
            !memcmp(demand.out.data,status.data,status.size));
    REQUIRE(strstr(status.data,"open\t03a 03b 03c P03 12b\t") && strstr(status.data,"gross=0 net=0"));
    free_result(demand);
    free(status.data);
    puts("GD37: argument and suspension rules checked, production refusal 86 preserved");
}
