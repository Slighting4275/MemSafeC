#include "test_process.h"
#include <stdlib.h>
#include <string.h>

static bool command(const char *line){
    const char *driver="/opt/fil/bin/filcc ";
    return !strncmp(line,driver,strlen(driver)) && strstr(line," -std=c23 ") &&
           strstr(line," -Wall -Wextra -Werror ") && !strstr(line," -Wno-") &&
           !strstr(line," -fno-") && !strstr(line," -mllvm ") && !strstr(line," -w ");
}
int main(void){
    const char *bad[]={"FILCC=/missing","FILCC=unapproved","CC=unapproved",
        "STD=-std=c17","WARN=-Wall","CFLAGS_RELEASE=-O2","CFLAGS_DEBUG=-g",
        "VERIFY_FLAGS=-w","ARENA_C_CODEGEN=-O3","HOST_DEBUG="};
    for(size_t i=0;i<sizeof bad/sizeof *bad;i++){
        Result r=run_command((const char *[]){"make","-n",bad[i],"release",nullptr});
        REQUIRE(r.status==2&&strstr(r.err.data,"Fil-C policy:"));
        free_result(r);
    }
    /* Existing source, absent output. Without -rR the builtin link rule
     * would select a compiler. Dry runs never execute the rule. */
    const char *probes[]={"verification/filc_policy","verification/filc_policy.o"};
    for(unsigned i=0;i<2;i++){
        Result r=run_command((const char *[]){"make","-n",probes[i],nullptr});
        REQUIRE(r.status==2&&!strstr(r.out.data," -o "));
        free_result(r);
    }
    Result r=run_command((const char *[]){"make","-Bn","build/tests/pp_wf_test","build/tests/parse_wf_test","build/tests/thread_wf_test","build/tests/builtins_wf_test","build/tests/opt_wf_test","build/tests/intern_wf_test","build/tests/runtime_contract_test","build/tests/arena_exit_wf_test","build/tests/multi_tu_wf_test","build/tests/pkg_wf_test","build/tests/selfhost_wf_test","build/tests/static_init_wf_test","build/tests/verification_report","build/tests/gd19_generate","build/tests/gd19_check","build/tests/gd18_events","build/tests/gd18_generate","build/tests/gd18_check","build/tests/gd18_source","build/tests/gd17_rows","build/tests/gd17_generate","build/tests/gd17_check","build/tests/gd17_source","build/tests/gd16_events","build/tests/gd16_generate","build/tests/gd16_check","build/tests/gd16_source","build/tests/gd16_discharge","build/tests/gd14_events","build/tests/gd14_trace","build/tests/gd14_check","build/tests/gd14_multiplicity","build/tests/gd15_generate","build/tests/gd15_check","build/tests/gd15_helpers","build/tests/gd15_graph","build/tests/gd15_prefix","release","debug","build/tests/filc_policy","build/tests/gd13-stream/fil","build/tests/gd13_lir","build/tests/gd13_check","build/tests/gd13_trace","build/tests/gd12_service","build/tests/gd12_extract","build/tests/gd12_check","build/tests/gd12_io","build/tests/gd12_trace","build/tests/gd11_native","build/tests/gd11_trace","build/tests/gd11_cfg","build/tests/gd11_alloc","build/tests/gd11_drop","build/tests/gd11_check","build/tests/gd11_closure","build/tests/gd11.i","build/tests/gd10_services","build/tests/gd10_extract","build/tests/gd10_check","build/tests/gd10_case.fil","build/tests/gd10_loop.fil","build/tests/gd9_cost","build/tests/gd9_extract","build/tests/gd9_check","build/tests/gd9_runtime","build/tests/gd8_lir","build/tests/gd8_diff","build/tests/gd8_scale","build/tests/gd8_check","build/tests/gd8_heap","build/tests/gd8_runtime","build/tests/gd8_extract","build/tests/gd8_debug.i","build/tests/gd7_lir","build/tests/gd7_cuts","build/tests/gd7_check","build/tests/gd7_heap","build/tests/gd7_runtime","build/tests/gd7_extract","build/tests/gd7_debug.i","build/tests/gd6_snapshot","build/tests/gd6_check","build/tests/gd6_extract","build/tests/gd6_nonnull","build/tests/gd6_runtime","build/tests/gd5_debug.i","build/tests/gd5_extract","build/tests/gd5_check","build/tests/gd5_runtime","build/tests/gd4_width","build/tests/gd4_check","build/tests/gd4_extract","build/tests/gd4_flags","build/tests/gd4_state","build/tests/gd3_check","build/tests/gd3_extract","build/tests/gd3_state","build/tests/gd3_address","build/tests/gd3_decisions","build/tests/gd3_ctype.i","build/tests/filcc_workflows","build/tests/bench_sc_wav",nullptr});
    REQUIRE(!r.status);
    static const char *const emitted[]={
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/semver_sc.h -o $new/semver_sc.c src/pkg/semver.sc && mv -f $new/semver_sc.h $new/semver_sc.c build/selfhost/ && rmdir $new",
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/sha256_sc.h -o $new/sha256_sc.c src/backend/sha256.sc && mv -f $new/sha256_sc.h $new/sha256_sc.c build/selfhost/ && rmdir $new",
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/toml_sc.h -o $new/toml_sc.c src/pkg/toml.sc && mv -f $new/toml_sc.h $new/toml_sc.c build/selfhost/ && rmdir $new",
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/index_sc.h -o $new/index_sc.c src/pkg/index.sc && mv -f $new/index_sc.h $new/index_sc.c build/selfhost/ && rmdir $new",
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/resolve_sc.h -o $new/resolve_sc.c src/pkg/resolve.sc && mv -f $new/resolve_sc.h $new/resolve_sc.c build/selfhost/ && rmdir $new",
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/target_sc.h -o $new/target_sc.c src/common/target.sc && mv -f $new/target_sc.h $new/target_sc.c build/selfhost/ && rmdir $new",
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/bitset_sc.h -o $new/bitset_sc.c src/common/bitset.sc && mv -f $new/bitset_sc.h $new/bitset_sc.c build/selfhost/ && rmdir $new",
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/lex_sc.h -o $new/lex_sc.c src/front/lex.sc && mv -f $new/lex_sc.h $new/lex_sc.c build/selfhost/ && rmdir $new",
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/pp_eval_sc.h -o $new/pp_eval_sc.c src/front/pp_eval.sc && mv -f $new/pp_eval_sc.h $new/pp_eval_sc.c build/selfhost/ && rmdir $new",
        "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/pp_expand_sc.h -o $new/pp_expand_sc.c src/front/pp_expand.sc && mv -f $new/pp_expand_sc.h $new/pp_expand_sc.c build/selfhost/ && rmdir $new"};
    /* The bit set proofs read these .i files, so the objects come from them, and only
     * these objects are linked. */
    static const char *const proved[]={
        " -c -o build/obj-release/selfhost/bitset_sc.o build/obj-release/selfhost/bitset_sc.i",
        " -c -o build/obj-release/common/bitset_host.o build/obj-release/common/bitset_host.i"};
    unsigned compiled[2]={},linked=0,preprocessors=0;
    static constexpr unsigned UNITS=sizeof emitted/sizeof *emitted;
    unsigned count=0,bootstraps[UNITS]={};
    for(char *p=strtok(r.out.data,"\n");p;p=strtok(nullptr,"\n")){
        if(!strstr(p," -o "))continue;
        for(unsigned i=0;i<2;i++){
            const size_t all=strlen(p),tail=strlen(proved[i]);
            if(all>tail&&!strcmp(p+all-tail,proved[i]))compiled[i]++;
            else REQUIRE(!strstr(p,i?" -o build/obj-release/common/bitset_host.o ":" -o build/obj-release/selfhost/bitset_sc.o "));
        }
        if(strstr(p," -o build/safec23.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/bitset_sc.o ")&&strstr(p," build/obj-release/common/bitset_host.o ")&&
                    !strstr(p," build/obj-release/common/bitset.o "));
            /* Nor is stage 0's lexer. */
            REQUIRE(strstr(p," build/obj-release/selfhost/lex_sc.o ")&&strstr(p," build/obj-release/front/lex_host.o ")&&
                    !strstr(p," build/obj-release/front/lex.o "));
            linked++;
        }
        /* Stage 0's #if evaluator and macro expander are in neither the compiler nor the test of pp.c. */
        if(strstr(p," -o build/safec23.new.$$ ")||strstr(p," -o build/tests/pp_wf_test.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/pp_eval_sc.o ")&&strstr(p," build/obj-release/front/pp_eval_host.o ")&&
                    !strstr(p," build/obj-release/front/pp_eval.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/pp_expand_sc.o ")&&strstr(p," build/obj-release/front/pp_expand_host.o ")&&
                    !strstr(p," build/obj-release/front/pp_expand.o "));
            preprocessors++;
        }
        /* The compiler modules written in Safe C23, each emitted once by stage 0. */
        unsigned unit=0;
        while(unit<UNITS&&strcmp(p,emitted[unit]))unit++;
        if(unit<UNITS){bootstraps[unit]++;continue;}
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd13-stream/stream.c.new.$$ verification/gd13_stream.sc && mv -f build/tests/gd13-stream/stream.c.new.$$ build/tests/gd13-stream/stream.c"))continue;
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd14.c.new.$$ verification/gd14.sc && mv -f build/tests/gd14.c.new.$$ build/tests/gd14.c"))continue;
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd12.c.new.$$ verification/gd12.sc && mv -f build/tests/gd12.c.new.$$ build/tests/gd12.c"))continue;
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd11.c.new.$$ verification/gd11.sc && mv -f build/tests/gd11.c.new.$$ build/tests/gd11.c"))continue;
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd10_case.c.new.$$ verification/gd10_case.sc && mv -f build/tests/gd10_case.c.new.$$ build/tests/gd10_case.c"))continue;
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd10_loop.c.new.$$ verification/gd10_loop.sc && mv -f build/tests/gd10_loop.c.new.$$ build/tests/gd10_loop.c"))continue;
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd9.c.new.$$ verification/gd9.sc && mv -f build/tests/gd9.c.new.$$ build/tests/gd9.c"))continue;
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd8.c.new.$$ verification/gd8.sc && mv -f build/tests/gd8.c.new.$$ build/tests/gd8.c"))continue;
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd7.c.new.$$ verification/gd7.sc && mv -f build/tests/gd7.c.new.$$ build/tests/gd7.c"))continue;
        if(!strcmp(p,"./build/safec23 emit-c --no-review -o build/tests/gd6_owned.c.new.$$ verification/gd6_owned.sc && mv -f build/tests/gd6_owned.c.new.$$ build/tests/gd6_owned.c"))continue;
        if(!strstr(p," -c ")&&!strstr(p," -E "))REQUIRE(strstr(p,".new.$$ ")&&strstr(p," && mv -f "));
        char *debug=strstr(p," -fno-inline ");
        if(debug)memset(debug+1,' ',strlen("-fno-inline"));
        REQUIRE(command(p));
        REQUIRE(strstr(p," -O2 -g ")||(debug&&strstr(p," -O0 -g ")));
        count++;
    }
    free_result(r);
    REQUIRE(count>=155);
    for(unsigned i=0;i<UNITS;i++)REQUIRE(bootstraps[i]==1);
    REQUIRE(compiled[0]==1&&compiled[1]==1&&linked==1&&preprocessors==2);
    Blob source=read_file("Makefile");
    REQUIRE(strstr(source.data,"override MAKEFLAGS += -rR")&&strstr(source.data,".SUFFIXES:"));
    for(char *p=strtok(source.data,"\n");p;p=strtok(nullptr,"\n")){
        if(*p!='\t')continue;
        REQUIRE(!strstr(p,"gcc ")&&!strstr(p,"clang ")&&!strstr(p,"\tcc ")&&!strstr(p,"$(CC)"));
        if(strstr(p,"$(FILCC) ")&&strstr(p," -o "))
            REQUIRE(strstr(p,"CFLAGS_")||strstr(p,"VERIFY_FLAGS")||strstr(p,"ARENA_C_")||
                    strstr(p,"$(STD) $(WARN)"));
    }
    free(source.data);
    printf("PASS Fil-C policy: %u dry-run commands, 10 overrides and 2 implicit rules rejected\n",count);
}
