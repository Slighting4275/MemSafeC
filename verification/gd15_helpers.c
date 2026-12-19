/* Extend the GD11 row interpretation with the callees on its weak branch. */
#define main gd11_main
#include "gd11_drop.c"
#undef main
#include "gd15_view.h"

typedef struct {bool join,diff,notify,sticky,source,empty,set,arena,span,msg;} Ops;
static const char *subject(const char *file,const char *sig){
    static char data[8000000];
    FILE *f=fopen(file,"rb");
    if(!f)exit(4);
    size_t n=fread(data,1,sizeof data,f);
    if(ferror(f)||fclose(f))exit(4);
    if(n==sizeof data)exit(3);
    if(memchr(data,0,n))exit(5);
    data[n]=0;
    const char *p=strstr(data,sig);
    if(!p||strstr(p+1,sig))exit(2);
    return p;
}
static bool words(const char *s,Ops *o){
    return take(&s,"bool sc_bitset_union_with(ScBitSet *dst, const ScBitSet *src) {\n"
        "    uint32_t n = dst->num_words < src->num_words ? dst->num_words : src->num_words;\n"
        "    bool changed = false;\n"
        "    for (uint32_t i = 0; i < n; ++i) {\n"
        "        uint64_t old = dst->words[i];\n"
        "        uint64_t updated = old ")
        &&alt(&s,"|","&",&o->join)&&take(&s," src->words[i];\n        if (updated ")
        &&alt(&s,"!=","==",&o->diff)&&take(&s," old) {\n            dst->words[i] = updated;\n            changed = ")
        &&alt(&s,"true","false",&o->notify)&&take(&s,";\n        }\n    }\n    return ")
        &&alt(&s,"changed","false",&o->sticky)&&take(&s,";\n}\n");
}
static bool assign(const char *s,Ops *o){
    return take(&s,"static void sc_loan_assign(ScBorrowState *st, uint32_t dst, uint32_t src, bool weak) {\n"
        "    if (dst == src) return;\n"
        "    if (!weak) {\n"
        "        sc_bitset_clear_all(&st->loans[dst]);\n"
        "        st->invalid[dst] = false;\n"
        "    }\n"
        "    (void)sc_bitset_union_with(&st->loans[dst], &st->loans[src]);\n"
        "    if (st->invalid[")
        &&alt(&s,"src","dst",&o->source)&&take(&s,"] && !st->invalid[")
        &&alt(&s,"dst","src",&o->empty)&&take(&s,"]) {\n        st->invalid[dst] = ")
        &&alt(&s,"true","false",&o->set)&&take(&s,";\n        st->invalid_is_arena[dst] = st->invalid_is_arena[")
        &&alt(&s,"src","dst",&o->arena)&&take(&s,"];\n        st->invalid_span[dst] = st->invalid_span[")
        &&alt(&s,"src","dst",&o->span)&&take(&s,"];\n        st->invalid_msg[dst] = st->invalid_msg[")
        &&alt(&s,"src","dst",&o->msg)&&take(&s,"];\n    }\n}\n");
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
int main(int argc,char **argv){
    if(argc!=4)return 4;
    ViewOps view;
    if(!path(subject(argv[3],"static ScRegionView sc_region_child("),&view)
       ||!range(subject(argv[3],"static void sc_region_range("),&view))return 2;
    if(!preserves(view))return 1;
    for(unsigned m=0;m<63;m++){
        ViewOps mutant={m&1,m&2,m&4,m&8,m&16,m&32};
        if(preserves(mutant))return 1;
    }
    Ops o;
    Rule r;
    if(!words(subject(argv[1],"bool sc_bitset_union_with(ScBitSet *dst, const ScBitSet *src) {"),&o)
       ||!assign(subject(argv[2],"static void sc_loan_assign("),&o)
       ||!decode(subject(argv[2],"static void sc_apply_drop_transfers("),&r))return 2;
    if(!r.weak||!proof(o)||!lemma(r))return 1;
    for(unsigned m=0;m<1023;m++){
        Ops altop={m&1,m&2,m&4,m&8,m&16,m&32,m&64,m&128,m&256,m&512};
        if(proof(altop))return 1;
    }
    puts("GD15 local-loop helper-union and helper-assign weak branch derived under row representation");
    return 0;
}
