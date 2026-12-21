#include "test_process.h"
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "front/pp.c" /* actual private types, built without observer macros */
#include "gd31/resource.h"
#include "rules.h"
#include "source.h"
#include "witness.h"
#define PRESERVED (ORIGIN|(TEXT&~BIT(InverseHistory))|BIT(Index))
#include "algebra.h"

/* Proof grammar uses bounded unsigned coefficients, single spaces and
 * literal newlines. No signed conversions, skipped whitespace or trailing
 * records. None of these bounds apply to executions of the subject. */
static FILE *proof;
static void literal(const char *s) {
    while (*s) REQUIRE(fgetc(proof)==*s++);
}
static unsigned number(unsigned limit) {
    literal(" ");
    int c=fgetc(proof);
    REQUIRE(c>='0' && c<='9');
    unsigned v=(unsigned)(c-'0');
    while ((c=fgetc(proof))>='0' && c<='9') {
        REQUIRE(v && v<=limit);
        v=v*10+(unsigned)(c-'0');
    }
    REQUIRE(v<=limit && c!=EOF && ungetc(c,proof)==c);
    return v;
}
static void masks(const char *name, unsigned *m, unsigned count) {
    for (unsigned i=1; i<count; i++) {
        literal(name);
        REQUIRE(number(count)==i);
        m[i]=number(127);
        literal("\n");
    }
}

static void confinement(const unsigned *effects) {
    /* Post-fixed point check. Edges represent calls or local aliases.
     * A path of length n+1 is covered by one edge and the n-step bound
     * at its destination. This includes recursive 501 and every depth. */
    for (unsigned i=1; i<Carriers; i++) {
        REQUIRE(!(effects[i] & ~(Read|Edit|Grow|Retire|CacheEdit|Mark)));
        for (const Use *u=region[i].sites; u->line; u++) {
            unsigned need=u->effects | effects[u->to];
            REQUIRE(!(need & ~effects[i]));
        }
    }
    REQUIRE(effects[FormalArgs]==(Read|CacheEdit|Mark));
    REQUIRE(effects[FamilyBase]==(Read|CacheEdit|Mark|Retire));
    REQUIRE(effects[Emit]==CacheEdit && effects[SliceArg]==Read);
    REQUIRE(effects[Body]==(Read|Edit|Grow|Retire));
    REQUIRE(effects[Optional]==effects[Body] && effects[Raw]==effects[Body]);
    REQUIRE(effects[SubOut]==(Read|Edit|Grow) && effects[Push]==effects[SubOut]);
    REQUIRE(effects[Fold]==(Read|Edit) && effects[Left]==Edit);
    REQUIRE(effects[ReadArgs]==effects[Push]);
    REQUIRE(effects[SubRaw]==Read && effects[String]==Read && effects[Selection]==Read);
    /* Only the designated owners have a free, including on failed paths. */
    for (unsigned i=1; i<Carriers; i++)
        if (i!=Raw && i!=Body && i!=Optional && i!=FamilyBase) REQUIRE(!(effects[i]&Retire));
}

static void support_closure(const unsigned *m) {
    /* For any occurrence, the most recent authorized constructor is a
     * base or uses a smaller history. An EOF merge preserves one input.
     * The non-EOF arm establishes NEW generated text and hide, conditional
     * on a successful durable scan. An origin is never inferred from text. */
    for (unsigned i=1; i<Values; i++) {
        unsigned need=value[i].introduce;
        for (unsigned j=0; j<5; j++) need |= m[value[i].parent[j]];
        REQUIRE(!(need & ~m[i]));
        REQUIRE(!(m[i] & (Slot|EntryAddress|Scratch)));
    }
    REQUIRE(m[Compacted]==(FileBytes|Key|Decimal|Hide));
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
            REQUIRE(number(Steps)==op);
            unsigned bit=number(127), how=number(3);
            literal("\n");
            REQUIRE(bit && !(bit&(bit-1)) && !(covered&bit));
            switch (how) {
            case Identity: REQUIRE(!(bit&affected[op])); break;
            case Inverse: REQUIRE(bit==Key && (affected[op]&Key)); break;
            case Prefix: REQUIRE(bit==Hide && (affected[op]&Hide)); break;
            default: REQUIRE(false);
            }
            covered |= bit;
        }
        REQUIRE(covered==support);
    }
}

#include "composition.h"
#include "lineage.h"
static void replay(const char *path) {
    proof=fopen(path,"rb");
    REQUIRE(proof);
    literal("GD36/1\n");
    unsigned effects[Carriers]={}, support[Values]={};
    masks("effects",effects,Carriers);
    confinement(effects);
    masks("support",support,Values);
    support_closure(support);
    transports(support[Compacted]);
    for (unsigned i=1; i<Transitions; i++) compose(i,support);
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
    REQUIRE(fgetc(proof)==EOF && !ferror(proof) && !fclose(proof));
}

int main(int argc, char **argv) {
    REQUIRE(argc==3);
    bool demand=!strcmp(argv[1],"--production");
    bool instance=!strcmp(argv[1],"--instance");
    REQUIRE(demand || instance || !strcmp(argv[1],"--conditional"));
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
