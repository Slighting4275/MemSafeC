/* n=x+1 distinct unary identity definitions, y extra bytes in
 * their names, K(x) x ## R, F0(...Fn-1(K(L))...). L=w followed
 * by z identifier continuations, R starts with z and has t further
 * continuations. Require L,R,LR ordinary non-keyword identifiers,
 * LR not a macro. One LF per line. */
static Text42 route42(Checked41 old) {
    Loan a=old.frame.source;
    directive(true);
    Linear n=term("wrappers",succ(x));
    Linear def=term("definition.bytes",plus(scale(15,n),y));
    Linear tok=term("definition.tokens",scale(7,n));
    check(equal(at(def,0,succ(x)),plus(def,constant(15))) &&
          equal(at(tok,0,succ(x)),plus(tok,constant(7))));
    Linear l=term("left.length",succ(z)),r=term("right.length",succ(t));
    Linear op=term("paste.byte",plus(def,constant(offsets[Paste])));
    Linear rhs=term("right.byte",plus(def,constant(offsets[Right])));
    Linear opened=plus(scale(2,n),y);
    Linear call=term("call.byte",plus(plus(def,plus(constant(offsets[Call]),t)),opened));
    Linear lhs=term("left.byte",succ(succ(call)));
    Linear size=term("source.end",plus(plus(lhs,l),succ(succ(n))));
    check(equal(plus(op,constant(3)),rhs) && le(plus(rhs,r),call));
    Linear invoke=term("call.ordinal",plus(plus(tok,constant(Call)),scale(2,n)));
    Linear arg=term("left.ordinal",succ(succ(invoke)));
    Linear tail=term("right.ordinal",plus(tok,constant(Right)));
    Occurrence left=emit(&old.lexer,a,size,Name26,arg,lhs,l,4);
    Occurrence right=emit(&old.lexer,a,size,Name26,tail,rhs,r,2);
    Linear raw=term("outer.raw",plus(constant(4),scale(3,x)));
    Linear rank=term("outer.watched",scale(2,n));
    Linear below=term("outer.top",succ(n));
    check(equal(at(raw,0,zero),constant(4)) && equal(at(raw,0,succ(x)),plus(raw,constant(3))));
    check(equal(plus(succ(rank),below),succ(raw)));
    field("outer.start",0);
    Linear window=plus(raw,constant(3));
    Occurrence watched=collect(a,left,succ(tail),size,window,rank,below,succ(below),
                               old.seed,left.bytes);
    check(equal(watched.lexeme,left.lexeme) && equal(watched.offset,left.offset));
    /* Every nested 590 seed seals the current interior. The final
     * four tokens have window K ( L ), so the closing token is below L. */
    Linear last=constant((int)field("inner.top",1));
    Occurrence selected=collect(a,watched,invoke,size,constant(4),zero,last,succ(last),
                                old.seed,watched.bytes);
    field("inner.start",0);
    field("inner.count",1);
    field("first.read",408);
    field("raw.read",520);
    bool adjacent=Use+1==Paste && offsets[Paste]>offsets[Use];
    field("cache.K",!adjacent);
    field("left.site",adjacent?536:0);
    field("operator.site",546);
    field("right.site",Right==Paste+1?546:0);
    field("fold",561);
    Linear cost=term("cost",plus(scale(2,n),constant(4)));
    check(equal(at(cost,0,zero),constant(6)) && equal(at(cost,0,succ(x)),succ(succ(cost))));
    term("active.loans",n);
    check(old.domain&RawKey41); /* contrast only */
    term("after.loans",zero); /* GD41's resumed K after the last wrapper */
    Text42 result=concatenate(selected,right);
    result.operator=op; result.rank=plus(tok,constant(Paste)); result.call=call;
    return result;
}

/* Induction on a stack extension. Classify one arbitrary location
 * by whether it belongs to the old prefix, the top hole or shared
 * immutable bytes. Ticket transport is global, not one pair per frame. */
static void lift42(Contract c,Durable d,Text42 text) {
    Linear base=term("stack.empty",zero),step=term("stack.step",succ(x));
    check(equal(at(step,0,base),unit));
    Linear held=term("held.index",y),depth=term("held.depth",succ(plus(y,z)));
    check(le(succ(held),depth) && le(succ(depth),at(step,0,depth)));
    Cell31 a={1,field("held.share",1)},b={1,field("current.share",usable42(d))},sum;
    check(join31(a,b,&sum) && sum.share==2);
    unsigned old=scalar("older.share");
    check(join31(sum,(Cell31){1,old},&sum));
    field("older.writes",0);
    term("field.byte",c.hole.field);
    term("raw.event",c.hole.raw);
    Linear child=term("IH.size",c.child_size);
    Linear parent=term("IH.parent",c.parent_size);
    check(le(succ(child),parent));
    unsigned seed=field("IH.base",1);
    Linear size=term("IH.success",plus(step,constant((int)seed)));
    check(equal(at(size,0,succ(x)),succ(size)));
    /* Empty lhs and rhs hide heads. Copy along 572 prepends each
     * distinct old member to the fresh wrapper tail. */
    Linear op=term("result.operator",plus(scale(15,step),plus(y,constant(15))));
    Linear span=term("result.call",plus(scale(17,step),plus(scale(2,y),plus(t,constant(20)))));
    Linear id=term("result.sym",at(d.fact.id,0,plus(step,plus(constant(11),spare))));
    check(equal(op,text.operator) && equal(span,text.call) && equal(text.length,d.fact.length));
    check(le(unit,id) && le(succ(succ(op)),span));
    begin("result.flags"); /* BOL, space, paste, offset-high, length-high */
    check(number()==1 && number()==1 && !number() && !number() && !number());
    literal("\n");
    field("K.space",0);
    field("inner.space",0);
    field("wrapper.space",1); /* outermost only */
    term("wrapper.hide",size);
    field("intersection",0);
    field("hide.new",564);
    field("hide.copy",572);
    field("schedule",579);
    field("append",600);
    /* Carry the operator provenance as the file projection. Its file
     * loan is distinct from the generated key and arena points. */
    Occurrence operator={text.rank,op,constant(2),c.source.reader.range,1};
    Word41 item={.source=593,.access=1,.occurrence=operator,.span=span,.hide=unit};
    Word41 one=close41(c,push41(item,zero,zero,true),zero,zero,Success);
    check(equal(one.occurrence.lexeme,text.rank) && equal(one.occurrence.offset,op) &&
          equal(one.span,span) && equal(one.hide,unit) && usable42(d));
    Word41 lifted=one;
    lifted.dispose=0;
    lifted.hide=step; /* arbitrary nonempty prior history */
    lifted=close41(c,push41(lifted,zero,zero,true),zero,zero,Success);
    check(lifted.access && lifted.dispose && equal(succ(lifted.hide),size) &&
          equal(lifted.occurrence.lexeme,item.occurrence.lexeme) && equal(lifted.span,item.span));
    term("cache.rank",one.rank);
    term("cache.event",one.event);
    field("cache.access",one.access);
    field("cache.copy",one.access?534:0);
    field("cache.disposal",one.dispose?581:0);
    check(usable42(d)==1);
    Word41 failed=close41(c,push41(item,succ(x),succ(spare),false),succ(x),spare,Failure);
    Word41 grown=close41(c,push41(item,succ(x),succ(spare),true),succ(x),succ(spare),Failure);
    check(equal(grown.event,succ(failed.event)) && equal(grown.len,failed.len) && !grown.access);
    field("failed.access",failed.access);
    field("failed.dispose",failed.dispose);
    term("failed.prefix",failed.len);
}

/* A service step on an arbitrary collected point. Count extension is
 * allowed; earlier ID, bytes, interval, epoch and holder are fixed.
 * A move of the raw container transports the point to its current
 * generation, without moving the referred spelling. */
static void preserve42(Durable d) {
    Linear start=term("sequence.empty",zero),next=term("sequence.step",succ(x));
    check(equal(at(next,0,start),unit) && equal(at(next,0,succ(x)),succ(next)));
    Meaning now=d.fact;
    now.count=term("service.count",plus(d.fact.count,spare));
    now.id=term("service.old",d.fact.id);
    now.length=term("service.old.length",d.fact.length);
    check(equal(at(now.count,4,zero),d.fact.count) &&
          equal(at(now.count,4,succ(spare)),succ(now.count)));
    Meaning again=recall(d.fact,d.fact,now);
    field("service.owner",Canon);
    field("service.read",usable42(d));
    /* A separate universal slot binder. Neither index substitutes into
     * the frozen query parameters. Instantiate it explicitly below. */
    Linear j=term("collected.rank",y),first=term("collected.start",x);
    Linear q=term("collected.slot",plus(first,j));
    term("collected.order",q);
    field("collected.live",1);
    term("collected.generated",again.id);
    term("consumer.slot",q);
    field("consumer.read",usable42(d));
    field("consumer.length",292);
    field("consumer.lookup",293);
    check(usable42(d)==1);
}

/* B(a,b) b a ## t. At entry its replacement input is B ( G , K
 * ( foo ) ), G the earlier generated name. Model the two disjoint
 * record intervals and the old raw point through b's nested writer.
 * Premises include the actual scheduled word and the service frame. */
static void sibling42(Durable d,Contract c) {
    unsigned first=field("B.start",0);
    unsigned second=field("B.next",first+1);
    unsigned raw=field("B.raw",second+4);
    unsigned pos=field("B.slot",first);
    check(pos<second && second<raw);
    Linear hole=term("B.hole",at(c.hole.field,1,unit));
    check(le(constant(48),hole) && le(plus(hole,constant(24)),constant(96)));
    /* The same shared M tail is on the inserted name and closing
     * parenthesis. B has not yet built its own post-fold hide. */
    Link41 m=cons41(c.base+50,1,(Link41){});
    Link41 k=cons41(c.base+51,2,m);
    Link41 newer=cons41(c.base+52,2,m);
    check(k.tail==newer.tail && k.cell.owner!=newer.cell.owner);
    field("B.hide.same.tail",k.tail==m.cell.owner);
    field("B.hide.same.head",k.cell.owner==newer.cell.owner);
    unsigned raw_value=field("B.occurrence",1);
    Object31 slot={c.base+53,c.base+53,88*raw,88*raw,88,8,Token31};
    View31 watched={{slot.owner,slot.event,88*pos,88},{raw_value,1}};
    View31 input={{slot.owner,slot.event,88*second,88*4},{2,1}};
    check(!combine31(slot,(View31[]){watched,input},2));
    check(watched.range.start+88<=input.range.start);
    /* Replay the service join on a free old ID j with no suffix.
     * Distinct prelexed names in B are followed by the G insertion.
     * Additional trailing identifiers can force either growth here. */
    begin("B.writers");
    const unsigned pre[]={16,254,356};
    for (unsigned i=0;i<3;i++) {
        Shape42 s={0,256,512};
        while (s.count<pre[i]) query42(&s,0);
        unsigned old=query42(&s,0);
        check(query42(&s,old)==old);
        unsigned e=s.entries,b=s.buckets;
        unsigned next=query42(&s,0);
        check(query42(&s,next)==next && next==old+1);
        check(number()==old && number()==next && number()==(s.entries!=e) &&
              number()==(s.buckets!=b));
        Meaning collected=d.fact;
        collected.id=at(d.fact.id,0,constant((int)pre[i]));
        collected.count=at(at(d.fact.count,1,zero),0,constant((int)pre[i]));
        Meaning after=collected;
        after.count=constant((int)s.count);
        check(extends(collected,after) && equal(collected.id,constant((int)old)));
        check(!access31(slot,watched,false) && !access31(k.cell,full41(k.cell),false));
        check(usable42(d)==1);
    }
    literal("\n");
    field("B.read",pos);
    field("B.copy",watched.cell.value);
    field("B.publish",536);
    field("B.fold.left",1); /* b already supplied slot zero */
    field("B.lookup",293);
}
