/* A view is a logical variable with an allocation binder and epoch.
 * Matching a numeric address or a type alone is insufficient. */
typedef struct {
    unsigned owner, allocation, epoch, type, index, facts;
} View;
enum { Live=1, Initialized=2, Readable=4, Aligned=8, Positive=16 };
static bool supplies(View q,View r) {
    return q.owner==r.owner && q.allocation==r.allocation && q.epoch==r.epoch &&
        q.type==r.type && q.index==r.index && (q.facts&r.facts)==r.facts;
}
static bool interfaces(void) {
    View current={1,2,1,1,1,Live|Initialized|Readable|Aligned|Positive};
    View field={1,2,1,1,1,Live|Initialized|Readable|Aligned};
    if (!supplies(current,field)) return false;
    for (unsigned i=0;i<9;++i) {
        View bad=current;
        switch (i) {
            case 0: bad.owner++; break;
            case 1: bad.allocation++; break;
            case 2: bad.epoch--; break;
            case 3: bad.type++; break;
            case 4: bad.index++; break;
            default: bad.facts &= ~(1u<<(i-5)); break;
        }
        if (supplies(bad,field)) return false;
    }
    return true;
}
/* Prefix induction. At i<n take a copied token, at i=n take the
 * argument captured by value before realloc. At i>n no read. For
 * every bit of every origin coordinate the current and incoming
 * projections are independent. Container epochs never rebind file
 * content, arena-string or logical token identity. */
static bool tokens(const unsigned char *w) {
    for (unsigned grow=0;grow<2;grow++)
        for (unsigned side=0;side<3;side++) {
            unsigned source=*w++,epoch=*w++;
            if (source>2) return false;
            if (side==2) { if (source||epoch) return false; continue; }
            for (unsigned bits=0;bits<4;++bits) {
                unsigned origins[]={2,bits&1,bits>>1};
                if (origins[source]!=(side ? bits>>1 : bits&1)) return false;
            }
            View dst={2,3,epoch,2,side,source ? Live|Initialized|Readable : 0};
            View current={2,3,1+grow,2,side,Live|Initialized|Readable};
            if (!supplies(dst,current)) return false;
        }
    return true;
}
enum { T1,T2,T3,T4,T5,T6,T7,T8,T9,T10,Total };
#define D(t) (1u<<(t))
/* T1 defines a relation. Establishing it at reachable calls is T8.
 * T2 consumes the relation. T3 and T4 are independent preservation
 * obligations for the surrounding history, not implementation steps. */
static bool graph(const unsigned *dep,bool report) {
    unsigned unresolved[]={0,0,4,4,0,2,1,2,0,0};
    unsigned closed[Total]={};
    unsigned direct=0,pairs=0;
    for (unsigned i=0;i<Total;++i) {
        if (dep[i]>=D(i)) return false;
        for (unsigned j=0;j<i;j++) {
            if (!(dep[i]&D(j))) continue;
            closed[i]|=closed[j]|D(j);
            unresolved[i]|=unresolved[j];
            ++direct;
            if (report) printf("edge\tT%u\tT%u\n",i+1,j+1);
        }
        for (unsigned j=0;j<i;j++) pairs+=!!(closed[i]&D(j));
        if (report) printf("node\tT%u\tmask=%u\n",i+1,unresolved[i]);
    }
    if (report) printf("graph\tdirect=%u\tpairs=%u\n",direct,pairs);
    return dep[T2]==D(T1) && !unresolved[T2] && unresolved[T9]==7 &&
        unresolved[T10]==7 && closed[T9]==D(T9)-1;
}
static bool contracts(const unsigned char *edges,bool report) {
    const unsigned required[]={0,D(T1),D(T1),D(T1),D(T3)|D(T4),D(T4),D(T3)|D(T4),
                  D(T5)|D(T6)|D(T7),D(T2)|D(T8),D(T9)};
    unsigned d[Total];
    for (unsigned i=0;i<Total;i++) {
        d[i]=edges[2*i]+256u*edges[2*i+1];
        if (d[i]!=required[i]) return false;
    }
    if (edges[20]!=7) return false;
    if (!interfaces() || !graph(d,report)) return false;
    d[T1]|=D(T2);
    if (graph(d,false)) return false;
    d[T1]=0; d[T9]&=~D(T8);
    return !graph(d,false);
}
