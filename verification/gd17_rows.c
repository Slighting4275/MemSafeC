#include "driver/frontend.h"
#include "check/borrowck.c"
#include <stdio.h>

static bool trial(uint32_t k) {
    ScArena arena;
    sc_arena_init(&arena, 64);
    ScBorrowState s = {0}, snap = {0};
    sc_bstate_alloc(&arena, &s, 4, k);
    sc_bstate_alloc(&arena, &snap, 4, k);
    for (unsigned i = 0; i < 4; ++i) {
        if (s.invalid[i] || s.invalid_is_arena[i] || s.invalid_msg[i] ||
            s.invalid_span[i].offset || s.loans[i].num_bits != k ||
            s.loans[i].num_words != (k + 63) / 64) return false;
        for (unsigned j = 0; j < s.loans[i].num_words; ++j)
            if (s.loans[i].words[j]) return false;
    }
    if (k) sc_bitset_set(&s.loans[0], k - 1);
    if (k > 1) sc_bitset_set(&s.loans[1], 0);
    if (sc_bitset_union_with(s.loans,s.loans)) return false;
    s.invalid[0] = s.invalid_is_arena[0] = true;
    s.invalid_span[0].offset = 12;
    s.invalid_msg[0] = "source";
    s.invalid[2] = true;
    s.invalid_span[2].offset = 23;
    s.invalid_msg[2] = "first";
    sc_bstate_copy(&snap,&s,4);
    ScDropTransfer self = {0,0,nullptr}, a = {0,1,&self}, b = {1,2,&a}, dup = {1,2,&b};
    for (unsigned pass = 0; pass < 2; ++pass) {
        sc_apply_drop_transfers(&s,&dup);
        if (!s.invalid[1] || !s.invalid_is_arena[1] || s.invalid_msg[1]!=s.invalid_msg[0] ||
            s.invalid_span[1].offset!=12 || !s.invalid[2] || s.invalid_is_arena[2] ||
            s.invalid_span[2].offset!=23 || s.invalid_msg[2]!=snap.invalid_msg[2] ||
            s.invalid[3] || snap.invalid[1]) return false;
        for (unsigned j=0; j<s.loans[0].num_words; ++j) {
            uint64_t last = j==(k-1)/64 ? UINT64_C(1)<<((k-1)%64) : 0;
            uint64_t first = j==0 && k>1;
            if (s.loans[0].words[j]!=last || s.loans[1].words[j]!=(first|last) ||
                s.loans[2].words[j]!=(first|last) || s.loans[3].words[j] ||
                snap.loans[1].words[j]!=first || snap.loans[2].words[j]) return false;
        }
    }
    sc_loan_assign(&s,2,3,false);
    if (s.invalid[2] || sc_bitset_union_with(&s.loans[2],s.loans)!=(k!=0)) return false;
    sc_arena_destroy(&arena);
    return true;
}
int main(void) {
    const unsigned widths[] = {0,1,63,64,65,129};
    for (unsigned i=0; i<sizeof widths/sizeof *widths; ++i)
        if (!trial(widths[i])) return 1;
    puts("GD17 intermediate loan rows and diagnostic witnesses passed");
    return 0;
}
