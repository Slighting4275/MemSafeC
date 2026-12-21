#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>

static const char reader[]="build/tests/gd39_check", proof[]="build/gd39/suffix.cert";
typedef struct { const char *old,*replacement,*rule; } Mutation;

static void reject39(Blob original,Mutation m) {
    const char *at=strstr(original.data,m.old);
    REQUIRE(at && !strstr(at+1,m.old));
    unsigned record=1;
    for (const char *p=original.data;p<at;p++) record+=*p=='\n';
    char path[]="build/gd39/rejected-XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0);
    FILE *f=fdopen(fd,"wb");
    size_t before=(size_t)(at-original.data);
    REQUIRE(f && fwrite(original.data,1,before,f)==before);
    REQUIRE(fputs(m.replacement,f)>=0 && fputs(at+strlen(m.old),f)>=0 && !fclose(f));
    Result r=run_command((const char *[]){reader,path,nullptr});
    REQUIRE(!remove(path));
    char expected[128];
    int n=snprintf(expected,sizeof expected,"GD39 reject\t%u\t%s\n",record,m.rule);
    REQUIRE(n>0 && (size_t)n<sizeof expected);
    if (r.status!=1 || r.out.size || r.err.size!=(size_t)n || memcmp(expected,r.err.data,(size_t)n)) {
        fprintf(stderr,"expected %sreceived %d %s%s",expected,r.status,r.err.data,r.out.data);
        exit(1);
    }
    free_result(r);
}

int main(void) {
    const Mutation tests[]={
        {"pending.slot 0 1","pending.slot 1 0","pending.slot"},
        {"capacity 1 1 1 0 0 2","capacity 1 1 1 0 0 1","capacity"},
        {"destination 1 1 0 1","destination 1 1 0 0","destination"},
        {"partition 2 2 2 1 1","partition 2 2 1 1 1","partition"},
        {"space 0 1","space 0 0","space"},
        {"renew 2 6","renew 2 2","renew"},
        {"hide.cons 1","hide.cons 0","hide.cons"},
        {"hide.parent 1","hide.parent 0","hide.parent"},
        {"owner 1 1 2 2 2 6","owner 1 1 2 2 2 2","owner"},
        {"rhs.id 1 0 0 0 0 8","rhs.id 1 0 0 0 0 7","rhs.id"},
        {"cleanup 0 0 0 3","cleanup 0 0 0 2","cleanup"},
        {"owner 1 1","owner 1 2","owner"},
        {"name.id 1","name.id 0","name.id"},
        {"step.work 2","step.work 1","step.work"},
        {"target.byte 0 0 0 0 12 10","target.byte 0 0 0 0 12 32","target.byte"},
        {"charge 1 0 0 0 2 6\nleft 1 0 0 0 0 0\nright 1 0 0 0 0 2\nright.index 0 0 0 0 4 12\nright.offset 0 0 0 0 12 30",
         "charge 1 0 0 0 0 4\nleft 1 0 0 0 0 0\nright 1 0 0 0 0 2\nright.index 0 0 0 0 4 12\nright.offset 0 0 0 0 12 30","charge"},
        {"right.offset 0 0 0 0 24 37","right.offset 0 0 0 0 24 36","right.offset"},
        {"end\n","end\nclosed\n","end"}
    };
    Result r=run_command((const char *[]){reader,"build/gd39",nullptr});
    REQUIRE(r.status==2 && !r.out.size && !strcmp(r.err.data,"GD39 proof I/O failure\n"));
    free_result(r);
    Blob b=read_file(proof);
    for (size_t i=0;i<sizeof tests/sizeof *tests;i++) reject39(b,tests[i]);
    free(b.data);
    printf("GD39 rejected %zu invalid derivations\n",sizeof tests/sizeof *tests);
}
