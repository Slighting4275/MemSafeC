#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "front/pp.c" /* actual private types, built without observer macros */
#include "gd31/resource.h"
#include "rules.h"
#include "source.h"
#include "inputs.h"
#include "witness.h"
#include "rejection.h"
#define PRESERVED (ORIGIN|(TEXT&~BIT(InverseHistory))|BIT(Index))
#include "algebra.h"

/* Proof grammar uses bounded unsigned coefficients, single spaces and
 * literal newlines. No signed conversions, skipped whitespace or trailing
 * records. None of these bounds apply to executions of the subject. */
static FILE *proof;
static void io_check(bool ok) {
    if (!ok) {
        fputs("GD36 proof I/O failure\n",stderr);
        exit(2);
    }
}
static int next_byte(void) {
    int c=fgetc(proof);
    if (c==EOF) io_check(!ferror(proof));
    return c;
}
static void literal(const char *s) {
    while (*s) {
        bool newline=*s=='\n';
        if (next_byte()!=*s++) reject(record,"literal",__FILE__,__LINE__,"fgetc(proof)==*s++");
        if (newline) record++;
    }
}
static unsigned number(unsigned limit) {
    literal(" ");
    int c=next_byte();
    RULE("decimal",c>='0' && c<='9');
    unsigned v=(unsigned)(c-'0');
    while ((c=next_byte())>='0' && c<='9') {
        RULE("decimal",v && v<=limit);
        v=v*10+(unsigned)(c-'0');
    }
    RULE("range",v<=limit && c!=EOF);
    io_check(ungetc(c,proof)==c);
    return v;
}
static void masks(const char *name, unsigned *m, unsigned count) {
    for (unsigned i=1; i<count; i++) {
        literal(name);
        RULE("mask-index",number(count)==i);
        m[i]=number(127);
        literal("\n");
    }
}

static void confinement(const unsigned *effects) {
    /* Post-fixed point check. Edges represent calls or local aliases.
     * A path of length n+1 is covered by one edge and the n-step bound
     * at its destination. This includes recursive 501 and every depth. */
    unsigned base=record-Carriers;
    for (unsigned i=1; i<Carriers; i++) {
        AT_RULE(base+i,"effect-kind",!(effects[i] & ~(Read|Edit|Grow|Retire|CacheEdit|Mark)));
        for (const Use *u=region[i].sites; u->line; u++) {
            unsigned need=u->effects | effects[u->to];
            AT_RULE(base+i,"effect-closure",!(need & ~effects[i]));
        }
    }
    static const unsigned exact[Carriers]={
        [FormalArgs]=Read|CacheEdit|Mark, [FamilyBase]=Read|CacheEdit|Mark|Retire,
        [Emit]=CacheEdit, [SliceArg]=Read, [Body]=Read|Edit|Grow|Retire,
        [Optional]=Read|Edit|Grow|Retire, [Raw]=Read|Edit|Grow|Retire,
        [SubOut]=Read|Edit|Grow, [Push]=Read|Edit|Grow, [Fold]=Read|Edit,
        [Left]=Edit, [ReadArgs]=Read|Edit|Grow
    };
    for (unsigned i=1; i<Carriers; i++)
        if (exact[i]) AT_RULE(base+i,"carrier-effect",effects[i]==exact[i]);
    unsigned frame=effects[SubRaw]!=Read ? SubRaw : effects[String]!=Read ? String : Selection;
    AT_RULE(base+frame,"read-frame",effects[SubRaw]==Read && effects[String]==Read && effects[Selection]==Read);
    /* Only the designated owners have a free, including on failed paths. */
    for (unsigned i=1; i<Carriers; i++)
        if (i!=Raw && i!=Body && i!=Optional && i!=FamilyBase)
            AT_RULE(base+i,"retirement-right",!(effects[i]&Retire));
}

static void support_closure(const unsigned *m) {
    /* For any occurrence, the most recent authorized constructor is a
     * base or uses a smaller history. An EOF merge preserves one input.
     * The non-EOF arm establishes NEW generated text and hide, conditional
     * on a successful durable scan. An origin is never inferred from text. */
    for (unsigned i=1; i<Values; i++) {
        unsigned need=value[i].introduce;
        for (unsigned j=0; j<5; j++) need |= m[value[i].parent[j]];
        AT_RULE(record-Values+i,"support-closure",!(need & ~m[i]));
        AT_RULE(record-Values+i,"durable-support",!(m[i] & (Slot|EntryAddress|Scratch)));
    }
    AT_RULE(record-Values+Compacted,"compact-support",m[Compacted]==(FileBytes|Key|Decimal|Hide));
}

static void transports(unsigned support) {
    /* The old occurrence is arbitrary. Test every supported dependency
     * against the actual affected logical stores. A hit may rehash.
     * The child case uses only a strictly smaller returning derivation
     * with the service postcondition, never a control-only child. */
    static const unsigned affected[Steps] = {
        [Append]=Slot, [Replace]=Slot, [Intern]=Key|EntryAddress|Hide,
        [AllocateHide]=Hide, [Scan]=Scratch|Key|EntryAddress|Hide,
        [Dispose]=Slot, [Child]=Slot|Scratch|EntryAddress|Key|Hide
    };
    for (unsigned op=1; op<Steps; op++) {
        unsigned covered=0;
        for (unsigned i=0; i<4; i++) {
            literal("transport");
            RULE("transport-order",number(Steps)==op);
            unsigned bit=number(127), how=number(3);
            literal("\n");
            AT_RULE(record-1,"transport-bit",bit && !(bit&(bit-1)) && !(covered&bit));
            switch (how) {
            case Identity: AT_RULE(record-1,"identity",!(bit&affected[op])); break;
            case Inverse: AT_RULE(record-1,"inverse",bit==Key && (affected[op]&Key)); break;
            case Prefix: AT_RULE(record-1,"prefix",bit==Hide && (affected[op]&Hide)); break;
            default: AT_RULE(record-1,"transport-method",false);
            }
            covered |= bit;
        }
        AT_RULE(record-1,"transport-coverage",covered==support);
    }
}

#include "transition.h"
#include "composition.h"
#include "lineage.h"
static void replay(const char *path) {
    proof=fopen(path,"rb");
    io_check(proof!=nullptr);
    literal("GD36/1\n");
    unsigned effects[Carriers]={}, support[Values]={};
    masks("effects",effects,Carriers);
    confinement(effects);
    masks("support",support,Values);
    support_closure(support);
    transports(support[Compacted]);
    for (unsigned i=1; i<Transitions; i++) compose(i,support,effects);
    literal("family");
    unsigned first=number(48), limit=number(48);
    literal("\n");
    family_frame(first,limit);
    origins();
    merge_history();
    nested(support[Copy508]);
    literal("loan");
    unsigned loan=number(2), keep=number(2), outside=number(2);
    conserve(effects,loan,keep,outside);
    literal("\npartition");
    unsigned back=number(9), ahead=number(9), width=number(9);
    owned_partition(back,ahead,width);
    literal("\ndrops");
    cleanup(support[Rescanned]);
    literal("\nend\n");
    bool end=next_byte()==EOF;
    io_check(!fclose(proof));
    if (!end) reject(record,"trailing-data",__FILE__,__LINE__,
                     "fgetc(proof)==EOF && !ferror(proof) && !fclose(proof)");
}

int main(int argc, char **argv) {
    if (argc==2 && !strcmp(argv[1],"--inputs")) {
        replay_inputs(true,true);
        return fflush(stdout) ? 2 : 0;
    }
    REQUIRE(argc==3);
    bool demand=!strcmp(argv[1],"--production");
    bool instance=!strcmp(argv[1],"--instance");
    explain=!strcmp(argv[1],"--explain");
    REQUIRE(demand || instance || explain || !strcmp(argv[1],"--conditional"));
    replay_inputs(instance,false);
    bind_source();
    typed_layout();
    replay(argv[2]);
    if (instance) {
        prerequisite((const char *[]){"build/tests/gd35_replay","--live","pair","build/gd35/pair.live",nullptr});
        puts("finite\tpaired headers\ttwo successful and one failed guarded paste");
    }
    puts("conditional\t16 operation schemas\tcompatible restrictions on one transition, grouped retirement order");
    puts("local\t499 556\tprivate carrier closure, raw read frame, typed partition");
    puts("conditional\t508 536 546 -> 502 561 -> 462\tsemantic support under service transport");
    puts("open\t12b\t05b 09b 06a 12c, recursive heap and suspended frame 05c");
    if (fflush(stdout)) return 2;
    return demand ? 86 : 0;
}
