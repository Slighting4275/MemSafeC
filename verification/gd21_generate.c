/* Binary witness, little endian. No checker routines or source recognizer. */
#include <stddef.h>
#include "driver/frontend.h"
#include "front/parse.c"

static void byte(unsigned v) {
    if (v > 255 || putchar((int)v) == EOF) exit(4);
}
static void half(size_t v) {
    if (v > UINT16_MAX) exit(3);
    byte(v & 255);
    byte(v >> 8);
}
#define FIELD(T,m) half(offsetof(T,m)); half(sizeof(((T *)0)->m))
int main(void) {
    fputs("GD21h",stdout);
    FIELD(ScFrontend,arena);
    FIELD(ScFrontend,intern);
    FIELD(ScFrontend,tu);
    FIELD(ScParser,arena);
    FIELD(ScParser,intern);
    FIELD(ScParser,local_tags);
    FIELD(ScParser,all_local_tags);
    FIELD(ScParser,local_tag_count);
    FIELD(ScLocalTag,name);
    FIELD(ScLocalTag,decl);
    FIELD(ScLocalTag,in_scope);
    FIELD(ScLocalTag,all);
    FIELD(ScDecl,record.is_forward);
    FIELD(ScDecl,record.is_union);
    FIELD(ScInterner,arena);
    FIELD(ScInterner,entries);
    FIELD(ScInterner,count);
    FIELD(ScInterner,entry_cap);
    FIELD(ScInterner,buckets);
    FIELD(ScInterner,bucket_cap);
    FIELD(ScTranslationUnit,decls);
    FIELD(ScTranslationUnit,decl_count);
    FIELD(ScArena,head);
    FIELD(ScArena,total_allocated);
    FIELD(ScArenaChunk,used);
    FIELD(ScArenaChunk,data);
    FIELD(ScArenaChunk,next);
    FIELD(ScArenaChunk,cap);
    FIELD(ScStmt,kind);
    FIELD(ScStmt,span);
    /* Per-type strides and alignment. */
#define ARRAY(T) half(sizeof(T)); half(alignof(T))
    ARRAY(ScDecl); ARRAY(ScLocalTag); ARRAY(ScStmt); ARRAY(ScDecl *);
    ARRAY(ScSymId); ARRAY(ScInternEntry); ARRAY(ScTranslationUnit); ARRAY(char);
    /* Accessible states of one selected subobject. Bits represent live,
       reserved, bytes defined, typed value, and published. */
    for (unsigned i=0;i<32;i++) byte((i & (i+1)) == 0);
    /* Provenance projection for copy, selection, argument, return,
       decay, indexing, indirection, aggregate pointer slot. */
    for (unsigned i=0;i<8;i++) {
        byte(0); byte(1); byte(2); /* owner, generation, allocation */
    }
    /* Linear combination multipliers for containment, vector suffix,
       copy interval, remaining capacity and list embedding. */
    const unsigned coeff[]={1,1,1, 1,1, 1,1, 1,1, 1,1, 1,1};
    for(size_t i=0;i<sizeof coeff/sizeof *coeff;i++) byte(coeff[i]);
    /* Exponents for tables, probing stride, occupancy fraction. */
    byte(8); byte(9); byte(1); byte(7); byte(10);
    /* Actual argument origins at parser->intern, intern->duplicate,
       parser->alloc, tag->decl and publication. */
    byte(4); byte(14); byte(3); byte(9); byte(6); byte(5);
    /* List embedding, pending counter, next, decrement, list step,
       vector stride, merge prefix step, empty base. */
    byte(1); byte(1); byte(11); byte(1); byte(1); half(sizeof(ScDecl *)); byte(1); byte(0);
    for(unsigned i=0;i<12;i++)byte(1);
    byte(0);byte(2);byte(3);byte(4);
    for(unsigned i=0;i<4;i++)byte(0);
    const unsigned cuts[]={0,1,1,3,7,14};
    for(unsigned i=0;i<6;i++)byte(cuts[i]);
    for(unsigned i=0;i<3;i++){byte(i!=1);byte(2);byte(i==1);}
    /* Dependencies by topological row. */
    const unsigned edges[]={0,1,3,6,14,22,48,64,128,256,512,1,3072,4096,8192,16384};
    for(size_t i=0;i<sizeof edges/sizeof *edges;i++) half(edges[i]);
    byte(31); byte(0);
    return ferror(stdout)||fflush(stdout) ? 4 : 0;
}
