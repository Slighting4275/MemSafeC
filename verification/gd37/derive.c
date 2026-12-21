/* Discovery only. Propose forward provenance sets and a decomposition
 * of the watched slot. No generator routine is linked into the reader. */
#include <stdio.h>
#include "gd36/rules.h"
#include "gd36/witness.h"

static void propose(bool sealed) {
    /* Descriptor, backing, family, embedded output, cache backing. */
    unsigned set[Carriers]={[Raw]=1,[FamilyBase]=4};
    for (unsigned k=0;k<Carriers;k++) {
        for (unsigned i=1;i<Carriers;i++) {
            if (!set[i]) continue;
            for (const Use *u=region[i].sites;u->line;u++) {
                unsigned next=set[i];
                if (!u->to || (i==Raw && sealed && u->line==559) ||
                    (!sealed && u->line==560)) continue;
                if (i==Slice || (i==ChildRaw && u->to==Seed)) next=2;
                if (u->to==SliceArg) next=16;
                if (u->to==Emit) next=8;
                if (u->to==Replaced) next=(next&1 ? 2 : 0)|(next&8 ? 16 : 0);
                if (i==Selection && u->line==523) next&=2;
                set[u->to]|=next;
            }
            if (i==Emit) set[Push]|=8;
            if (i==SelectedArg) set[Selection]|=16;
        }
    }
    for (unsigned i=1;i<Carriers;i++) if (set[i])
        printf("%s %u %u\n",sealed?"sealed":"building",i,set[i]);
}

/* Project the collected index and final length from a word split
 * X Y [t] Z T. Coefficients are ordered X,Y,Z,T,spare,constant. */
static void propose_lengths(void) {
    const unsigned pieces[]={0,1,5,2,3};
    unsigned width[6]={};
    for (unsigned i=0;i<5;i++) {
        if (i==2) {
            printf("slot");
            for (unsigned j=0;j<6;j++) printf(" %u",width[j]);
            putchar('\n');
        }
        width[pieces[i]]++;
    }
    printf("end");
    for (unsigned j=0;j<6;j++) printf(" %u",width[j]);
    putchar('\n');
}

int main(void) {
    puts("GD37/1");
    propose(false);
    puts("collect 4 0 8");
    propose(true);
    /* In coordinates closed, prior-in-segment, later-in-segment,
     * later-segments, spare, constant. */
    propose_lengths();
    puts("borrow 1 1 0");
    /* Slot view after birth, spare append, moving append. */
    puts("events 1 0 1");
    puts("append 445 425 1 1");
    puts("append 600 593 1 1");
    puts("retain 0 1 1 1");
    puts("retain 1 2 1 1");
    puts("resume 1 1 2 1");
    /* Reverse push, adjacent read, first and second passes. */
    puts("consumers 590 534 357 379");
    /* Discover the child's possible local cache phases by forward reach. */
    unsigned pending=1, done=0, failed=0;
    for (;;) {
        unsigned old=pending;
        pending|=2;  /* a push may commit */
        done|=pending;
        failed|=pending;
        if (old==pending) break;
    }
    printf("child %u %u %u\n",pending,done,failed);
    puts("cleanup 581 16 582 4 583 2 584 0");
    unsigned position=VECTOR|BIT(Occurrence)|BIT(TokenValue)|BIT(Execution)|BIT(Activation)|BIT(Cut);
    printf("capture 2 425 %u %u %u\n",position,TEXT|BIT(HideHistory),BIT(InverseHistory));
    puts("last-use 0");
    puts("end");
    return fflush(stdout)!=0;
}
