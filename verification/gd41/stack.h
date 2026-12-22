/* One cut of the continuation induction. Project at ANY waiting lender
 * and at the current expansion. Old is the union of strictly older closed
 * frames. Service includes the stable source, dictionary and arena. */
enum Region41 {
    Old, Service, Source, Nodes, Pending, Family, Raw, Destination,
    Input, Inner, Collected, Expanded, Body, Count41
};
#define B(r) (1u<<(r))
typedef struct {
    unsigned roots, edges[Count41], rights;
    Object31 obj[Count41];
} Cut;

static unsigned reachable(const Cut *h, unsigned roots) {
    unsigned last;
    do {
        last=roots;
        for (unsigned i=0;i<Count41;i++) if (roots&B(i)) roots|=h->edges[i];
    } while (last!=roots);
    return roots;
}

static View31 full41(Object31 o) {
    return (View31){{o.owner,o.event,0,o.extent},{1,2}};
}

static void create41(Cut *h,unsigned r,unsigned base) {
    check(!h->obj[r].owner && !(h->rights&B(r)));
    unsigned id=base+r;
    /* One arbitrary record or token, in the GD31 point projection. */
    bool record=r==Family || r==Inner;
    unsigned n=record?48:88;
    h->obj[r]=(Object31){id,id,n,n,n,8,record?Descriptor31:Token31};
    h->rights|=B(r);
    if (r==Destination || r==Expanded) h->edges[r==Destination?Family:Inner]|=B(r);
    else h->roots|=B(r);
}

static void dispose41(Cut *h,unsigned r) {
    if (r==Destination || r==Expanded) {
        unsigned f=r==Destination?Family:Inner;
        check(h->edges[f]&B(r));
        check(access31(h->obj[f],full41(h->obj[f]),false)==Good31);
        h->edges[f]&=~B(r); /* last field read, before free */
    } else {
        check(h->roots&B(r));
        h->roots&=~B(r);
    }
    Ref31 refs[Count41];
    unsigned used=0, seen=reachable(h,h->roots);
    for (unsigned i=0;i<Count41;i++) if (seen&B(i)) {
        check(h->obj[i].owner);
        refs[used++]=full41(h->obj[i]).range;
    }
    Object31 *o=&h->obj[r];
    check(!(seen&B(r)) && h->rights&B(r));
    check(!apply31(o,(Action31){Drop31,full41(*o),true,0,0},nullptr,0,refs,used));
    h->rights&=~B(r);
    h->edges[r]=0;
}

/* Read the inner cut through a total renaming. Old denotes the closed
 * part of the still-live predecessor, not a fresh source or arena. */
static unsigned write41(Cut *,unsigned,unsigned,unsigned);
static void descend41(Cut *h,unsigned common,unsigned suspended,unsigned frame,
                      unsigned raw,unsigned out,unsigned pending,unsigned operation) {
    unsigned private=B(frame)|B(raw)|B(out);
    check(!(suspended&private) && (suspended&B(pending)));
    check(!(reachable(h,suspended)&private));
    Cut sub={.roots=B(Old)|B(Pending)|B(Service)|B(Family)|B(Raw)};
    unsigned map[]={Old,Service,Source,Nodes,pending,frame,raw,out};
    for (unsigned i=0;i<=Destination;i++) {
        sub.obj[i]=h->obj[map[i]];
        if (i!=Destination) check(sub.obj[i].owner);
        for (unsigned j=0;j<i;j++) check(sub.obj[i].owner!=sub.obj[j].owner);
        sub.edges[i]=h->edges[map[i]];
    }
    unsigned pack=suspended&~(B(pending)|common|B(Service));
    check((pack&(B(Old)|B(Pending)|B(Family)|B(Raw)))==(B(Old)|B(Pending)|B(Family)|B(Raw)));
    unsigned outgoing=0;
    Object31 saved[Count41];
    for (unsigned i=0;i<Count41;i++) if (pack&B(i)) {
        saved[i]=h->obj[i];
        outgoing|=h->edges[i]&~pack;
    }
    check(outgoing==common && reachable(h,pack)==(pack|common));
    sub.edges[Old]=outgoing;
    check(!sub.edges[Family] && sub.edges[Raw]==common && sub.edges[Pending]==common);
    check(reachable(&sub,sub.roots)==(B(Destination)-1));
    check(reachable(&sub,B(Service))== (B(Service)|common));
    /* Apply the same local rule to the smaller call: no emissions,
     * first emission, or the induction step from a populated prefix. */
    sub.rights=B(Family)|B(Raw);
    unsigned base=(unsigned)h->obj[frame].owner-frame+out-Destination;
    if (operation) {
        if (operation>1) {
            create41(&sub,Destination,base);
            sub.edges[Destination]=common;
            if (operation==2) sub.obj[Destination].extent=176;
        }
        check(write41(&sub,base,operation==3?2:1,common)==operation);
        check(reachable(&sub,sub.roots)==(B(Input)-1));
        check(sub.edges[Family]==B(Destination));
        h->obj[out]=sub.obj[Destination];
        h->edges[frame]=B(out);
        h->edges[out]=sub.edges[Destination];
        h->rights|=B(out);
    }
    check(reachable(h,suspended)==suspended);
    for (unsigned i=0;i<Count41;i++) if (pack&B(i))
        check(saved[i].owner==h->obj[i].owner && saved[i].event==h->obj[i].event);
}

/* Normalize the newly written point, plus at most one arbitrary old
 * point. Each incoming reference still observable across realloc must
 * be reachable after removal of the single field being rewritten. */
static unsigned write41(Cut *h,unsigned base,unsigned emission,unsigned tokens) {
    Object31 *v=&h->obj[Destination];
    bool occupied=v->owner!=0;
    if (!occupied) {
        create41(h,Destination,base);
        v->initialized=0;
    }
    check((h->rights&B(Destination)) && h->edges[Family]==B(Destination));
    if (emission==2) {
        View31 prior=full41(*v);
        h->edges[Family]=0;
        unsigned seen=reachable(h,h->roots);
        Ref31 live[Count41];
        size_t used=0;
        for (unsigned i=0;i<Count41;i++) if (seen&B(i)) live[used++]=full41(h->obj[i]).range;
        check(!replace31(v,prior,true,base+Count41,176,live,used));
        check(access31(*v,prior,false)==Stale31);
        h->edges[Family]=B(Destination);
    }
    View31 last={{v->owner,v->event,v->initialized,88},{2,2}};
    check(!apply31(v,(Action31){Store31,last,false,0,0},nullptr,0,nullptr,0));
    h->edges[Destination]=tokens;
    check(!access31(*v,full41(*v),false) && h->edges[Family]==B(Destination));
    check(v->event==(emission==2?base+Count41:base+Destination));
    return !occupied?1:emission==2?3:2;
}

/* Production introduces addresses only at these private stores. A
 * copied token has numeric dependencies and possibly an arena head.
 * The descriptor edges are installed separately by allocation. */
static unsigned retire41(Loan loan,unsigned base) {
    unsigned transport=0;
    unsigned saved=field("caller.roots",B(Old)|B(Service)|B(Pending));
    unsigned common=field("shared.links",B(Source)|B(Nodes));
    unsigned tokens=field("value.links",common);
    unsigned raw=field("selection.520",B(Raw));
    unsigned child=field("params.414",raw|B(Family)|B(Service));
    unsigned pushed=field("push.600",B(Family)|B(Destination));
    unsigned nested=field("params.598",B(Input)|B(Service)|tokens);
    unsigned inner=field("params.nested",B(Inner)|B(Collected)|B(Service));
    unsigned slot=field("slot.edge",B(Expanded));
    unsigned retired=field("after.603",saved|B(Family)|B(Raw)|common);
    unsigned order[4];
    begin("retire.order");
    for (unsigned i=0;i<4;i++) {
        static const unsigned expected[]={Expanded,Inner,Collected,Body};
        order[i]=number();
        check(order[i]==expected[i]);
    }
    literal("\n");
    /* Shape product over returning nested calls. Includes null data,
     * full/partial results, no schedule and scheduled survivors. */
    unsigned frame=field("map.family",Inner), data=field("map.raw",Collected);
    unsigned out=field("map.output",Expanded), pending=field("map.pending",Input);
    field("older.private",0);
    field("inner.escapes",0);
    field("retained.520",raw);
    for (unsigned mask=0;mask<16;mask++) for (unsigned emission=0;emission<3;emission++) {
        if (emission==2 && !(mask&1)) continue;
        Cut h={.roots=saved};
        h.obj[Source]=loan.file;
        for (unsigned r=Old;r<=Pending;r++) if (r!=Source) {
            h.obj[r]=(Object31){base+r,base+r,1,1,1,1,Bytes31};
            if (r!=Nodes) h.edges[r]=common;
        }
        create41(&h,Family,base);
        create41(&h,Raw,base);
        h.edges[Raw]=tokens;
        if (mask&1) {
            create41(&h,Destination,base);
            if (emission==1) h.obj[Destination].extent=176;
            h.edges[Destination]=tokens;
            check(reachable(&h,child)==(child|common|B(Destination)));
            check((pushed&~reachable(&h,child))==0);
        }
        create41(&h,Input,base);
        h.edges[Input]=tokens;
        unsigned suspended=reachable(&h,h.roots|child|raw);
        check(reachable(&h,nested)==(nested|common));
        create41(&h,Inner,base);
        if (mask&2) { create41(&h,Collected,base); h.edges[Collected]=tokens; }
        if (mask&4) {
            if (mask&2) descend41(&h,common,suspended,frame,data,out,pending,1);
            else create41(&h,Expanded,base);
            h.edges[Expanded]=tokens;
            check(h.edges[Inner]==slot);
            if (mask&2) check(reachable(&h,inner)==(inner|slot|common));
        }
        if (mask&8) { create41(&h,Body,base); h.edges[Body]=tokens; }
        for (unsigned i=0;i<4;i++) {
            if (h.obj[order[i]].owner) dispose41(&h,order[i]);
            check((reachable(&h,h.roots)&suspended)==suspended);
        }
        check(reachable(&h,h.roots)==suspended);
        if (emission) transport|=B(write41(&h,base,emission,tokens));
        dispose41(&h,Input);
        check(reachable(&h,h.roots)==(retired|((mask&1)||emission?B(Destination):0)));
        /* Rejoining the two readers does not end the caller's 520
         * designator. It expires on overwrite or on false return. */
        Object31 r=h.obj[Raw];
        Ref31 interior={r.owner,r.event,8,1};
        check(release31(r,true,full41(r),&interior,1)==Escape31);
        if ((mask&1)||emission) dispose41(&h,Destination);
        dispose41(&h,Family);
        dispose41(&h,Raw);
        check(!h.rights && reachable(&h,h.roots)==(saved|common));
    }
    return transport;
}

/* Split a record into the complement of [48i+16,48i+40) and
 * that same-event field. The family right is never split. */
static void partition41(Loan a) {
    Linear index=term("index",x), records=term("count",succ(plus(x,y)));
    Linear start=scale(48,index), end=plus(start,constant(48));
    Linear hole=term("field",plus(start,constant(16)));
    Linear flag=term("mark",plus(hole,constant(24)));
    check(le(succ(flag),end) && le(end,scale(48,records)));
    Linear other=term("sibling",scale(48,succ(plus(x,z))));
    check(le(end,other) && le(plus(other,constant(48)),scale(48,at(records,1,succ(plus(z,t))))));
    /* Other ordering by exchanging the indices. At the selected
     * index the three adjacent 8-byte fields end exactly at mark. */
    for (int j=0;j<3;j++) check(le(plus(hole,constant(8*(j+1))),flag));
    unsigned family=field("calloc.owner",554);
    unsigned generation=field("calloc.live",1);
    field("calloc.initialized",48);
    field("field.owner",family);
    field("field.event",generation);
    field("field.dispose",0);
    unsigned active=field("borrow.write",2);
    unsigned lender=field("suspended.write",0);
    Cell31 total;
    check(join31((Cell31){1,lender},(Cell31){1,active},&total) && total.share==2);
    field("ancestor.write",0);
    field("family.freeze",1);
    field("family.right",1);
    field("sibling.write",0);
    unsigned held=field("raw.held",1);
    unsigned read=field("raw.read",1);
    check(join31((Cell31){7,held},(Cell31){7,read},&total) && total.share==2);
    field("source.held",a.retained.cell.share);
    field("source.active",a.reader.cell.share);
    field("source.older",0);
    restore(a);
}

/* Newly entered expansion starts at null. Given an arbitrary emitted
 * word of size n, witness every prior i and the new element n. The
 * generation step rebinds ALL older slots at unchanged logical rank. */
static void append41(void) {
    Linear n=term("prefix",succ(plus(x,y)));
    Linear i=term("kept.rank",x);
    Linear next=term("emit.rank",n);
    Linear extent=term("emit.end",scale(88,succ(n)));
    check(le(scale(88,succ(i)),scale(88,next)));
    check(equal(at(n,1,succ(y)),succ(n)) && le(extent,scale(176,n)));
    Linear capacity=term("spare.capacity",succ(plus(n,z)));
    check(le(extent,scale(88,capacity)));
    Linear g=term("event.in",succ(t));
    term("spare.event",g);
    Linear renewed=term("full.event",succ(g));
    term("retained.event",renewed);
    check(equal(at(g,3,succ(t)),renewed));
    field("first.capacity",16);
    field("zero.length",0);
    field("replacement.readers",0);
    field("append.site",600);
    Linear emitted=term("emissions",x);
    check(equal(at(emitted,0,zero),zero));
    term("after.emit",succ(emitted));
    term("after.macro",emitted);
    term("on.failure",emitted);
    term("consumer.rank",i);
    field("element.parent",593);
    /* One retained slot at an arbitrary position. Normalize first
     * allocation and doubling to one occupied point and the new point. */
    Object31 vec={3,1,88,88,88,8,Token31};
    View31 old=full41(vec);
    check(!replace31(&vec,old,true,2,176,nullptr,0));
    check(access31(vec,old,false)==Stale31);
    old.range.event=vec.event;
    View31 dst={{3,2,88,88},{2,2}};
    check(!apply31(&vec,(Action31){Store31,dst,false,0,0},&old,1,nullptr,0));
    check(vec.initialized==176 && !access31(vec,old,false));
}
