/* The reader decides which source is permitted for each projection.
 * It never calls the generator. A capture denotes the value BEFORE the
 * write. Even on self-copy the destination owns its own permissions. */
static Mapping validated[Transitions];
static const unsigned fixed=BIT(Execution)|BIT(Activation)|BIT(Descriptor)|BIT(Backing)|BIT(Permission);

static Mapping checked_step(unsigned action) {
    REQUIRE(action && action<Transitions && (validated[action].columns[ResultTerm]&BIT(Cut)));
    return validated[action];
}

static bool use_at(unsigned carrier, unsigned line, unsigned callee, unsigned effect) {
    for (const Use *u=region[carrier].sites; u->line; u++)
        if (u->line==line && u->to==callee && (u->effects&effect)==effect) return true;
    return false;
}

/* Interpret the source-bound carrier effects under the existing conditional
 * child contract. A returning expansion may publish into an embedded cache
 * and marks the argument even on failure. Its enclosing state must be
 * obtained at return. This does not establish the returned heap. */
static void return_effect(const unsigned *effects) {
    REQUIRE(use_at(SelectedArg,528,ExpandArg,0) && use_at(TailArg,498,ExpandArg,0));
    REQUIRE(use_at(ExpandArg,414,Emit,Read) && use_at(Emit,600,None,CacheEdit));
    REQUIRE(use_at(ExpandArg,416,None,Mark));
    REQUIRE(effects[ExpandArg]==(Read|CacheEdit|Mark));
    REQUIRE(use_at(SelectedArg,529,None,Read) && use_at(SelectedArg,530,None,Read));
}

static void check_step(unsigned action, Mapping m, const unsigned *effects) {
    bool publication=action>=Raw536 && action<=Optional508;
    bool choose=action==ChooseLeft || action==ChooseRight;
    bool scan=action==SuccessfulScan;
    bool move=action==MovedAppend;
    bool append=move || action==SpareAppend;
    bool compact=action==Compact466;
    bool schedule=action==Schedule579;
    bool hide=action==Hide572;
    bool relocate=compact || schedule || hide || publication;
    bool construct=publication || choose || scan || hide;
    bool call=scan || action==FailedScan || action==Resume;
    if (action==Resume) return_effect(effects);
    if (move) REQUIRE(use_at(Push,239,Replaced,Grow) && use_at(Push,241,None,Edit));
    if (publication) {
        unsigned at=action==Optional508 ? 508 : action<=Cache536 ? 536 : 546;
        REQUIRE(use_at(SubOut,at,AddOut,0) && use_at(AddOut,257,Push,0));
    }
    if (compact) REQUIRE(use_at(Fold,466,None,Edit));
    if (choose || scan || action==FailedScan) REQUIRE(use_at(Fold,462,Left,Read));
    if (hide) REQUIRE(use_at(Body,573,None,Edit));
    if (schedule) REQUIRE(use_at(Body,579,None,Read));

    for (unsigned c=0; c<Columns; c++) {
        unsigned source=Terms;
        for (unsigned s=0; s<Terms; s++) if (m.columns[s]&BIT(c)) {
            REQUIRE(source==Terms);
            source=s;
        }
        bool fresh=false, copied=false;
        switch (c) {
        case Execution: case Activation: case Descriptor: case Backing: case Permission:
            break;
        case Cut: fresh=true; break;
        case Suspended:
            if (action==Resume) AT_RULE(record-1,"returned-frame",source==ResultTerm);
            fresh=action==Resume;
            break;
        case Sequence: fresh=append || relocate || choose || scan; break;
        case Generation: fresh=move; break;
        case Index: fresh=relocate; break;
        case Interval: fresh=relocate || move; break;
        /* Both 466 and 573 overwrite existing initialized cells. */
        case Initialized: fresh=append || publication || schedule; break;
        case Occurrence: case ConstructorHistory: case TokenValue:
            fresh=construct;
            copied=compact || schedule;
            break;
        case HideHistory:
            fresh=scan || hide;
            copied=publication || choose || compact || schedule;
            break;
        case InverseHistory: case Spelling: case TextOwner: case TextEvent: case TextInterval:
            fresh=scan || (c==InverseHistory && call);
            copied=publication || choose || compact || schedule || hide;
            break;
        case Services: fresh=call || hide; break;
        default: REQUIRE(false);
        }
        REQUIRE(!(fresh && copied));
        unsigned required=fresh ? ResultTerm : copied ? CapturedTerm : FrameTerm;
        AT_RULE(record-1,"projection-source",source==required);
    }
}
