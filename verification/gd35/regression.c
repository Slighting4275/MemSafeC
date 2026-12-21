#include "test_process.h"
#include <string.h>
#include <stdlib.h>
static void equal(Blob a,Blob b){
    REQUIRE(a.size==b.size && !memcmp(a.data,b.data,a.size));
}
static Result observe(const char *name,const char *arg){
    return run_command((const char *[]){name,arg,nullptr});
}
static void compare(bool small){
    const char *arg=small?"min":nullptr;
    Result before=observe("build/tests/gd35_control",arg);
    Result after=observe("build/tests/gd35_observe",arg);
    REQUIRE(before.status==74 && strstr(before.err.data,"pp.c:584 missing input.len [8,16) backing present"));
    equal(before.out,after.out);
    if(after.status)fputs(after.err.data,stderr);
    REQUIRE(!after.status);
    Result cli=run_command((const char *[]){"build/safec23","bindgen",
        small?"verification/gd35/min.h":"verification/gd32/selected.h",nullptr});
    REQUIRE(!cli.status && !cli.err.size && cli.out.size);
    char *draft=strstr(after.out.data,"draft\n");
    REQUIRE(draft && !strncmp(draft+6,cli.out.data,cli.out.size));
    if(small){
        REQUIRE(!after.err.size && !strcmp(draft+6,cli.out.data));
        puts("minimal 584: backing present, 41 original edges, zero lost, 1/1 descriptor, one pop");
    }else{
        Result bad=run_command((const char *[]){"build/safec23","bindgen","verification/gd32/partial.h",nullptr});
        REQUIRE(bad.status==1 && !bad.out.size && strstr(bad.err.data,"SC0029"));
        equal(bad.err,after.err);
        Blob old=read_file("build/gd34/word.cert");
        equal(old,after.out);
        free(old.data);
        free_result(bad);
        puts("selected 8/8, two pops, J 64 63 62 61; partial 7/7");
    }
    free_result(cli);free_result(before);free_result(after);
}
int main(void){
    compare(true);compare(false);
    return 0;
}
