/* Isolated preflight only. Deliberately create invalid copies in a NEW
 * private evidence root, never modify any original attempt. */
#define main attempt_main
#include "attempt.c"
#undef main
#include "../gd42/markers.h"
#include "../gd43/markers.h"
#include "../gd44/markers.h"

/* Exercise omissions even when the receipt hashes and GD41 markers match.
 * These synthetic fragments never enter the reservation directory. */
static void marker_stream(const char *sample,bool (*complete)(const char *)) {
    char copy[1536];
    REQUIRE(2*strlen(sample)+32<sizeof copy && complete(sample));
    for (const char *line=sample;*line;) {
        const char *next=strchr(line,'\n')+1;
        size_t before=(size_t)(line-sample),after=(size_t)(next-sample);
        memcpy(copy,sample,before);
        strcpy(copy+before,next);
        REQUIRE(!complete(copy));
        memcpy(copy,sample,after);
        strcpy(copy+after,line);
        REQUIRE(!complete(copy));
        strcpy(copy+after,"other Make output\n");
        strcat(copy,next);
        REQUIRE(complete(copy));
        line=next;
    }
    strcpy(copy,sample);
    copy[strlen(sample)-1]=0;
    REQUIRE(!complete(copy));
}
static void marker_cases(void) {
    static const char sample[]=
        "GD42 rejected 367 altered derivations and source, malformed, missing, I/O, unsupported, unresolved controls\n"
        "GD42 restricted generated spelling\tidentifier concatenation inside unary loans\t345-347 600 414 529 534 581\n"
        "conditional\tsame epoch and classified service actions\tprior ID and current spelling through 520\n"
        "open\t03a 03b 03c 05c 06a 06b 12b\tarbitrary scheduled payloads, stores and roots\n";
    marker_stream(sample,proof42_complete);
    static const char added[]=
        "GD43 direct\tconstructor flow and hide pointer classes\n"
        "GD43 inductive\tpending word and outstanding reads under compatible steps\n"
        "GD43 origins\tconstructor mask upper bound\t63\n"
        "GD43 rejected 101 alterations and eight diagnostic controls\n"
        "GD43 conditional\t590 579 425 445 408 520\tcurrent carrier and compatible service steps\n"
        "GD43 restricted\tmixed body and suffix\tarbitrary occurrence through raw selection\n";
    marker_stream(added,proof43_complete);
    static const char private_stream[]=
        "GD44 induction\tforward backward difference and forward recheck\n"
        "GD44 rejected 44 alterations and seven diagnostics\n"
        "GD44 MSC-024 projected private\t363 364 388 389 390 391\tquery loans and release\n"
        "GD44 MSC-024 projected fold\t502 561 462\tprivate destination and indexed handoff\n"
        "GD44 conditional\tpaired indices and quoted length\t03a open\n";
    marker_stream(private_stream,proof44_complete);
    char copy[2*sizeof sample];
    strcpy(copy,private_stream);
    *strstr(copy,"44 alterations")='0';
    REQUIRE(!proof44_complete(copy));
    strcpy(copy,added);
    *strstr(copy,"101 alterations")='0';
    REQUIRE(!proof43_complete(copy));
    const char *bad_counts[]={"","0","12x","366","0367","4294967296"};
    for (size_t i=0;i<sizeof bad_counts/sizeof *bad_counts;i++) {
        int n=snprintf(copy,sizeof copy,"GD42 rejected %s%s",bad_counts[i],strstr(sample," altered"));
        REQUIRE(n>0 && (size_t)n<sizeof copy && !proof42_complete(copy));
    }
    strcpy(copy,sample);
    copy[sizeof sample-2]=0;
    REQUIRE(!proof42_complete(copy));
    puts("GD42 receipt checks passed for four omissions, four duplicates, interleaving, malformed counts and truncation");
    puts("PASS GD43 receipt omissions, duplicates, interleaving, count and truncation");
    puts("PASS GD44 receipt omissions, duplicates, interleaving, count and truncation");
}

static void rejected(const char *const command[],const char *reason) {
    Result r=run_command(command);
    REQUIRE(r.status==65 && !r.out.size && !strcmp(r.err.data,reason));
    free_result(r);
}
int main(int argc,char **argv) {
    if (argc==2 && !strcmp(argv[1],"--markers")) {
        marker_cases();
        return fflush(stdout) || ferror(stdout);
    }
    REQUIRE(argc==4);
    marker_cases();
    const char *root=argv[1],*rev=argv[2],*dist=argv[3];
    const char *tool="build/tests/gd41_attempt";
    const char *command[]={tool,"run",root,"C",rev,dist,"2",nullptr};
    const char *verify[]={tool,"verify",root,"C",rev,dist,"2","1",nullptr};
    REQUIRE(!getenv("GNUMAKEFLAGS") && !setenv("GNUMAKEFLAGS","-n",1));
    rejected(command,"GD41 evidence rejected environment\n");
    REQUIRE(!unsetenv("GNUMAKEFLAGS"));
    Result r=run_command(command);
    REQUIRE(!r.status);
    free_result(r);
    r=run_command(verify);
    REQUIRE(!r.status);
    char *tab=strchr(r.out.data,'\t');
    REQUIRE(tab);
    *tab=0;
    const char *real=r.out.data;
    const char *wrong="0000000000000000000000000000000000000000000000000000000000000000";
    verify[5]=wrong;
    rejected(verify,"GD41 evidence rejected distribution\n");
    verify[5]=dist;
    verify[7]="2";
    rejected(verify,"GD41 evidence rejected reservation\n");
    Path copy=path(root,"C-verify-invariants-XXXXXX");
    REQUIRE(mkdtemp(copy.s) && !symlink(copy.s,path(root,"C-verify-invariants-2").s));
    write_new(copy.s,"row","0 timeout 300 make verify-invariants\n");
    write_new(copy.s,"launch","0 timeout 300 make verify-invariants\n");
    rejected(verify,"GD41 evidence rejected launch\n");
    REQUIRE(!rename(path(copy.s,"launch").s,path(copy.s,"rejected.launch").s));
    Path fake=path(root,"C-verify-proofs-XXXXXX");
    REQUIRE(mkdtemp(fake.s) && !symlink(fake.s,path(root,"C-verify-proofs-1").s));
    write_new(fake.s,"launch","0 timeout 300 make verify-proofs\n");
    const char *first_gate[]={tool,"verify",root,"C",rev,dist,"1","1",nullptr};
    rejected(first_gate,"GD41 evidence rejected launch\n");
    rejected((const char *[]){"build/tests/gd41_audit",root,"C",rev,dist,
             "1","2","1","1","1","1","1","1","1",nullptr},"GD41 audit rejected receipt\n");
    const char *files[]={"launch","start","result","guard","guard.pressure","guard.stdout","guard.stderr"};
    for (unsigned i=0;i<7;i++) {
        Blob b=read_file(path(real,files[i]).s);
        if (!i) {
            REQUIRE(strlen(real)==strlen(copy.s));
            char *pos=strstr(b.data,"verify-invariants 1 retry=0 ");
            REQUIRE(pos);
            memcpy(pos,"verify-invariants 2 retry=1 ",strlen("verify-invariants 2 retry=1 "));
            for (pos=b.data;(pos=strstr(pos,real));pos+=strlen(real))
                memcpy(pos,copy.s,strlen(real));
        }
        write_new(copy.s,files[i],b.data);
        free(b.data);
    }
    integrity(copy.s,true);
    rejected(verify,"GD41 evidence rejected guard\n");
    REQUIRE(!truncate(path(copy.s,"guard.stdout").s,0));
    rejected(verify,"GD41 evidence rejected hashes\n");
    verify[7]="1";
    Result check=run_command(verify);
    REQUIRE(!check.status);
    free_result(check);
    free_result(r);
    r=run_command((const char *[]){tool,"support",root,"C",rev,dist,"failed","false",nullptr});
    REQUIRE(r.status==1);
    free_result(r);
    r=run_command(command);
    REQUIRE(!r.status);
    free_result(r);
    verify[7]="3";
    r=run_command(verify);
    REQUIRE(!r.status);
    free_result(r);
    puts("GD41 receipts accepted original and retry, rejected dry run, wrong digest, missing, fabricated, copied and truncated evidence");
}
