/* Non-vacuity only. Observe the live producer directly without keeping
 * table pointers across free/realloc. */
#include "common/intern.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(p) do { if (!(p)) { fprintf(stderr,"GD23 witness line %d\n",__LINE__); exit(1); } } while(0)
static void invariant(const ScInterner *i) {
    CHECK(i->count<i->entry_cap && i->count<i->bucket_cap && i->entries && i->buckets);
    unsigned seen[128]={};
    for (unsigned j=0;j<i->bucket_cap;j++) {
        ScSymId k=i->buckets[j];
        if (!k) continue;
        CHECK(k<=i->count && k<128 && !seen[k]++);
        const ScInternEntry *e=&i->entries[k];
        CHECK(e->str && !e->str[e->len]);
        uint64_t h=14695981039346656037ULL;
        for (size_t t=0;t<e->len;++t) h=(h^(unsigned char)e->str[t])*1099511628211ULL;
        CHECK(h==e->hash);
    }
    for (unsigned k=1;k<=i->count;k++) CHECK(seen[k]==1);
}
int main(void) {
    ScArena arena;
    ScInterner i;
    sc_arena_init(&arena,0);
    sc_intern_init(&i,&arena,64);
    invariant(&i);
    unsigned found=0;
    for (unsigned a=0;a<256 && found<2;a++) {
        char c=(char)a;
        if ((((14695981039346656037ULL^a)*1099511628211ULL)&127)!=127) continue;
        ScSymId k=sc_intern_n(&i,&c,1);
        CHECK(k==found+1 && i.buckets[found?0:127]==k);
        CHECK(sc_intern_n(&i,&c,1)==k);
        found++;
    }
    CHECK(found==2);
    CHECK(sc_intern_n(&i,"",0)==3 && sc_intern_n(&i,"",0)==3);
    CHECK(sc_intern_n(&i,"a\0b",3)==4 && sc_intern_n(&i,"a\0c",3)==5);
    for (unsigned j=6;j<=95;j++) {
        char key[32];
        int n=snprintf(key,sizeof key,"key-%u",j);
        CHECK(n>0 && n<32 && sc_intern(&i,key)==j);
        invariant(&i);
        CHECK(sc_intern(&i,key)==j && sc_intern_len(&i,j)==(size_t)n);
    }
    CHECK(i.bucket_cap==256 && i.entry_cap==128 && sc_intern_n(&i,"a\0b",3)==4);
    sc_intern_destroy(&i);
    sc_arena_destroy(&arena);
    /* Accessor boundary in a separate fixture. No fabricated large read. */
    ScInternEntry fixture[2]={};
    ScInterner test={.entries=fixture,.count=1,.entry_cap=2};
    fixture[1].len=(size_t)UINT32_MAX+1;
    CHECK(sc_intern_len(&test,1)==(size_t)UINT32_MAX+1);
    puts("witness\tempty insert hit embedded-zero collision wrap replace rehash length-accessor");
}
