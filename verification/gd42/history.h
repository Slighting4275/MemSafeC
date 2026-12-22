/* One arbitrary old ID. A prefix relates completed cuts only. Entries
 * may move. Key denotes a byte function, not a hash or an address. */
typedef struct {
    unsigned epoch,key;
    Linear id,length,count;
} Meaning;

static bool extends(Meaning a,Meaning b) {
    return a.epoch && a.epoch==b.epoch && a.key==b.key &&
        equal(a.length,b.length) && equal(a.id,b.id) &&
        le(unit,a.id) && le(a.id,a.count) && le(a.count,b.count);
}
static Meaning recall(Meaning a,Meaning mid,Meaning end) {
    check(extends(a,mid) && extends(mid,end) && extends(a,end));
    return end;
}

/* Project placement of a new ID on every old probe prefix. The barrier
 * includes the home slot and excludes the placement. No ordering of
 * unrelated hashes is assumed. Also used for the empty-to-C migration. */
static void inverse42(void) {
    unsigned keep=scalar("rehash.keep");
    for (unsigned mask=0;mask<16;mask++) {
        bool occupied=mask&1,old=mask&2,barrier=mask&4,vacancy=mask&8;
        if ((old||barrier) && !occupied) continue;
        if ((old&&barrier)||(occupied&&vacancy)) continue;
        bool after=vacancy || (occupied && keep);
        check(keep<=1 && (!old || (after&&!vacancy)) && (!barrier || after));
    }
    unsigned put=field("inverse.new",1);
    /* Pointwise inverse, including empty, old and newly placed ID.
     * 0 is empty, 1 denotes the watched ID, 2 an unrelated ID. */
    unsigned preserve=scalar("inverse.prefix");
    for (unsigned slot=0;slot<=2;slot++) for (unsigned place=0;place<2;place++) {
        if (slot && place) continue;
        unsigned next=place?put:slot*preserve;
        check((next==1)==(place || slot==1) && (next==2)==(slot==2));
    }
    /* At capacity B the first triggering count is floor((7B-1)/10).
     * Count cannot skip it. B=2^31 aborts there, before wrap. A full
     * entry table would require C=2^31-1, beyond this bound. */
    unsigned load=field("load",7),denom=field("denominator",10);
    check(sizeof(ScInternEntry)==24 && sizeof(ScSymId)==4);
    for (uint64_t b=512;b<=UINT32_MAX;b*=2) {
        uint64_t c=(load*b-1)/denom;
        check(c<b && c*denom<load*b && (c+1)*denom>=load*b &&
              c+1<(UINT32_MAX/2) && (c+1)*denom<load*(b*2));
        check(2*b-2<=UINT32_MAX && b*sizeof(ScInternEntry)<=SIZE_MAX);
        /* Mask reduction over [0,2B-2], with B a power of two:
           d<e, h+d<B<=h+e implies h+e-B < h+d since e<B. */
        check(!(b&(b-1)));
    }
    /* Hash, length and all bytes. The zero-length memcmp arm is
     * vacuous. Equal hashes with unequal bytes continue probing. */
    unsigned hit=scalar("probe.hit");
    unsigned decisions=0;
    for (unsigned p=0;p<8;p++) {
        bool accept=(p&1)&&(p&2)&&(p&4);
        if (accept) decisions|=1u<<p;
    }
    check(hit==decisions);
    field("collision.advance",!(hit&(1u<<3)));
    field("vacant.stop",1);
    field("rehash.before.lookup",78);
}

static void relocation42(void) {
    unsigned epoch=field("epoch.live",1);
    Linear id=term("prior.id",succ(x));
    Meaning a={epoch,1,id,t,term("prior.count",plus(id,y))};
    check(extends(a,a));
    /* x is id-1, y is the suffix of the old table. A miss appends
     * exactly one entry. Rebinding old entries is prefix-preserving. */
    Linear fresh=term("miss.id",succ(a.count));
    check(le(succ(id),fresh));
    term("hit.id",id);
    term("hit.count",a.count);
    field("miss.copy",105);
    term("miss.nul",a.length);
    term("entry.bytes",plus(scale(24,id),constant(24)));
    term("old.tail",plus(a.count,unit));
    for (unsigned grow=0;grow<2;grow++) {
        size_t n=grow?24:4;
        Object31 o={5,6,n,n,n,grow?8:4,grow?Entry31:Bucket31};
        View31 before=full41(o);
        Ref31 held[]={{1,1,0,1},{2,3,0,1}};
        if (grow) {
            check(!apply31(&o,(Action31){Move31,before,true,7,2*n},nullptr,0,held,2));
        } else {
            check(!apply31(&o,(Action31){Drop31,before,true,0,0},nullptr,0,held,2));
            o=(Object31){5,7,2*n,2*n,n,4,Bucket31};
        }
        check(access31(o,before,false)==Stale31);
        View31 current=before;
        current.range.event=scalar(grow?"entries.current":"buckets.current");
        check(!access31(o,current,false));
    }
    /* Composition over two arbitrary extension suffixes. A miss extends
       the old count, a hit has length zero. Epoch change has no rule. */
    Meaning mid=a;
    mid.count=term("join.count",plus(a.count,z));
    mid.key=scalar("join.old.bytes");
    check(extends(a,mid));
    Meaning end=mid;
    end.count=term("end.count",plus(a.count,plus(z,spare)));
    end.length=term("end.old.length",t);
    end.epoch=scalar("end.epoch");
    Meaning recovered=recall(a,mid,end);
    term("recall.id",recovered.id);
    field("recall.logical",recovered.key);
    field("recall.address",0);
    check(equal(at(mid.count,2,zero),a.count) && equal(at(mid.count,2,unit),fresh));
    /* Fatal OOM or a capacity abort has no recall cut. A scanner that
     * later fails retains any completed prefix, including a new ID. */
    field("fatal.return",0);
    term("failed.scan.count",mid.count);
    field("destroy.epoch",0);
}
