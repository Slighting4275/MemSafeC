/* Reconstruct all successors, including the observation immediately BEFORE
 * an operation without its capability. Fault is absorbing. A loan in another
 * frame cannot be returned in this frame (see the indexed substitution). */
static unsigned post(unsigned action,unsigned p) {
    switch (action) {
    case Stop: case Keep: return p;
    case Acquire: return p==Empty ? Whole : Fault;
    case Inspect: return p==Whole ? Reading : Fault;
    case ReadBack: return p==Reading ? Whole : Fault;
    case Mutate: return p==Whole ? Updating : Fault;
    case WriteBack: return p==Updating ? Whole : Fault;
    case Replace: return p==Whole ? Moving : Fault;
    case Rebind: return p==Moving ? Whole : Fault;
    case Exclusive: return p==Whole ? Whole : Fault;
    case Retire: return p==Whole ? Ended : Fault;
    case Weak: return p==Residual ? Whole|Residual : p;
    default: return Fault;
    }
}
static bool tightProof,renamedProof;
static unsigned safe[Cuts];
static void induction(void) {
    unsigned f[Cuts],b[Cuts];
    for (unsigned k=0;k<Cuts;k++) {
        field("cut",k,"control");
        f[k]=number(' ');
        b[k]=number(' ');
        safe[k]=number('\n');
        require((f[k]|b[k]|safe[k])<256,"domain");
        if (tightProof) require(!(f[k]&Residual),"tight projection");
    }
    require(f[Start]&Empty,"initiation");
    require(!(b[Start]&Empty),"initial exclusion");
    for (unsigned k=0;k<Cuts;k++)
        require(!(f[k]&Fault&~b[k]),"failure coverage");
    for (size_t i=0;i<COUNT44(edges);i++) {
        Arc e=edges[i];
        field("edge",i,"edge order");
        require(number(' ')==e.site,"source edge");
        unsigned witnesses=number('\n'),pre=0;
        for (unsigned p=1;p<=Fault;p*=2) if (p&f[e.from]) {
            unsigned successors=post(e.action,p);
            require(!(successors&~f[e.to]),"forward closure");
            if (successors&b[e.to]) pre|=p;
        }
        require(!(witnesses&~pre),"unsupported inverse");
        require(pre==witnesses,e.to==Failure ? "failure predecessor" : "predecessor");
        require(!(pre&~b[e.from]),"backward closure");
    }
    /* Independent ordinary forward check. Neither the supplied preimages
     * nor backward predicate participate in the step test. */
    for (unsigned k=0;k<Cuts;k++) {
        require(safe[k]==(f[k]&~b[k]),"difference");
        require(!(safe[k]&Fault),"safety");
    }
    require(safe[Start]&Empty,"safe entry");
    for (size_t i=0;i<COUNT44(edges);i++) {
        Arc e=edges[i];
        for (unsigned p=1;p<=Fault;p*=2) if (p&safe[e.from])
            require(!(post(e.action,p)&~safe[e.to]),"safe step");
    }
}

/* Check K * M = R * U at an arbitrary point. Keep a fixed R in the
 * second pass. Supply the proposal from the actual preceding cut or
 * return an open caller goal. Empty intervals still owe disposal. */
enum Op { QueryRead, Dispose, Capture, RawSlice, SelectedSlice };
static bool contract(unsigned site,enum Op op,unsigned have) {
    unsigned need=op==Dispose || op==Capture ? 2 : 1;
    field("share",site,"contract site");
    unsigned m=number(' '),u=number('\n');
    Cell31 left,right;
    require(join31((Cell31){1,have},(Cell31){1,m},&left),"duplicate authority");
    require(join31((Cell31){1,need},(Cell31){1,u},&right) &&
            left.share==right.share && left.value==right.value,"invalid frame");
    require(!m || !u,"nonminimal strengthening");
    bool bytes=op==QueryRead || op==Dispose;
    unsigned width=bytes ? 1 : 88;
    Object31 point={1,1,width,width,width,bytes?1:8,bytes?Bytes31:Token31};
    View31 read={{1,1,0,width},{1,1}},frame={read.range,{1,u}},grant={read.range,left};
    if (op==Dispose) {
        /* The disposal permission has a separate coordinate. */
        require(!u && !release31(point,true,grant,nullptr,0) &&
                release31(point,false,grant,nullptr,0)==Retire31,"dispose contract");
    } else if (op==Capture) {
        require(!u && !access31(point,grant,false) && !access31(point,grant,true),
                "capture contract");
    } else {
        require(!access31(point,read,false) &&
                (!u || !combine31(point,(View31[]){read,frame},2)),"re-execution");
    }
    if (op==RawSlice || op==SelectedSlice) {
        /* Empty calls form no pointer. For positive calls use i=start+x
         * and count=x+1+y. z is the remaining initialized suffix. */
        Linear i=plus(t,x),end=plus(t,plus(succ(x),y));
        require(le(succ(i),end) && le(end,plus(end,z)) && le(t,i),"slice");
    }
    /* Positive caller grants are derived only at a matching source
     * cut. No resource from an unrelated private event can supply raw.
     * This is relative to the projected transition contracts. */
    size_t sites=0;
    for (size_t j=0;j<COUNT44(edges);j++) {
        Arc e=edges[j];
        if (e.site!=site || e.action==Keep) continue;
        if (op==QueryRead && e.action==Inspect) {
            require(safe[e.from]==Whole && safe[e.to]==Reading,"read caller");
        } else if (op==Dispose && e.action==Retire) {
            require(safe[e.from]==Whole,"dispose caller");
        } else if (op==Capture && e.action==Mutate) {
            require(safe[e.from]==Whole && safe[e.to]==Updating,"capture caller");
        } else continue;
        sites++;
    }
    return sites==1;
}
static void callers(void) {
    alternatives();
    require(contract(388,QueryRead,2) && contract(389,QueryRead,2) &&
            contract(390,Dispose,1) && contract(391,Dispose,1) &&
            contract(462,Capture,0),"caller");
    bool raw=contract(408,RawSlice,0);
    bool selection=contract(520,SelectedSlice,0);
    literal("inference ");
    require(number(' ')==0,"circular resource");
    require(number(' ')==raw && number('\n')==selection,"unproved caller");
    field("consumers",414,"raw caller");
    require(number(' ')==590 && number(' ')==520 && number(' ')==523 &&
            number(' ')==534 && number(' ')==528 && number('\n')==529,"selection caller");
    field("uses",363,"allocation");
    require(number(' ')==364 && number(' ')==388 && number(' ')==389 &&
            number(' ')==390 && number('\n')==391,"buffer uses");
    field("publish",508,"publisher");
    require(number(' ')==536 && number('\n')==546,"publisher");
    field("callers",504,"constructor");
    require(number(' ')==523 && number(' ')==502 && number('\n')==561,"constructor");
    field("effects",316,"missing failure");
    require(number(' ')==348,"missing failure");
    /* No frame for arbitrary reachable service effects is supplied by
     * the private relation, either on recursive entry or on scanning. */
    require(number(' ')==0 && number('\n')==0,"unresolved effect");
    field("possible",529,"indirect effect");
    unsigned change=number(' '),keep=number('\n');
    require(keep==Residual,"weak preservation");
    require(change==Whole && (change|keep)==post(Weak,Residual),"weak alternatives");
}
