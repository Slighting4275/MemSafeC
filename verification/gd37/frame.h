/* Color the first possible acquisition of a pointer into this activation.
 * D, R, F, E and C name descriptor, raw elements, family, its expansion
 * subobject and cache elements. Colors include interior and one-past
 * pointers. They denote possible origins, not additional access tickets. */
enum { D=1, R=2, F=4, E=8, C=16 };
/* A color is admissible only at a port with the matching C type and
 * lifetime. Closure still has to supply every actually derived bit. */
static unsigned scope(unsigned role,bool sealed) {
    switch (role) {
    case Raw: return D;
    case FamilyBase: return F;
    case ReadArgs: return sealed ? 0 : D;
    case Push: return sealed ? E : D;
    case Replaced: return sealed ? C : R;
    default: break;
    }
    if (!sealed) return 0;
    switch (role) {
    case SubRaw: case ChildRaw: case Slice: return D;
    case Selection: return R|C;
    case Seed: case String: case Element: case Text: return R;
    case FormalArgs: case SelectedArg: case TailArg: case ExpandArg: return F;
    case Emit: return E;
    case SliceArg: return C;
    default: return 0;
    }
}

/* 559 also lends F, before the GD36 FamilyBase range starts. For any
 * current in-bounds index the only targets are the two metadata words.
 * The numeric guard and fresh-slot argument are checked in collection. */
static void metadata(unsigned family) {
    word("collect");
    unsigned to=number37(31);
    RULE("family-loan",to==family && family==F);
    unsigned offsets[]={0,8};
    for (size_t i=0;i<COUNT(offsets);i++) {
        unsigned offset=number37(48);
        RULE("metadata-write",offset==offsets[i] && offset+8<=16);
    }
    newline();
}

static unsigned backing(unsigned descriptor) {
    REQUIRE(!(descriptor & ~(D|E)));
    return (descriptor&D ? R : 0) | (descriptor&E ? C : 0);
}

/* Use the address projection at the actual port, not transitive call
 * reachability. In particular 408 takes a struct copy, 590 passes a
 * token value and 600 passes the embedded descriptor itself. */
static void flows(unsigned from, unsigned origin, Use use, unsigned *bound) {
    unsigned port=origin;
    switch (from) {
    case ChildRaw:
        if (use.to==Seed) port=backing(origin);
        break;
    case Slice:
        REQUIRE(use.line==408);
        port=backing(origin);
        break;
    case SelectedArg: case ExpandArg:
        REQUIRE(origin==F);
        if (use.to==SliceArg) port=C; /* 408 only tests count and start */
        if (use.to==Emit) port=E;
        if (use.line==529) RULE("reload",bound[Selection]&C);
        break;
    case Selection:
        /* The stringizing guard precedes 528 and 529. */
        REQUIRE(!(origin&~(R|C)));
        if (use.to==String) port=origin&R;
        break;
    case Emit:
        REQUIRE(use.line==600 && origin==E);
        RULE("child-destination",(bound[Push]&origin)==origin);
        break;
    case Push:
        if (use.to==Replaced) port=backing(origin);
        break;
    default: break;
    }
    if (use.to) RULE("first-acquisition",(bound[use.to]&port)==port);
}

/* Actual effects on a colored object. A default read cannot transfer
 * the enclosing address. Text, token, span and hide projections are
 * distinguished from their containing slot by the source checks. */
static void authorized(unsigned i,unsigned color,Use use,bool sealed) {
    REQUIRE(!(use.effects&Escape));
    if (use.effects&Retire) {
        REQUIRE((i==FamilyBase && use.line==582 && color==F) ||
                (i==Raw && use.line==583 && color==D));
    }
    if (use.effects&Mark) REQUIRE(i==ExpandArg && use.line==416 && color==F);
    if (use.effects&CacheEdit) REQUIRE(i==Emit && use.line==600 && color==E);
    if (use.effects&(Edit|Grow)) {
        if (i==Replaced) {
            /* 241 assigns the returned base to the descriptor, never
             * through the result pointer. 239 has already ended the
             * old event, including on a same-address replacement. */
            REQUIRE(use.line==241 && color==backing(sealed ? E : D));
            return;
        }
        RULE("phase-write",i==Push);
        unsigned allowed=sealed ? E : D;
        RULE("phase-write",color==allowed);
    }
    if (i==SliceArg) REQUIRE(use.line==408 && !use.to && use.effects==Read);
    if (i==Seed) REQUIRE(use.line==590 && !use.to && use.effects==Read);
    if (i==Text) REQUIRE(!use.to && use.effects==Read);
}

/* Check initiation and closure over every address-bearing site. During
 * collection no substitution has begun. During substitution no call
 * into read_args can receive this raw, even in a descendant at 598.
 * All new activations start with their own fresh D,F and empty cache. */
static void confinement37(bool sealed) {
    unsigned bound[Carriers]={};
    const char *name=sealed ? "sealed" : "building";
    unsigned previous=0;
    while (starts(name)) {
        word(name);
        unsigned role=number37(Carriers-1);
        RULE("role-order",role>previous);
        previous=role;
        bound[role]=number37(31);
        RULE("empty-role",bound[role]);
        RULE("port-type",!(bound[role]&~scope(role,sealed)));
        newline();
    }
    unsigned next_record=record;
    --record; /* closed set is judged at its final record */
    RULE("fresh-roots",bound[Raw]==D && bound[FamilyBase]==F);
    for (unsigned i=1;i<Carriers;i++) if (bound[i]) {
        for (const Use *u=region[i].sites;u->line;u++) {
            if (i==Raw && u->line==559 && sealed) continue;
            if ((i==Raw || i==FamilyBase) && u->line==560 && !sealed) continue;
            flows(i,bound[i],*u,bound);
            authorized(i,bound[i],*u,sealed);
        }
    }
    /* No path into a fold/left writer, optional or ordinary replacement,
     * or the add_replacement destination. Neither reserved output
     * addresses nor cache data can be lent back to the seeding loop. */
    for (unsigned i=Body;i<=Left;i++) if (i!=Push && i!=Replaced)
        RULE("outside-owner",!bound[i]);
    if (sealed) {
        RULE("sealed",!bound[ReadArgs] && bound[Seed]==R && bound[Selection]==(R|C) &&
             bound[Text]==R && bound[String]==R && bound[SliceArg]==C);
    } else RULE("building",bound[ReadArgs]==D && !bound[SubRaw] && !bound[FormalArgs]);
    record=next_record;
    if (!sealed) metadata(bound[FamilyBase]);
}

/* Ownership of the actual arguments at the calls not expressible by the
 * GD36 carrier alone. Check every PP edge into an allocator, free, push,
 * expansion, stringification or rescan against its reviewed phase. */
static void interfaces(void) {
    static const struct { const char *callee; unsigned lines[10]; } ports[]={
        {"sc_pp_push",{257,445,579,590,600}},{"sc_pp_expand",{414}},
        {"sc_pp_expand_macro",{598}},{"sc_pp_read_args",{559}},
        {"sc_pp_stringize",{504,523}},{"sc_pp_text",{313,314,357,379}},
        {"sc_pp_add_replacement",{508,536,546}},{"sc_pp_arg_tokens",{414,520}},
        {"sc_pp_substitute",{501,560}},{"sc_pp_expand_arg",{498,528}},
        {"sc_pp_finish_pastes",{502,561}},{"sc_pp_paste",{462}},
        {"realloc",{239}},{"calloc",{554}},{"malloc",{318,363,364}},
        {"free",{345,390,391,510,516,581,582,583,584,603}}
    };
    for (size_t j=0;j<COUNT(ports);j++) {
        unsigned seen=0;
        for (unsigned i=0;i<call_count;i++) {
            Call37 c=calls[i];
            Body37 b=bodies[c.parent];
            if (!b.reached || b.unit!=PP || strcmp(c.name,ports[j].callee)) continue;
            REQUIRE(seen<COUNT(ports[j].lines) && c.line==ports[j].lines[seen]);
            ++seen;
        }
        REQUIRE(seen==COUNT(ports[j].lines) || !ports[j].lines[seen]);
    }
}

/* Independently classify actual call expressions which mention a
 * colored carrier. The source matcher tracks nested parentheses; a
 * quoted argument contributes no identifier. All other calls must
 * see no colored actual. Service code has no ambient private root.
 * All data carriers in that code descend from its arguments, static
 * constants, local objects or fresh allocations under the reviewed
 * no-fabrication interpretation of this pinned C slice. */
static void call_loans(void) {
    Blob pp=read_file(unit_path[PP]);
    for (unsigned i=0;i<call_count;i++) {
        Call37 c=calls[i];
        if (!bodies[c.parent].reached || bodies[c.parent].unit!=PP) continue;
        char *begin=pp.data+c.offset;
        begin+=strspn(begin," \t\r\n");
        REQUIRE(*begin=='(');
        char *p=begin+1;
        for (unsigned n=1;n;p++) {
            REQUIRE(*p);
            if (*p=='"' || *p=='\'') {
                char delimiter=*p;
                while (*++p && *p!=delimiter) {
                    if (*p=='\\') { p++; REQUIRE(*p); }
                }
                REQUIRE(*p);
            } else if (*p=='(') ++n;
            else if (*p==')') --n;
        }
        char save=*p;
        *p=0;
        unsigned actual=0;
        for (unsigned role=1;role<Carriers;role++) {
            const CarrierRule *r=&region[role];
            if (c.line>=r->first && c.line<=r->last &&
                (scope(role,true) || scope(role,false)) &&
                mentions(begin,r->name)) actual|=BIT(role);
        }
        if (c.line==559 && mentions(begin,"args")) actual|=BIT(FamilyBase);
        *p=save;
        unsigned expected=0;
        switch (c.line) {
        case 239: expected=BIT(Push); break; /* own backing to realloc */
        case 292: case 293: case 295: case 301:
            expected=BIT(Text); break; /* scalar projection only */
        case 357: expected=BIT(String); break;
        case 379: expected=BIT(Element); break;
        case 414: expected=BIT(ChildRaw)|BIT(ExpandArg); break;
        case 445: expected=BIT(ReadArgs); break;
        case 498: expected=BIT(SubRaw)|BIT(TailArg); break;
        case 501: expected=BIT(SubRaw)|BIT(FormalArgs); break;
        case 520: case 528: expected=BIT(SubRaw)|BIT(SelectedArg); break;
        case 523: expected=BIT(Selection); break;
        case 559: case 560: expected=BIT(Raw)|BIT(FamilyBase); break;
        case 581: case 582: expected=BIT(FamilyBase); break;
        case 583: expected=BIT(Raw); break;
        case 590: expected=BIT(Seed); break; /* captured value */
        case 600: expected=BIT(Emit); break;
        default: break;
        }
        if (actual!=expected)
            fprintf(stderr,"GD37 call at %u has carriers %u, expected %u\n",c.line,actual,expected);
        REQUIRE(actual==expected);
    }
    free(pp.data);
}
