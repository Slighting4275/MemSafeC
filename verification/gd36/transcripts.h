static bool diagnostic(Blob err, const char *file, const char *why) {
    char prefix[128];
    int n=snprintf(prefix,sizeof prefix,"FAIL [test harness] verification/gd36/%s:",file);
    REQUIRE(n>0 && (size_t)n<sizeof prefix);
    if (strlen(err.data)!=err.size || strncmp(err.data,prefix,(size_t)n)) return false;
    const char *p=err.data+n;
    size_t digits=strspn(p,"0123456789");
    if (!digits || *p=='0') return false;
    p+=digits;
    return !strncmp(p,": ",2) && !strncmp(p+2,why,strlen(why)) && !strcmp(p+2+strlen(why),"\n");
}

/* Frozen CLI contract. The inference tests in regress.c use only rule
 * identities and proof records. Keep these transcripts independent. */
static void check_transcript(const char *rule, const char *path) {
    static const struct { const char *rule,*file,*text; } legacy[]={
        {"effect-closure","check.c","!(need & ~effects[i])"},
        {"effect-kind","check.c","!(effects[i] & ~(Read|Edit|Grow|Retire|CacheEdit|Mark))"},
        {"read-frame","check.c","effects[SubRaw]==Read && effects[String]==Read && effects[Selection]==Read"},
        {"support-closure","check.c","!(need & ~m[i])"},
        {"durable-support","check.c","!(m[i] & (Slot|EntryAddress|Scratch))"},
        {"identity","check.c","!(bit&affected[op])"},
        {"overlap","composition.h","(part&seen)==(part&joined.columns[s])"},
        {"family-offset","algebra.h","first==offsetof(ScMacroArg,expansion)"},
        {"family-limit","algebra.h","limit==offsetof(ScMacroArg,expanded)+sizeof(bool)"},
        {"cache-origin","lineage.h","source==529 && producer==536"},
        {"raw-origin","lineage.h","source==520 && producer==536"},
        {"optional-origin","lineage.h","source==502 && producer==508"},
        {"merge-payload","lineage.h","same_payload(result.payload,expected)"},
        {"merge-order","lineage.h","result.parent[0]==left.occurrence && result.parent[1]==OperatorTerm && result.parent[2]==right.occurrence"},
        {"merge-kind","lineage.h","number(Transitions)==path"},
        {"survivor","lineage.h","parent==survivor.occurrence"},
        {"spelling-event","lineage.h","spellingEvent==out.payload.event"},
        {"reacquire","lineage.h","afterMove==current && out.parent[0]==survivor.occurrence"},
        {"outside-loan","algebra.h","claimed==outside && !outside"},
        {"share-join","algebra.h","loan && keep && join31((Cell31){full.value,loan},(Cell31){full.value,keep},&joined)"},
        {"left-slot","algebra.h","equal(left,x)"},
        {"right-slot","algebra.h","equal(right,succ(i))"},
        {"retirement-order","composition.h","(live&object) && object==BIT(j)"},
        {"trailing-data","check.c","fgetc(proof)==EOF && !ferror(proof) && !fclose(proof)"},
        {"literal","check.c","fgetc(proof)==*s++"},
        {"returned-frame","transition.h","source==ResultTerm"},
        {"projection-source","transition.h","source==required"}
    };
    for (size_t i=0; i<sizeof legacy/sizeof *legacy; i++) {
        if (strcmp(rule,legacy[i].rule)) continue;
        Result r=run_command((const char *[]){checker,"--conditional",path,nullptr});
        REQUIRE(r.status==1 && !r.out.size && diagnostic(r.err,legacy[i].file,legacy[i].text));
        REQUIRE(!diagnostic(r.err,legacy[i].file,"wrong assertion"));
        free_result(r);
        return;
    }
    REQUIRE(false);
}
