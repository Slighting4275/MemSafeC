#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>

static const char reader[]="build/tests/gd38_check", proof[]="build/gd38/lexical.cert";
typedef struct { const char *old,*replacement,*rule; } Mutation;

static void reject38(Blob original,Mutation m) {
    const char *at=strstr(original.data,m.old);
    REQUIRE(at && !strstr(at+1,m.old));
    unsigned record=1;
    for (const char *p=original.data;p<at;p++) record+=*p=='\n';
    char path[]="build/gd38/rejected-XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0);
    FILE *f=fdopen(fd,"wb");
    size_t before=(size_t)(at-original.data);
    REQUIRE(f && fwrite(original.data,1,before,f)==before);
    REQUIRE(fputs(m.replacement,f)>=0 && fputs(at+strlen(m.old),f)>=0 && !fclose(f));
    Result r=run_command((const char *[]){reader,path,nullptr});
    REQUIRE(!remove(path));
    char expected[128];
    int n=snprintf(expected,sizeof expected,"GD38 reject\t%u\t%s\n",record,m.rule);
    REQUIRE(n>0 && (size_t)n<sizeof expected);
    if (r.status!=1 || r.out.size || r.err.size!=(size_t)n || memcmp(expected,r.err.data,(size_t)n)) {
        fprintf(stderr,"expected %sreceived %d %s%s",expected,r.status,r.err.data,r.out.data);
        exit(1);
    }
    free_result(r);
}

int main(void) {
    const Mutation tests[]={
        {"registered.capacity 1 0","registered.capacity 1 1","registered.capacity"},
        {"guarded.raw 0 0 0 1 0","guarded.raw 0 0 0 1 1","guarded.raw"},
        {"symbols 6 7 8 8","symbols 6 7 8 9","symbols"},
        {"sites 415","sites 514","sites"},
        {"loan 1 1","loan 1 2","loan"},
        {"loan 1 1 1 1","loan 1 1 1 2","loan"},
        {"loan 1 1 1 1 0 0","loan 1 1 1 1 0 1","loan"},
        {"seed.slot 0 1","seed.slot 1 0","seed.slot"},
        {"word.offset 1 1","word.offset 1 0","word.offset"},
        {"before.star 0 0 0 0 1 3","before.star 0 0 0 0 1 2","before.star"},
        {"word.index 1","word.index 0","word.index"},
        {"words 1 1","words 1 2","words"},
        {"collected 1 1","collected 1 2","collected"},
        {"word.top 0 0 0 0 0 1","word.top 0 0 0 0 0 0","word.top"},
        {"right.index 0 0 0 0 0 8","right.index 0 0 0 0 0 6","right.index"},
        {"end\n","end\nclaim 03a\n","end"}
    };
    Result r=run_command((const char *[]){reader,"build/gd38",nullptr});
    REQUIRE(r.status==2 && !r.out.size && !strcmp(r.err.data,"GD38 proof I/O failure\n"));
    free_result(r);
    Blob b=read_file(proof);
    for (size_t i=0;i<sizeof tests/sizeof *tests;i++) reject38(b,tests[i]);
    free(b.data);
    printf("GD38 rejected %zu invalid derivations\n",sizeof tests/sizeof *tests);
}
