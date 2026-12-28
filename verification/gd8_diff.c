#include "check/borrowck.c"
#include <stdio.h>
/* GD7 reference fold. Keep the access predicate common so that the
 * differential isolates traversal order, masking and diagnostic state. */
static void reference(ScBorrowState *st,
                                      uint32_t n_locals,
                                      const ScLoan *loans,
                                      uint32_t n_loans,
                                      ScMirPlace access_place,
                                      bool is_write,
                                      uint32_t skip_local,
                                      ScSpan conflict_span,
                                      const char *reason) {
    for (uint32_t l = 0; l < n_locals; ++l) {
        if (l == skip_local || st->invalid[l]) {
            continue;
        }
        for (uint32_t k = 0; k < n_loans; ++k) {
            if (!sc_bitset_test(&st->loans[l], k)) {
                continue;
            }
            const ScLoan *ln = &loans[k];
            /* Shared reads cannot conflict with a reservation or a shared
             * loan. Only eligible sites need the projection and ancestry walk. */
            if (!is_write && ln->is_two_phase) {
                continue;
            }
            if (is_write || ln->is_mut) {
                if (!sc_place_conflicts(ln->place, access_place) &&
                    !sc_ancestor_conflict(loans, ln, st, n_locals, access_place)) {
                    continue;
                }
                st->invalid[l] = true;
                st->invalid_is_arena[l] = false;
                st->invalid_span[l] = conflict_span;
                st->invalid_msg[l] = reason;
                break;
            }
        }
    }
}
static uint32_t seed=42;
/* Induction step for an arbitrary holder and site. Other holders can
 * contribute a site to the union, but cannot witness this row's hit.
 * 'prior' is the fold over any number of lower words. */
static bool word_step(void){
    for(unsigned k=0;k<64;k++)for(unsigned bits=0;bits<128;bits++){
        bool skip=bits&1,prior=bits&2,member=bits&4,other=bits&8;
        bool eligible=bits&16,direct=bits&32,inherited=bits&64;
        uint64_t bit=UINT64_C(1)<<k;
        uint64_t row=member?bit:0;
        uint64_t present=(other?bit:0)|((skip||prior)?0:row);
        uint64_t hits=eligible&&(direct||inherited)?present:0;
        bool next=prior||(!skip&&(hits&row));
        if(next!=(prior||(!skip&&member&&eligible&&(direct||inherited))))return false;
    }
    return true;
}
static unsigned sample(void){
    seed=1664525u*seed+1013904223u;
    return seed>>8;
}
int main(void){
    if(!word_step())return 1;
    const unsigned widths[]={0,1,2,31,63,64,65,127,128,129,257};
    for(unsigned t=0;t<4096;t++){
        ScArena arena;
        sc_arena_init(&arena,4096);
        unsigned n=widths[t%11],h=1+sample()%38;
        ScBorrowState a,b,indexed;
        sc_bstate_alloc(&arena,&indexed,h,n);
        indexed.roots=sc_arena_alloc_array(&arena,uint8_t,h);
        sc_bstate_alloc(&arena,&a,h,n);
        sc_bstate_alloc(&arena,&b,h,n);
        a.types=b.types=indexed.types=sc_arena_alloc_array(&arena,const ScType *,h);
        ScLoan loans[257]={0};
        for(unsigned k=0;k<n;k++){
            loans[k].place.local=sample()%h;
            loans[k].place.has_deref=sample()%2;
            loans[k].is_two_phase=sample()%2;
            loans[k].is_mut=sample()%2;
            loans[k].ancestors=sc_bitset_new(&arena,n);
            if(k)sc_bitset_set(&loans[k].ancestors,sample()%k);
            indexed.roots[loans[k].place.local]|=loans[k].is_mut?3:1;
            indexed.derived_mutable|=loans[k].is_mut&&loans[k].ancestors.words;
        }
        for(unsigned i=0;i<h;i++){
            a.invalid[i]=sample()%5==0;
            a.invalid_is_arena[i]=a.invalid[i];
            for(unsigned k=0;k<n;k++)if(sample()%(1+t%65)==0)sc_bitset_set(&a.loans[i],k);
        }
        sc_bstate_copy(&b,&a,h);
        sc_bstate_copy(&indexed,&a,h);
        ScMirPlace p={.local=sample()%h,.has_deref=sample()%2};
        unsigned skip=sample()%(h+1);
        ScSpan where={.offset=t+1};
        const char *msg="GD8";
        reference(&a,h,loans,n,p,t%2,skip,where,msg);
        sc_invalidate_conflicting(&b,h,loans,n,p,t%2,skip,where,msg);
        sc_invalidate_conflicting(&indexed,h,loans,n,p,t%2,skip,where,msg);
        if(!sc_bstate_equals(&a,&indexed,h))return 1;
        for(unsigned i=0;i<h;i++)if(a.invalid_span[i].offset!=indexed.invalid_span[i].offset||
            a.invalid_msg[i]!=indexed.invalid_msg[i]||a.invalid_is_arena[i]!=indexed.invalid_is_arena[i])return 1;
        if(!sc_bstate_equals(&a,&b,h))return 1;
        for(unsigned i=0;i<h;i++)if(a.invalid_span[i].offset!=b.invalid_span[i].offset||
            a.invalid_msg[i]!=b.invalid_msg[i]||a.invalid_is_arena[i]!=b.invalid_is_arena[i])return 1;
        sc_arena_destroy(&arena);
    }
    puts("PASS GD8 4096 differential conflict folds");
}
