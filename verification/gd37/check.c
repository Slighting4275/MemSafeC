#include "test_process.h"
#include <stdlib.h>
#include <string.h>
#include "common/intern.h"
#include "gd31/resource.h"
#include "gd36/linear.h"
#include "gd36/rules.h"
#include "gd36/witness.h"
#include "gd36/rejection.h"
#include "gd36/mentions.h"
#include "calls.h"

static const char *cursor;
static bool starts(const char *s) { return !strncmp(cursor,s,strlen(s)); }
static void word(const char *s) {
    RULE("record",starts(s));
    cursor+=strlen(s);
}
static unsigned number37(unsigned maximum) {
    word(" ");
    RULE("number",*cursor>='0' && *cursor<='9');
    unsigned value=0;
    do {
        unsigned digit=(unsigned)(*cursor++-'0');
        RULE("bound",digit<=maximum && value<=(maximum-digit)/10);
        value=value*10+digit;
        if (*cursor<'0' || *cursor>'9') return value;
        RULE("canonical",value);
    } while (true);
}
static void newline(void) {
    word("\n");
    ++record;
}

#include "ports.h"
/* Recover the actual restrictions just validated by the independent
 * GD36 reader on the stable input. Retain its column numbering. */
static Mapping step37[Transitions];
static void import_steps(void) {
    Blob operand=read_file("build/gd36/operand.cert");
    const char *first=strstr(operand.data,"\nrestrict ");
    REQUIRE(first);
    cursor=first+1;
    for (unsigned op=1;op<Transitions;op++) {
        Mapping *m=&step37[op];
        for (unsigned p=0;p<4;p++) {
            word("restrict");
            REQUIRE(number37(Transitions)==op && number37(3)==p);
            for (unsigned s=0;s<Terms;s++) m->columns[s]|=number37(ALL);
            word("\n");
        }
        unsigned seen=0;
        for (unsigned s=0;s<Terms;s++) {
            REQUIRE(!(seen&m->columns[s]));
            seen|=m->columns[s];
        }
        REQUIRE(seen==ALL);
    }
    cursor=nullptr;
    free(operand.data);
}
#include "frame.h"
#include "transport.h"
#include "collection.h"

/* Certificate contents are untrusted. Distinguish a read failure from
 * bad syntax even when the stream starts with a valid record. */
static Blob load_proof(const char *path) {
    FILE *f=fopen(path,"rb");
    Blob b={};
    bool ok=f!=nullptr;
    if (f) {
        size_t cap=4096;
        b.data=malloc(cap);
        REQUIRE(b.data);
        for (;;) {
            size_t n=fread(b.data+b.size,1,cap-b.size,f);
            b.size+=n;
            if (b.size<cap) break;
            /* Proof syntax limit, independent of subject executions. */
            RULE("proof-size",cap<65536);
            cap*=2;
            b.data=realloc(b.data,cap);
            REQUIRE(b.data);
        }
        ok=feof(f) && !ferror(f);
        if (fclose(f)) ok=false;
    }
    if (!ok) {
        free(b.data);
        fputs("GD37 proof I/O failure\n",stderr);
        exit(2);
    }
    b.data[b.size]=0;
    return b;
}
static void prerequisite37(const char *const args[]) {
    Result r=run_command(args);
    if (r.status) fprintf(stderr,"GD37 prerequisite %s failed: %s\n",args[0],r.err.data);
    REQUIRE(!r.status);
    free_result(r);
}

int main(int argc,char **argv) {
    REQUIRE(argc==3);
    bool inventory_mode=!strcmp(argv[1],"--services");
    bool demand=!strcmp(argv[1],"--production");
    REQUIRE(inventory_mode || demand || !strcmp(argv[1],"--check") ||
            !strcmp(argv[1],"--suspended") || !strcmp(argv[1],"--witness") ||
            !strcmp(argv[1],"--remaining"));
    explain=true;
    prerequisite37((const char *[]){"sha256sum","--quiet","-c","verification/gd37/source.sha256",nullptr});
    prerequisite37((const char *[]){"build/tests/gd36_check","--conditional","build/gd36/operand.cert",nullptr});
    import_steps();
    close_calls();
    call_edges(false);
    interfaces();
    bind_services();
    call_loans();
    Blob proof=load_proof(argv[2]);
    cursor=proof.data;
    word("GD37/1");
    newline();
    confinement37(false);
    confinement37(true);
    Slot37 restored=collection();
    suspended();
    services();
    witness(restored);
    last_use37(restored);
    word("end");
    newline();
    RULE("trailing",cursor==proof.data+proof.size);
    free(proof.data);
    if (inventory_mode) call_edges(true);
    bool all=demand || !strcmp(argv[1],"--check");
    if (all) puts("local\t425 445 433 408 520 534\tordered slot and backing under pinned C port interpretation");
    if (all || !strcmp(argv[1],"--suspended"))
        puts("frame\t414 590 600 416\tstorage projection, failed prefix presence under the frame");
    if (all || !strcmp(argv[1],"--witness")) {
        puts("conditional\tservices\tprior entry and arena prefix under represented writers");
        puts("partial\tRaw536\tslot restriction only, full TokenRep and service valuation unavailable");
    }
    if (all || !strcmp(argv[1],"--remaining")) {
        puts("open\t03a 03b 03c P03 12b\t05c 06a 06b 12c 12d, actual referents and common suspended heap");
        puts("ledger\tgross=0 net=0\toriginal scope unchanged");
    }
    if (fflush(stdout)) return 2;
    return demand ? 86 : 0;
}
