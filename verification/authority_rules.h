/* Membership sequents for arbitrary sites D (derived), P (parent),
 * A (ancestor). A path need not be simple. The induction step can
 * reuse the same static site at a later dynamic occurrence. */
static void authority_induction(void) {
    enum { EdgeDP=1, PathPA=2, PathDP=4, PathDA=8, ParentAccess=16,
           Incompatible=32, HeldD=64, InvalidD=128, FutureUse=256, Alarm=512,
           Returned=1024, SnapshotP=2048, ExpiredA=4096 };
    MembershipRule rules[]={
        {Returned|SnapshotP,EdgeDP}, {EdgeDP,PathDP}, {EdgeDP|PathPA,PathDA},
        {PathDA|ParentAccess|Incompatible|HeldD,InvalidD},
        {PathDA|ExpiredA|HeldD,InvalidD}, {InvalidD|FutureUse,Alarm}
    };
    size_t n=sizeof rules/sizeof rules[0];
    CHECK(derives(EdgeDP,rules,n,PathDP));
    CHECK(derives(EdgeDP|PathPA,rules,n,PathDA));
    unsigned call=Returned|SnapshotP|PathPA|ParentAccess|Incompatible|HeldD|FutureUse;
    CHECK(derives(call,rules,n,Alarm));
    for (unsigned bit=1;bit<=SnapshotP;bit<<=1)
        if (call&bit) CHECK(!derives(call^bit,rules,n,Alarm));
    CHECK(derives(EdgeDP|PathPA|ExpiredA|HeldD|FutureUse,rules,n,Alarm));
    /* Arbitrary descendant-list prefix. Accumulator is the existence
     * of a demanded overlapping incompatible witness. Removal of the
     * current witness cannot repair an invalid parent or another block. */
    for (unsigned v=0;v<256;v++) {
        bool valid=v&1, prior=v&2, demand=v&4, overlap=v&8, write=v&16;
        bool exclusive=v&32, parent_mut=v&64, expired=v&128;
        bool permitted=valid && !expired && (!write || parent_mut);
        bool blocks=demand && overlap && (exclusive || write);
        bool before=permitted && !(prior || blocks);
        bool after=permitted && !prior;
        CHECK(before==(after && !blocks));
        CHECK((after && !before)==(blocks && permitted && !prior));
        CHECK(!after || (valid && !expired && (!write || parent_mut)));
    }
}

static void authority_rows(ScArena *arena) {
    const unsigned widths[]={0,1,63,64,65,127,128,129};
    for (unsigned i=0;i<sizeof widths/sizeof widths[0];i++) {
        unsigned w=widths[i];
        ScBorrowState a={},b={},c={},left={},right={};
        ScBorrowState *rows[]={&a,&b,&c,&left,&right};
        for (unsigned r=0;r<5;r++) sc_bstate_alloc(arena,rows[r],3,w);
        for (unsigned j=0;j<w;j++) sc_bitset_set(&rows[j%3]->loans[2],j);
        a.invalid[0]=b.invalid[0]=true;
        a.invalid_msg[0]="first";
        b.invalid_msg[0]="second";
        b.invalid_is_arena[0]=true;
        sc_bstate_copy(&left,&a,3);
        CHECK(sc_bstate_join(&left,&b,3)==(w>=2));
        CHECK(sc_bstate_join(&left,&c,3)==(w>=3));
        sc_bstate_copy(&right,&b,3);
        sc_bstate_join(&right,&c,3);
        sc_bstate_join(&right,&a,3);
        CHECK(sc_bstate_equals(&left,&right,3));
        CHECK(left.invalid_msg[0]==a.invalid_msg[0] && right.invalid_msg[0]==b.invalid_msg[0]);
        CHECK(!left.invalid_is_arena[0] && right.invalid_is_arena[0]);
        CHECK(!sc_bstate_join(&left,&right,3));
        for (unsigned j=0;j<w;j++) CHECK(sc_bitset_test(&left.loans[2],j));
        if (w) {
            sc_bitset_clear(&left.loans[2],w-1);
            CHECK(!sc_bstate_equals(&left,&right,3));
            CHECK(sc_bstate_join(&left,&right,3));
        }
    }
    ScLoan loans[130]={};
    ScStmt region={};
    loans[0].arena_region=&region;
    loans[64].ancestors=sc_bitset_new(arena,130);
    loans[129].ancestors=sc_bitset_new(arena,130);
    ScBitSet parents=sc_bitset_new(arena,130);
    sc_bitset_set(&parents,64);
    CHECK(sc_extend_ancestry(loans,129,&parents));
    sc_bitset_clear_all(&parents);
    sc_bitset_set(&parents,0);
    sc_bitset_set(&parents,129);
    CHECK(sc_extend_ancestry(loans,64,&parents));
    CHECK(sc_extend_ancestry(loans,129,&loans[64].ancestors));
    CHECK(sc_ancestor_in_region(loans,&loans[129],&region));
    CHECK(sc_bitset_test(&loans[129].ancestors,129));
    CHECK(!sc_extend_ancestry(loans,64,&parents));
    puts("PASS authority induction, 8 row widths and cyclic ancestry");
}
