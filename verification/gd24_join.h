#include "common/span.h"
/* Relational composition uses the proved T2 predicate partition. In a
 * successful return the consumed observation is either K in the old
 * prefix or the ID C+1 in its extension. No table pointer escapes. */
typedef struct {
    unsigned buckets, entries, count, initialized, placed;
    bool copied;
} Store24;

static bool phase24(const Store24 *t,unsigned pending) {
    return t->initialized<=t->count && t->placed<=t->initialized &&
           t->count-t->placed==pending && (!t->initialized || t->copied);
}

/* Successful string reservation. Variables 1,n,u,cap,j. For an old
 * byte j<u the write interval starts strictly later. If the add fails
 * or the chunk has insufficient space a disjoint fresh allocation is
 * used instead. The new head points to the old chain. */
static bool reservation24(void) {
    if (alignof(char)!=1 || sizeof(size_t)!=8) return false;
    Form n=F(0,1),used=F(0,0,1),room=F(-1,-1,-1,1);
    Form old=F(-1,0,1,0,-1),readable=F(-1,1,0,0,-1);
    unsigned sum[]={1,1,1};
    return consequence(F(-1,-1,0,1),(Form[]){room,used},sum,2) &&
           consequence(F(-1,1,1,0,-1),(Form[]){old,n},sum,2) &&
           consequence(F(-1,0,-1,1,-1),(Form[]){room,readable,F(1)},sum,3) &&
           consequence(F(0,1,0,0,-1),(Form[]){readable,F(1)},sum,2);
}

/* The location of a free surviving entry is independent of that of B.
 * A candidate vacancy remains vacant across replacement and copying.
 * The old key may be arena-owned, but may not be in a retired table,
 * overlap metadata updates or the new reservation. */
static bool continuation24(const Edge24 *edge,const Lemma24 *l,const Octet *w,
                           unsigned path,unsigned result) {
    const Cut24 *q=&l->after;
    if (!splice24(edge,q) || !l->normal || result>1 || (path==0)!=result) return false;
    Store24 t={.buckets=1+(q->term[EpochB]==17),.entries=1};
    unsigned failures=0;
    if (!result) {
        if (path==2) {
            failures|=1; /* realloc null, old store intact, abort */
            if (!frame24(edge,OldE|Header,OldB|Reserved)) return false;
            ++t.entries;
        }
        /* New generation, same C initialized entries by prefix_step.
         * ++count is visible before the checked n+1 reservation. */
        ++t.count;
        if (!phase24(&t,1) || !reservation24() ||
            !frame24(edge,Header|Allocator|SplitStore,OldB|OldE|Reserved)) return false;
        failures|=2|4; /* extent or malloc failure, no publication */
        t.copied=true;
        ++t.initialized;
        if (!phase24(&t,1) || !frame24(edge,OldE,OldB|Reserved)) return false;
        /* The store of id into the vacancy is the only change to B.
           Apply the same arbitrary (j,k) inverse extension as migration. */
        ++t.placed;
        if (!frame24(edge,OldB,OldE|Reserved)) return false;
    }
    return phase24(&t,0) && w[0]==t.buckets && w[1]==t.entries && w[2]==t.count &&
           w[3]==(result?1:2) && w[4]==failures;
}

static bool composition24(const Context24 *c,const Join24 *w) {
    if (w->edges!=3 || memcmp(w->input,c->edgehash,sizeof w->input)) return false;
    const unsigned writes[]={0,OldB|Header,OldE|Header,Header|Allocator|SplitStore,OldE,OldB};
    for (unsigned phase=0;phase<6;phase++) {
        if (w->effects[phase]!=writes[phase]) return false;
        if (phase<2 && c->lemma[phase].after.written!=writes[phase]) return false;
        if (phase>=2 && (!frame24(c->arms,writes[phase],Reserved) ||
                         !frame24(c->arms+1,writes[phase],Reserved))) return false;
    }
    unsigned exits=0;
    for (unsigned bits=0;bits<32;bits++) {
        const Octet *out=w->outcomes[bits];
        if (memcmp(c->t2+46+2*bits,out,2)) return false;
        unsigned result=out[1];
        /* On an ID return, the term evaluator must have loaded a
           positive K, with equality of digest, length and byte key.
           The mismatch branch consumes no continuation yet. */
        bool hit=(bits&7)==7 && (bits&24);
        if (result==2) {
            if (!(bits&1) || hit) return false;
            continue;
        }
        if ((result==1)!=hit || (!result && (bits&1))) return false;
        for (unsigned g=0;g<2;g++) for (unsigned path=0;path<3;path++) {
            if ((!path)!=hit) continue;
            if (!continuation24(c->arms+g,c->lemma+g,w->continuation[g][path],path,result))
                return false;
            exits|=1u<<(3*g+path);
        }
    }
    return exits==63;
}

/* Private-owner route. In the decoded bindgen cut no pointer to either
 * table, the interner or its arena is provided to an intermediate
 * helper. All stores are to distinct automatic objects or allocations
 * reachable from the fresh manager, or to file service state. The
 * caller must supply a readable path and the scan needs m<UINT32_MAX
 * newlines. GD23 checks the two run counters at arbitrary byte i. */
static bool route24(const Context24 *c,const Join24 *w) {
    for (unsigned alloc=0;alloc<4;alloc++) {
        bool entries=alloc&1,buckets=alloc&2;
        if (w->fresh[alloc]!=(!(!entries||!buckets))) return false;
    }
    for (unsigned files=0;files<8;files++) {
        bool open=files&1, seek=files&2, size=files&4;
        unsigned id=0;
        if (open && seek && size) {
            /* Empty manager, cap=8. No duplicate iteration, no growth.
             * fread<=sz. Both independent n+1 requests fit. */
            if (LONG_MAX>=SIZE_MAX || sizeof(ScSourceFile)>SIZE_MAX/8 ||
                !frame24(c->arms,SplitStore,OldB|OldE|Header|Allocator)) return false;
            ++id;
        }
        if (w->files[files]!=(id!=SC_FILE_NONE)) return false;
    }
    unsigned orders=0;
    for (unsigned i=0;i<6;i++) {
        unsigned selected=0,count=0,order=0;
        for (unsigned j=0;j<3;j++) {
            unsigned ix=w->permutations[i][j];
            if (ix>=3 || (selected&(1u<<ix))) return false;
            selected|=1u<<ix;
            order=3*order+ix;
            /* Literal alphabet excludes NUL, so strlen yields exactly
             * the decoded length. Distinct lengths exclude all earlier
             * hits even for colliding hashes. The empty inverse grows
             * by one and the returned ID initializes this member. */
            size_t n=c->src.keys[ix];
            if (!n || n>=SIZE_MAX-1 || c->residual[17+ix]!=5) return false;
            for (unsigned k=0;k<j;k++)
                if (c->src.keys[w->permutations[i][k]]==n) return false;
            if ((count+1)*c->src.scale>=512*c->src.load || count+1>=256 ||
                !continuation24(c->arms,c->lemma,w->continuation[0][1],1,0)) return false;
            ++count;
        }
        if (count!=3 || selected!=7 || (orders&(1u<<order))) return false;
        orders|=1u<<order;
    }
    return true;
}
