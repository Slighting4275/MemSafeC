/* Reference relation. No production decoder or checking rules are linked. */
#include "backend/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void emit(unsigned n) {
    if (n > 255 || putchar((int)n) == EOF) exit(4);
}

int main(void) {
    static unsigned char source[1000000];
    size_t n = fread(source,1,sizeof source,stdin);
    unsigned char digest[32];
    if (!n || n == sizeof source || ferror(stdin)) return 4;
    sc_sha256(source,n,digest);
    fwrite(digest,1,sizeof digest,stdout);
    /* Derive E-1-k from C-k and E-1-C. Then give the cyclic
       distance coefficients (constant, vacancy, slot, capacity). */
    emit(1); emit(1);
    for (unsigned behind = 0; behind < 2; ++behind) {
        emit(1); emit(2); emit(0); emit(1+behind); /* biased by one */
    }
    /* Carry truth table for slot+1. */
    for (unsigned k = 0; k < 4; ++k) emit((k&1)+(k>>1));
    /* An arbitrary valuation of the five primitive predicates.
       Event bits: guard, reload, select, hash, size, pointer, comparison.
       Results: vacant, return, continue. */
    for (unsigned i=0;i<32;++i) {
        unsigned seen=1, exit_kind=0;
        if (i&1) {
            exit_kind=2;
            seen |= 2|4|8;
            if (i&2) {
                seen |= 16;
                if (i&4) {
                    if (i&8) exit_kind=1;
                    else {
                        seen |= 32|64;
                        if (i&16) exit_kind=1;
                    }
                }
            }
        }
        emit(seen); emit(exit_kind);
    }
    /* Pointwise token transfer. Index classes before, at, after append.
       A spare position has no readable origin. */
    for (unsigned move=0;move<2;++move)
        for (unsigned side=0;side<3;++side) {
            emit(side==0 ? 1 : side==1 ? 2 : 0);
            emit(side==2 ? 0 : 1+move);
        }
    /* Direct dependencies over T1..T10, then the three outstanding
       external responsibilities of production history. */
    const unsigned edges[]={0,1,1,1,12,8,12,112,130,256};
    for (unsigned i=0;i<10;i++) {
        emit(edges[i]&255); emit(edges[i]>>8);
    }
    emit(1|2|4);
    return ferror(stdout) ? 4 : 0;
}
