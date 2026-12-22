/* A segment expression denotes the function (parent occurrence, index)
 * on [0,length). This is stronger than equality of any sampled bytes. */
typedef struct { Linear first,length,parent; } Segment;
typedef struct { Segment left,right; Linear length,operator,rank,call; } Text42;
static Text42 concatenate(Occurrence left,Occurrence right) {
    Segment l={term("dst.left",zero),left.length,term("origin.left",left.lexeme)};
    Segment r={term("dst.right",plus(l.first,l.length)),right.length,
               term("origin.right",right.lexeme)};
    Linear end=term("sentinel",plus(r.first,r.length));
    Linear allocation=term("allocation",succ(end));
    check(le(unit,l.length) && le(unit,r.length) && equal(end,plus(left.length,right.length)));
    check(le(succ(end),allocation) && le(succ(right.lexeme),left.lexeme));
    /* 315: only the false edge of a>M evaluates M-a. Express M as
     * a+b+room on success. The failure splits are a=M+1+u or
     * M=a+r, b=r+1+u. No unchecked sum occurs on either failure. */
    unsigned power=field("limit.power",20);
    size_t maximum=(size_t)1<<power;
    check(maximum<SIZE_MAX && maximum<UINT32_MAX && maximum==1048576);
    Linear limit=term("limit.split",plus(end,spare));
    check(le(l.length,end) && le(end,limit));
    term("reject.first",succ(plus(x,y)));
    term("reject.second",succ(plus(t,y)));
    field("reject.write",0);
    term("copy.320",l.length);
    term("copy.321",r.length);
    field("copy.322",0);
    /* At any prefix j of the identifier, inclusive start 0, the next
     * character is a continuation iff j<N. Both segments are names in
     * the restricted grammar. EOF is emitted at N, not at N+1. */
    Linear j=term("scan.index",x),size=term("scan.more",succ(plus(x,y)));
    check(le(succ(j),size) && equal(at(size,1,zero),succ(j)));
    term("scan.end",end);
    term("scan.length",end);
    term("scan.eof",end);
    field("scan.slots",2);
    field("scan.kind",SC_TOK_IDENT);
    field("scan.errors",0);
    field("scan.trailing",0);
    return (Text42){.left=l,.right=r,.length=end};
}

/* Points of disjoint allocations. Every currently needed pointer in
 * the restricted scanner is either a last-use local or one of these
 * typed edges. Slot, entry and file values are tracked separately.
 * Dead locals are never traversed. */
enum Node42 { Canon, Copy, Text, Path, Lines, Files, Vector, Outer, Entries, Dump, Nodes42 };
typedef struct {
    Object31 object[Nodes42];
    Cell31 values[Nodes42];
    unsigned rights,roots,edge[Nodes42];
} Scan42;
static void make42(Scan42 *s,unsigned r,unsigned base,unsigned value) {
    check(!s->object[r].owner);
    unsigned id=base+r;
    s->object[r]=(Object31){id,id,1,0,1,1,Bytes31};
    Object31 *o=&s->object[r];
    View31 store=full41(*o);
    store.cell.value=value;
    check(!apply31(o,(Action31){.op=Store31,.operand=store},nullptr,0,nullptr,0));
    s->values[r]=store.cell;
    s->rights|=B(r);
}
static unsigned read42(const Scan42 *s,unsigned r,unsigned share) {
    check(r<Nodes42);
    Object31 o=s->object[r];
    View31 view=full41(o);
    view.cell=s->values[r];
    check(share<=view.cell.share);
    view.cell.share=share;
    check(!access31(o,view,false));
    return view.cell.value;
}
static unsigned closure42(const Scan42 *s) {
    unsigned roots=s->roots,last;
    do {
        last=roots;
        for (unsigned i=0;i<Nodes42;i++) if (roots&B(i)) roots|=s->edge[i];
    } while (last!=roots);
    return roots;
}
static void retire42(Scan42 *s,unsigned r,unsigned authority) {
    check(r<Nodes42 && authority==1 && (s->rights&B(r)));
    Ref31 survivors[Nodes42];
    unsigned n=0,live=closure42(s);
    for (unsigned i=0;i<Nodes42;i++) if (live&B(i)) {
        check(s->object[i].owner);
        survivors[n++]=full41(s->object[i]).range;
    }
    Object31 *o=&s->object[r];
    View31 all=full41(*o);
    all.cell=s->values[r];
    check(!apply31(o,(Action31){Drop31,all,authority,0,0},nullptr,0,survivors,n));
    s->rights&=~B(r);
}

typedef struct {
    unsigned base,owner,store,read,authority,loans,root,manager,service,result;
    unsigned order[6];
} Disposal;
static Disposal plan42(unsigned base) {
    Disposal p={.base=base};
    p.owner=field("text.owner",base+Text);
    p.store=field("file.content",base+Copy);
    p.read=field("input.loan",1);
    p.loans=field("input.return",p.read);
    p.root=field("active.roots",B(Outer)|B(Entries)|B(Dump));
    p.manager=field("manager.edges",B(Path)|B(Copy)|B(Lines));
    p.service=field("entry.edges",B(Canon));
    p.result=field("token.pointers",0); /* sym, span and generated_spelling are integers */
    p.authority=field("temporary.dispose",1);
    const unsigned expected[]={Text,Path,Copy,Lines,Files,Vector};
    begin("release");
    for (unsigned i=0;i<6;i++) check((p.order[i]=number())==expected[i]);
    literal("\n");
    return p;
}

/* Lift the same copy law to an arbitrary coordinate of either segment
 * or the sentinel. The hit arm starts with established equal bytes.
 * A returning failure projects the same frees, without publication. */
static Scan42 scanner42(Disposal p,unsigned point,bool hit,bool publish) {
    Scan42 s={};
    make42(&s,Outer,p.base,4);
    make42(&s,Entries,p.base,5);
    make42(&s,Dump,p.base,6);
    s.roots=p.root;
    if (hit) make42(&s,Canon,p.base,point);
    make42(&s,Text,p.base,point);
    make42(&s,Files,p.base,7);
    make42(&s,Path,p.base,8);
    make42(&s,Copy,p.base,point==3?3:read42(&s,Text,p.read));
    make42(&s,Lines,p.base,9);
    s.roots|=B(Text)|B(Files);
    s.edge[Files]=p.manager;
    check(s.object[Copy].owner==p.store && s.object[Text].owner==p.owner);
    unsigned key=point==3?3:read42(&s,Copy,p.read);
    check(key==point && p.loans==p.read);
    if (!hit) make42(&s,Canon,p.base,key);
    check(read42(&s,Canon,1)==key);
    s.edge[Entries]=p.service;
    make42(&s,Vector,p.base,10); /* 415 follows 414 */
    s.roots|=B(Vector);
    if (publish) {
        if (point!=3) check(read42(&s,Text,p.read)==key);
        s.edge[Dump]=p.result;
    }
    /* No future lookup through the discarded diagnostic copy or lexer.
     * Each file-field use ends immediately before its free. */
    unsigned hold=s.rights&~(B(Text)|B(Files)|B(Vector)|s.edge[Files]);
    for (unsigned i=0;i<6;i++) {
        unsigned r=p.order[i];
        if (s.edge[Files]&B(r)) s.edge[Files]&=~B(r);
        else s.roots&=~B(r);
        retire42(&s,r,p.authority);
    }
    check(s.rights==hold && closure42(&s)==hold && !s.edge[Files]);
    return s;
}

typedef struct { Meaning fact; Loan point[2][3]; } Durable;
static Durable publish42(Disposal p,Text42 text) {
    Linear id=term("query.id",succ(x));
    Linear count=term("query.count",plus(id,y));
    Meaning key={1,42,id,text.length,count};
    /* Independent environments: id/count here use their own free
     * coordinates. The word parameters are frozen during query joins.
     * Only IDs that preexist may have a nonempty suffix. */
    field("query.lex",414);
    field("query.text",340);
    field("second.hit",1);
    field("second.append",0);
    term("token.sym",key.id);
    term("token.generated",key.id);
    term("key.length",key.length);
    Linear before=term("miss.before",x);
    Linear fresh=term("miss.installed",succ(before));
    check(equal(fresh,id));
    Linear post_miss=term("miss.second",at(key.count,1,zero));
    Linear post_hit=term("prior.second",key.count);
    field("failed.publish",0);
    field("failure.cleanup",6);
    Durable d={.fact=key};
    Scan42 results[2][3];
    for (unsigned hit=0;hit<2;hit++) {
        Meaning installed=key;
        if (!hit) installed.count=id;
        Meaning returned=installed;
        returned.count=hit?post_hit:post_miss;
        check(extends(installed,returned) && equal(installed.count,returned.count));
        for (unsigned point=1;point<=3;point++) {
            results[hit][point-1]=scanner42(p,point,hit,true);
            Scan42 failed=scanner42(p,point,hit,false);
            check(read42(&failed,Canon,1)==point);
        }
    }
    /* Evaluate the proposed survivor against the actual POST-state,
     * before checking its identity. Copy has equal bytes but is dead. */
    unsigned r=scalar("survivor.owner");
    for (unsigned i=0;i<2;i++) for (unsigned j=0;j<3;j++) {
        Scan42 *s=&results[i][j];
        check(read42(s,r,1)==j+1 && r==Canon);
        Object31 o=s->object[r];
        View31 v=full41(o);
        v.cell=s->values[r];
        check(v.cell.share==2);
        v.cell.share=1;
        d.point[i][j]=(Loan){o,v,v};
    }
    unsigned event=scalar("survivor.event");
    check(event==d.point[0][0].file.event);
    unsigned share=scalar("survivor.read");
    for (unsigned i=0;i<2;i++) for (unsigned j=0;j<3;j++) {
        Loan *a=&d.point[i][j];
        a->reader.range.event=event;
        a->reader.cell.share=share;
        check(!combine31(a->file,(View31[]){a->retained,a->reader},2));
        restore(*a);
    }
    field("survivor.bytes",key.key);
    term("survivor.extent",key.length);
    return d;
}
static unsigned usable42(Durable d) {
    unsigned share=d.point[0][0].reader.cell.share;
    for (unsigned i=0;i<2;i++) for (unsigned j=0;j<3;j++) {
        Loan a=d.point[i][j];
        check(a.reader.cell.share==share && a.reader.cell.value==j+1 &&
              !combine31(a.file,(View31[]){a.reader,a.retained},2));
    }
    return share;
}
