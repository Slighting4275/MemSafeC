/* Variables x,y,z,t,spare are lengths of arbitrary words before the
 * argument, before j, after j in this argument, in later arguments,
 * and spare capacity. Their coefficients do not bound executions. */
static Linear coefficients(const char *label) {
    word(label);
    Linear a={};
    for (size_t i=0;i<COUNT(a.a);i++) a.a[i]=(int)number37(9);
    newline();
    return a;
}

static Slot37 collection(void) {
    const Linear zero={};
    unsigned slot_row=record;
    Linear slot=coefficients("slot"), end=coefficients("end");
    /* 554,556: start=count=len=0. At 440 the next unused calloc
     * element gets exactly the previous end. 444 is a pending count,
     * committed as a word only on the return from 445. */
    Linear closed=x, current=y, raw=plus(closed,current);
    REQUIRE(equal(plus(zero,zero),zero));
    Linear separator=plus(raw,zero), appended=plus(closed,succ(current));
    REQUIRE(equal(separator,raw) && equal(appended,succ(raw)));
    AT_RULE(slot_row,"constructor-index",equal(slot,raw));
    /* 425 pops the last live input. The counter split covers a nested
     * delimiter, an ordinary token and a comma in the variadic tail.
     * A top-level ')' is consumed before either change. */
    Linear pops=plus(x,y), depth=x;
    REQUIRE(le(succ(depth),succ(pops)) && le(x,succ(x)));
    static_assert(SIZE_MAX/88+1<SIZE_MAX && SIZE_MAX/48+1<SIZE_MAX);
    /* index < fixed before a variadic split, or index+1 < fixed
     * after the fixed rejection. p<fixed, or p==fixed for the tail.
     * Use an independent natural substitution in each branch. */
    Linear fixed=plus(succ(x),y), variadic=succ(fixed);
    REQUIRE(le(succ(succ(x)),variadic) && le(succ(x),fixed));
    REQUIRE(le(succ(fixed),variadic) && le(scale(48,succ(x)),scale(48,fixed)));
    /* No split if fixed==0 and variadic. No family for count==0:
     * !variadic with fixed==0 rejects any nonempty raw at 429.
     * Every nonempty segment was opened. Missing tail remains zero. */
    Linear count=plus(succ(y),z);
    AT_RULE(slot_row+1,"committed-prefix",equal(end,plus(plus(x,count),t)));
    Linear cap=plus(end,spare);
    REQUIRE(le(succ(slot),plus(x,count)) && le(plus(x,count),end));
    REQUIRE(le(scale(88,succ(slot)),scale(88,end)) && le(end,cap));
    /* A later step extends current or a later segment, or is a
     * separator/closing pop. Neither extension changes the slot. */
    REQUIRE(equal(succ(end),plus(plus(x,succ(count)),t)));
    REQUIRE(equal(succ(end),plus(plus(x,count),succ(t))));
    REQUIRE(le(scale(88,succ(slot)),scale(88,end)));
    /* The source of the next capture is logically the same slot even
     * after replacement. No access under the retired event survives. */
    word("borrow");
    unsigned keep=number37(2), loan=number37(2), residual=number37(2);
    Cell31 joined={};
    RULE("read-split",keep && loan && !residual &&
         join31((Cell31){1,keep},(Cell31){1,loan},&joined) && joined.share==2);
    newline();
    word("events");
    unsigned first=number37(1), stay=number37(1), grow=number37(1);
    /* Push with empty, spare or full nonzero backing. At equality the
     * checked doubling guard applies, failure aborts, no loop head. */
    RULE("first-event",first && SIZE_MAX/88>=16);
    RULE("spare-event",!stay && le(succ(end),plus(succ(end),spare)));
    RULE("replacement-event",grow && le(succ(end),scale(2,end)));
    newline();
    Slot37 birth=append37(445,425);
    Slot37 emitted=append37(600,593);
    REQUIRE(equal(birth.index,slot) && emitted.parent==593);
    Slot37 spare_case=retain37(birth,false,keep,loan);
    Slot37 moved_case=retain37(birth,true,keep,loan);
    REQUIRE(same_slot(spare_case,moved_case));
    /* Under renaming of the current event the same return lemma
     * covers either case. Use the renewed event for the joined path. */
    Slot37 restored=resume37(moved_case,keep,loan);
    word("consumers");
    /* 590: j ranges in reverse by choosing i=j+1. 534 and both
     * stringize passes range forward. Skip EOF text access only. */
    RULE("reverse-seed",number37(605)==590 && le(succ(y),count));
    RULE("adjacent",number37(605)==534 && equal(plus(x,y),slot));
    RULE("measure",number37(605)==357);
    RULE("quote",number37(605)==379);
    newline();
    return restored;
}

static void suspended(void) {
    /* For arbitrary watched member and target, enumerate the three
     * possible orders. Only the target descriptor and mark may change.
     * A backing allocation is never a subobject of the family. */
    Linear a=scale(48,x), b=scale(48,plus(succ(x),y));
    Linear meta=scale(16,unit), write_end=scale(41,unit);
    REQUIRE(le(plus(a,write_end),b) && le(plus(a,meta),plus(b,meta)) &&
            le(plus(a,write_end),scale(48,succ(x))));
    /* Word bit 1=empty, 2=has committed output. Before a child return
     * only 600 emits. 593 consumes and 598 does not itself emit. A
     * returning failure still commits that prefix. Check base,
     * stuttering, append, both exits. Abort has no successor. */
    word("child");
    unsigned pending=number37(3), success=number37(3), failure=number37(3);
    RULE("empty-entry",pending&1);
    for (unsigned state=1;state<=2;state*=2) if (pending&state) {
        RULE("child-push",pending&2);
        RULE("child-return",success&state);
        RULE("failed-prefix",failure&state);
    }
    newline();
    /* Arbitrary earlier output of length x and y emissions. The push
     * index adds the new last cell, independent of intervening macros.
     * For 414 the earlier prefix is empty on an admitted miss. */
    REQUIRE(equal(succ(plus(x,y)),plus(x,succ(y))));
    word("cleanup");
    const unsigned targets[]={C,F,backing(D),0};
    for (unsigned line=581;line<=584;line++) {
        RULE("cleanup-order",number37(605)==line && at_call(PP,line,"free"));
        RULE("release-owner",number37(31)==targets[line-581]);
    }
    newline();
}

/* A is the used prefix, y alignment padding, z+1 the new extent.
 * If the checked addition succeeds and fits, the new write cannot
 * intersect the old prefix. Otherwise a fresh head links to the
 * still-live previous chain. Arena allocation never replaces a head's
 * data. Apply separately to strings and each new hide node. */
static void services(void) {
    Linear aligned=plus(x,y), end=plus(aligned,succ(z));
    REQUIRE(le(x,aligned) && le(succ(aligned),end) && le(end,plus(end,t)));
    REQUIRE(at_call(ArenaUnit,94,"ckd_add") && at_call(ArenaUnit,105,"sc_arena_new_chunk"));
    REQUIRE(at_call(ArenaUnit,127,"ckd_add") && at_call(ArenaUnit,132,"memcpy"));
    /* The concrete private interner starts at 256 entries/512 buckets.
     * For each reachable capacity, n+1 reaching entry capacity in an
     * admitted miss must be strictly below 2^31: otherwise the load
     * guard has already aborted. A hit may still have rehashed. */
    static_assert(SIZE_MAX/sizeof(ScInternEntry)>=UINT32_C(2147483648));
    for (uint64_t buckets=512;buckets<=UINT32_MAX;buckets*=2) {
        uint64_t threshold=(7*buckets+9)/10;
        REQUIRE(threshold<buckets && threshold<UINT64_C(2147483648));
        if (buckets>UINT32_MAX/2) REQUIRE(threshold*10>=7*buckets);
        else REQUIRE(buckets*2<=UINT32_MAX);
    }
    /* Old id i>=1, count=i+y. The only new entry write is count+1.
     * The bucket loop moves ids only. Reacquire the entry after growth.
     * This preserves a prior issued entry on a returning represented
     * writer, without establishing an initialized query at all writers. */
    Linear id=succ(x), count=plus(id,y);
    REQUIRE(le(succ(id),succ(count)));
    REQUIRE(at_call(InternUnit,80,"sc_intern_rehash") && at_call(InternUnit,96,"realloc"));
    REQUIRE(at_call(InternUnit,105,"sc_arena_strndup") && at_call(PP,346,"sc_srcmgr_destroy"));
    REQUIRE(at_call(Lex,414,"sc_intern_n") && at_call(Lex,531,"sc_intern_n") &&
            at_call(Lex,602,"sc_intern_n"));
}

static void witness(Slot37 current) {
    word("capture");
    RULE("capture-event",number37(2)==current.event);
    RULE("capture-ancestry",number37(605)==current.parent && current.producer==445);
    REQUIRE(equal(current.index,plus(x,y)));
    unsigned actual=number37(ALL), referenced=number37(ALL), renewed=number37(ALL);
    /* A restriction of the slot at the actual current cut. Do not
     * promote a typed copy to an interpretation of its referents.
     * Even a preserved old symbol is looked up in the present inverse. */
    RULE("slot-witness",actual==(VECTOR|BIT(Execution)|BIT(Activation)|BIT(Cut)|
                                  BIT(Occurrence)|BIT(TokenValue)));
    RULE("referent-demand",referenced==(TEXT|BIT(HideHistory)) && !(actual&referenced));
    RULE("current-inverse",renewed==BIT(InverseHistory) && !(renewed&~referenced));
    REQUIRE(step37[Raw536].columns[CapturedTerm]==referenced);
    REQUIRE((step37[Resume].columns[ResultTerm]&renewed)==renewed);
    REQUIRE((step37[Resume].columns[FrameTerm]&VECTOR)==VECTOR);
    REQUIRE((step37[Raw536].columns[ResultTerm]&BIT(Occurrence))!=0);
    REQUIRE((ALL&~(actual|referenced))==(BIT(Suspended)|BIT(ConstructorHistory)|BIT(Services)));
    newline();
}
