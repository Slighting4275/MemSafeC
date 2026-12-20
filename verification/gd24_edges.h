/* Variables bound once per call. B* names are fresh Skolem terms from
 * calloc/rehash, never the pre-state names, even for address reuse. */
enum Index24 { Object24, Count24, ExtentE, TableE, ExtentB, TableB, EpochB,
               EpochE, Arena24, Query24, EpochQ, Length24, Digest24, Prefix24 };
enum Region24 { OldB=1, OldE=2, Header=4, Allocator=8, Reserved=16, SplitStore=32 };
typedef struct {
    Octet term[Variables];
    unsigned live, written;
    bool occupied_inverse, vacant;
} Cut24;
typedef struct {
    unsigned domains, terminal, normal;
    Cut24 after;
} Lemma24;

/* The separating frame covers the independent arrays, metadata and
 * newly reserved range. An input may share an already published string.
 * An arbitrary byte of any retained region has the old value after all
 * stores. No assertion about the rest of the compiler heap is needed. */
static bool frame24(const Edge24 *e,unsigned changed,unsigned borrows) {
    if (changed & borrows) return false;
    for (unsigned r=0;r<6;r++) {
        if ((1u<<r)&changed) continue;
        for (unsigned bits=0;bits<4;bits++) {
            unsigned values[]={bits>>1,bits&1};
            if (e->frame[r]>1 || values[e->frame[r]]!=(bits&1)) return false;
        }
    }
    return true;
}

/* At hash iteration i<N both operands are unsigned after conversion.
 * The byte at i is live. The mathematical fold is defined modulo 2^64.
 * i+1<=N<=SIZE_MAX, including the last possible increment. For rehash
 * use 1,m,C,EC,b' and variant C-m. ID m+1 is in the current prefix.
 * The checked GD22 inverse/permutation lemmas give a free slot, since
 * its absence injects b' positions into m<b' identifiers. */
static bool ranks24(const Edge24 *e) {
    const Octet *w=e->induction;
    Form more=F(-1,-1,1), step=F(1);
    return sizeof(uint8_t)==1 && sizeof(uint64_t)==8 &&
        consequence(F(0,-1,1),(Form[]){more,step},(unsigned[]){w[0],w[1]},2) &&
        consequence(F(-2,-1,0,1),(Form[]){more,F(-1,0,-1,1)},(unsigned[]){w[2],w[3]},2) &&
        consequence(F(-2,-1,0,0,1),(Form[]){more,F(-1,0,-1,0,1)},(unsigned[]){w[4],w[5]},2);
}

static uint64_t boundary24(const Octet *s) {
    uint64_t r=0;
    for (int i=3;i>=0;--i) r=r*256+s[i];
    return r;
}

/* Inductive domain of the three actual initializations. For every
 * possible pair of capacities the guard is affine and strictly monotone
 * in C. The proposed split L must be the unique last count satisfying
 * scale*C < load*b. The pre-state C<=L and C<EC is intersected with
 * each arm. Only upper endpoints maximize the affine bounds. */
static bool bounds24(const Subject24 *s,const Edge24 *e,unsigned g,Lemma24 *l) {
    if (!s->scale || s->load>=s->scale || s->double_b!=2 || s->double_e!=2) return false;
    for (unsigned j=0;j<Domains;j++) {
        uint64_t b=UINT64_C(128)<<j, cap=boundary24(e->split[j]);
        if (cap>=b || s->scale*cap>=s->load*b || s->scale*(cap+1)<s->load*b) return false;
        for (unsigned k=6;k<=31;k++) {
            uint64_t ec=UINT64_C(1)<<k, top=cap<ec ? cap:ec-1;
            if (top+1>UINT32_MAX || top>=b) return false;
            uint64_t lo=g?cap:0, hi=top;
            if (!g && hi==cap) --hi;
            if (lo>hi) continue;
            if (((lo+1)*s->scale>=b*s->load)!=g ||
                ((hi+1)*s->scale>=b*s->load)!=g) return false;
            l->domains++;
            bool limit=b>UINT32_MAX/2;
            for (unsigned fail=0;fail<=1;fail++) {
                unsigned out=e->exits[limit+2*fail];
                if (g && (limit||fail)) {
                    if (out!=(limit?2u:3u)) return false;
                    l->terminal|=1u<<out;
                    continue;
                }
                if (out!=1) return false;
                ++l->normal;
                uint64_t nb=g?b*s->double_b:b;
                if (nb>UINT32_MAX || (nb&(nb-1)) || nb>SIZE_MAX/sizeof(ScSymId) ||
                    hi+1>=nb || (hi+1)*s->scale>=nb*s->load) return false;
                /* Entry replacement occurs only on vacancy. If selected,
                   C+1==EC. Otherwise the existing capacity suffices. */
                if (hi+1==ec && (ec*s->double_e>UINT32_MAX ||
                    ec*s->double_e>SIZE_MAX/sizeof(ScInternEntry) ||
                    hi+1>=ec*s->double_e)) return false;
            }
        }
    }
    return l->normal && l->terminal==(g?12u:0u);
}

static Cut24 predecessor24(void) {
    Cut24 p={.live=Live|Initialized|Readable|Aligned,.occupied_inverse=true};
    for (unsigned i=0;i<Variables;i++) p.term[i]=i+1;
    return p;
}
static bool edge24(const Subject24 *s,const Edge24 *e,unsigned g,Lemma24 *l) {
    *l=(Lemma24){.after=predecessor24()};
    if (e->guard!=g || !ranks24(e) || !bounds24(s,e,g,l)) return false;
    Cut24 *q=&l->after;
    if (g) {
        /* At m=0 calloc zeroes all unsigned buckets. Apply migration22
           at arbitrary m<C, then free the old array and publish. No
           owner read is licensed in the intervening retired state. */
        q->written=OldB|Header;
        q->term[ExtentB]=15; q->term[TableB]=16; q->term[EpochB]=17;
    }
    q->vacant=q->occupied_inverse && l->normal;
    if (!frame24(e,q->written,OldE|Allocator|Reserved) ||
        !frame24(e,0,~0u)) return false;
    return !memcmp(e->actual,q->term,Variables);
}

/* The caller names are instantiated at the unchanged GD23 formal
 * variables. Single substitution, including count and key, across the
 * two reads, the optional comparison and the first consumer. */
static bool splice24(const Edge24 *e,const Cut24 *q) {
    if (!q->vacant || !q->occupied_inverse || q->live!=(Live|Initialized|Readable|Aligned) ||
        memcmp(q->term,e->formal,Variables)) return false;
    const Octet *v=e->formal;
    View b={v[Object24],v[TableB],v[EpochB],Buckets,X,q->live};
    View a={v[Object24],v[TableE],v[EpochE],ElementK,K,q->live};
    View key={v[Arena24],v[Query24],v[EpochQ],Input,v[Length24],q->live};
    return supplies(b,(View){1,e->guard?16:6,e->guard?17:7,Buckets,X,15}) &&
           supplies(a,(View){1,4,8,ElementK,K,15}) &&
           supplies(key,(View){9,10,11,Input,12,Live|Initialized|Readable});
}
