/* Propose a finite inductive invariant. Replay independently checks its
 * initiation, every edge, separation and closure. */
#include <stdio.h>
#include "rules.h"
#include "test_process.h"
#include "witness.h"
static Mapping transport_map(unsigned action) {
    unsigned result=BIT(Cut), capture=0;
    unsigned captureValue=ORIGIN|TEXT;
    unsigned emit=BIT(Sequence)|BIT(Index)|BIT(Interval)|BIT(Initialized)|
                  BIT(Occurrence)|BIT(ConstructorHistory)|BIT(TokenValue);
    unsigned services=BIT(Services)|BIT(InverseHistory);
    switch (action) {
    case Raw536: case Cache536: case Optional508:
    case Ordinary546: case Marker546: case Quoted546:
        /* Successful append into a prepared slot. For 546 the argument
         * is the constructed replacement, before the final spacing edit.
         * Allocation, if needed, is a separate preceding transition. */
        result |= emit;
        capture = captureValue;
        break;
    case SpareAppend: result |= BIT(Sequence)|BIT(Initialized); break;
    case MovedAppend:
        /* An older occurrence, reacquired at the same logical index. */
        result |= BIT(Sequence)|BIT(Initialized)|BIT(Generation)|BIT(Interval);
        break;
    case Resume:
        /* A nested return with the private destination suspended.
         * Snapshot of the rest of the stack may include a new cache. */
        result |= services|BIT(Suspended);
        break;
    case Compact466:
        result |= BIT(Sequence)|BIT(Index)|BIT(Interval);
        capture = captureValue;
        break;
    case ChooseLeft: case ChooseRight:
        /* Source is the left or right value selected by 307, respectively.
         * Result history records BOTH parents even when their bytes agree. */
        result |= BIT(Sequence)|BIT(Occurrence)|BIT(ConstructorHistory)|BIT(TokenValue);
        capture = captureValue;
        break;
    case SuccessfulScan:
        result |= services|BIT(Sequence)|ORIGIN|TEXT;
        break;
    case FailedScan: result |= services; break;
    case Hide572:
        result |= BIT(Sequence)|BIT(Index)|BIT(Interval)|ORIGIN|BIT(Services);
        capture = TEXT;
        break;
    case Schedule579:
        result |= BIT(Sequence)|BIT(Index)|BIT(Interval)|BIT(Initialized);
        capture = captureValue;
        break;
    default: REQUIRE(false);
    }
    capture &= ~result;
    return (Mapping){{ALL & ~(result|capture),capture,result}};
}

int main(void) {
    static const unsigned semantic[] = {FileBytes,Key,Decimal,Hide};
    unsigned effects[Carriers] = {}, support[Values] = {};
    bool changed;
    do {
        changed = false;
        for (unsigned i = 1; i < Carriers; i++) {
            unsigned old = effects[i];
            for (const Use *u = region[i].sites; u->line; u++)
                effects[i] |= u->effects | effects[u->to];
            changed |= old != effects[i];
        }
        for (unsigned i = 1; i < Values; i++) {
            unsigned old = support[i];
            support[i] |= value[i].introduce;
            for (unsigned k = 0; k < 5; k++) support[i] |= support[value[i].parent[k]];
            changed |= old != support[i];
        }
    } while (changed);
    puts("GD36/1");
    for (unsigned i = 1; i < Carriers; i++) printf("effects %u %u\n", i, effects[i]);
    for (unsigned i = 1; i < Values; i++) printf("support %u %u\n", i, support[i]);
    for (unsigned op = 1; op < Steps; op++) {
        for (unsigned i = 0; i < 4; i++) {
            bool writer = op == Intern || op == Scan || op == Child;
            bool arena = writer || op == AllocateHide;
            unsigned method = Identity;
            if (semantic[i] == Key && writer) method = Inverse;
            if (semantic[i] == Hide && arena) method = Prefix;
            printf("transport %u %u %u\n",op,semantic[i],method);
        }
    }
    /* Propose the restriction maps of a common poststate. */
    const unsigned projection[]={STATE|VECTOR|BIT(Occurrence),
        STATE|TEXT|BIT(Occurrence)|BIT(TokenValue),STATE|ORIGIN|BIT(Spelling),
        STATE|BIT(Permission)|BIT(Descriptor)|BIT(Generation)|BIT(InverseHistory)};
    for (unsigned action=1; action<Transitions; action++) {
        Mapping map=transport_map(action);
        for (unsigned part=0; part<4; part++)
            printf("restrict %u %u %u %u %u\n",action,part,
                   map.columns[0]&projection[part],map.columns[1]&projection[part],
                   map.columns[2]&projection[part]);
    }
    puts("family 16 41");
    for (unsigned i=0; i<2; i++) {
        unsigned fold=i ? 561 : 502;
        printf("origin 1 520 536 %u\norigin 2 529 536 %u\n",fold,fold);
        printf("origin 3 480 546 %u\n",fold);
        if (i) puts("origin 4 514 546 561\norigin 5 504 546 561");
        printf("origin 4 540 546 %u\norigin 5 523 546 %u\n",fold,fold);
    }
    puts("origin 6 502 508 561");
    puts("merge 11 2 3 4 2\nmerge 12 2 3 4 4\nmerge 13 2 3 4 5");
    puts("nested 5 4 3");
    /* Candidate linear decomposition, owner split, last index, right
     * offset, merge width, plus a precedence order for the four drops. */
    puts("loan 1 1 0\npartition 1 1 2\ndrops 1 2 3 4\nend");
    return ferror(stdout);
}
