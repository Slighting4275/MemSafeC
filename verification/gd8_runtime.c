#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include "gd8_wire.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static bool accept(const char **p,const char *word){
    *p+=strspn(*p," \t\n");
    size_t n=strlen(word);
    if(strncmp(*p,word,n))return false;
    *p+=n;return true;
}
#include "gd8_emitted.h"
#include "gd9_bind.h"
/* Decode the complete two list constructors and interpret the guard,
 * width and weak expressions over their independent input partitions. */
static bool ranges(const char *unit){
    const char *p=strstr(unit,"static void sc_region_range(");
    if(!p)return false;
    for(unsigned leaf=0;leaf<2;leaf++){
        if(!accept(&p,leaf?
            "static void sc_region_leaf_holder(ScRegionCheck *check, ScLoanRange **list, uint32_t slot, bool weak) {":
            "static void sc_region_range(ScRegionCheck *check, ScLoanRange **list, ScRegionView view, bool weak) {"))return false;
        bool guard=false;
        if(!leaf){
            if(!accept(&p,"uint32_t width = sc_region_width(view);"))return false;
            guard=accept(&p,"if (!width) return;");
        }
        if(!accept(&p,leaf?"ScLoanRange *r =":"ScLoanRange *range =")||
           !accept(&p,"((ScLoanRange *)sc_arena_calloc_aligned((check->export_arena), 1, sizeof(ScLoanRange), alignof(ScLoanRange)));")||
           !accept(&p,leaf?"*r = (ScLoanRange){ .first = check->holders[slot],":"*range = (ScLoanRange){ .first = check->holders[view.slot],"))return false;
        bool constant=accept(&p,".width = 1,");
        if(!constant&&!accept(&p,".width = width,"))return false;
        if(!accept(&p,".weak = weak"))return false;
        bool either=accept(&p,"|| view.weak"),both=!either&&accept(&p,"&& view.weak");
        if(!accept(&p,", .next = *list };")||!accept(&p,leaf?"*list = r;":"*list = range;")||!accept(&p,"}"))return false;
        for(unsigned bits=0;bits<16;bits++){
            unsigned width=bits>>2;
            bool direct=bits&1,summary=bits&2;
            bool flag=either?direct||summary:both?direct&&summary:direct;
            if((guard&&!width)!=(!leaf&&!width))return false;
            if(guard&&!width)continue;
            if((constant?1:width)!=(leaf?1:width)||flag!=(direct||(!leaf&&summary)))return false;
        }
    }
    return true;
}
static void status(const char *file,int code){
    Result r=run_command((const char *[]){"build/tests/gd8_check",file,"verification/gd8.sc",nullptr});
    REQUIRE(r.status==code);
    free_result(r);
}
int main(void){
    Blob generated=read_file("build/tests/gd8.c");
    REQUIRE(emitted(generated.data));
    char *index=strstr(generated.data,"n & 1");
    REQUIRE(index);
    index[4]='0';
    REQUIRE(!emitted(generated.data));
    free(generated.data);
    char path[]="build/tests/gd8-invalid.XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0&&!close(fd));
    status(path,1);
    for(unsigned i=2;i<=3;i++){
        Image8 c={.version=i==2?9:8,.count=Limit+1};
        FILE *f=fopen(path,"wb");
        REQUIRE(f&&fwrite(&c,sizeof c,1,f)&&!fclose(f));
        status(path,i);
    }
    REQUIRE(!unlink(path));
    status(path,4);
    for(unsigned i=0;i<2;i++){
        Blob unit=read_file(i?"build/tests/gd8_debug.i":"build/obj-release/check/regionck.i");
        REQUIRE(ranges(unit.data));
        REQUIRE(binding(unit.data));
        char *guard=strstr(strstr(unit.data,"static void sc_region_bind_holders("),"fn->loan_slots >= SC_STORAGE_UNKNOWN");
        REQUIRE(guard);
        char *equal=strchr(guard,61);
        *equal=32; REQUIRE(!binding(unit.data)); *equal=61;
        char *expr=strstr(strstr(unit.data,"static void sc_region_range("),"|| view.weak");
        REQUIRE(expr);
        memcpy(expr,"&&",2);
        REQUIRE(!ranges(unit.data));
        free(unit.data);
        const char *bin=i?"build/tests/gd8-native":"build/tests/gd8-fil";
        Result r=run_command((const char *[]){"build/safec23","build","--no-review",
            i?"--backend=native":"--backend=filcc","-o",bin,"verification/gd8.sc",nullptr});
        REQUIRE(!r.status);
        free_result(r);
        r=run_command((const char *[]){bin,nullptr});
        REQUIRE(r.status==7&&r.out.size==9&&!memcmp(r.out.data,"333333333",9)&&!r.err.size);
        free_result(r);
    }
    Result r=run_command((const char *[]){"build/safec23","check","verification/gd8_conflict.sc",nullptr});
    REQUIRE(r.status==1&&strstr(r.err.data,"SC0401")&&strstr(r.err.data,"parent borrow written here"));
    free_result(r);
    r=run_command((const char *[]){"build/safec23","check","verification/gd8_defer.sc",nullptr});
    REQUIRE(r.status==1&&strstr(r.err.data,"SC0401")&&strstr(r.err.data,"parent borrow written here"));
    free_result(r);
    puts("PASS GD8 range constructors, both backends, destructor and deferred conflicts");
}
