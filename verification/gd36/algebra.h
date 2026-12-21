/* Coefficientwise inequalities are sufficient on arbitrary natural
 * valuations. Coordinates here are symbolic, never a fixture index.
 * Five variables and a constant. The largest coefficient computed is
 * below 4096, including a rejected (single digit) proposal. */
typedef struct { int a[6]; } Linear;
static const Linear x={{1}}, y={{0,1}}, z={{0,0,1}}, t={{0,0,0,1}},
    spare={{0,0,0,0,1}}, unit={{0,0,0,0,0,1}};

static Linear plus(Linear a, Linear b) {
    for (unsigned i=0; i<6; i++) a.a[i] += b.a[i];
    return a;
}
static Linear scale(int c, Linear a) {
    for (unsigned i=0; i<6; i++) a.a[i] *= c;
    return a;
}
static Linear succ(Linear a) { return plus(a,unit); }
static bool le(Linear a, Linear b) {
    for (unsigned i=0; i<6; i++) if (a.a[i] > b.a[i]) return false;
    return true;
}
static bool equal(Linear a, Linear b) { return le(a,b) && le(b,a); }

/* Interpret j as a subobject index, never a distinct allocation.
 * Field intervals must tile the view, stay inside the same element and
 * end before the next slot. Padding belongs to the parent. */
static void typed_layout(void) {
    static_assert(sizeof(ScPpToken)==88 && alignof(ScPpToken)==8);
    static_assert(sizeof(ScMacroArg)==48 && alignof(ScMacroArg)==8);
    static_assert(offsetof(ScMacroArg,expansion)==16 && sizeof(ScPpTokens)==24);
    static_assert(offsetof(ScPpTokens,data)==0 && offsetof(ScPpTokens,len)==8 &&
                  offsetof(ScPpTokens,cap)==16 && sizeof(size_t)==8);
    static_assert(offsetof(ScMacroArg,expanded)==40);
    static_assert(offsetof(ScPpToken,hide)+sizeof(const ScPpHide *)<=sizeof(ScPpToken));
    Linear elem = scale(sizeof(ScMacroArg),x);
    Linear view = plus(elem,scale(offsetof(ScMacroArg,expansion),unit));
    Linear end = plus(view,scale(sizeof(ScPpTokens),unit));
    REQUIRE(le(elem,view) && equal(end,plus(elem,scale(offsetof(ScMacroArg,expanded),unit))));
    REQUIRE(le(end,scale(sizeof(ScMacroArg),succ(x))));
    REQUIRE(le(scale(sizeof(ScMacroArg),succ(x)),scale(sizeof(ScMacroArg),plus(succ(x),y))));
    /* x completed raw cells, y completed cells of this argument. */
    Linear raw = plus(x,y);
    REQUIRE(equal(succ(raw),plus(x,succ(y))));
    REQUIRE(le(plus(x,succ(y)),plus(succ(raw),z)));
    /* Completed raw prefix may be frozen even if a subsequent segment
     * is extended or has no elements. */
    REQUIRE(le(plus(x,y),plus(raw,t)));
}

static void owned_partition(unsigned back, unsigned ahead, unsigned stride) {
    /* L results before last, k previous merges, tail after right. */
    Linear used=succ(x), i=plus(used,scale(2,y));
    Linear n=plus(succ(succ(i)),z), cap=plus(n,spare);
    Linear left=plus(used,scale(-(int)back,unit));
    Linear right=plus(i,scale((int)ahead,unit));
    int width=sizeof(ScPpToken);
    RULE("left-slot",equal(left,x));
    RULE("right-slot",equal(right,succ(i)));
    RULE("merge-stride",equal(plus(i,scale((int)stride,unit)),plus(used,scale(2,succ(y)))));
    Linear lo=scale(width,left), hi=plus(lo,scale(width,unit));
    REQUIRE(equal(hi,scale(width,used)) && le(hi,scale(width,i)));
    REQUIRE(le(scale(width,succ(i)),scale(width,right)));
    REQUIRE(le(scale(width,succ(right)),scale(width,n)));
    REQUIRE(le(scale(width,n),scale(width,cap)));
    /* Reassemble [0,lo) + slot + processed gap + op + right + tail
     * + spare. Distinguish initialized bytes from logical length. */
    Linear other=plus(scale(2,y),plus(scale(2,unit),plus(z,spare)));
    REQUIRE(equal(plus(hi,scale(width,other)),scale(width,cap)));
    /* Plain capture and self-copy, including an initially empty prefix. */
    Linear cursor=plus(x,scale(2,y));
    REQUIRE(le(x,cursor) && le(succ(x),succ(cursor)));
    REQUIRE(equal(succ(cursor),plus(succ(x),scale(2,y))));
    /* A one-cell append to a spare slot or a nonzero full vector. */
    REQUIRE(le(succ(x),plus(succ(x),spare)));
    REQUIRE(le(succ(succ(x)),scale(2,succ(x))));
    REQUIRE(SIZE_MAX/sizeof(ScPpToken)>=16);
}

/* Induct on paths rooted at the new private descriptor. Intervening
 * calls either receive no such carrier or a scoped argument whose
 * entire use relation has already been checked. Only the 462 callee in the fold
 * receives a writable slot pointer, and it is a return-bounded, write-only loan.
 * No outside authority can be manufactured by a token copy. */
static unsigned residual(const unsigned *effects, unsigned root) {
    unsigned seen=BIT(root);
    for (unsigned step=0; step<Carriers; step++) {
        unsigned old=seen;
        for (unsigned i=1; i<Carriers; i++) if (seen&BIT(i)) {
            for (const Use *u=region[i].sites; u->line; u++) {
                if (u->effects&Escape) return 1;
                if (u->to==Left) REQUIRE(i==Fold && u->line==462);
                if (u->to) seen |= BIT(u->to);
            }
        }
        if (old==seen) {
            REQUIRE((seen&BIT(Left)) && effects[Left]==Edit);
            REQUIRE((seen&BIT(Push)) && (seen&BIT(SubOut)));
            REQUIRE(!(seen&(BIT(Raw)|BIT(SubRaw)|BIT(Selection))));
            return 0;
        }
    }
    REQUIRE(false);
}

/* At an arbitrary point of the left slot. Enter push with fresh or
 * reacquired full ownership. Capture ends before the paste body. The
 * address expression itself does not consume a read ticket. */
static void conserve(const unsigned *effects, unsigned loan, unsigned keep, unsigned claimed) {
    for (unsigned root=Body; root<=Optional; root++) {
        unsigned outside=residual(effects,root);
        RULE("outside-loan",claimed==outside && !outside);
        Cell31 full={1,2}, joined={};
        RULE("share-join",loan && keep && join31((Cell31){full.value,loan},(Cell31){full.value,keep},&joined));
        REQUIRE(joined.share==full.share && joined.value==full.value);
        REQUIRE(!join31(joined,(Cell31){1,1},&joined));
        REQUIRE(!join31((Cell31){1,loan},(Cell31){2,keep},&joined));
        /* A failed call keeps the old value. An update replaces it
         * while restoring the same total on every authorized point. */
        for (unsigned valueTag=1; valueTag<=2; valueTag++) {
            REQUIRE(join31((Cell31){valueTag,loan},(Cell31){valueTag,keep},&joined));
            REQUIRE(joined.share==2 && joined.value==valueTag);
        }
    }
}

/* Child writes the embedded vector or its expanded flag. The frozen
 * start/count of an arbitrary slot k is disjoint, even if j==k.
 * Input indices are admitted checked elements of one family. */
static void family_frame(unsigned first, unsigned limit) {
    static_assert(offsetof(ScMacroArg,start)==0 && offsetof(ScMacroArg,count)==8);
    static_assert(sizeof(bool)==1);
    AT_RULE(record-1,"family-offset",first==offsetof(ScMacroArg,expansion));
    AT_RULE(record-1,"family-limit",limit==offsetof(ScMacroArg,expanded)+sizeof(bool));
    for (unsigned order=0; order<3; order++) {
        Linear later=plus(succ(x),y);
        Linear j=order==1 ? later : x, k=order==2 ? later : x;
        Linear child=scale(sizeof(ScMacroArg),j);
        Linear slot=scale(sizeof(ScMacroArg),k);
        Linear a=plus(child,scale((int)first,unit));
        Linear b=plus(child,scale((int)limit,unit));
        REQUIRE(le(b,scale(sizeof(ScMacroArg),succ(j))));
        REQUIRE(le(plus(slot,scale(16,unit)),a) || le(b,slot));
        if (order) REQUIRE(le(plus(slot,scale(48,unit)),a) || le(b,slot));
    }
    /* Slice at 408. x=start, y=j, z=remaining, t=later segments.
     * Empty args return null before pointer arithmetic. */
    Linear count=plus(succ(y),z), rawLen=plus(plus(x,count),t);
    REQUIRE(le(succ(plus(x,y)),rawLen));
    REQUIRE(le(scale(sizeof(ScPpToken),succ(plus(x,y))),scale(sizeof(ScPpToken),rawLen)));
}
