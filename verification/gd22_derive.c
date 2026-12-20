/* Independent construction of the indexed interner induction witness.
 * Neither the transition checker nor its representation predicates are used. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static void emit(unsigned byte) {
    if (byte > UINT8_MAX || putchar((int)byte) == EOF) exit(4);
}

static void word(uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) emit((value >> (8 * i)) & 255);
}

int main(void) {
    /* Largest stable count at each production bucket width. */
    for (unsigned bit = 7; bit <= 31; ++bit) {
        uint64_t capacity = UINT64_C(1) << bit;
        word((uint32_t)((capacity * 7 - 1) / 10));
    }
    /* Sum, then carry, packed into a two-bit integer. */
    for (unsigned i = 0; i < 8; ++i)
        emit((i & 1) + ((i >> 1) & 1) + (i >> 2));

    /* Pointwise inverse map extension. Bits denote equal slot, equal
       identifier, former association. Output bits are the new bucket
       and inverse-position queries, respectively. */
    for (unsigned row = 0; row < 8; ++row) {
        bool here = row & 1, fresh = row & 2, previous = row & 4;
        emit((here ? fresh : previous) + 2 * (fresh ? here : previous));
    }
    /* Arbitrary entry query in a replacement array. 0 = reserved or
       undefined, 1 = retained value, 2 = newly constructed value. */
    for (unsigned append = 0; append < 2; ++append) {
        emit(0);
        emit(1);
        emit(append ? 2 : 0);
        emit(0);
    }
    /* Relative (counter, initialized entries, occupied buckets) through
       reservation, string copy, typed assignment and publication. */
    for (unsigned step = 0; step < 5; ++step)
        emit((step >= 1) + 2 * (step >= 3) + 4 * (step >= 4));
    /* A successful bucket allocation, a returning hit or miss, and
       an optional successful realloc. Entry and bucket generations
       are relative to the input state. */
    for (unsigned branch = 0; branch < 8; ++branch) {
        unsigned rehash = branch & 1, miss = (branch >> 1) & 1;
        unsigned replace = miss && (branch & 4);
        emit(rehash + 2 * replace + 4 * miss);
    }
    /* Post-step migration image for k compared to the current cursor. */
    for (int order = -1; order <= 1; ++order) emit(order <= 0);
    for (unsigned row = 0; row < 16; ++row) {
        bool same = (row & 3) == 3;
        bool read = same && !(row & 4);
        bool found = same && (row & 12);
        emit(read + 2 * found);
    }
    /* At a returning public boundary k is absent or fully represented. */
    for (unsigned state = 0; state < 32; ++state) emit(state == 0 || state == 31);
    /* Each edge points to a premise. These are the claimed dependencies
       of this witness. The verifier derives its own required premises. */
    const uint32_t edges[] = {
        0, 1, 1, 2, 6, 28, 56, 12, 1, 496, 1022, 1025, 1025,
        1025, 14336, 17408, 32769, 65536
    };
    for (size_t i = 0; i < sizeof edges / sizeof *edges; ++i) word(edges[i]);
    emit(7);
    emit(0);
    return fflush(stdout) == 0 ? 0 : 4;
}
