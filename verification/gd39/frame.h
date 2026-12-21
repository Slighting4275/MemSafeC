/* s pending, q survivors. A binding stores a *function* on an arbitrary
 * occurrence, never a vector of sample tokens. All indices are elements. */
typedef struct { Linear pending,slot,write,length; } Schedule;

static Schedule schedule(Linear seed) {
    /* Pending occurrence after x others, before y others. Physical
       order is reverse(R). Separation also covers the case j=0. */
    Linear j=term("pending.slot",at(seed,1,y));
    Linear s=term("vacated",succ(plus(x,y)));
    Linear cap=term("capacity",plus(succ(s),z));
    check(equal(plus(succ(j),x),s) && le(succ(j),s) && le(succ(s),cap));
    /* t pushes complete. Next survivor has spare predecessors in Q.
       Thus q=spare+1+t. Reverse copying writes once, at s+t. */
    Linear dst=term("destination",plus(s,t));
    Linear n=term("stack.length",plus(succ(dst),spare));
    check(equal(at(dst,3,zero),s) && equal(at(dst,3,succ(t)),succ(dst)));
    check(equal(plus(succ(j),plus(x,succ(plus(t,spare)))),n));
    check(le(scale(88,succ(j)),scale(88,dst)) && le(succ(dst),n));
    check(equal(at(at(n,3,zero),4,zero),succ(s)) && le(succ(s),cap));
    check(equal(at(cap,2,zero),succ(s)) && le(succ(succ(s)),at(cap,2,succ(z))));
    /* Empty R has no watched point. The same recurrence starts at 0.
       If Q is empty there is no push. The 577 write for nonempty R
       is confined to the top j=s-1 (x=0), and edits spacing only. */
    check(equal(at(j,1,zero),zero) && equal(at(s,0,zero),succ(j)));
    return (Schedule){s,j,dst,n};
}

/* GD31 point projections: retain a watched lower cell, erase intervening
 * whole cells and unused capacity. The affine separation above justifies
 * deletion and the embedding back at the original offsets. On growth,
 * first reassemble the whole allocation, with no residual slot pointer.
 * File and arena references are independent of this relocation. */
typedef struct {
    Linear parent,member,serial,definition,target;
    Object31 node;
    View31 link;
} Head;
typedef struct {
    Object31 input;
    View31 pending,top,star;
    Head head;
    Schedule schedule;
    Loan source;
} Frame;
typedef struct { Frame one,spare_slot,renewed; } Returns;

static Frame partition(Loan file,Schedule s) {
    begin("partition");
    unsigned descriptor=number(), pending=number(),write=number();
    unsigned parent=number(),child=number();
    literal("\n");
    Cell31 full;
    check(descriptor==2 && pending==2 && write==2 && parent==file.retained.cell.share &&
          child==file.reader.cell.share && join31(file.retained.cell,file.reader.cell,&full) &&
          full.share==2 && !combine31(file.file,(View31[]){file.retained,file.reader},2));
    Frame f={.input={2,2,176,176,88,8,Token31},.pending={{2,2,0,88},{1,pending}},
             .top={{2,2,88,88},{2,write}},.schedule=s,.source=file};
    check(!combine31(f.input,(View31[]){f.pending,f.top},2));
    return f;
}

/* Zero survivors, nonempty R. The point at its head now needs the
 * write ticket. Cell value 1/2 encodes the same payload, space off/on.
 * Neither of the other points in the partition is written. */
static void empty_edit(Frame initial) {
    begin("space");
    for (unsigned prior=0;prior<2;prior++) for (unsigned name=0;name<2;name++) {
        Frame f=initial;
        unsigned result=number();
        check(result==(prior|name));
        f.pending.cell.value=1+prior;
        check(!access31(f.input,f.pending,false));
        f.pending.cell.value=1+result;
        Ref31 source=f.source.reader.range;
        check(!apply31(&f.input,(Action31){.op=Store31,.operand=f.pending},nullptr,0,&source,1));
        check(!access31(f.source.file,f.source.reader,false));
    }
    literal("\n");
}

/* x names already expanded. A link stores the pair (member,parent).
 * Serial 0 is null. Serial k+1 identifies the arena cell introduced
 * by expansion k, separate from the carried token slot. */
static Head construct(Linear id,Linear ordinal) {
    Head h={.node={5,5,16,0,16,8,HideNode31},.link={{5,5,0,16},{1,2}}};
    h.parent=term("hide.parent",x);
    h.member=term("hide.member",id);
    h.serial=term("hide.cons",succ(h.parent));
    check(equal(at(h.parent,0,zero),zero) && equal(at(h.parent,0,succ(x)),h.serial));
    check(!apply31(&h.node,(Action31){.op=Store31,.operand=h.link},nullptr,0,nullptr,0));
    /* 480 has null hide, so at 572 union takes no iterations. */
    begin("union");
    check(number()==0 && number()==0); /* b depth and pending depth */
    literal("\n");
    h.definition=term("rhs.rank",plus(ordinal,y)); /* y=first line bonus */
    h.target=term("rhs.id",at(id,0,succ(x)));
    Linear earlier=succ(plus(t,z));
    check(le(succ(at(h.member,0,t)),at(h.member,0,earlier)) &&
          le(succ(h.member),h.target) && equal(at(h.member,0,succ(x)),h.target));
    return h;
}

static Frame refill(Frame f,Head h) {
    /* 593 decreased len. The last body value is scheduled first.
       The term with the definition and new link replaces the name. */
    check(!access31(f.input,f.top,false) && !access31(h.node,h.link,false));
    f.head=h;
    f.top.cell.value=3;
    Ref31 deps[]={f.source.reader.range,h.link.range};
    check(!apply31(&f.input,(Action31){.op=Store31,.operand=f.top},&f.pending,1,deps,2));
    return f;
}

static Frame push_star(Frame f,unsigned factor,unsigned event) {
    View31 all={{2,2,0,176},{1,2}};
    Ref31 deps[]={f.source.reader.range,f.head.link.range};
    if (factor==1) {
        check(f.input.extent==264 && event==f.input.event);
    } else {
        check(factor==2 && event==6 && SIZE_MAX/88/factor*factor<=SIZE_MAX/88);
        check(!replace31(&f.input,all,true,event,176*factor,deps,2));
        check(access31(f.input,f.pending,false)==Stale31 && access31(f.input,f.top,false)==Stale31);
        f.pending.range.event=f.top.range.event=event;
    }
    f.star=(View31){{2,event,176,88},{4,2}};
    check(!apply31(&f.input,(Action31){.op=Store31,.operand=f.star},
                   (View31[]){f.pending,f.top},2,deps,2));
    return f;
}

/* 581 is vacuous, 582 and 583 free null. Failure before 579 has
 * neither a scheduled occurrence nor the newly constructed hide.
 * At 584 only the fresh body may be retired. */
static Frame cleanup(Frame f,unsigned body,unsigned written,bool ok) {
    Object31 local={3,3,16*88,written*88,88,8,Token31};
    Ref31 kept[]={f.source.reader.range,f.pending.range,f.top.range,f.head.link.range,f.star.range};
    if (written) {
        View31 all={{body,3,0,16*88},{1,2}};
        check(!apply31(&local,(Action31){.op=Drop31,.operand=all,.authority=true},
                       nullptr,0,kept,ok?3+written:2));
        check(!local.owner);
    }
    check(!access31(f.input,f.pending,false) && !access31(f.source.file,f.source.reader,false));
    check(f.pending.cell.value==1 && f.top.cell.value==(ok?3u:2u));
    if (ok) {
        check(!access31(f.head.node,f.head.link,false));
        check(!combine31(f.input,(View31[]){f.pending,f.top,f.star},1+written));
    } else check(!f.head.node.owner);
    restore(f.source);
    return f;
}
static Returns transition(Loan a,Schedule s,Linear id,Linear token) {
    Frame before=partition(a,s), slack=before;
    empty_edit(before);
    slack.input.extent+=88;
    Head h=construct(id,token);
    Frame one=refill(before,h);
    begin("renew");
    unsigned factor=number(),event=number();
    literal("\n");
    Frame two=push_star(one,factor,event), fit=push_star(refill(slack,h),1,2);
    begin("cleanup");
    check(number()==0 && number()==0 && number()==0);
    unsigned body=number();
    literal("\n");
    cleanup(before,body,0,false);
    cleanup(before,body,1,false);
    Returns out={cleanup(one,body,1,true),cleanup(fit,body,2,true),cleanup(two,body,2,true)};
    begin("owner");
    check(number()==out.one.source.reader.range.owner && number()==out.one.source.reader.range.event &&
          number()==out.one.input.owner && number()==out.one.input.event &&
          number()==out.spare_slot.pending.range.event && number()==out.renewed.pending.range.event);
    literal("\n");
    return out;
}
