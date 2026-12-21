#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>

static const char reader[]="build/tests/gd40_check", proof[]="build/gd40/continuation.cert";
typedef struct { const char *old,*replacement,*rule; } Mutation;

static void reject40(Blob original,Mutation m) {
    const char *at=strstr(original.data,m.old);
    REQUIRE(at && !strstr(at+1,m.old));
    unsigned record=1;
    for (const char *p=original.data;p<at;p++) record+=*p=='\n';
    char path[]="build/gd40/rejected-XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0);
    FILE *f=fdopen(fd,"wb");
    size_t before=(size_t)(at-original.data);
    REQUIRE(f && fwrite(original.data,1,before,f)==before);
    REQUIRE(fputs(m.replacement,f)>=0 && fputs(at+strlen(m.old),f)>=0 && !fclose(f));
    Result r=run_command((const char *[]){reader,path,nullptr});
    REQUIRE(!remove(path));
    char expected[128];
    int n=snprintf(expected,sizeof expected,"GD40 reject\t%u\t%s\n",record,m.rule);
    REQUIRE(n>0 && (size_t)n<sizeof expected);
    if (r.status!=1 || r.out.size || r.err.size!=(size_t)n || memcmp(expected,r.err.data,(size_t)n)) {
        fprintf(stderr,"expected %sreceived %d %s%s",expected,r.status,r.err.data,r.out.data);
        exit(1);
    }
    free_result(r);
}

#define CHANGE(field,from,to) {field " " from "\n",field " " to "\n",field}
int main(void) {
    const Mutation tests[]={
        CHANGE("M.eligible","1","0"), CHANGE("plus.invoke","0","1"),
        CHANGE("resumed.key","1 0 0 0 0 9","0 0 0 0 0 9"),
        CHANGE("resumed.origin","2 0 0 0 0 6","0 0 0 0 0 6"),
        CHANGE("open","0 0 1 0 1","0 0 0 0 1"),
        CHANGE("close","2 0 0 0 0","0 0 0 0 1"),
        CHANGE("nested.close","0 1 0 0 1","2 0 0 0 0"),
        CHANGE("nested.comma","0 1 1 0 1","1 1 1 1 0"),
        CHANGE("inspect.length","0 1 1 0 1 2","0 1 1 0 1 1"),
        CHANGE("consume.length","0 1 1 0 1 1","0 1 1 0 1 2"),
        CHANGE("matched.rank","3 1 0 0 0 18","3 1 0 0 0 17"),
        CHANGE("pending.rank","3 1 0 0 0 19","3 1 0 0 0 20"),
        CHANGE("data.slot","0 0 0 1 1 1","0 0 0 1 1 0"),
        CHANGE("record.byte","48 0 0 0 0 0","24 0 0 0 0 0"),
        CHANGE("embedded.byte","48 0 0 0 0 16","48 0 0 0 0 0"),
        CHANGE("flag.byte","48 0 0 0 0 40","48 0 0 0 0 39"),
        CHANGE("remaining.record","1 0 1 0 0 1","1 0 1 0 0 0"),
        CHANGE("initialized","48 48 0 0 0 48","48 48 0 0 0 0"),
        CHANGE("raw.prefix","1 1 0 0 0 0","1 0 0 0 0 0"),
        CHANGE("free.family","15","17"), CHANGE("free.cache","17","15"),
        CHANGE("free.raw","16","15"), CHANGE("free.body","18","16"),
        CHANGE("raw.generation","16","15"), CHANGE("current.generation","55","16"),
        CHANGE("realloc.event","4","3"), CHANGE("base.offset","0","88"),
        CHANGE("sibling","60","17"), CHANGE("sibling.target","60","17"),
        CHANGE("sibling.event","60","17"), CHANGE("raw.point","176","0"),
        CHANGE("caller.roots","14","6"), CHANGE("service.edges","1","65"),
        CHANGE("scheduled.edges","17","145"), CHANGE("scheduled.edges","17","1"),
        CHANGE("resumed","31","95"), CHANGE("publish.failure","7 0","3 0"),
        CHANGE("partial.raw","3 0","1 0"), CHANGE("enter.failure","2 0","2 1"),
        CHANGE("private.ticket","2","1"), CHANGE("extra.writer","0","2"),
        CHANGE("active.share","1","0"), CHANGE("retained.share","1","2"),
        CHANGE("outstanding","0","64"), CHANGE("child.loans","96","32"),
        CHANGE("returned.share","2","1"), CHANGE("file.event","1","2"),
        CHANGE("schedule.slot","0 0 0 0 1 0","0 0 0 0 0 0"),
        CHANGE("child.origin","0 0 0 0 0 18","0 0 0 0 0 6"),
        CHANGE("second.wid","0 0 0 0 0 42","0 0 0 0 0 37"),
        CHANGE("word.bytes","0 0 1 0 0 2","0 0 0 0 0 2"),
        CHANGE("cache.parent","18","6"), CHANGE("body.parent","6","18"),
        CHANGE("intersection","0","7"), CHANGE("hide.member","7","9"),
        CHANGE("hide.tail","0","16"), CHANGE("lookup","9","7"),
        CHANGE("parameter.use","8","9"), CHANGE("child.invoke","0","1"),
        CHANGE("cache.arm","536","546"), CHANGE("child.emitted","1","0"),
        CHANGE("noninvocation.length","1 0 0 0 0 1","1 0 0 0 0 0"),
        CHANGE("loop.base","1 0 0 0 0 0","1 0 0 0 0 1"),
        CHANGE("loop.next","1 0 0 0 0 1","1 0 0 0 0 0"),
        CHANGE("records","1 1 0 0 0 1","1 1 0 0 0 2"),
        CHANGE("child.measure","0 0 0 0 0 1","1 0 0 0 0 2"),
        CHANGE("continuation.next","1 0 0 0 0 1","1 0 0 0 0 0"),
        CHANGE("exits","31","30"), CHANGE("scheduled","7 1","7 0"),
        CHANGE("discharged","3","15"), CHANGE("child.remaining","0 0 0 0 0 0","0 0 0 0 0 1"),
        CHANGE("service.edges","1","0"), CHANGE("definition.arm","546","508"),
        CHANGE("scheduled.edges","17","49"), CHANGE("caller.roots","14","78"),
        CHANGE("free.cache","17","0"), CHANGE("raw.point","176","88"),
        {"subject c9","subject c8","subject"},
        {"end\n","end\nuniversal\n","end"}
    };
    Result r=run_command((const char *[]){reader,"build/gd40",nullptr});
    REQUIRE(r.status==2 && !r.out.size && !strcmp(r.err.data,"GD40 proof I/O failure\n"));
    free_result(r);
    Blob b=read_file(proof);
    for (size_t i=0;i<sizeof tests/sizeof *tests;i++) reject40(b,tests[i]);
    free(b.data);
    r=run_command((const char *[]){reader,proof,"--original",nullptr});
    REQUIRE(r.status==86 && !r.out.size && !strcmp(r.err.data,"GD40 unresolved\t05c\t414 arbitrary child roots\n"));
    free_result(r);
    r=run_command((const char *[]){reader,proof,"--unsupported",nullptr});
    REQUIRE(r.status==87 && !r.out.size && !strcmp(r.err.data,"GD40 unsupported demand\n"));
    free_result(r);
    printf("GD40 rejected %zu invalid derivations plus original and unsupported demands\n",sizeof tests/sizeof *tests);
}
