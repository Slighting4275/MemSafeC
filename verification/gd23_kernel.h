/* Contract of an array view: current live allocation, aligned typed
 * base, at least count*stride bytes. At arbitrary index i the remaining
 * bytes after the selected element are stride*(count-1-i). */
#define F(...) ((Form){{__VA_ARGS__}})
#define FIELD(T,m) (offsetof(T,m)+sizeof(((T*)0)->m)<=sizeof(T))
static bool storage(const unsigned char *weights) {
    if (!FIELD(ScInterner,entries) || !FIELD(ScInterner,buckets) ||
        !FIELD(ScInterner,bucket_cap) || !FIELD(ScInternEntry,str) ||
        !FIELD(ScInternEntry,len) || !FIELD(ScInternEntry,hash)) return false;
    if (sizeof(ScSymId)!=4 || CHAR_BIT!=8 || SC_SYM_NONE!=0 ||
        SIZE_MAX!=UINT64_MAX || !_Generic((ScSymId)0,unsigned int:1,default:0) ||
        !_Generic((uint32_t)0,ScSymId:1,default:0) ||
        !_Generic(((ScInternEntry*)0)->len,size_t:1,default:0) ||
        !_Generic(((ScInternEntry*)0)->hash,uint64_t:1,default:0) ||
        !_Generic(sc_intern_len,size_t (*)(const ScInterner*,ScSymId):1,default:0) ||
        !_Generic((uint32_t)0+1,uint32_t:1,default:0)) return false;
    /* 1,k,C,e. k is unsigned. k!=0 implies k>=1 by exclusion
       of its sole zero representation. T1 supplies C-k and e-C-1. */
    unsigned mult[]={weights[0],weights[1]};
    if (!consequence(F(-1,-1,0,1),(Form[]){F(0,-1,1),F(-1,0,-1,1)},mult,2))
        return false;
    size_t stride[]={sizeof(ScSymId),sizeof(ScInternEntry)};
    size_t align[]={alignof(ScSymId),alignof(ScInternEntry)};
    for (unsigned j=0;j<2;++j) {
        if (stride[j]>INT_MAX || UINT32_MAX>SIZE_MAX/stride[j] ||
            stride[j]%align[j]) return false;
        int d=(int)stride[j];
        if (!consequence(F(-d,-d,d),(Form[]){F(-1,-1,1)},(unsigned[]){(unsigned)d},1))
            return false;
    }
    /* Successful strndup checks n+1 before copying. Prove preservation
       of each free length bit by aggregate initialization and the
       accessor. This includes bit 32 without a large allocation. */
    for (unsigned bit=0;bit<sizeof(size_t)*CHAR_BIT;++bit) {
        size_t n=(size_t)1<<bit;
        ScInternEntry entry={.len=n};
        if (entry.len!=n || n+1<=entry.len) return false;
    }
    /* 1,n,k,j. Equality of entry length n and request k gives the
       stored-side extent for arbitrary compared byte j<k. */
    return consequence(F(-1,1,0,-1),(Form[]){F(0,1,-1),F(-1,0,1,-1)},
                       (unsigned[]){1,1},2);
}

/* 1,z,x,b. z is any fixed vacant bucket. distance is the unique
 * residue of z-x in [0,b). On an occupied step x!=z. Verify the
 * piecewise affine rank, including substitution x'=0 at x=b-1. */
static bool rank23(const unsigned char *w) {
    Form r[2];
    for (int behind=0;behind<2;++behind) {
        r[behind]=F(0);
        for (unsigned j=0;j<4;++j) r[behind].term[j]=(int)*w++-1;
        Form order=behind ? F(-1,-1,1) : F(-1,1,-1);
        Form pos=behind ? F(-1,1,-1,1) : order;
        Form space=behind ? order : F(-1,-1,1,1);
        /* x>z: d-1=(b-1-x)+z. x<=z: b-1-d=(b-1-z)+x. */
        Form floor=behind ? F(-1,0,-1,1) : F(-1,-1,0,1);
        Form other=behind ? F(0,1) : F(0,0,1);
        if (!consequence(behind?pos:space,(Form[]){floor,other},(unsigned[]){1,1},2) ||
            !consequence(r[behind],(Form[]){pos,F(1)},(unsigned[]){1,1},2) ||
            !consequence(F(-1,0,0,1),(Form[]){r[behind],space},(unsigned[]){1,1},2))
            return false;
        Form after=r[behind];
        after.term[0]+=after.term[2]; /* x+1 */
        if (!consequence(r[behind],(Form[]){after,F(1)},(unsigned[]){1,1},2))
            return false;
    }
    /* Before wrap x=b-1. After wrap 0<=z. For x=z the
       non-behind formula reduces to the base rank zero. */
    Form before=r[1],after=r[0];
    before.term[0]-=before.term[2];
    before.term[3]+=before.term[2];
    before.term[2]=after.term[2]=0;
    if (!consequence(before,(Form[]){after,F(1)},(unsigned[]){1,1},2) ||
        r[0].term[0] || r[0].term[3] || r[0].term[1]+r[0].term[2]) return false;

    /* Each possible capacity b=2^q. A free hash bit survives
       truncation and masking exactly below q. A free cursor bit
       plus carry decomposes as output + 2*carry'. Induction gives
       low_q(x+1) and overflow exactly when all q inputs were one. */
    for (unsigned q=0;q<32;++q) {
        uint32_t b=1u<<q,mask=b-1;
        if ((uint64_t)mask+1!=b) return false;
        for (unsigned i=0;i<64;++i) {
            uint64_t bit=UINT64_C(1)<<i;
            if (((uint32_t)bit & mask)!=(i<q ? bit : 0)) return false;
        }
        unsigned reached=1u<<3; /* carry, all lower bits one */
        for (unsigned i=0;i<q;++i) {
            unsigned next=0;
            for (unsigned t=0;t<4;++t) if (reached&(1u<<t)) {
                for (unsigned bit=0;bit<=1;++bit) {
                    unsigned sum=w[bit+2*(t&1)];
                    if (sum!=bit+(t&1)) return false;
                    unsigned all=bit && (t&2);
                    if ((sum>>1)!=all) return false;
                    next |= 1u<<((sum>>1)+2*all);
                }
            }
            reached=next;
        }
    }
    /* Check the full half-adder relation, including the high carry. */
    for (unsigned i=0;i<4;++i) if (w[i]!=((i&1)^(i>>1))+2*(i==3)) return false;
    return true;
}
