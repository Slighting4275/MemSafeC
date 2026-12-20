/* Values denote terms, never sample addresses. CurrentB and CurrentE
 * are independent, universally quantified live (allocation,generation)
 * names from the owner. k means select(B,x), x is the current cursor.
 * No rule for assigning a heap lvalue exists in the accepted grammar. */
enum Term {
    Bad, I, Input, N, H, None, M, X, K, AddressK, Int0, Int1,
    Bcap, CurrentB, CurrentE, HashK, LenK, BytesK, ElementK,
    LowHash, Increment, Start, Successor, Difference, False, True
};
typedef struct {
    unsigned facts, reads;
    enum Term local[Entry+1];
    bool occupied, same_length, positive;
    View selected;
} State;
static bool truth(enum Term a) { return a==True || a==False; }
static enum Term boolean(bool value) { return value ? True : False; }
static bool once(State *s, unsigned event) {
    if (s->reads & event) return false;
    s->reads |= event;
    return true;
}
/* Lvalue conversions of local scalars are substitutions. Reading the
 * same nonvolatile object at the same index in the unchanged heap
 * returns the same term, even in the presence of shared read aliases. */
static enum Term evaluate(State *s,unsigned i) {
    const Node t=nodes[i];
    if (t.op<=Entry) {
        if (t.op==Entry && !supplies(s->selected,
            (View){I,CurrentE,1,ElementK,K,Live|Initialized|Readable|Aligned})) return Bad;
        return s->local[t.op];
    }
    if (t.op==Zero) return Int0;
    if (t.op==One) return Int1;
    if (t.op==Unknown) return Bad;
    enum Term a=evaluate(s,t.a);
    if (a==Bad) return Bad;
    switch (t.op) {
        case CapField: return a==I ? Bcap : Bad;
        case Buckets: return a==I ? CurrentB : Bad;
        case Entries: return a==I ? CurrentE : Bad;
        case Address: return a==ElementK ? AddressK : Bad;
        case Narrow: return a==H ? LowHash : Bad;
        case Digest: return a==AddressK && once(s,8) ? HashK : Bad;
        case SizeField: return a==AddressK && once(s,16) ? LenK : Bad;
        case String: return a==AddressK && once(s,32) ? BytesK : Bad;
        case Both:
        case Either:
            if (!truth(a)) return Bad;
            if ((a==True)==(t.op==Either)) return a;
            break;
        default: break;
    }
    enum Term b=evaluate(s,t.b);
    if (b==Bad) return Bad;
    switch (t.op) {
        case Index:
            if (a==CurrentB && b==X) {
                if (!once(s,s->occupied ? 2 : 1)) return Bad;
                return K;
            }
            /* The guard and second read name the same k. The positive
               prefix entailment in storage() licenses E+k. No aggregate
               read occurs under unary &. */
            if (a==CurrentE && b==K && s->occupied && (s->reads&2) && once(s,4)) {
                s->selected=(View){s->local[Owner],a,1,ElementK,b,
                                    Live|Initialized|Readable|Aligned|Positive};
                return ElementK;
            }
            return Bad;
        case Sub: return a==Bcap && b==Int1 ? M : Bad;
        case Add: return a==X && b==Int1 ? Increment : Bad;
        case BitAnd:
            if (b!=M) return Bad;
            return a==LowHash ? Start : a==Increment ? Successor : Bad;
        case Different:
            return a==K && b==None ? boolean(s->facts&1) : Bad;
        case Equal:
            if (a==HashK && b==H) return boolean(s->facts&2);
            if (a==LenK && b==N) {
                s->same_length=!!(s->facts&4);
                return boolean(s->same_length);
            }
            if (a==N && b==Int0) {
                s->positive=!(s->facts&8);
                return boolean(!s->positive);
            }
            if (a==Difference && b==Int0) return boolean(s->facts&16);
            return Bad;
        case Both: case Either: return truth(b) ? b : Bad;
        case Compare:
            /* size_t equality transfers [0,N) from E[k].len. Input
               supplies the other prefix. memcmp permits read overlap. */
            return a==BytesK && b==Input && evaluate(s,t.c)==N &&
                s->same_length && s->positive && once(s,64) ? Difference : Bad;
        default: return Bad;
    }
}

/* The independent observation spec is phrased by the first failed
 * predicate. Predicate bits after a short circuit remain unconstrained. */
static bool paths(Loop l,const unsigned char *proof,bool report) {
    unsigned cover=0;
    for (unsigned bits=0;bits<32;++bits) {
        State s={.facts=bits,.local={I,Input,N,H,None}};
        if (evaluate(&s,l.mask)!=M) return false;
        s.local[Mask]=M;
        if (evaluate(&s,l.first)!=Start || s.reads) return false;
        /* Start and every back edge instantiate the same X<b lemma. */
        s.local[Slot]=X;
        enum Term guard=evaluate(&s,l.guard);
        if (!truth(guard) || s.reads!=1) return false;
        unsigned result=0;
        if (guard==True) {
            s.occupied=true;
            s.local[Existing]=evaluate(&s,l.id);
            if (s.local[Existing]!=K || s.reads!=3) return false;
            s.local[Entry]=evaluate(&s,l.ptr);
            if (s.local[Entry]!=AddressK || s.reads!=7) return false;
            enum Term hit=evaluate(&s,l.condition);
            if (hit==True) {
                if (evaluate(&s,l.hit)!=K) return false;
                result=1;
            } else {
                if (hit!=False || evaluate(&s,l.next)!=Successor) return false;
                result=2;
            }
        }
        unsigned path=!(bits&1) ? 0 : !(bits&2) ? 1 : !(bits&4) ? 2 :
                      bits&8 ? 3 : bits&16 ? 4 : 5;
        static const unsigned footprint[]={1,15,31,31,127,127};
        static const unsigned transfer[]={0,2,2,1,1,2};
        if (s.reads!=footprint[path] || result!=transfer[path] ||
            proof[2*bits]!=s.reads || proof[2*bits+1]!=result) return false;
        if (report && !(cover & (1u<<path)))
            printf("path\t%u\treads=%u\texit=%u\n",path,s.reads,result);
        cover |= 1u<<path;
    }
    return cover==63;
}
