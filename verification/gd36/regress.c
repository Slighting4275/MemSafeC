#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>

static const char certificate[]="build/gd36/operand.cert";
static const char checker[]="build/tests/gd36_check";
static const char accepted[]=
    "conditional\t16 operation schemas\tcompatible restrictions on one transition, grouped retirement order\n"
    "local\t499 556\tprivate carrier closure, raw read frame, typed partition\n"
    "conditional\t508 536 546 -> 502 561 -> 462\tsemantic support under service transport\n"
    "open\t12b\t05b 09b 06a 12c, recursive heap and suspended frame 05c\n";

#include "transcripts.h"
#include "stage.h"

static bool decision(Result r, const char *rule, unsigned record) {
    char line[128];
    int n=snprintf(line,sizeof line,"reject\t%u\t%s\n",record,rule);
    REQUIRE(n>0 && (size_t)n<sizeof line);
    return r.status==1 && !r.out.size && r.err.size==(size_t)n && !memcmp(r.err.data,line,r.err.size);
}

static void challenge(Blob original, const char *from, const char *to, const char *rule, unsigned record) {
    const char *at=strstr(original.data,from);
    REQUIRE(at && !strstr(at+1,from));
    size_t before=(size_t)(at-original.data);
    char trial[]="build/gd36/trial-XXXXXX";
    int fd=mkstemp(trial);
    REQUIRE(fd>=0);
    FILE *f=fdopen(fd,"wb");
    REQUIRE(f && fwrite(original.data,1,before,f)==before);
    REQUIRE(fputs(to,f)>=0 && fputs(at+strlen(from),f)>=0 && !fclose(f));
    Result r=run_command((const char *[]){checker,"--explain",trial,nullptr});
    if (!decision(r,rule,record))
        fprintf(stderr,"expected %s at %u, received %d %s\n",rule,record,r.status,r.err.data);
    REQUIRE(decision(r,rule,record));
    REQUIRE(!decision(r,"wrong-rule",record) && !decision(r,rule,record+1));
    free_result(r);
    check_transcript(rule,trial);
    REQUIRE(!remove(trial));
}

int main(int argc,char **argv) {
    if (argc==3 && !strcmp(argv[1],"--stage")) {
        stage(argv[2]);
        return ferror(stdout);
    }
    REQUIRE(argc==1);
    /* An unreadable stream is not a malformed first record. */
    Result io=run_command((const char *[]){checker,"--explain","build/gd36",nullptr});
    REQUIRE(io.status==2 && !io.out.size && !strcmp(io.err.data,"GD36 proof I/O failure\n"));
    free_result(io);
    Blob original=read_file(certificate);
    Result ok=run_command((const char *[]){checker,"--conditional",certificate,nullptr});
    Result open=run_command((const char *[]){checker,"--production",certificate,nullptr});
    REQUIRE(!ok.status && !ok.err.size && open.status==86 && !open.err.size);
    REQUIRE(ok.out.size==sizeof accepted-1 && !memcmp(ok.out.data,accepted,ok.out.size));
    REQUIRE(open.out.size==sizeof accepted-1 && !memcmp(open.out.data,accepted,open.out.size));
    free_result(ok);
    free_result(open);
    Result instance=run_command((const char *[]){checker,"--instance",certificate,nullptr});
    static const char finite[]="finite\tpaired headers\ttwo successful and one failed guarded paste\n";
    REQUIRE(!instance.status && !instance.err.size && instance.out.size==sizeof finite+sizeof accepted-2);
    REQUIRE(!memcmp(instance.out.data,finite,sizeof finite-1));
    REQUIRE(!memcmp(instance.out.data+sizeof finite-1,accepted,sizeof accepted-1));
    free_result(instance);
    Result old=run_command((const char *[]){"build/tests/gd35_replay","--demand",nullptr});
    static const char weak[]="OPEN pp.c:462 from 536/546 [12b,05c,06a]: readable slots do not entail exclusive left or current spelling event\n";
    REQUIRE(old.status==75 && !old.out.size && old.err.size==sizeof weak-1 && !memcmp(old.err.data,weak,old.err.size));
    free_result(old);
    challenge(original,"effects 3 7","effects 3 3","effect-closure",4);
    challenge(original,"effects 1 15","effects 1 31","effect-kind",2);
    challenge(original,"effects 11 1\n","effects 11 3\n","read-frame",12);
    challenge(original,"support 10 15","support 10 7","support-closure",36);
    challenge(original,"support 4 10","support 4 74","durable-support",30);
    challenge(original,"transport 3 2 2","transport 3 2 1","identity",51);
    challenge(original,"transport 5 8 3","transport 5 8 1","identity",61);
    challenge(original,"restrict 1 1 2097165 1015808 20482",
                       "restrict 1 1 2101261 1015808 16386","overlap",71);
    challenge(original,"restrict 8 0 2103661 0 1682",
                       "restrict 8 0 2103789 0 1554","overlap",101);
    challenge(original,"family 16 41","family 15 41","family-offset",134);
    challenge(original,"origin 1 520 536 502","origin 1 529 536 502","raw-origin",135);
    challenge(original,"origin 6 502","origin 6 529","optional-origin",147);
    challenge(original,"merge 11 2 3 4 2","merge 11 2 3 4 4","merge-payload",148);
    challenge(original,"merge 13 2 3 4 5","merge 13 4 3 2 5","merge-order",150);
    challenge(original,"merge 13 2","merge 14 2","merge-kind",150);
    challenge(original,"nested 5 4 3","nested 2 4 3","survivor",151);
    challenge(original,"nested 5 4 3","nested 5 3 3","spelling-event",151);
    challenge(original,"nested 5 4 3","nested 5 4 2","reacquire",151);
    challenge(original,"loan 1 1 0","loan 1 1 1","outside-loan",152);
    challenge(original,"loan 1 1 0","loan 2 1 0","share-join",152);
    challenge(original,"partition 1 1 2","partition 0 1 2","left-slot",153);
    challenge(original,"partition 1 1 2","partition 1 2 2","right-slot",153);
    challenge(original,"drops 1 2 3 4","drops 2 1 3 4","retirement-order",154);
    challenge(original,"\nend\n","\nend\nx","trailing-data",156);
    /* Change every projection together. Agreement cannot justify a stale frame. */
    challenge(original,
        "restrict 9 0 8181 0 2097162\nrestrict 9 1 512005 0 2621450\n"
        "restrict 9 2 1110021 0 2097162\nrestrict 9 3 2213 0 2621450",
        "restrict 9 0 8189 0 2097154\nrestrict 9 1 512013 0 2621442\n"
        "restrict 9 2 1110029 0 2097154\nrestrict 9 3 2221 0 2621442",
        "returned-frame",105);
    challenge(original,"restrict 1 1 2097165","restricX 1 1 2101261","literal",71);
    challenge(original,"restrict 10 0 2100461 4096 786","restrict 10 0 2099437 4096 1810",
              "projection-source",109);
    challenge(original,"origin 2 529 536 502","origin 2 520 536 502","cache-origin",136);
    challenge(original,"family 16 41","family 16 40","family-limit",134);
    free(original.data);
    puts("GD36: 24 negative inferences/grammar cases rejected, historical 75 and production-open 86 confirmed");
}
