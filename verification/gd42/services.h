/* Product induction. Quantify over one watched point and one step.
 * The witness is a current view together with its separation context.
 * Old raw points can move while protected canonical bytes cannot.
 * This is an algebra of already classified actions, not a classifier
 * for arbitrary C calls. Unknown effects fall outside the induction. */
enum Change42 { Inspect, AppendOther, MoveRaw, Rehash, GrowEntries, PublishKey,
                AddHide, DisposeScratch, FailAfterKey, Changes42 };
static void sequence42(Durable d) {
    unsigned covered=0;
    begin("actions");
    /* Footprint tags, not allocation numbers. Context includes every
     * suspended activation; their shared reads use one ticket pool. */
    enum { Context=1, KeyBytes=2, RawWord=4, Other=8, Buckets=16,
           Table=32, Fresh=64, Scratch=128 };
    const unsigned writes[]={0,Other,RawWord,Buckets,Table,Table|Buckets|Fresh,Fresh,Scratch,
                             Table|Buckets|Fresh|Scratch};
    for (unsigned i=0;i<Changes42;i++) {
        unsigned op=number(),effect=number();
        check(op<Changes42 && !(covered&B(op)) && effect==writes[op]);
        check(!(effect&(Context|KeyBytes)));
        covered|=B(op);
        for (unsigned generated=0;generated<2;generated++) {
            Object31 raw={2,1,88,88,88,8,Token31};
            View31 slot=full41(raw);
            slot.cell.value=generated?42:1;
            Ref31 visible[]={d.point[0][0].reader.range,{1,1,0,1}};
            if (effect&RawWord) {
                /* Unexposed raw at the append, no 520 pointer yet. */
                check(!replace31(&raw,slot,true,2,176,visible,2));
                check(access31(raw,slot,false)==Stale31);
                slot.range.event=raw.event;
            }
            check(!access31(raw,slot,false) && slot.cell.value==(generated?42u:1u));
            Meaning after=d.fact;
            if (op==PublishKey || op==FailAfterKey) after.count=succ(after.count);
            check(extends(d.fact,after) && usable42(d));
        }
    }
    literal("\n");
    field("action.coverage",covered);
    check(covered==B(Changes42)-1);
    field("raw.move.event",2);
    field("raw.move.exposed",0);
    field("recursive.failure",B(Failure));
}

/* Demand is the set difference between required and proved cases.
 * Require an actual case proof before including it. Discovery can propose
 * a smaller set but cannot add a universal case by relabelling an edge.
 * Unproved general instances at the same site remain separate. */
enum Case42 {
    LexicalCase, NamePasteCase, UnaryCase, FramedCase,
    OtherToken, OtherPublication, OtherWriter, OtherFrame, OtherExit, Cases42
};
static unsigned requirements42(void) {
    Result r=run_command((const char *[]){"build/tests/gd37_check","--services",
                                           "build/gd37/argument.cert",nullptr});
    if (r.status || r.err.size) exit(2);
    unsigned required=0,inventory=0;
    const char *line=after42(r.out.data,"definition-or-host-effect\n");
    while (*line) {
        char file[80],caller[80],callee[80],effect[80];
        unsigned site;
        if (sscanf(line,"%79s%79s%u%79s%79s",file,caller,&site,callee,effect)!=5) exit(2);
        if (!strcmp(file,"src/front/pp.c")) {
            if (site==445) required|=B(LexicalCase)|B(OtherToken);
            if (site==340) required|=B(NamePasteCase)|B(OtherToken);
            if (site==536 || site==546) required|=B(OtherPublication);
            if (site==414) required|=B(UnaryCase)|B(OtherFrame);
            if (site==520) required|=B(FramedCase);
            if (site>=581 && site<=584) required|=B(OtherExit);
        }
        if (!strcmp(callee,"sc_intern_n") || !strcmp(effect,"replace") ||
            !strcmp(effect,"format")) required|=B(OtherWriter);
        inventory++;
        line=after42(line,"\n");
    }
    free_result(r);
    if (inventory!=240 || required!=B(Cases42)-1) exit(5);
    return required;
}
