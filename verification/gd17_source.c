/* Reuse the exact word and assignment decoder, sweep lemma, occurrence
 * partition, interval automaton and pinned dependency relation. */
#define GD17_SOURCE
#include "gd15_helpers.c"
#include "gd17_drop.h"
#include "gd17_storage.h"
#define main occurrence
#include "gd16_check.c"
#undef main
#define main endpoint
#include "gd17_check.c"
#undef main
#define main baseline
#include "gd15_graph.c"
#undef main

/* Abstract image of a union is a union, even for many-to-one and
 * nonfunctional substitutions. Lift a new intermediate witness through
 * both sides of composition. x is an arbitrary actual leaf and z a
 * distinguished output. 'prior' is the fold over earlier formals. */
static bool activation(void){
    for(unsigned i=0;i<256;i++){
        bool prior=i&1,actual=i&2,link=i&4,output=i&8;
        bool a=i&16,b=i&32,prev=i&64,demand=i&128;
        bool left=prior||((actual&&link)&&output);
        bool right=prior||(actual&&(link&&output));
        if(left!=right)return false;
        bool joined=prev||((a||b)&&left);
        if(joined!=((prev||(a&&right))||(b&&right)))return false;
        if((joined&&demand)!=((prev&&demand)||((a||b)&&(left&&demand))))return false;
    }
    return true;
}

/* Simultaneous inputs are frozen by the GD16 matrix. A later
 * instantiated weak edge consumes its result in the same coordinate.
 * Pull a demand for the edge destination back through both steps. */
static bool sequence(void){
    for(unsigned op=0;op<=AGE;op++){
        bool inhabited=false;
        for(unsigned m=0;m<64;m++){
            if(!relation(op,m))continue;
            inhabited=true;
            for(unsigned lane=1;lane<=2;lane*=2)
            for(unsigned v=0;v<8;v++)for(unsigned old=0;old<2;old++)
            for(unsigned d=0;d<2;d++){
                bool src=forward(m,v)&lane;
                bool dst=old||src;
                bool pre=(d&&old)||(v&transpose(m,d?lane:0));
                if((d&&dst)!=pre)return false;
            }
        }
        if(!inhabited)return false;
    }
    return true;
}

/* Prove the pointwise import for an arbitrary edge in the list.
 * The union result is used even when invalidity was already sticky.
 * Prefix is the induction hypothesis over completed words. */
static bool local(Ops o,Rule r){
    if(!proof(o)||!lemma(r)||!r.weak)return false;
    for(unsigned i=0;i<256;i++){
        bool self=i&1,s=i&2,d=i&4,si=i&8,di=i&16,prefix=i&32,other=i&64,pad=i&128;
        if((self&&(s!=d||si!=di))||(pad&&(s||d)))continue;
        bool joined=o.join?(d||s):(d&&s);
        bool written=other||(d!=joined);
        bool result=written?joined:d;
        bool changed=written?o.notify:prefix;
        if(result!=(d||s)||changed!=(prefix||other||(!d&&s))||(pad&&result))return false;
        unsigned bad=si+2*di;
        unsigned first=di?2:si?1:0;
        bool copy=si&&!di;
        if(copy&&(self||!o.set||!o.arena||!o.span||!o.msg))return false;
        unsigned diag=copy?1:di?2:0;
        if(diag!=first||!edge(bad,1|(3<<2)|(diag<<4)))return false;
        if(self&&(changed!=prefix)&&!other)return false;
    }
    return true;
}

/* Recompute the residual inherited graph. All three imported results
 * are checked before this function can be entered. The preserved
 * row-validity node still represents the broader semantic obligation. */
static bool delta(void){
    unsigned u=node("helper-union"),a=node("helper-assign"),p=node("padding");
    unsigned l=node("local-loop"),c=node("capacity");
    if(!direct[l][u]||!direct[l][a]||!direct[c][p]||!direct[l][node("row-validity")])return false;
    for(unsigned i=0;i<count;i++)
        if(direct[u][i]||direct[a][i]||direct[p][i]||
           (i!=l&&(direct[i][u]||direct[i][a]))||(i!=c&&direct[i][p]))return false;
    direct[l][u]=direct[l][a]=direct[c][p]=false;
    memcpy(reach,direct,sizeof reach);
    for(unsigned k=0;k<count;k++)for(unsigned i=0;i<count;i++)
        for(unsigned j=0;j<count;j++)reach[i][j]|=reach[i][k]&&reach[k][j];
    unsigned pairs=0,edges=0,leaves=0,removed=0;
    for(unsigned i=0;i<count;i++){
        bool leaf=true;
        for(unsigned j=0;j<count;j++){
            bool helper=j==u||j==a;
            if(reach[i][j]!=(saved[i][j]&&!helper&&j!=p)||reach[i][i])return false;
            if(!saved[i][j])continue;
            if(helper)removed++;
            leaf&=!direct[i][j];
            edges+=direct[i][j];
            pairs+=reach[i][j];
            printf("GD17\t%s\t%s\t%s\n",names[i],names[j],helper?
                (j==u?"word-induction":"diagnostic-induction"):j==p?"padding-induction":
                direct[i][j]?"direct":"indirect");
        }
        leaves+=leaf&&i!=u&&i!=a&&i!=p;
    }
    fprintf(stderr,"GD17 local-loop helper-union helper-assign proved, %u removed pairs, %u edges %u pairs %u leaves\n",
            removed,edges,pairs,leaves);
    return !ferror(stdout);
}
int main(int argc,char **argv){
    if(argc!=7)return 4;
    int result=helper_replay(4,argv);
    if(result)return result;
    result=occurrence(2,argv+4);
    if(result)return result;
    result=endpoint(2,argv+5);
    if(result)return result;
    Inst i;
    Insert j;
    ArenaRule a;
    LayoutRule layout;
    if(!layout_decode(subject(argv[2],"uint32_t n_blocks = fn->block_count;\n    uint32_t n_locals = fn->local_count + fn->loan_slots;\n    ScBorrowState *in_st ="),
                      subject(argv[2],"uint64_t *old = dst->loans[l].words;"),&layout)||!ownership(layout))return 2;
    for(unsigned m=0;m<63;m++)
        if(ownership((LayoutRule){m&1,m&2,m&4,m&8,m&16,m&32}))return 1;
    Ops o;
    Rule r;
    if(!words(subject(argv[1],"bool sc_bitset_union_with(ScBitSet *dst, const ScBitSet *src) {"),&o)
       ||!assign(subject(argv[2],"static void sc_loan_assign("),&o)
       ||!decode(subject(argv[2],"static void sc_apply_drop_transfers("),&r)
       ||!endpoints(subject(argv[2],"if (fn->loan_slots > (4294967295U) - fn->local_count)"))
       ||!instantiate(subject(argv[3],"static void sc_drop_instantiate("),&i)
       ||!insert(subject(argv[3],"static bool sc_drop_union("),&j)
       ||!cursor(subject(argv[4],"static void sc_arena_oom(void) {"),&a)
       ||!allocate(subject(argv[4],"void *sc_arena_alloc_aligned(ScArena *arena, size_t size, size_t align) {"),&a))
        return 2;
    if(!storage(a)||!substitute(i)||!list_step(j)||!activation()||!local(o,r)||!sequence())return 1;
    for(unsigned m=0;m<255;m++)
        if(storage((ArenaRule){m&1,m&2,m&4,m&8,m&16,m&32,m&64,m&128}))return 1;
    for(unsigned m=0;m<127;m++)
        if(list_step((Insert){m&1,m&2,m&4,m&8,m&16,m&32,m&64}))return 1;
    for(unsigned m=0;m<1023;m++)
        if(substitute((Inst){m&1,m&2,m&4,m&8,m&16,m&32,m&64,m&128,m&256,m&512}))return 1;
    return baseline()||!delta();
}
