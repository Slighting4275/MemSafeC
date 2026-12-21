/* A term variable stands for the full interpreted object, not a hash.
 * Bindings 1 and 2 stand for two different INDICES. Their values and
 * even their payload owners are allowed to coincide under valuation.
 * Fresh terms are indexed by the operation, its predecessor cut and
 * the ordered argument terms. */
typedef struct {
    unsigned bytes, length, owner, event, interval, meaning, hide;
} Payload;
typedef struct {
    unsigned occurrence, parent[3];
    Payload payload;
} Atom;
enum { Original=1, LeftTerm=2, OperatorTerm=3, RightTerm=4, NewTerm=5 };

static bool same_payload(Payload a, Payload b) {
    return a.bytes==b.bytes && a.length==b.length && a.owner==b.owner &&
        a.event==b.event && a.interval==b.interval &&
        a.meaning==b.meaning && a.hide==b.hide;
}

/* The order of the arguments in this table is semantic, independent of
 * the C evaluation permutation. No row creates a right to the operand's
 * source vector. Each case is a schema, not a sampled argument. */
static Atom capture(unsigned path, unsigned source, unsigned producer) {
    switch (path) {
    case Raw536:
        AT_RULE(record-1,"raw-origin",source==520 && producer==536); /* adjacent, j<len */
        break;
    case Cache536:
        AT_RULE(record-1,"cache-origin",source==529 && producer==536); /* true 528, reload 529/530 */
        break;
    case Ordinary546:
        AT_RULE(record-1,"definition-origin",source==480 && producer==546);
        break;
    case Marker546:
        AT_RULE(record-1,"marker-origin",(source==514 || source==540) && producer==546);
        break;
    case Quoted546:
        AT_RULE(record-1,"quoted-origin",(source==504 || source==523) && producer==546);
        break;
    case Optional508:
        AT_RULE(record-1,"optional-origin",source==502 && producer==508); /* true, !stringify, j<len */
        break;
    default: AT_RULE(record-1,"origin-kind",false);
    }
    /* Each metavariable denotes a DIFFERENT field of the selected
     * pre-copy token. Assignment of spacing or diagnostic span leaves
     * these projections intact. 389 and the marker edits precede capture. */
    return (Atom){.occurrence=Original,.payload={1,2,3,4,5,6,7}};
}

/* At a merge, frame a DIFFERENT initialized cell. For a prefix cell
 * x, the destination is x+1+y. For a later suffix cell it is x, and
 * that cell is x+3+2k+t. This uses the actual successful back edge.
 * On scan failure 463 has no such continuation. */
static void other_cell(unsigned how) {
    REQUIRE(how==ChooseLeft || how==ChooseRight || how==SuccessfulScan);
    Mapping update=checked_step(how);
    REQUIRE(update.columns[FrameTerm]&BIT(Generation));
    REQUIRE(update.columns[ResultTerm]&BIT(Sequence));
    int w=sizeof(ScPpToken);
    Linear later=plus(succ(x),y);
    REQUIRE(le(scale(w,succ(x)),scale(w,later)));
    Linear i=plus(succ(x),scale(2,y));
    Linear suffix=plus(succ(succ(i)),t);
    REQUIRE(le(scale(w,succ(x)),scale(w,suffix)));
    if (how==SuccessfulScan) {
        REQUIRE(update.columns[ResultTerm]&BIT(InverseHistory));
        REQUIRE(update.columns[ResultTerm]&BIT(Services));
        /* The Scan inverse and arena prefix rules have been checked
         * for all supports. A frame uses these, never the result's
         * fresh spelling and hide, for the untouched cell. */
    } else REQUIRE(update.columns[FrameTerm]&BIT(Services));
}
/* Each term is identified by its column and the cut which supplied it.
 * These labels separate proof variables even if two values coincide.
 * A carried value can be the capture at a later step, never vice versa. */
typedef struct { unsigned at[Columns]; } Binding;

static Binding advance(Binding frame, const Binding *capture, unsigned action) {
    Mapping m=checked_step(action);
    Binding next={};
    unsigned cut=frame.at[Cut]+1;
    for (unsigned c=0; c<Columns; c++) {
        if (m.columns[CapturedTerm]&BIT(c)) {
            REQUIRE(capture);
            next.at[c]=capture->at[c];
        } else if (m.columns[FrameTerm]&BIT(c)) next.at[c]=frame.at[c];
        else next.at[c]=cut;
    }
    return next;
}

static void carried(Binding before, Binding after, unsigned fields) {
    for (unsigned c=0; c<Columns; c++)
        if (fields&BIT(c)) REQUIRE(after.at[c]==before.at[c]);
}

/* On the true 528 continuation the load at 534 is from the expansion
 * selected by 529 and 530. Its value is a projection of the returned
 * family, not a saved address from before expansion. A cache hit may
 * interpret the new state variable as equal to the old one. This rule
 * assumes the child contract for a miss, never just the expanded flag. */
static Binding reload(Binding returned) {
    REQUIRE(use_at(Selection,529,None,0) && use_at(Selection,534,None,Read));
    unsigned snapshot=returned.at[Suspended];
    REQUIRE(snapshot==returned.at[Cut] && snapshot==returned.at[Services]);
    REQUIRE(snapshot==returned.at[InverseHistory]);
    Binding selected=returned;
    for (unsigned c=0; c<Columns; c++)
        if ((ORIGIN|TEXT)&BIT(c)) selected.at[c]=snapshot;
    return selected;
}

static Atom through_fold(Atom incoming, unsigned site, unsigned fold, unsigned path) {
    AT_RULE(record-1,"fold",fold==502 || fold==561);
    if (site==508) AT_RULE(record-1,"outer-fold",fold==561); /* no nested VA_OPT */
    Binding input={}, destination={};
    for (unsigned c=0; c<Columns; c++) destination.at[c]=1;
    if (path==Cache536) {
        Binding returned=advance(destination,nullptr,Resume);
        carried(destination,returned,fixed|VECTOR);
        destination=returned;
        input=reload(returned);
    }
    Binding publication=advance(destination,&input,path);
    carried(destination,publication,fixed|BIT(Suspended)|BIT(Services));
    if (path==Cache536)
        carried(input,publication,STATE&~BIT(Cut));
    unsigned payload=TEXT|BIT(HideHistory);
    carried(input,publication,payload);
    REQUIRE(publication.at[Occurrence]==publication.at[Cut]);
    Atom published={.occurrence=incoming.occurrence+1,.parent={incoming.occurrence},
                    .payload=incoming.payload};
    /* Preservation basis, applicable repeatedly to arbitrary earlier
     * publications, relocation, nested return and prior service effects.
     * Acquiring a new inverse history does not change an old meaning. */
    const unsigned steps[]={SpareAppend,MovedAppend,Resume};
    Binding current=publication;
    for (unsigned k=0; k<sizeof steps/sizeof *steps; k++) {
        Binding next=advance(current,nullptr,steps[k]);
        carried(current,next,PRESERVED|fixed);
        if (steps[k]==MovedAppend) {
            REQUIRE(next.at[Generation]==next.at[Cut] && next.at[Interval]==next.at[Cut]);
        } else carried(current,next,BIT(Generation)|BIT(Interval));
        if (steps[k]==Resume) {
            REQUIRE(next.at[Suspended]==next.at[Cut] && next.at[Services]==next.at[Cut]);
            REQUIRE(next.at[InverseHistory]==next.at[Cut]);
        }
        current=next;
    }
    /* At a guarded operator the right slot is unread. For a left
     * singleton 466 first copies the corresponding intact occurrence.
     * GD35 proves the cut indices, including preservation of the tail
     * by every previous merge. */
    Binding left=advance(current,&current,Compact466);
    carried(current,left,TEXT|ORIGIN|fixed|BIT(Generation)|BIT(Suspended));
    carried(publication,left,ORIGIN|(TEXT&~BIT(InverseHistory)));
    REQUIRE(published.parent[0]==incoming.occurrence);
    REQUIRE(same_payload(published.payload,incoming.payload));
    return published;
}

static void origins(void) {
    unsigned covered=0;
    /* Corresponding cases at both entries. 508 cannot feed the inner
     * 502 directly because of the delimiter rejection at 492. */
    enum { ParameterMarker=Optional508, OptionalQuote, BranchCount };
    unsigned both=BIT(2*BranchCount)-1;
    unsigned outerOnly=BIT(2*(Optional508-1))|BIT(2*(Marker546-1))|BIT(2*OptionalQuote);
    unsigned expected=both & ~outerOnly;
    while (covered!=expected) {
        literal("origin");
        unsigned path=number(Optional508);
        unsigned source=number(600);
        unsigned producer=number(600);
        unsigned fold=number(600);
        literal("\n");
        Atom input=capture(path,source,producer);
        if (source==514 || source==504) AT_RULE(record-1,"outer-fold",fold==561);
        unsigned branch=source==540 ? ParameterMarker : source==504 ? OptionalQuote : path-1;
        unsigned key=2*branch+(fold==561);
        AT_RULE(record-1,"origin-coverage",(expected&BIT(key)) && !(covered&BIT(key)));
        covered |= BIT(key);
        through_fold(input,producer,fold,path);
    }
}

/* Arbitrary earlier chain. Each successful result gets a new identity
 * even when 307 preserves an input payload. 338 uses the new durable
 * query and the ordered intersection. These are symbolic producer
 * terms, whose actual existence requires the 12c service premise. */
static void merge_history(void) {
    const Atom left={.occurrence=LeftTerm,.payload={1,2,3,4,5,6,7}};
    const Atom right={.occurrence=RightTerm,.payload={8,9,10,11,12,13,14}};
    const Payload generated={15,16,17,18,19,20,21};
    for (unsigned path=ChooseLeft; path<=SuccessfulScan; path++) {
        literal("merge");
        RULE("merge-kind",number(Transitions)==path);
        Atom result={.occurrence=NewTerm};
        for (unsigned j=0; j<3; j++) result.parent[j]=number(NewTerm);
        unsigned select=number(NewTerm);
        other_cell(path);
        literal("\n");
        AT_RULE(record-1,"merge-order",result.parent[0]==left.occurrence && result.parent[1]==OperatorTerm &&
                result.parent[2]==right.occurrence);
        AT_RULE(record-1,"merge-selection",select==LeftTerm || select==RightTerm || select==NewTerm);
        result.payload=select==LeftTerm ? left.payload :
            select==RightTerm ? right.payload : generated;
        Payload expected=path==ChooseLeft ? left.payload :
            path==ChooseRight ? right.payload : generated;
        AT_RULE(record-1,"merge-payload",same_payload(result.payload,expected));
        Mapping step=checked_step(path);
        REQUIRE(step.columns[ResultTerm]&BIT(ConstructorHistory));
        REQUIRE(step.columns[FrameTerm]&BIT(Generation));
    }
}

/* Conditional path composition at the nested join. Start with an
 * arbitrary selected survivor of the successful inner fold. Every one
 * of its seven semantic fields is an independent variable. The backing
 * events are different variables from every spelling event. The output
 * of each constructor binds the next input in the same valuation. */
static void nested(unsigned support) {
    enum { OptionalOwner=1, OuterOwner=2, Reacquired=3 };
    literal("nested");
    unsigned parent=number(5), spellingEvent=number(8), afterMove=number(3);
    literal("\n");
    Atom survivor={.occurrence=NewTerm,.parent={LeftTerm,OperatorTerm,RightTerm},
                   .payload={1,2,3,4,5,6,7}};
    /* The selected successful contracted cell in this case has no
     * dependency on optional storage. At 506 only spacing is edited. */
    REQUIRE(!(support&(Slot|EntryAddress|Scratch)));
    Mapping copy=checked_step(Optional508);
    unsigned preserve=TEXT|BIT(HideHistory);
    REQUIRE((copy.columns[CapturedTerm]&preserve)==preserve);
    AT_RULE(record-1,"survivor",parent==survivor.occurrence);
    Atom out=through_fold(survivor,508,561,Optional508);
    AT_RULE(record-1,"spelling-event",spellingEvent==out.payload.event);
    /* 510 removes one capability. The descriptor loan has returned,
     * and a later growing push requires a NEW slot interval. */
    unsigned live=BIT(OptionalOwner)|BIT(OuterOwner);
    live &= ~BIT(OptionalOwner);
    REQUIRE(live==BIT(OuterOwner));
    Mapping move=checked_step(MovedAppend);
    REQUIRE((move.columns[ResultTerm]&(BIT(Generation)|BIT(Interval)))==
            (BIT(Generation)|BIT(Interval)));
    unsigned current=(move.columns[ResultTerm]&BIT(Generation)) ? Reacquired : OuterOwner;
    AT_RULE(record-1,"reacquire",afterMove==current && out.parent[0]==survivor.occurrence);
    REQUIRE(same_payload(out.payload,survivor.payload));
    /* Apply the outer-fold preservation and capture rules to this
     * particular atom. The other operand need not share its payload. */
    Mapping fold=checked_step(Compact466);
    REQUIRE(fold.columns[CapturedTerm]&BIT(Occurrence));
    REQUIRE(out.occurrence!=out.parent[0]);
}
