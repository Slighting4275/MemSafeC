/* Resource refinement for the accepted cursor equations. The inputs
   are initialized, privately owned vector storage, live spelling
   constructors and an exclusive, well-formed interner/arena. Unknown
   writers and failed formatting are outside the implication. */
bool services35(void);

typedef struct {Form lo,hi;} Span35;
static Span35 interval35(Form lo,Form hi,int stride){
    return (Span35){times(stride,lo),times(stride,hi)};
}
static bool apart35(Span35 a,Span35 b){
    return le(a.hi,b.lo)||le(b.hi,a.lo);
}

/* Removing the destination leaves two disjoint intervals containing
   every other initialized byte, even an interior byte of a gap cell.
   Every nonempty residual interval must be a subinterval of one of
   these, or belong to a different owner. The sole borrow of the
   destination is its own by-value read, completed before the call. */
static bool split35(Form dst,Form n,Form unread,int width){
    Span35 write=interval35(dst,next(dst),width);
    Span35 prefix=interval35(zero,dst,88);
    Span35 rest=interval35(next(dst),n,88);
    Span35 suffix=interval35(unread,n,88);
    return le(zero,dst)&&le(next(dst),unread)&&le(unread,n)&&
        eq(prefix.hi,write.lo)&&eq(write.hi,rest.lo)&&
        apart35(prefix,write)&&apart35(rest,write)&&apart35(suffix,write);
}
static void stores35(Coordinates q){
    /* The affine certificate has already been checked. Multiply only
       its accepted forms by the ABI stride, never an unchecked input. */
    Form i=cursor(q,cells,prior);
    Form n=add(next(i),tail);
    ACCEPT(split35(cells,n,next(i),88)); /* ordinary compact or self copy */
    Form u=next(cells);
    i=cursor(q,u,add(prior,trail));
    Form right=next(i);
    n=add(next(right),tail);
    Form left=prev(u);
    Span35 x=interval35(left,u,88),op=interval35(i,right,88);
    Span35 y=interval35(right,next(right),88);
    ACCEPT(split35(left,n,next(right),88));
    ACCEPT(apart35(x,op)&&apart35(x,y)&&apart35(op,y));
    ACCEPT(le(y.hi,times(88,n))&&le(x.hi,op.lo));
    ACCEPT(!split35(left,n,next(right),87));
    ACCEPT(!split35(right,n,right,88));
    /* Full ownership is returned by a temporary read. Arithmetic
       alone does not show that outstanding readers have returned. */
    for(unsigned outstanding=0;outstanding<=2;outstanding++){
        Cell31 held={1,2-outstanding},outside={1,outstanding},sum={};
        ACCEPT(join31(held,outside,&sum)&&sum.share==2);
        ACCEPT((held.share==2)==(outstanding==0));
    }
}

/* Retention of an arbitrary old entry j, 1 <= j <= count. On a miss
   entry count+1 is the sole write, after any array relocation. The
   pointer copied in the old entry designates arena bytes, never an
   entry or bucket. The miss does not make a new alias of old bytes. */
static bool entry35(Form writeIndex){
    Form j=next(cells),count=add(j,prior);
    Span35 old=interval35(j,next(j),24);
    Span35 added=interval35(writeIndex,next(writeIndex),24);
    return le(next(j),next(count)) && eq(writeIndex,next(count)) && apart35(old,added);
}
static void spellingTransport35(void){
    /* Protect the whole prefix through the old view's end. The new
       string length is independent of that end, the unused gap and
       the alignment padding. A new chunk is fresh by malloc's contract. */
    Form end=cells,used=add(end,prior),aligned=add(used,trail);
    Span35 bytes={zero,end},allocation={aligned,next(add(aligned,tail))};
    ACCEPT(le(end,used)&&le(used,aligned)&&lt(aligned,allocation.hi));
    ACCEPT(apart35(bytes,allocation));
    ACCEPT(!apart35(bytes,(Span35){zero,next(end)}));
    Form count=add(next(cells),prior);
    ACCEPT(entry35(next(count)));
    ACCEPT(!entry35(count));
    /* On the grow arm count<cap and count+1>=cap imply cap=count+1.
       realloc transports every old entry but not pointers to entries.
       In the spare arm use an independent amount of extra space. */
    Form cap=next(count),spare=add(next(cap),trail);
    ACCEPT(le(next(cap),times(2,cap))&&le(next(cap),spare));
    ACCEPT(le(times(24,next(next(cells))),times(24,cap)));
    /* During rehash, before moving key j there are j-1 occupied
       slots and at least one vacancy. j ranges up to the old count.
       A successful insert fills a vacancy without erasing any earlier
       probe prefix. The occupied-prefix induction needs no key order
       agreement between the new and old tables. */
    Form buckets=add(next(count),trail),doubled=times(2,buckets);
    ACCEPT(lt(cells,doubled)&&lt(count,doubled));
    ACCEPT(lt(times(10,next(count)),times(7,doubled)));
    /* Machine side of the same implication. In the production power
       of two family count*10 < 7*b and b <= 2^31. The guard precedes
       doubling buckets, and entry growth is only from count+1. */
    uint64_t maxBuckets=UINT64_C(1)<<31;
    uint64_t maxCount=(7*maxBuckets-1)/10;
    ACCEPT(maxCount+1<maxBuckets && 2*(maxCount+1)<=UINT32_MAX);
    ACCEPT(2*(maxCount+1)<=SIZE_MAX/24 && maxBuckets<=SIZE_MAX/4);
}
static void resources35(Coordinates q){
    ACCEPT(services35());
    stores35(q);
    spellingTransport35();
    puts("12b\tconditional resource transport\t88-byte write partition and disjoint unread suffix");
    puts("06a\tfile and arena prefix stable through interning under live origin and service premises");
    puts("open\tfull caller separation, origin initiation, formatting and prior scan constructors");
}
