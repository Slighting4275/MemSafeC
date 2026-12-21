/* Check a proposed cover as a gluing of restrictions on ONE symbolic
 * transition. Overlaps constrain source terms, not just values. */
static void compose(unsigned action, const unsigned *support) {
    Mapping joined={};
    unsigned seen=0;
    const unsigned minimum[]={
        STATE|VECTOR|BIT(Occurrence),
        STATE|TEXT|BIT(Occurrence)|BIT(TokenValue),
        STATE|ORIGIN|BIT(Spelling),
        STATE|BIT(Permission)|BIT(Descriptor)|BIT(Generation)|BIT(InverseHistory)
    };
    for (unsigned p=0; p<4; p++) {
        literal("restrict");
        REQUIRE(number(Transitions)==action && number(3)==p);
        unsigned domain=0;
        for (unsigned s=0; s<Terms; s++) {
            unsigned part=number(ALL);
            REQUIRE(!(part&domain));
            REQUIRE((part&seen)==(part&joined.columns[s]));
            joined.columns[s] |= part;
            domain |= part;
        }
        literal("\n");
        REQUIRE((domain&minimum[p])==minimum[p]);
        seen |= domain;
    }
    REQUIRE(seen==ALL);
    Mapping operation=transport_map(action);
    for (unsigned s=0; s<Terms; s++) REQUIRE(operation.columns[s]==joined.columns[s]);

    /* Backward demands independent of the proposed cover. None of
     * the value transformations transfers the destination's authority.
     * The underlying owner is stable even at a new allocation event. */
    unsigned frame=joined.columns[FrameTerm], from=joined.columns[CapturedTerm];
    unsigned changed=joined.columns[ResultTerm];
    unsigned fixed=BIT(Execution)|BIT(Activation)|BIT(Descriptor)|BIT(Backing)|BIT(Permission);
    REQUIRE((frame&fixed)==fixed && (changed&BIT(Cut)));
    REQUIRE((bool)(changed&BIT(Generation))==(action==MovedAppend));
    if (action==MovedAppend || action==SpareAppend || action==Resume || action==FailedScan) {
        unsigned persist=PRESERVED;
        REQUIRE((frame&persist)==persist);
        REQUIRE(!(support[Compacted]&(Slot|EntryAddress|Scratch)));
    }
    if (action<=Optional508 || action==ChooseLeft || action==ChooseRight) {
        REQUIRE((from&(TEXT|BIT(HideHistory)))==(TEXT|BIT(HideHistory)));
        REQUIRE((changed&(ORIGIN&~BIT(HideHistory)))==(ORIGIN&~BIT(HideHistory)));
    }
    if (action==Compact466 || action==Schedule579)
        REQUIRE((from&(ORIGIN|TEXT))==(ORIGIN|TEXT));
    if (action==SuccessfulScan) REQUIRE((changed&(TEXT|ORIGIN))==(TEXT|ORIGIN));
    if (action==FailedScan) REQUIRE((frame&VECTOR)==VECTOR);
    if (action==Hide572) REQUIRE((from&TEXT)==TEXT && (changed&BIT(HideHistory)));
    if (action==Resume || action==SuccessfulScan || action==FailedScan)
        REQUIRE((changed&BIT(InverseHistory)) && (changed&BIT(Services)));
}

/* A cut through the cleanup sequence owns each remaining group once.
 * A group can refer only to a group that has not yet been released.
 * The family fields for consumed expansion backings are dead at 582.
 * Cache is a separating product over the remaining family suffix.
 * A null item consumes no backing authority. */
static void cleanup(unsigned support) {
    enum { Cache=1, Family=2, RawBacking=4, Replacement=8, Continuation=16 };
    unsigned live=Cache|Family|RawBacking|Replacement|Continuation;
    REQUIRE(!(support&(Slot|EntryAddress|Scratch)));
    for (unsigned j=0; j<4; j++) {
        unsigned action=number(4);
        REQUIRE(action);
        unsigned object=BIT(action-1);
        REQUIRE((live&object) && object==BIT(j));
        /* Family must survive every expansion access. No future view of
         * a retired group may be used to supply the next release. */
        if (object==Cache) REQUIRE(live&Family);
        if (object==Family) REQUIRE(!(live&Cache));
        live &= ~object;
        REQUIRE(live&Continuation);
    }
    REQUIRE(live==Continuation);
}
