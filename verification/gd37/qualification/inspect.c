#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>
/* Apply report.c's omission predicates to completed, merged transcripts.
   Preserve actual exit statuses from the existing line-oriented runner. */
static const char *log_path;
static int status;
static Result saved_transcript(const char *const args[],unsigned seconds){
    REQUIRE(seconds==300 && !strcmp(args[0],"make"));
    Result r={.status=status,.out=read_file(log_path),.err={calloc(1,1),0}};
    REQUIRE(r.err.data && r.out.size && r.out.size==strlen(r.out.data));
    return r;
}
#define main unused_report_entry
#define run_command_timeout saved_transcript
#include "report.c"
#undef run_command_timeout
#undef main
int main(int argc,char **argv){
    REQUIRE(argc==3);
    const char *names[]={"verify-proofs","verify-invariants","verify-semantics",
        "verify-backends","verify-optimizations","verify-coverage","safety-test",
        "verify-vector-targets","verify-cross-targets"};
    FILE *s=fopen(argv[1],"r"); REQUIRE(s);
    char row[4096],path[512],target[128];
    for(size_t i=0;i<COUNT(names);i++){
        REQUIRE(fgets(row,sizeof row,s));
        REQUIRE(sscanf(row,"%511s%d",path,&status)==2);
        char *end=strchr(row,'\n'); REQUIRE(end); *end=0;
        char *last=strrchr(row,' '); REQUIRE(last && strlen(last+1)<sizeof target);
        strcpy(target,last+1); REQUIRE(!strcmp(target,names[i]));
        if(i==8) REQUIRE(strstr(row,"\t0 timeout 300 make "));
        log_path=path;
        Gate g={.target=target};
        run_gate(&g,argv[2],"offline-transcript");
        REQUIRE(g.exit_status==0 && !g.omitted);
    }
    REQUIRE(fgetc(s)==EOF && !ferror(s) && !fclose(s));
    return 0;
}
