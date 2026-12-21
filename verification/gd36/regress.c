#include "test_process.h"
#include <stdlib.h>
#include <string.h>

static const char certificate[]="build/gd36/operand.cert";
static const char trial[]="build/gd36/trial.cert";
static const char checker[]="build/tests/gd36_check";
static const char accepted[]=
    "conditional\t16 operation schemas\tcompatible restrictions on one transition, grouped retirement order\n"
    "local\t499 556\tprivate carrier closure, raw read frame, typed partition\n"
    "conditional\t508 536 546 -> 502 561 -> 462\tsemantic support under service transport\n"
    "open\t12b\t05b 09b 06a 12c, recursive heap and suspended frame 05c\n";

static bool diagnostic(Blob err, const char *file, const char *why) {
    char prefix[128];
    int n=snprintf(prefix,sizeof prefix,"FAIL [test harness] verification/gd36/%s:",file);
    REQUIRE(n>0 && (size_t)n<sizeof prefix);
    if (strlen(err.data)!=err.size || strncmp(err.data,prefix,(size_t)n)) return false;
    const char *p=err.data+n;
    size_t digits=strspn(p,"0123456789");
    if (!digits || *p=='0') return false;
    p+=digits;
    return !strncmp(p,": ",2) && !strncmp(p+2,why,strlen(why)) && !strcmp(p+2+strlen(why),"\n");
}

static void challenge(Blob original, const char *from, const char *to, const char *file, const char *why) {
    const char *at=strstr(original.data,from);
    REQUIRE(at && !strstr(at+1,from));
    size_t before=(size_t)(at-original.data);
    FILE *f=fopen(trial,"wb");
    REQUIRE(f && fwrite(original.data,1,before,f)==before);
    REQUIRE(fputs(to,f)>=0 && fputs(at+strlen(from),f)>=0 && !fclose(f));
    Result r=run_command((const char *[]){checker,"--conditional",trial,nullptr});
    if (r.status!=1 || r.out.size || !diagnostic(r.err,file,why))
        fprintf(stderr,"unexpected decision for %s: %d %s\n",from,r.status,r.err.data);
    REQUIRE(r.status==1 && !r.out.size && diagnostic(r.err,file,why));
    REQUIRE(!diagnostic(r.err,file,"wrong assertion"));
    free_result(r);
}

int main(void) {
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
    challenge(original,"effects 3 7","effects 3 3","check.c","!(need & ~effects[i])");
    challenge(original,"effects 1 15","effects 1 31","check.c","!(effects[i] & ~(Read|Edit|Grow|Retire|CacheEdit|Mark))");
    challenge(original,"effects 11 1\n","effects 11 3\n","check.c",
              "effects[SubRaw]==Read && effects[String]==Read && effects[Selection]==Read");
    challenge(original,"support 10 15","support 10 7","check.c","!(need & ~m[i])");
    challenge(original,"support 4 10","support 4 74","check.c","!(m[i] & (Slot|EntryAddress|Scratch))");
    challenge(original,"transport 3 2 2","transport 3 2 1","check.c","!(bit&affected[op])");
    challenge(original,"transport 5 8 3","transport 5 8 1","check.c","!(bit&affected[op])");
    /* Conflicting occurrence restrictions and a stale event. */
    const char conflict[]="(part&seen)==(part&joined.columns[s])";
    challenge(original,"restrict 1 1 2097165 1015808 20482",
                       "restrict 1 1 2101261 1015808 16386","composition.h",conflict);
    challenge(original,"restrict 8 0 2103661 0 1682",
                       "restrict 8 0 2103789 0 1554","composition.h",conflict);
    challenge(original,"family 16 41","family 15 41","algebra.h","first==offsetof(ScMacroArg,expansion)");
    challenge(original,"origin 1 520 536 502","origin 1 529 536 502","lineage.h","source==520 && producer==536");
    challenge(original,"origin 6 502","origin 6 529","lineage.h","source==502 && producer==508");
    challenge(original,"merge 11 2 3 4 2","merge 11 2 3 4 4","lineage.h","same_payload(result.payload,expected)");
    challenge(original,"merge 13 2 3 4 5","merge 13 4 3 2 5","lineage.h",
              "result.parent[0]==left.occurrence && result.parent[1]==OperatorTerm && result.parent[2]==right.occurrence");
    challenge(original,"merge 13 2","merge 14 2","lineage.h","number(Transitions)==path");
    challenge(original,"nested 5 4 3","nested 2 4 3","lineage.h","parent==survivor.occurrence");
    challenge(original,"nested 5 4 3","nested 5 3 3","lineage.h","spellingEvent==out.payload.event");
    challenge(original,"nested 5 4 3","nested 5 4 2","lineage.h","afterMove==current && out.parent[0]==survivor.occurrence");
    challenge(original,"loan 1 1 0","loan 1 1 1","algebra.h","claimed==outside && !outside");
    challenge(original,"loan 1 1 0","loan 2 1 0","algebra.h","loan && keep && join31((Cell31){full.value,loan},(Cell31){full.value,keep},&joined)");
    challenge(original,"partition 1 1 2","partition 0 1 2","algebra.h","equal(left,x)");
    challenge(original,"partition 1 1 2","partition 1 2 2","algebra.h","equal(right,succ(i))");
    challenge(original,"drops 1 2 3 4","drops 2 1 3 4","composition.h","(live&object) && object==BIT(j)");
    challenge(original,"\nend\n","\nend\nx","check.c","fgetc(proof)==EOF && !ferror(proof) && !fclose(proof)");
    REQUIRE(!remove(trial));
    free(original.data);
    puts("GD36: 24 negative inferences/grammar cases rejected, historical 75 and production-open 86 confirmed");
}
