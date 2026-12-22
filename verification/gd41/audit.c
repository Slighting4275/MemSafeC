/* Reconstruct the nine decisions from immutable attempts. Raw result
 * streams are fed separately through the existing omission predicates. */
#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include "../gd42/markers.h"
#include "../gd43/markers.h"
#include "../gd44/markers.h"
#include <stdlib.h>
#include <string.h>
static char out41[512],err41[512];
static unsigned gate41;
static Result evidence41(const char *const args[],unsigned seconds) {
    REQUIRE(seconds==300 && !strcmp(args[0],"make"));
    Result r={.out=read_file(out41),.err=read_file(err41)};
    REQUIRE(r.out.size && r.out.size==strlen(r.out.data) && r.err.size==strlen(r.err.data));
    const char *markers[]={"PASS commit-bound allocation manifest and expected subject outcomes",
        "PASS invariant inventory: 28 invariants, 28 with regression links, 10 marked partial",
        "PASS Fil-C POSIX mutex shim: competing trylock, synchronized payload handoff and TLS isolation",
        "PASS Core 4 ownership and cleanup: 8 matching event traces in build/core4.",
        "PASS control-flow differential fuzz seed 0, cases 0..47 (28 completed, 8 trapped, 12 rejected)",
        "PASS [driver] option rules and Backend A compiler command","PASS [suite safety]",
        "PASS aarch64-linux-gnu NEON (QEMU execution, 1 vector blocks in allocated LIR, exit 82)",
        "PASS native ABI aarch64-macos scalar:"};
    REQUIRE(strstr(r.out.data,markers[gate41]));
    if (gate41==8) {
        unsigned passes=0;
        for (char *p=r.out.data;(p=strstr(p,"\nPASS "));p+=6) passes++;
        REQUIRE(passes==21 && strstr(r.out.data,"PASS reference parity: 8 programs x 4 inputs x 2 backend configurations") &&
            strstr(r.out.data,"PASS Core 4 ownership and cleanup: 4 matching event traces") &&
            strstr(r.out.data,"PASS packed layout on QEMU AArch64 and Wine Win64"));
    }
    if (!strcmp(args[3],"verify-proofs")) {
        REQUIRE(strstr(r.out.data,"GD41 rejected ") &&
                strstr(r.out.data,"restricted-production\t414 536 546 581-584 462\t") &&
                proof42_complete(r.out.data) && proof43_complete(r.out.data) && proof44_complete(r.out.data));
    }
    return r;
}
#define main historical_report
#define run_command_timeout evidence41
#include "report.c"
#undef run_command_timeout
#undef main

int main(int argc,char **argv) {
    REQUIRE(argc==14);
    const char *names[]={"verify-proofs","verify-invariants","verify-semantics",
        "verify-backends","verify-optimizations","verify-coverage","safety-test",
        "verify-vector-targets","verify-cross-targets"};
    char dir[220];
    int n=snprintf(dir,sizeof dir,"%s/%s-audit-XXXXXX",argv[1],argv[2]);
    REQUIRE(n>0 && (size_t)n<sizeof dir && mkdtemp(dir));
    char verified[9][512];
    for (size_t i=0;i<COUNT(names);i++) {
        char index[]={(char)('1'+i),0};
        Result v=run_command((const char *[]){"build/tests/gd41_attempt","verify",argv[1],
            argv[2],argv[3],argv[4],index,argv[5+i],nullptr});
        if (v.status || v.err.size) { fputs("GD41 audit rejected receipt\n",stderr); return 65; }
        REQUIRE(v.out.size<sizeof verified[i] && v.out.size==strlen(v.out.data));
        strcpy(verified[i],v.out.data);
        char *tab=strchr(v.out.data,'\t');
        REQUIRE(tab && strstr(tab,"\t0 timeout --kill-after=2 300 make ")==tab);
        *tab=0;
        char *last=strrchr(tab+1,' ');
        REQUIRE(last && strlen(last+1)==strlen(names[i])+1 && !memcmp(last+1,names[i],strlen(names[i])));
        REQUIRE(snprintf(out41,sizeof out41,"%s/guard.stdout",v.out.data)<(int)sizeof out41);
        REQUIRE(snprintf(err41,sizeof err41,"%s/guard.stderr",v.out.data)<(int)sizeof err41);
        Gate g={.target=names[i]};
        gate41=(unsigned)i;
        run_gate(&g,dir,"offline-separated-streams");
        REQUIRE(!g.exit_status && !g.omitted);
        free_result(v);
    }
    FILE *rows=open_artifact(dir,"accepted.tsv");
    for (size_t i=0;i<COUNT(names);i++) REQUIRE(fputs(verified[i],rows)>=0);
    REQUIRE(!fflush(rows) && !fsync(fileno(rows)) && !fclose(rows));
    printf("accepted %s/accepted.tsv\n",dir);
}
