#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>

/* Mutate the actual producer stream, holding all other coordinates fixed. */
static void reject_change(Blob trace,const char *match,const char *change,const char *rule) {
    char *p=strstr(trace.data,match);
    REQUIRE(p && !strstr(p+1,match));
    char path[]="build/gd37/seed-XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0);
    FILE *f=fdopen(fd,"wb");
    size_t prefix=(size_t)(p-trace.data);
    REQUIRE(f && fwrite(trace.data,1,prefix,f)==prefix && fputs(change,f)>=0 &&
            fputs(p+strlen(match),f)>=0 && !fclose(f));
    Result r=run_command((const char *[]){"build/tests/gd37_seed_replay",path,nullptr});
    REQUIRE(!remove(path));
    char *last=strrchr(r.err.data,'\t');
    REQUIRE(r.status==1 && !r.out.size && last && !strcmp(last+1,rule));
    free_result(r);
}

int main(void) {
    Blob b=read_file("build/gd37/seed.cert");
    REQUIRE(b.size==strlen(b.data));
    reject_change(b,"view 445 1 2 2 ","view 445 1 2 1 ","event\n");
    reject_change(b,"view 425 5 0 1 1 0 ","view 425 5 0 1 1 1 ","interval\n");
    reject_change(b,"view 534 1 2 3 1 0 45 0 ","view 534 1 2 3 1 0 45 1 ","interval\n");
    reject_change(b,"view 536 1 2 1 1 0 28 0 3 11 0 0","view 536 1 2 1 1 0 28 0 3 11 1 0","referent\n");
    reject_change(b,"view 590 6 13 4 ","view 590 5 13 4 ","occurrence\n");
    reject_change(b,"restore 4 9 0 1 1","restore 4 9 0 1 0","restore\n");
    reject_change(b,"cache int\n","cache bad\n","payload\n");
    reject_change(b,"right 2 1 18 1 +","right 2 1 19 1 +","operand\n");
    reject_change(b,"copied 4 widz\ncleanup 1 2\nexit","copied 4 widx\ncleanup 1 2\nexit","copy\n");
    reject_change(b,"3 wid 11\nright 1","3 wid 12\nright 1","inverse\n");
    free(b.data);
    puts("GD37 seed controls rejected stale event, high words, hide, slot, cache, operand, copy and inverse faults");
}
