/* Extend the GD11 row interpretation with the callees on its weak branch. */
#define main gd11_main
#include "gd11_drop.c"
#undef main
#include "gd15_view.h"
#include "bitset_units.h"

typedef struct {bool join,diff,notify,sticky,source,empty,set,arena,span,msg;} Ops;
#include "gd16_subject.h"
/* The union in bitset.sc, as bitset_units.h reads its emitted C. */
static bool words(const char *s,Ops *o){
    return s&&take(&s,BU_UNION " { size_t n = shorter ( dst . len , src . len ) ; bool changed = false ; "
        "for ( size_t i = 0 ; ( i < n ) ; ++ i ) { uint64_t old = dst [ i ] ; uint64_t updated = ( old ")
        &&alt(&s,"|","&",&o->join)&&take(&s," src [ i ] ) ; if ( ( updated ")
        &&alt(&s,"!=","==",&o->diff)&&take(&s," old ) ) { dst . ptr [ i ] = updated ; changed = ")
        &&alt(&s,"true","false",&o->notify)&&take(&s," ; } } return ")
        &&alt(&s,"changed","false",&o->sticky)&&take(&s," ; } ");
}
/* The two linked units, whole and with every subscript in range. Stage 0's bitset.i is
 * refused in place of either. */
static const char *union_source(char **argv){
    static BuUnits u;
    if(!bu_load(&u,argv[1],argv[2])||!bu_controls(&u,argv[3])||!bu_admit(&u)
       ||!strstr(u.host.text,"bool sc_bitset_union_with ( ScBitSet * dst , const ScBitSet * src ) { "
                 "return sc_bitset_core_union_with ( words_of ( dst ) , const_words_of ( src ) ) ; }"))return nullptr;
    return strstr(u.core.text,BU_UNION);
}
static bool assign(const char *s,const char *d,Ops *o){
    return take(&s,"static void sc_loan_assign(ScBorrowState *st, uint32_t dst, uint32_t src, bool weak) {\n"
        "    if (dst == src) return;\n"
        "    if (!weak) {\n"
        "        sc_bitset_clear_all(&st->loans[dst]);\n"
        "        st->invalid[dst] = false;\n"
        "    }\n"
        "    (void)sc_bitset_union_with(&st->loans[dst], &st->loans[src]);\n"
        "    sc_inherit_invalid(st, dst, src);\n}\n")
        &&take(&d,"static void sc_inherit_invalid(ScBorrowState *st, uint32_t dst, uint32_t src) {\n"
        "    if (!st->invalid[")
        &&alt(&d,"src","dst",&o->source)&&take(&d,"] || st->invalid[")
        &&alt(&d,"dst","src",&o->empty)&&take(&d,"]) return;\n    st->invalid[dst] = ")
        &&alt(&d,"true","false",&o->set)&&take(&d,";\n    st->invalid_is_arena[dst] = st->invalid_is_arena[")
        &&alt(&d,"src","dst",&o->arena)&&take(&d,"];\n    st->invalid_span[dst] = st->invalid_span[")
        &&alt(&d,"src","dst",&o->span)&&take(&d,"];\n    st->invalid_msg[dst] = st->invalid_msg[")
        &&alt(&d,"src","dst",&o->msg)&&take(&d,"];\n}\n");
}
static bool proof(Ops o){
    /* Equality reduction induction over a word. Both folds start at false.
       other is the common reduction on the remaining bits. prefix is the
       induction hypothesis for words strictly before i. */
    for(unsigned m=0;m<16;m++){
        bool d=m&1,s=m&2,other=m&4,prefix=m&8;
        bool u=o.join?(d||s):(d&&s);
        if(u!=(d||s)||(other||(u!=d))!=(other||(s&&!d)))return false;
        bool write=((other||(u!=d))==o.diff);
        bool changed=write?o.notify:prefix;
        if((write?u:d)!=(d||s)||(o.sticky&&changed)!=(prefix||other||(s&&!d)))return false;
    }
    /* Tags 0,1 stand for the entire previous and incoming records.
       Equal indices return immediately and have identical input values. */
    for(unsigned m=0;m<8;m++){
        bool d=m&1,s=m&2,self=m&4;
        if(self&&s!=d)continue;
        bool bad[]={d,s};
        bool copy=!self&&bad[o.source]&&!bad[!o.empty];
        if((copy?o.set:d)!=(d||s))return false;
        if((copy&&o.arena)!=(s&&!d)||(copy&&o.span)!=(s&&!d)||(copy&&o.msg)!=(s&&!d))return false;
    }
    return true;
}
#ifdef GD17_SOURCE
static int helper_replay(int argc,char **argv){
#else
int main(int argc,char **argv){
#endif
    if(argc!=6)return 4;
    ViewOps view;
    if(!path(subject(argv[5],"static ScRegionView sc_region_child("),&view)
       ||!range(subject(argv[5],"static void sc_region_range("),&view))return 2;
    if(!preserves(view))return 1;
    for(unsigned m=0;m<63;m++){
        ViewOps mutant={m&1,m&2,m&4,m&8,m&16,m&32};
        if(preserves(mutant))return 1;
    }
    Ops o;
    Rule r;
    if(!words(union_source(argv),&o)
       ||!assign(subject(argv[4],"static void sc_loan_assign("),subject(argv[4],"static void sc_inherit_invalid("),&o)
       ||!decode(subject(argv[4],"static void sc_apply_drop_transfers("),&r))return 2;
    if(!r.weak||!proof(o)||!lemma(r))return 1;
    for(unsigned m=0;m<1023;m++){
        Ops altop={m&1,m&2,m&4,m&8,m&16,m&32,m&64,m&128,m&256,m&512};
        if(proof(altop))return 1;
    }
    puts("GD15 local-loop helper-union and helper-assign weak branch derived under row representation");
    return 0;
}
