#ifndef MSC_LIFETIME_MODEL_H
#define MSC_LIFETIME_MODEL_H

/* Finite denotations used independently of the compiler's loan and region
 * bitsets. A return is either a caller input or stable storage. A recursive
 * edge transports the two input identities, possibly exchanging them. */
typedef struct LifetimeFunction {
    unsigned base;  /* 0: no normal base, 1/2: input, 3: static */
    unsigned callee;
    bool exchange;
} LifetimeFunction;

static unsigned lifetime_returns(const LifetimeFunction functions[2], unsigned start) {
    bool visited[2][2]={};
    unsigned result=0, current=start, exchanged=0;
    while (!visited[current][exchanged]) {
        visited[current][exchanged]=true;
        LifetimeFunction fn=functions[current];
        if (fn.base==3) result|=4;
        else if (fn.base) result|=1u<<((fn.base-1)^exchanged);
        current=fn.callee;
        exchanged^=fn.exchange;
    }
    return result;
}

static unsigned lifetime_substitute(unsigned summary,bool exchange) {
    if (!exchange) return summary;
    return (summary&4)|((summary&1)<<1)|((summary&2)>>1);
}

/* Normal return sets are the least solution of the base-and-call equations.
 * This oracle walks the four possible function/permutation states instead
 * of performing the summary iteration used by production. */
static bool lifetime_summary_model(void) {
    for (unsigned bits=0;bits<256;++bits) {
        LifetimeFunction functions[2];
        for (unsigned f=0;f<2;++f) {
            unsigned p=(bits>>(4*f))&15;
            functions[f]=(LifetimeFunction){p&3,(p>>2)&1,(p&8)!=0};
        }
        unsigned summaries[2]={}, rounds=0;
        for (;;) {
            bool changed=false;
            for (unsigned f=0;f<2;++f) {
                LifetimeFunction fn=functions[f];
                unsigned base=fn.base?1u<<(fn.base-1):0;
                unsigned next=base|lifetime_substitute(summaries[fn.callee],fn.exchange);
                if (summaries[f]&~next) return false;
                changed|=summaries[f]!=next;
                summaries[f]=next;
            }
            if (!changed) break;
            if (++rounds>6) return false;
        }
        for (unsigned f=0;f<2;++f)
            if (summaries[f]!=lifetime_returns(functions,f)) return false;
    }
    return true;
}

/* A single arbitrary storage atom. A view denotes a set of atoms of one
 * allocation and epoch. Projection restricts the set, and loss of index
 * precision enlarges it. This check is a one-atom partition of the
 * pointwise inclusions used in the paper induction. */
static bool lifetime_atom_model(void) {
    for (unsigned bits=0;bits<1024;++bits) {
        bool a=bits&1,b=bits&2,wide_a=bits&4,wide_b=bits&8;
        bool first=bits&16,second=bits&32,other=bits&64;
        bool same_storage=bits&128,same_epoch=bits&256,known=bits&512;
        if ((a&&!wide_a)||(b&&!wide_b)) continue;
        bool concrete=a&&b&&same_storage&&same_epoch;
        bool abstract=wide_a&&wide_b&&(!known||(same_storage&&same_epoch));
        if (concrete&&!abstract) return false;
        if (abstract!=(wide_b&&wide_a&&(!known||(same_storage&&same_epoch)))) return false;
        bool selected=a&&first&&second;
        if (selected!=((a&&first)&&second)) return false;
        if ((selected||other)&&!((wide_a&&first&&second)||other)) return false;
    }
    return true;
}

#endif
