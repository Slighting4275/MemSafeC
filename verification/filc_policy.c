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
        "VERIFY_FLAGS=-w","ARENA_C_CODEGEN=-O3","HOST_DEBUG=",
        "STORAGE_DIR=x","STORAGE_INPUTS=x","STORAGE_OUTPUTS=x","STORAGE_PARTS=x",
        "STORAGE_OBJS=x","STORAGE_HOSTS=x","STORAGE_UNITS=x","COMMON_SRCS=x",
        "STAGE0_TWINS=x","STAGE0_SRCS=x","REL_OBJS=x","DBG_OBJS=x","LIB_REL_OBJS=x",
        "STAGE0_OBJS=x","COMMON_REL_OBJS=x","COMPILER_SRCS=x","BIN_STAGE0=x",
        "SELFHOST_DIR=x","BUILD_DIR=x","OBJ_REL_DIR=x","OBJ_DBG_DIR=x","SELFHOST_HOSTS=x",
        "SELFHOST_HEADERS=x","SELFHOST_UNITS=x","EMIT_SELFHOST=x","BITSET_UNITS=x","EXITS_UNITS=x",
        "GD17_ROWS=x","GD17_UNITS=x","GD19_INPUTS=x"};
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
    Result r=run_command((const char *[]){"make","-Bn","build/tests/m0_common_test","build/tests/m1_5_target_layout_test","build/tests/pp_wf_test","build/tests/parse_wf_test","build/tests/thread_wf_test","build/tests/builtins_wf_test","build/tests/opt_wf_test","build/tests/intern_wf_test","build/tests/runtime_contract_test","build/tests/arena_exit_wf_test","build/tests/multi_tu_wf_test","build/tests/pkg_wf_test","build/tests/selfhost_wf_test","build/tests/static_init_wf_test","build/tests/verification_report","build/tests/gd19_generate","build/tests/gd19_check","build/tests/gd18_events","build/tests/gd18_generate","build/tests/gd18_check","build/tests/gd18_source","build/tests/gd17_rows","build/tests/gd17_generate","build/tests/gd17_check","build/tests/gd17_source","build/tests/gd16_events","build/tests/gd16_generate","build/tests/gd16_check","build/tests/gd16_source","build/tests/gd16_discharge","build/tests/gd14_events","build/tests/gd14_trace","build/tests/gd14_check","build/tests/gd14_multiplicity","build/tests/gd15_generate","build/tests/gd15_check","build/tests/gd15_helpers","build/tests/gd15_graph","build/tests/gd15_prefix","release","debug","build/tests/filc_policy","build/tests/gd13-stream/fil","build/tests/gd13_lir","build/tests/gd13_check","build/tests/gd13_trace","build/tests/gd12_service","build/tests/gd12_extract","build/tests/gd12_check","build/tests/gd12_io","build/tests/gd12_trace","build/tests/gd11_native","build/tests/gd11_trace","build/tests/gd11_cfg","build/tests/gd11_alloc","build/tests/gd11_drop","build/tests/gd11_check","build/tests/gd11_closure","build/tests/gd11.i","build/tests/gd10_services","build/tests/gd10_extract","build/tests/gd10_check","build/tests/gd10_case.fil","build/tests/gd10_loop.fil","build/tests/gd9_cost","build/tests/gd9_extract","build/tests/gd9_check","build/tests/gd9_runtime","build/tests/gd8_lir","build/tests/gd8_diff","build/tests/gd8_scale","build/tests/gd8_check","build/tests/gd8_heap","build/tests/gd8_runtime","build/tests/gd8_extract","build/tests/gd8_debug.i","build/tests/gd7_lir","build/tests/gd7_cuts","build/tests/gd7_check","build/tests/gd7_heap","build/tests/gd7_runtime","build/tests/gd7_extract","build/tests/gd7_debug.i","build/tests/gd6_snapshot","build/tests/gd6_check","build/tests/gd6_extract","build/tests/gd6_nonnull","build/tests/gd6_runtime","build/tests/gd5_debug.i","build/tests/gd5_extract","build/tests/gd5_check","build/tests/gd5_runtime","build/tests/gd4_width","build/tests/gd4_check","build/tests/gd4_extract","build/tests/gd4_flags","build/tests/gd4_state","build/tests/gd3_check","build/tests/gd3_extract","build/tests/gd3_state","build/tests/gd3_address","build/tests/gd3_decisions","build/tests/ctype_test","build/tests/ast_query_test","build/tests/exits_test","build/tests/ownership_test","build/tests/drop_glue_test","build/tests/drop_overwrite_test","build/tests/filcc_workflows","build/tests/bench_sc_wav",nullptr});
    REQUIRE(!r.status);
    /* The Safe C23 modules, one row each. This list does not come from the Makefile's, which it checks. */
    static const struct{const char *dir,*name;}modules[]={
        {"pkg","semver"},{"backend","sha256"},{"pkg","toml"},{"pkg","index"},{"pkg","resolve"},
        {"common","target"},{"common","bitset"},{"front","lex"},{"front","pp_eval"},{"front","pp_expand"},
        {"common","span"},{"common","diag"},{"front","pp"},{"front","parse"},{"sema","layout"},{"sema","ctype"},{"sema","ast_query"},{"sema","checks"},{"sema","exits"},{"sema","typeck"},{"mir","lower"},{"check","flowck"},{"check","lockck"}};
    static constexpr unsigned UNITS=sizeof modules/sizeof *modules;
    static char emitted[UNITS][512];
    for(unsigned i=0;i<UNITS;i++){
        const char *m=modules[i].name;
        const int n=snprintf(emitted[i],sizeof emitted[i],
            "new=build/selfhost/new.$$ && mkdir -p $new && ./build/safec23-stage0 emit-c --lib --lib-header=$new/%s_sc.h -o $new/%s_sc.c src/%s/%s.sc"
            " && mv -f $new/%s_sc.h $new/%s_sc.c build/selfhost/ && rmdir $new",m,m,modules[i].dir,m,m,m);
        REQUIRE(n>0&&(size_t)n<sizeof emitted[i]);
    }
    /* The bit set and ownership proofs read these .i files, so the objects come from them, and only
     * these objects are linked. */
    static const char *const proved[]={
        " -c -o build/obj-release/selfhost/bitset_sc.o build/obj-release/selfhost/bitset_sc.i",
        " -c -o build/obj-release/common/bitset_host.o build/obj-release/common/bitset_host.i",
        " -c -o build/obj-release/front/parse_host.o build/obj-release/front/parse_host.i",
        " -c -o build/obj-release/sema/ctype_host.o build/obj-release/sema/ctype_host.i",
        " -c -o build/obj-release/sema/ast_query_host.o build/obj-release/sema/ast_query_host.i",
        " -c -o build/obj-release/sema/checks_host.o build/obj-release/sema/checks_host.i",
        " -c -o build/obj-release/selfhost/exits_sc.o build/obj-release/selfhost/exits_sc.i",
        " -c -o build/obj-release/sema/exits_host.o build/obj-release/sema/exits_host.i",
        " -c -o build/obj-release/sema/typeck_host.o build/obj-release/sema/typeck_host.i",
        " -c -o build/obj-release/mir/lower_host.o build/obj-release/mir/lower_host.i"};
    static const char *const proved_obj[]={
        " -o build/obj-release/selfhost/bitset_sc.o ",
        " -o build/obj-release/common/bitset_host.o ",
        " -o build/obj-release/front/parse_host.o ",
        " -o build/obj-release/sema/ctype_host.o ",
        " -o build/obj-release/sema/ast_query_host.o ",
        " -o build/obj-release/sema/checks_host.o ",
        " -o build/obj-release/selfhost/exits_sc.o ",
        " -o build/obj-release/sema/exits_host.o ",
        " -o build/obj-release/sema/typeck_host.o ",
        " -o build/obj-release/mir/lower_host.o "};
    unsigned compiled[10]={},linked=0,span_debug=0,diag_debug=0,pp_debug=0,parse_debug=0,layout_debug=0,ctype_debug=0,ast_query_debug=0,checks_debug=0,exits_debug=0,typeck_debug=0,lower_debug=0,flowck_debug=0,lockck_debug=0,layout_tests=0,ctype_tests=0,ast_query_tests=0,checks_tests=0,exits_tests=0,typeck_tests=0,ownership_tests=0,preprocessors=0,parsers=0;
    static const struct { const char *stem,*src; } storage[]={
        {"common/arena_host","src/common/arena_host.c"},
        {"common/intern_host","src/common/intern_host.c"},
        {"selfhost/storage/arena_sc","build/selfhost/storage/arena_sc.c"},
        {"selfhost/storage/intern_sc","build/selfhost/storage/intern_sc.c"}};
    unsigned split=0,stage0=0,links=0,prepared[4]={},objects[4]={};
    unsigned count=0,bootstraps[UNITS]={},uf_compiles=0,uf_links=0;
    for(char *p=strtok(r.out.data,"\n");p;p=strtok(nullptr,"\n")){
        if(strstr(p,"--lib-split")){
            REQUIRE(!strcmp(p,"./build/safec23-stage0 emit-c --lib --lib-root=. "
                "--lib-exports=src/common/storage.exports --lib-split=build/selfhost/storage "
                "src/common/arena.sc src/common/intern.sc"));
            split++;
            continue;
        }
        if(strstr(p," emit-c --lib"))REQUIRE(strstr(p," --lib-header=")&&strstr(p," -o "));
        if(!strstr(p," -o "))continue;
        /* Union-find belongs only to the common unit test. */
        const char *uf=strstr(p,"/common/union_find.o");
        if(uf){
            REQUIRE(!strstr(uf+1,"/common/union_find.o"));
            if(strstr(p," -c -o build/obj-release/common/union_find.o ")&&
               !strcmp(uf,"/common/union_find.o src/common/union_find.c"))
                uf_compiles++;
            else{
                REQUIRE(strstr(p," -o build/tests/m0_common_test.new.$$ ")&&
                        strstr(p," build/obj-release/common/union_find.o "));
                uf_links++;
            }
        }
        const bool boot=strstr(p," -o build/safec23-stage0.new.$$ ");
        const bool debug_link=strstr(p," -o build/safec23-debug.new.$$ ");
        const bool production=debug_link||strstr(p," -o build/safec23.new.$$ ")||
            strstr(p," -o build/tests/m0_common_test.new.$$ ")||
            strstr(p," -o build/tests/m1_5_target_layout_test.new.$$ ")||
            strstr(p," -o build/tests/intern_wf_test.new.$$ ")||
            strstr(p," -o build/tests/selfhost_wf_test.new.$$ ");
        if(boot){
            REQUIRE(strstr(p," build/obj-release/common/arena.o ")&&
                    strstr(p," build/obj-release/common/intern.o ")&&
                    strstr(p," build/obj-release/common/span.o ")&&
                    strstr(p," build/obj-release/common/diag.o ")&&
                    strstr(p," build/obj-release/front/pp.o ")&&
                    strstr(p," build/obj-release/front/parse.o ")&&
                    strstr(p," build/obj-release/sema/layout.o ")&&
                    strstr(p," build/obj-release/sema/ctype.o ")&&
                    strstr(p," build/obj-release/sema/ast_query.o ")&&
                    strstr(p," build/obj-release/sema/checks.o ")&&
                    strstr(p," build/obj-release/sema/exits.o ")&&
                    strstr(p," build/obj-release/sema/typeck.o ")&&
                    strstr(p," build/obj-release/mir/lower.o ")&&
                    strstr(p," build/obj-release/check/flowck.o ")&&
                    strstr(p," build/obj-release/check/lockck.o ")&&!strstr(p,"/selfhost/")&&!strstr(p,"_host.o "));
            stage0++;
        }else if(strstr(p,".new.$$ ")&&!strstr(p," emit-c ")){
            REQUIRE(!strstr(p,"/common/arena.o ")&&!strstr(p,"/common/intern.o ")&&
                    !strstr(p,"/common/arena.c ")&&!strstr(p,"/common/intern.c ")&&
                    !strstr(p,"/common/span.o ")&&!strstr(p,"/common/span.c ")&&
                    !strstr(p,"/common/diag.o ")&&!strstr(p,"/common/diag.c ")&&
                    !strstr(p,"/front/pp.o ")&&!strstr(p,"/front/pp.c ")&&
                    !strstr(p,"/front/parse.o ")&&!strstr(p,"/front/parse.c ")&&
                    !strstr(p,"/sema/layout.o ")&&!strstr(p,"/sema/layout.c ")&&
                    !strstr(p,"/sema/ctype.o ")&&!strstr(p,"/sema/ctype.c ")&&
                    !strstr(p,"/sema/ast_query.o ")&&!strstr(p,"/sema/ast_query.c ")&&
                    !strstr(p,"/sema/checks.o ")&&!strstr(p,"/sema/checks.c ")&&
                    !strstr(p,"/sema/exits.o ")&&!strstr(p,"/sema/exits.c ")&&
                    !strstr(p,"/sema/typeck.o ")&&!strstr(p,"/sema/typeck.c ")&&
                    !strstr(p,"/mir/lower.o ")&&!strstr(p,"/mir/lower.c ")&&
                    !strstr(p,"/check/flowck.o ")&&!strstr(p,"/check/flowck.c ")&&
                    !strstr(p,"/check/lockck.o ")&&!strstr(p,"/check/lockck.c "));
        }
        if(production)links++;
        for(unsigned i=0;i<4;i++){
            char path[160],tail[256];
            const char *stem=storage[i].stem;
            snprintf(path,sizeof path," -o build/obj-release/%s.i",stem);
            if(strstr(p,path)){
                snprintf(tail,sizeof tail," -MT build/obj-release/%s.i -E %s%s",stem,storage[i].src,path);
                REQUIRE(strlen(p)>strlen(tail)&&!strcmp(p+strlen(p)-strlen(tail),tail));
                if(i>=2)REQUIRE(strstr(p," -fwrapv -fvisibility=hidden -Istdlib "));
                prepared[i]++;
            }
            snprintf(path,sizeof path," -o build/obj-release/%s.o ",stem);
            if(strstr(p,path)){
                snprintf(tail,sizeof tail," -c%sbuild/obj-release/%s.i",path,stem);
                REQUIRE(strlen(p)>strlen(tail)&&!strcmp(p+strlen(p)-strlen(tail),tail));
                if(i>=2)REQUIRE(strstr(p," -fwrapv -fvisibility=hidden -c "));
                objects[i]++;
            }
            if(production){
                snprintf(path,sizeof path," build/obj-%s/%s.o ",debug_link?"debug":"release",stem);
                const char *found=strstr(p,path);
                REQUIRE(found&&!strstr(found+1,path));
            }
        }
        for(unsigned i=0;i<10;i++){
            const size_t all=strlen(p),tail=strlen(proved[i]);
            if(all>tail&&!strcmp(p+all-tail,proved[i]))compiled[i]++;
            else REQUIRE(!strstr(p,proved_obj[i]));
        }
        if(strstr(p," -o build/safec23.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/bitset_sc.o ")&&strstr(p," build/obj-release/common/bitset_host.o ")&&
                    !strstr(p," build/obj-release/common/bitset.o "));
            /* Nor is stage 0's lexer. */
            REQUIRE(strstr(p," build/obj-release/selfhost/lex_sc.o ")&&strstr(p," build/obj-release/front/lex_host.o ")&&
                    !strstr(p," build/obj-release/front/lex.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/span_sc.o ")&&strstr(p," build/obj-release/common/span_host.o ")&&
                    !strstr(p," build/obj-release/common/span.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/diag_sc.o ")&&strstr(p," build/obj-release/common/diag_host.o ")&&
                    !strstr(p," build/obj-release/common/diag.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/pp_sc.o ")&&strstr(p," build/obj-release/front/pp_host.o ")&&
                    !strstr(p," build/obj-release/front/pp.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/parse_sc.o ")&&strstr(p," build/obj-release/front/parse_host.o ")&&
                    !strstr(p," build/obj-release/front/parse.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/layout_sc.o ")&&strstr(p," build/obj-release/sema/layout_host.o ")&&
                    !strstr(p," build/obj-release/sema/layout.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/ctype_sc.o ")&&strstr(p," build/obj-release/sema/ctype_host.o ")&&
                    !strstr(p," build/obj-release/sema/ctype.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/ast_query_sc.o ")&&strstr(p," build/obj-release/sema/ast_query_host.o ")&&
                    !strstr(p," build/obj-release/sema/ast_query.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/checks_sc.o ")&&strstr(p," build/obj-release/sema/checks_host.o ")&&
                    !strstr(p," build/obj-release/sema/checks.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/exits_sc.o ")&&strstr(p," build/obj-release/sema/exits_host.o ")&&
                    !strstr(p," build/obj-release/sema/exits.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/typeck_sc.o ")&&strstr(p," build/obj-release/sema/typeck_host.o ")&&
                    !strstr(p," build/obj-release/sema/typeck.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/lower_sc.o ")&&strstr(p," build/obj-release/mir/lower_host.o ")&&
                    !strstr(p," build/obj-release/mir/lower.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/flowck_sc.o ")&&strstr(p," build/obj-release/check/flowck_host.o ")&&
                    !strstr(p," build/obj-release/check/flowck.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/lockck_sc.o ")&&strstr(p," build/obj-release/check/lockck_host.o ")&&
                    !strstr(p," build/obj-release/check/lockck.o "));
            linked++;
        }
        if(debug_link){
            REQUIRE(strstr(p," build/obj-debug/selfhost/span_sc.o ")&&strstr(p," build/obj-debug/common/span_host.o ")&&
                    !strstr(p," build/obj-debug/common/span.o ")&&!strstr(p," build/obj-release/common/span.o "));
            span_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/diag_sc.o ")&&strstr(p," build/obj-debug/common/diag_host.o ")&&
                    !strstr(p," build/obj-debug/common/diag.o ")&&!strstr(p," build/obj-release/common/diag.o "));
            diag_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/pp_sc.o ")&&strstr(p," build/obj-debug/front/pp_host.o ")&&
                    !strstr(p," build/obj-debug/front/pp.o ")&&!strstr(p," build/obj-release/front/pp.o "));
            pp_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/parse_sc.o ")&&strstr(p," build/obj-debug/front/parse_host.o ")&&
                    !strstr(p," build/obj-debug/front/parse.o ")&&!strstr(p," build/obj-release/front/parse.o "));
            parse_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/layout_sc.o ")&&strstr(p," build/obj-debug/sema/layout_host.o ")&&
                    !strstr(p," build/obj-debug/sema/layout.o ")&&!strstr(p," build/obj-release/sema/layout.o "));
            layout_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/ctype_sc.o ")&&strstr(p," build/obj-debug/sema/ctype_host.o ")&&
                    !strstr(p," build/obj-debug/sema/ctype.o ")&&!strstr(p," build/obj-release/sema/ctype.o "));
            ctype_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/ast_query_sc.o ")&&strstr(p," build/obj-debug/sema/ast_query_host.o ")&&
                    !strstr(p," build/obj-debug/sema/ast_query.o ")&&!strstr(p," build/obj-release/sema/ast_query.o "));
            ast_query_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/checks_sc.o ")&&strstr(p," build/obj-debug/sema/checks_host.o ")&&
                    !strstr(p," build/obj-debug/sema/checks.o ")&&!strstr(p," build/obj-release/sema/checks.o "));
            checks_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/exits_sc.o ")&&strstr(p," build/obj-debug/sema/exits_host.o ")&&
                    !strstr(p," build/obj-debug/sema/exits.o ")&&!strstr(p," build/obj-release/sema/exits.o "));
            exits_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/typeck_sc.o ")&&strstr(p," build/obj-debug/sema/typeck_host.o ")&&
                    !strstr(p," build/obj-debug/sema/typeck.o ")&&!strstr(p," build/obj-release/sema/typeck.o "));
            typeck_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/lower_sc.o ")&&strstr(p," build/obj-debug/mir/lower_host.o ")&&
                    !strstr(p," build/obj-debug/mir/lower.o ")&&!strstr(p," build/obj-release/mir/lower.o "));
            lower_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/flowck_sc.o ")&&strstr(p," build/obj-debug/check/flowck_host.o ")&&
                    !strstr(p," build/obj-debug/check/flowck.o ")&&!strstr(p," build/obj-release/check/flowck.o "));
            flowck_debug++;
            REQUIRE(strstr(p," build/obj-debug/selfhost/lockck_sc.o ")&&strstr(p," build/obj-debug/check/lockck_host.o ")&&
                    !strstr(p," build/obj-debug/check/lockck.o ")&&!strstr(p," build/obj-release/check/lockck.o "));
            lockck_debug++;
        }
        /* Stage 0's layout engine is not linked into m1_5_target_layout_test either. */
        if(strstr(p," -o build/tests/m1_5_target_layout_test.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/layout_sc.o ")&&strstr(p," build/obj-release/sema/layout_host.o ")&&
                    !strstr(p," build/obj-release/sema/layout.o "));
            layout_tests++;
        }
        /* Stage 0's ctype engine is not linked into ctype_test either. */
        if(strstr(p," -o build/tests/ctype_test.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/ctype_sc.o ")&&strstr(p," build/obj-release/sema/ctype_host.o ")&&
                    !strstr(p," build/obj-release/sema/ctype.o "));
            ctype_tests++;
        }
        /* Stage 0's ast_query engine is not linked into ast_query_test either. */
        if(strstr(p," -o build/tests/ast_query_test.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/ast_query_sc.o ")&&strstr(p," build/obj-release/sema/ast_query_host.o ")&&
                    !strstr(p," build/obj-release/sema/ast_query.o "));
            ast_query_tests++;
        }
        /* Stage 0's checks engine is not linked into checked test links either. */
        if(strstr(p," -o build/tests/ast_query_test.new.$$ ")||
           strstr(p," -o build/tests/builtins_wf_test.new.$$ ")||
           strstr(p," -o build/tests/ctype_test.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/checks_sc.o ")&&strstr(p," build/obj-release/sema/checks_host.o ")&&
                    !strstr(p," build/obj-release/sema/checks.o "));
            checks_tests++;
        }
        /* Stage 0's exits engine is not linked into exits/gd3..gd6 test links either. */
        if(strstr(p," -o build/tests/exits_test.new.$$ ")||
           strstr(p," -o build/tests/gd3_state.new.$$ ")||
           strstr(p," -o build/tests/gd4_state.new.$$ ")||
           strstr(p," -o build/tests/gd5_extract.new.$$ ")||
           strstr(p," -o build/tests/gd6_extract.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/exits_sc.o ")&&strstr(p," build/obj-release/sema/exits_host.o ")&&
                    !strstr(p," build/obj-release/sema/exits.o "));
            exits_tests++;
        }
        /* White-box ownership_test includes src/sema/typeck_host.c directly, so it links typeck_sc.o and neither typeck object. */
        if(strstr(p," -o build/tests/ownership_test.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/typeck_sc.o ")&&
                    !strstr(p," build/obj-release/sema/typeck.o ")&&
                    !strstr(p," build/obj-release/sema/typeck_host.o "));
            ownership_tests++;
        }
        /* Drop glue and overwrite tests link the checked typeck host and module, never Stage 0's twin. */
        if(strstr(p," -o build/tests/drop_glue_test.new.$$ ")||
           strstr(p," -o build/tests/drop_overwrite_test.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/typeck_sc.o ")&&strstr(p," build/obj-release/sema/typeck_host.o ")&&
                    !strstr(p," build/obj-release/sema/typeck.o "));
            typeck_tests++;
        }
        /* Stage 0's preprocessor, #if evaluator and macro expander are in neither the compiler nor pp_wf_test. */
        if(strstr(p," -o build/safec23.new.$$ ")||strstr(p," -o build/tests/pp_wf_test.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/pp_sc.o ")&&
                    !strstr(p," build/obj-release/front/pp.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/pp_eval_sc.o ")&&strstr(p," build/obj-release/front/pp_eval_host.o ")&&
                    !strstr(p," build/obj-release/front/pp_eval.o "));
            REQUIRE(strstr(p," build/obj-release/selfhost/pp_expand_sc.o ")&&strstr(p," build/obj-release/front/pp_expand_host.o ")&&
                    !strstr(p," build/obj-release/front/pp_expand.o "));
            preprocessors++;
        }
        /* Stage 0's parser is in neither the compiler nor parse_wf_test. */
        if(strstr(p," -o build/safec23.new.$$ ")||strstr(p," -o build/tests/parse_wf_test.new.$$ ")){
            REQUIRE(strstr(p," build/obj-release/selfhost/parse_sc.o ")&&
                    !strstr(p," build/obj-release/front/parse.o "));
            parsers++;
        }
        /* The compiler modules written in Safe C23, each emitted once by stage 0. */
        unsigned unit=0;
        while(unit<UNITS&&strcmp(p,emitted[unit]))unit++;
        if(unit<UNITS){bootstraps[unit]++;continue;}
        REQUIRE(!strstr(p," emit-c --lib"));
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
    REQUIRE(uf_compiles==1&&uf_links==1);
    REQUIRE(split==1&&stage0==1&&links==6);
    for(unsigned i=0;i<4;i++)REQUIRE(prepared[i]==1&&objects[i]==1);
    for(unsigned i=0;i<UNITS;i++)REQUIRE(bootstraps[i]==1);
    REQUIRE(compiled[0]==1&&compiled[1]==1&&compiled[2]==1&&compiled[3]==1&&compiled[4]==1&&compiled[5]==1&&compiled[6]==1&&compiled[7]==1&&compiled[8]==1&&compiled[9]==1&&linked==1&&span_debug==1&&diag_debug==1&&pp_debug==1&&parse_debug==1&&layout_debug==1&&ctype_debug==1&&ast_query_debug==1&&checks_debug==1&&exits_debug==1&&typeck_debug==1&&lower_debug==1&&flowck_debug==1&&lockck_debug==1&&layout_tests==1&&ctype_tests==1&&ast_query_tests==1&&checks_tests==3&&exits_tests==5&&typeck_tests==2&&ownership_tests==1&&preprocessors==2&&parsers==2);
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
    printf("PASS Fil-C policy: %u dry-run commands, %zu overrides and 2 implicit rules rejected\n",count,sizeof bad/sizeof *bad);
    puts("PASS storage policy: 23 standalone, 1 split, 11 proof routes, Stage 0 twins and 6 production links");
}
