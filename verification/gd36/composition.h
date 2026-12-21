/* Check a proposed cover as a gluing of restrictions on ONE symbolic
 * transition. Overlaps constrain source terms, not just values. */
static void compose(unsigned action, const unsigned *support, const unsigned *effects) {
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
        RULE("restriction-order",number(Transitions)==action && number(3)==p);
        unsigned domain=0;
        for (unsigned s=0; s<Terms; s++) {
            unsigned part=number(ALL);
            RULE("disjoint",!(part&domain));
            RULE("overlap",(part&seen)==(part&joined.columns[s]));
            joined.columns[s] |= part;
            domain |= part;
        }
        literal("\n");
        AT_RULE(record-1,"restriction-domain",(domain&minimum[p])==minimum[p]);
        seen |= domain;
    }
    AT_RULE(record-1,"coverage",seen==ALL);
    check_step(action,joined,effects);

    /* Backward demands independent of the proposed cover. None of
     * the value transformations transfers the destination's authority.
     * The underlying owner is stable even at a new allocation event. */
    unsigned frame=joined.columns[FrameTerm], from=joined.columns[CapturedTerm];
    unsigned changed=joined.columns[ResultTerm];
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
    validated[action]=joined;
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
        RULE("retirement-kind",action);
        unsigned object=BIT(action-1);
        RULE("retirement-order",(live&object) && object==BIT(j));
        /* Family must survive every expansion access. No future view of
         * a retired group may be used to supply the next release. */
        if (object==Cache) REQUIRE(live&Family);
        if (object==Family) REQUIRE(!(live&Cache));
        live &= ~object;
        REQUIRE(live&Continuation);
    }
    REQUIRE(live==Continuation);
}
