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
    Result r=run_command((const char *[]){"make","-Bn","build/tests/gd44_check","build/tests/gd44_derive","build/tests/gd44_regress","build/tests/gd44_observe","build/tests/gd43_check","build/tests/gd43_derive","build/tests/gd43_regress","build/tests/gd43_observe","build/tests/gd42_check","build/tests/gd42_derive","build/tests/gd42_regress","build/tests/gd42_observe","build/tests/gd41_receipts","build/tests/gd41_audit","build/tests/gd41_attempt","build/tests/gd41_check","build/tests/gd41_derive","build/tests/gd41_regress","build/tests/gd41_observe","build/tests/gd40_check","build/tests/gd40_derive","build/tests/gd40_regress","build/tests/gd39_check","build/tests/gd39_derive","build/tests/gd39_regress","build/tests/gd38_check","build/tests/gd38_derive","build/tests/gd38_regress","gd37-qualification-tools","build/tests/gd37_seed_observe","build/tests/gd37_seed_replay","build/tests/gd37_seed_regress","build/tests/gd37_check","build/tests/gd37_derive","build/tests/gd37_regress","build/tests/gd36_dependencies","build/tests/gd36_derive","build/tests/gd36_check","build/tests/gd36_regress","build/tests/gd35_descriptors","build/tests/gd35_derive","build/tests/gd35_replay","build/tests/gd35_control","build/tests/gd35_observe","build/tests/gd35_orders","build/tests/gd35_regression","build/tests/gd34_prefix","build/tests/gd34_registered","build/tests/gd34_orders","build/tests/gd34_derive","build/tests/gd34_copy","build/tests/gd34_cleanup","build/tests/gd34_regression","build/tests/gd34_repro","build/tests/gd34_adjacent","build/tests/gd34_replay","build/tests/gd33_derive","build/tests/gd33_replay","build/tests/gd32_derive","build/tests/gd32_check","build/tests/gd32_extract","build/tests/gd32_observe","build/tests/gd31_propose","build/tests/gd31_laws","build/tests/gd31_orders","build/tests/gd31_check","build/tests/gd31_graph","build/tests/gd31_extract","build/tests/gd31_observe","build/tests/gd31_replay","build/tests/gd30_generate","build/tests/gd30_isolation","build/tests/gd30_private","build/tests/gd30_proof","build/tests/gd30_totals","build/tests/gd30_trace","build/tests/gd29_derive","build/tests/gd29_check","build/tests/gd29_observe","build/tests/gd29_unwind","build/tests/gd29_domains","build/tests/gd29_prefix","build/tests/gd29_route","build/tests/gd28_generate","build/tests/gd28_check","build/tests/gd28_regress","build/tests/gd28_pointers","build/tests/gd28_process","build/tests/gd28_frontier","build/tests/gd28_nested","build/tests/gd28_payload","build/tests/gd28_paste","build/tests/gd27_check","build/tests/gd27_generate","build/tests/gd27_regress","build/tests/gd26_fault","build/tests/gd26_generate","build/tests/gd26_check","build/tests/gd25_witness","build/tests/gd25_generate","build/tests/gd25_check","build/tests/gd24_generate","build/tests/gd24_check","build/tests/gd24_witness","build/tests/gd23_generate","build/tests/gd23_check","build/tests/gd23_origin","build/tests/gd23_witness","build/tests/gd22_derive","build/tests/gd22_history","build/tests/gd22_generate","build/tests/gd22_check","build/tests/gd21_generate","build/tests/gd21_check","build/tests/gd21_fault","build/tests/gd21_parse_test","build/tests/gd21_inventory","build/tests/gd20_generate","build/tests/gd20_check","build/tests/gd20_inventory","build/tests/gd20_fault","build/tests/gd19_generate","build/tests/gd19_check","build/tests/gd18_events","build/tests/gd18_generate","build/tests/gd18_check","build/tests/gd18_source","build/tests/gd17_rows","build/tests/gd17_generate","build/tests/gd17_check","build/tests/gd17_source","build/tests/gd16_events","build/tests/gd16_generate","build/tests/gd16_check","build/tests/gd16_source","build/tests/gd16_discharge","build/tests/gd14_events","build/tests/gd14_trace","build/tests/gd14_check","build/tests/gd14_multiplicity","build/tests/gd15_generate","build/tests/gd15_check","build/tests/gd15_helpers","build/tests/gd15_graph","build/tests/gd15_prefix","release","debug","build/tests/filc_policy","build/tests/gd13-stream/fil","build/tests/gd13_lir","build/tests/gd13_check","build/tests/gd13_trace","build/tests/gd12_service","build/tests/gd12_extract","build/tests/gd12_check","build/tests/gd12_io","build/tests/gd12_trace","build/tests/gd11_native","build/tests/gd11_trace","build/tests/gd11_cfg","build/tests/gd11_alloc","build/tests/gd11_drop","build/tests/gd11_check","build/tests/gd11_closure","build/tests/gd11.i","build/tests/gd10_services","build/tests/gd10_extract","build/tests/gd10_check","build/tests/gd10_case.fil","build/tests/gd10_loop.fil","build/tests/gd9_cost","build/tests/gd9_extract","build/tests/gd9_check","build/tests/gd9_runtime","build/tests/gd8_lir","build/tests/gd8_diff","build/tests/gd8_scale","build/tests/gd8_check","build/tests/gd8_heap","build/tests/gd8_runtime","build/tests/gd8_extract","build/tests/gd8_debug.i","build/tests/gd7_lir","build/tests/gd7_cuts","build/tests/gd7_check","build/tests/gd7_heap","build/tests/gd7_runtime","build/tests/gd7_extract","build/tests/gd7_debug.i","build/tests/gd6_snapshot","build/tests/gd6_check","build/tests/gd6_extract","build/tests/gd6_nonnull","build/tests/gd6_runtime","build/tests/gd5_debug.i","build/tests/gd5_extract","build/tests/gd5_check","build/tests/gd5_runtime","build/tests/gd4_width","build/tests/gd4_check","build/tests/gd4_extract","build/tests/gd4_flags","build/tests/gd4_state","build/tests/gd3_check","build/tests/gd3_extract","build/tests/gd3_state","build/tests/gd3_address","build/tests/gd3_decisions","build/tests/gd3_ctype.i","build/tests/filcc_workflows","build/tests/bench_sc_wav",nullptr});
    REQUIRE(!r.status);
    unsigned count=0;
    for(char *p=strtok(r.out.data,"\n");p;p=strtok(nullptr,"\n")){
        if(!strstr(p," -o "))continue;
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
