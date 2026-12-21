/* One arbitrary record, arbitrary other records framed by index separation.
 * Edges are FUTURE reads, including via interior pointers. In particular
 * dead data bits in an already visited descriptor do not root a cache. */
enum Role { File, Service, Input, Output, Hide, Family, Raw, Cache, Body, Child, Roles };
#define BIT(r) (1u<<(r))
typedef struct {
    Object31 object[Roles];
    unsigned roots, future, tag[Roles], edges[Roles], dispose, loans;
} Heap;
typedef struct {
    unsigned saved, moved, rename, source, retained, active, parent, scheduled, hidden;
    unsigned owners[4], event, offset, residual, roots, indirect, held;
} Plan;

static unsigned closure(const Heap *h) {
    unsigned seen=h->roots|h->future, old;
    do {
        old=seen;
        for (unsigned i=0;i<Roles;i++)
            if (seen & BIT(i)) {
                check(h->object[i].event!=0);
                seen|=h->edges[i];
            }
    } while (old!=seen);
    return seen;
}
static View31 all(Object31 o) {
    return (View31){{o.owner,o.event,0,o.extent},{1,2}};
}
static void introduce(Heap *h,unsigned role,unsigned rename) {
    check(!h->object[role].owner);
    unsigned width=role==Family?48:88;
    size_t id=role+rename;
    /* Normalize private token storage to the initialized coordinate
       and a possible spare. Whole-event release below includes both.
       Caller/service atoms are opaque and have no disposal capability. */
    h->object[role]=(Object31){id,id,role==Family?48:176,role==Family?48:0,
                                width,8,role==Family?Descriptor31:Token31};
    if (role==Service || role==Output) /* opaque initialized root point */
        h->object[role]=(Object31){id,id,1,1,1,1,Bytes31};
    if (role==Input) h->object[role].extent=h->object[role].initialized=264;
    if (role==Hide) h->object[role]=(Object31){id,id,16,0,16,8,HideNode31};
    if (role>=Family) h->dispose|=BIT(role);
    if (role!=Cache) h->roots|=BIT(role);
    else h->edges[Family]|=BIT(Cache);
}
static View31 slot(const Heap *h,unsigned role) {
    View31 v=all(h->object[role]);
    v.range.bytes=88;
    return v;
}
static void copy_value(Heap *h,unsigned from,unsigned to) {
    View31 point=slot(h,from);
    if (from==Input) point.range.start=176;
    if (h->loans & BIT(from)) point.cell.share=1;
    check(!access31(h->object[from],point,false));
    h->tag[to]=h->tag[from];
    check(!apply31(&h->object[to],(Action31){Store31,slot(h,to),false,0,0},nullptr,0,nullptr,0));
    /* File coordinates and hide links, never an address of 'from'. */
    h->edges[to]|=h->edges[from];
}
static void drop(Heap *h,unsigned r,unsigned owner,unsigned generation,unsigned offset) {
    check(h->roots & BIT(r));
    h->roots&=~BIT(r);
    unsigned seen=closure(h);
    Ref31 retained[Roles];
    size_t n=0;
    for (unsigned j=0;j<Roles;j++) if (seen & BIT(j))
        retained[n++]=all(h->object[j]).range;
    Object31 *o=&h->object[r];
    View31 ptr=all(*o);
    ptr.range.owner=owner;
    ptr.range.event=generation;
    ptr.range.start=offset;
    check(!(h->loans & BIT(r)) && (h->dispose & BIT(r)) &&
          !apply31(o,(Action31){Drop31,ptr,true,0,0},nullptr,0,retained,n));
    h->dispose&=~BIT(r);
    h->edges[r]=0;
}
static void indexed(void) {
    /* i=x, n=i+1+y. Embed the descriptor, flag and neighbouring
       record in ONE calloc. Loop continuation needs i+1..n only. */
    Linear i=term("loop.base",x);
    Linear next=term("loop.next",succ(i));
    Linear n=term("records",plus(next,y));
    Linear start=term("record.byte",scale(48,i));
    Linear cache=term("embedded.byte",plus(start,constant(16)));
    Linear flag=term("flag.byte",plus(cache,constant(24)));
    Linear extent=term("initialized",scale(48,n));
    check(equal(at(i,0,zero),zero) && equal(at(start,0,next),plus(start,constant(48))) &&
          le(succ(flag),at(start,0,next)) && le(at(start,0,next),extent));
    Linear later=term("remaining.record",plus(next,z));
    check(le(succ(flag),at(start,0,later)) && le(succ(later),at(n,1,succ(plus(z,t)))));
    check(equal(at(n,1,zero),next) &&
          equal(at(n,1,succ(y)),at(n,0,next)) && le(next,n));
    /* Immutable record coordinates even if raw storage changes.
       The only raw link during construction is its descriptor. */
    Linear data=term("raw.prefix",plus(x,y));
    check(equal(at(data,1,zero),x) && equal(at(data,1,succ(y)),succ(data)));
    Object31 o={3,3,16*88,16*88,88,8,Token31};
    unsigned event=scalar("realloc.event");
    check(!replace31(&o,all(o),true,event,32*88,nullptr,0));
    check(!access31(o,(View31){{3,event,15*88,88},{1,2}},false));
    /* General doubling schema at cap=1+x, old cell j and tail t. */
    Linear cap=succ(x),end=term("grown",scale(2,cap));
    check(le(succ(cap),end) && le(succ(z),at(cap,0,plus(z,t))));
}

static Plan strategy(Loan a) {
    Plan p={};
    p.rename=scalar("fresh");
    check(p.rename>1);
    p.source=scalar("file.event");
    check(p.source==a.file.event);
    p.retained=scalar("retained.share");
    check(p.retained==a.retained.cell.share);
    p.active=scalar("active.share");
    check(p.active==a.reader.cell.share);
    Cell31 sum;
    check(join31((Cell31){1,p.active},(Cell31){1,p.retained},&sum));
    check(scalar("returned.share")==sum.share && sum.share==2);
    check(scalar("private.ticket")==2);
    check(!scalar("extra.writer"));
    p.saved=scalar("raw.point");
    check(p.saved==176);
    p.parent=scalar("caller.roots");
    check(p.parent==(BIT(Service)|BIT(Input)|BIT(Output)));
    p.indirect=scalar("service.edges");
    check(p.indirect==BIT(File));
    p.scheduled=scalar("scheduled.edges");
    check(p.scheduled==(BIT(File)|BIT(Hide)));
    p.hidden=scalar("hide.tail");
    check(!p.hidden);
    p.held=scalar("child.loans");
    check(p.held==(BIT(Raw)|BIT(Family)));
    p.residual=scalar("outstanding");
    check(!p.residual);
    p.roots=scalar("resumed");
    check(p.roots==(p.parent|p.indirect|p.scheduled));
    for (unsigned i=0;i<4;i++) {
        static const unsigned order[]={Cache,Family,Raw,Body};
        static const char *const labels[]={"free.cache","free.family","free.raw","free.body"};
        p.owners[i]=scalar(labels[i]);
        check(p.owners[i]==order[i]+p.rename);
    }
    p.event=scalar("raw.generation");
    check(p.event==p.owners[2]);
    p.moved=scalar("current.generation");
    check(p.moved>p.rename+Child);
    p.offset=scalar("base.offset");
    check(!p.offset);
    return p;
}
enum Exit { Charge, Parsing, Enter, Publish, Scheduled };
/* Forward constructors and a backward demand at each 581..584.
   Cache shape (null or initialized) is independent of 'expanded'. */
typedef struct { Loan loan; Linear ancestor,key; unsigned member; } Return;
static Return cleanup(Loan file,const Plan *p,bool used,bool populated,enum Exit exit,bool move) {
    Heap h={};
    h.object[File]=file.file;
    for (unsigned j=Service;j<=Output;j++) introduce(&h,j,p->rename);
    check(h.roots==p->parent);
    h.edges[Service]=p->indirect;
    h.future=p->parent;
    h.tag[Input]=populated?18:1;
    h.edges[Input]=BIT(File);
    introduce(&h,Family,p->rename);
    if (used) {
        introduce(&h,Raw,p->rename);
        copy_value(&h,Input,Raw);
        if (move) {
            Object31 *raw=&h.object[Raw];
            View31 old=slot(&h,Raw);
            check(!replace31(raw,all(*raw),true,p->moved,352,nullptr,0));
            check(access31(*raw,old,false)==Stale31 && !access31(*raw,slot(&h,Raw),false));
        }
    }
    if (populated) {
        check(used && exit>=Publish);
        h.loans=p->held;
        View31 borrowed=slot(&h,Raw);
        borrowed.cell.share=1;
        check(!combine31(h.object[Raw],(View31[]){borrowed,borrowed},2));
        introduce(&h,Child,p->rename);
        copy_value(&h,Raw,Child);
        /* Single K at 593, empty child stack precludes invocation. */
        introduce(&h,Cache,p->rename);
        copy_value(&h,Child,Cache);
        drop(&h,Child,p->rename+Child,p->rename+Child,0);
        Cell31 restored;
        check(join31(borrowed.cell,borrowed.cell,&restored) && restored.share==2);
        h.loans&=~(BIT(Family)|BIT(Raw));
        check(h.loans==p->residual && !access31(h.object[Family],all(h.object[Family]),true));
    }
    if (exit==Scheduled) {
        introduce(&h,Body,p->rename);
        if (populated) copy_value(&h,Cache,Body);
        else { /* definition occurrence at 546 */
            h.tag[Body]=6; /* intercept, slope two */
            h.object[Body].initialized=88;
            h.edges[Body]=BIT(File);
        }
        introduce(&h,Hide,p->rename);
        check(!apply31(&h.object[Hide],(Action31){Store31,all(h.object[Hide]),false,0,0},nullptr,0,nullptr,0));
        h.roots&=~BIT(Hide);
        h.edges[Hide]=p->hidden;
        h.edges[Body]|=BIT(Hide);
        check(h.edges[Body]==p->scheduled);
        View31 dst=slot(&h,Input),pending=dst;
        dst.range.start=88;
        check(!apply31(&h.object[Input],(Action31){Store31,dst,false,0,0},&pending,1,nullptr,0));
        h.edges[Input]|=h.edges[Body];
        h.tag[Input]=h.tag[Body];
    }
    check(!h.loans && !access31(h.object[Family],all(h.object[Family]),false));
    if (populated) {
        check(closure(&h)&BIT(Cache));
        h.edges[Family]&=~BIT(Cache); /* last embedded read, now free argument */
        h.roots|=BIT(Cache);
        drop(&h,Cache,p->owners[0],p->owners[0],0);
    } else check(!h.object[Cache].owner && !h.edges[Family]);
    drop(&h,Family,p->owners[1],p->owners[1],0);
    if (used) drop(&h,Raw,p->owners[2],move?p->moved:p->event,p->offset);
    if (exit==Scheduled) drop(&h,Body,p->owners[3],p->owners[3],0);
    check(!h.dispose && closure(&h)==(exit==Scheduled?p->roots:(p->parent|p->indirect)));
    check(!access31(h.object[File],file.reader,false) &&
          !access31(h.object[Input],slot(&h,Input),false));
    if (exit==Scheduled) {
        View31 top=slot(&h,Input);
        top.range.start=88;
        check(!access31(h.object[Input],top,false) &&
              !access31(h.object[Hide],all(h.object[Hide]),false));
    }
    Linear extra=populated?zero:x;
    Linear origin=plus(constant(h.tag[Input]),scale(2,extra));
    return (Return){file,origin,plus(constant(9),extra),7};
}

/* Local 581 step at arbitrary i. A second distinct event represents
 * any unvisited live sibling. The future operand list is the
 * derivative of the loop, not all raw bits of the enclosing object. */
static void frame_step(const Plan *p) {
    unsigned sibling=scalar("sibling");
    check(sibling>p->moved);
    Object31 enclosing={p->owners[1],p->owners[1],96,96,48,8,Descriptor31};
    View31 current=all(enclosing),later=current;
    current.range.bytes=later.range.bytes=48;
    later.range.start=48;
    check(!combine31(enclosing,(View31[]){current,later},2));
    Object31 peer={sibling,sibling,176,88,88,8,Token31};
    unsigned target=scalar("sibling.target");
    check(target==peer.owner);
    Ref31 indirect={target,scalar("sibling.event"),88,0};
    check(live31(peer,indirect) && !access31(peer,(View31){indirect,{1,1}},false));
    /* null, reserved empty, partially initialized, full. For arbitrary
       extents the only test release31 makes of the prefix is bounds. */
    for (unsigned prefix=0;prefix<=2;prefix++) {
        Object31 o={p->owners[0],p->owners[0],176,88*prefix,88,8,Token31};
        check(!access31(enclosing,current,false));
        Ref31 refs[]={later.range,indirect};
        check(!apply31(&o,(Action31){Drop31,all(o),true,0,0},nullptr,0,refs,2));
        check(!o.owner && !access31(enclosing,later,false) && live31(peer,indirect));
    }
    Linear size=term("private.extent",scale(88,plus(x,y)));
    check(le(scale(88,x),size) && equal(at(size,1,zero),scale(88,x)));
}
