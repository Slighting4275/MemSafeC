/* Normalize occurrences in the free word of performed emissions.
 * A step has arbitrary old prefix P. Appending its capture t creates
 * (activation, vector, |P|, parent=t), never (activation,vector,|P|,s)
 * for some equal-valued s. In later steps P itself can be P0 t P1.
 * Each label here is a variable, not a concrete event counter. */
typedef struct {
    unsigned activation, owner, event, occurrence;
    Linear index;
    unsigned producer,parent;
} Slot37;

static bool same_slot(Slot37 a,Slot37 b) {
    return a.activation==b.activation && a.owner==b.owner &&
        equal(a.index,b.index) && a.occurrence==b.occurrence &&
        a.producer==b.producer && a.parent==b.parent;
}

static Slot37 append37(unsigned site,unsigned pop) {
    word("append");
    RULE("append-site",number37(605)==site && at_call(PP,site,"sc_pp_push"));
    unsigned parent=number37(605);
    RULE("capture-source",parent==pop);
    /* The source slot is the top of an input of length z+1. Its
     * coordinates need not coincide with the append destination. The
     * stack may have supplied the same value at other pop events. */
    Slot37 source={1,3,1,1,z,pop,0};
    REQUIRE(le(succ(source.index),succ(z)));
    Slot37 stored={1,1,1,1,plus(x,y),site,pop};
    unsigned parent_activation=number37(2), parent_occurrence=number37(2);
    RULE("capture-occurrence",parent_activation==source.activation &&
         parent_occurrence==source.occurrence);
    REQUIRE(stored.owner!=source.owner && stored.producer!=pop);
    REQUIRE(equal(succ(stored.index),plus(x,succ(y))));
    newline();
    return stored;
}

/* Quotient by owner, event and occurrence equality. The pointwise
 * access calculation is at offset zero after translation of the
 * distinguished cell. The separate affine check proves containment
 * in the actual vector, including arbitrary surrounding cells.
 * release31 below uses the full single-cell restriction: no global
 * disposal follows from this point check alone. */
static Slot37 retain37(Slot37 before,bool replace,unsigned keep,unsigned loan) {
    word("retain");
    RULE("append-case",number37(1)==(unsigned)replace);
    unsigned event=number37(2), owner=number37(2), occurrence=number37(2);
    Slot37 after=before;
    after.owner=owner;
    after.event=event;
    after.occurrence=occurrence;
    Mapping move=step37[replace ? MovedAppend : SpareAppend];
    unsigned stable=BIT(Index)|BIT(Occurrence)|BIT(TokenValue)|BIT(Backing)|BIT(Descriptor)|
                    BIT(Activation)|BIT(Execution)|BIT(Permission);
    REQUIRE((move.columns[FrameTerm]&stable)==stable);
    REQUIRE((bool)(move.columns[ResultTerm]&BIT(Generation))==replace);
    REQUIRE((bool)(move.columns[ResultTerm]&BIT(Interval))==replace);
    Linear prefix=plus(succ(before.index),z);
    REQUIRE(le(succ(before.index),prefix)); /* store at prefix is disjoint */
    RULE("prefix-occurrence",same_slot(before,after));
    Object31 object={before.owner,before.event,88,88,88,8,Token31};
    View31 all={{before.owner,before.event,0,88},{before.occurrence,2}};
    if (replace) {
        REQUIRE(replace31(&object,all,true,2,88,nullptr,0)==Good31);
        REQUIRE(access31(object,all,false)==Stale31);
    }
    View31 views[]={
        {{after.owner,after.event,0,88},{after.occurrence,keep}},
        {{after.owner,after.event,0,88},{after.occurrence,loan}}
    };
    RULE("current-event",combine31(object,views,COUNT(views))==Good31);
    REQUIRE(access31(object,views[1],true)==NoWrite31);
    Cell31 joined={};
    REQUIRE(join31(views[0].cell,views[1].cell,&joined));
    REQUIRE(joined.share==2 && joined.value==before.occurrence);
    newline();
    return after;
}

static Slot37 resume37(Slot37 caller,unsigned keep,unsigned loan) {
    word("resume");
    /* The logical caller and frozen coordinates must be the same on
     * both ordinary exits. Expansion's mark and cache can change.
     * A loan into a suspended parent does not grant a retirement. */
    Slot37 returned=caller;
    returned.activation=number37(2);
    returned.owner=number37(2);
    returned.event=number37(2);
    returned.occurrence=number37(2);
    RULE("return-identity",same_slot(caller,returned));
    Object31 object={caller.owner,caller.event,88,88,88,8,Token31};
    View31 full={{returned.owner,returned.event,0,88},{}};
    REQUIRE(join31((Cell31){caller.occurrence,keep},
                   (Cell31){returned.occurrence,loan},&full.cell));
    RULE("return-event",access31(object,full,false)==Good31);
    /* 520 may still designate R at 416. Rejoining the child loan
     * cannot enable release against this continuation. */
    Ref31 suspended_data={caller.owner,caller.event,0,88};
    REQUIRE(release31(object,true,full,&suspended_data,1)==Escape31);
    newline();
    return returned;
}

/* Separate, later cut. All selection scopes have ended by 583, on
 * either ordinary exit. Any retained interior would refute eligibility.
 * Apply per point within the owner's full backing, including the spare
 * region. The owner's separate disposal authority is a premise. */
static void last_use37(Slot37 active) {
    word("last-use");
    unsigned outstanding=number37(1);
    Ref31 retained={active.owner,active.event,8,1};
    for (unsigned initialized=0;initialized<=1;initialized++) {
        Object31 object={active.owner,active.event,88,88*initialized,88,8,Token31};
        View31 all={{active.owner,active.event,0,88},{active.occurrence,2}};
        REQUIRE(release31(object,false,all,nullptr,0)==Retire31);
        RULE("retirement",release31(object,true,all,&retained,outstanding)==Good31);
    }
    newline();
}
