/* Composition rules for the restricted C grammar admitted by admit_solver.
 * Read the effect word from the actual switch. The grammar discharges
 * framing, exact operands, static guards and nesting, not monotonicity.
 * Each loop contributes its body once, for the arbitrary prefix step. */
typedef struct { const char *name, *word; } MirRule;
static const MirRule mir_rules[]={
    {"INIT",""},{"MOVE","W"},{"TAKE","W"},{"BORROW","ADIGCSV"},
    {"COPY_BORROW","CUV"},{"READ_PLACE","R"},{"WRITE_PLACE","W"},
    {"DEREF_READ","RD"},{"DEREF_WRITE","WD"},{"NULL_CHECK",""},
    {"ASSUME_NONNULL",""},{"ASSUME_NULL",""},{"TAG_CHECK",""},
    {"ASSUME_TAG",""},{"RESET_TAG",""},{"ARENA_ENTER",""},
    {"ARENA_EXIT","MEV"},{"ARENA_RESET",""},{"ARENA_FREE",""},
    {"BOUNDS_CHECK",""},{"CALL","DDMWWWGAACSVU"},{"DROP","DWW"},
    {"RETURN_VAL","D"},{"REF","CUV"},{"NONNULL_STORE",""}
};
enum { MIR_RULES=sizeof mir_rules/sizeof *mir_rules };

static int mir_index(Token t) {
    for (int i=0;i<MIR_RULES;i++)
        if (t.size==7+strlen(mir_rules[i].name) && !memcmp(t.start,"SC_MIR_",7)
            && !memcmp(t.start+7,mir_rules[i].name,t.size-7)) return i;
    return -1;
}

/* The order on one arbitrary fact is implication. Input pairs for
 * independent premises may differ. Constants include all static guards.
 * A conflict witness may itself be a positive product (indirect access).
 * An invalid row is skipped by the C loop, but already denotes true. */
static bool effect_step(char op) {
    for (unsigned v=0;v<256;v++) {
        bool x=v&1,y=v&2,z=v&4,guard=v&8;
        bool X=x||(v&16),Y=y||(v&32),Z=z||(v&64),other=v&128;
        bool low,high,spec;
        switch (op) {
        case 'A': /* existing ancestor, parent, or inherited ancestor */
            low=(x||y)||(guard&&z); high=(X||Y)||(guard&&Z);
            spec=x||y||(z&&guard);
            if ((x&&!low)||(X&&!high)) return false;
            break;
        case 'G': /* the fact for earlier runs of a site also takes over the site's */
            low=x||(guard&&y); high=X||(guard&&Y); spec=x||(y&&guard); break;
        case 'U': /* union after clear */
            low=x|y; high=X|Y; spec=x||y; break;
        case 'C': low=high=spec=false; break;
        case 'S': low=x|guard; high=X|guard; spec=x||guard; break;
        case 'D': /* observing invalidity leaves state unchanged */
            low=x; high=X; spec=x; break;
        case 'M': /* activation membership or arena witness */
            low=y&&guard; high=Y&&guard; spec=guard?y:false; break;
        case 'E': /* direct binder or ancestor binder */
            low=y&&(guard||z); high=Y&&(guard||Z); spec=(y&&guard)||(y&&z); break;
        case 'R': case 'W': case 'I': {
            /* y is membership, z is conflict, other is the access guard.
             * guard selects a mutable unreserved holding for a read. */
            bool mode=op!='R'||guard;
            low=x?true:(other&&y&&z&&mode);
            high=X?true:(other&&Y&&Z&&mode);
            spec=x||(mode&&other&&z&&y);
            break;
        }
        case 'V': /* selected assignment of a fact, constant or copied */
            low=guard?y:x; high=guard?Y:X; spec=(!guard&&x)||(guard&&y); break;
        default: return false;
        }
        if (low!=spec || (low&&!high)) return false;
    }
    return true;
}

static bool block_word(const char *unit) {
    const char *decl=strstr(unit,"typedef enum ScMirStmtKind : uint8_t {");
    const char *start=strstr(unit,"static bool sc_transfer_borrow_block(");
    if (!decl || !start) return false;
    Source e={.next=decl};
    need(&e,"typedef enum ScMirStmtKind : uint8_t {");
    for (int i=0;i<MIR_RULES;i++) {
        if (mir_index(token(&e.next))!=i) return false;
        if (!i) need(&e,"=0");
        need(&e,",");
    }
    if (!need(&e,"} ScMirStmtKind;")) return false;
    Source s={.next=strstr(start,"bool growth =")};
    if (!s.next || !need(&s,"bool growth = false; for(size_t i=0;i<bb->stmt_count;++i){"
        "const ScMirStmt *s=&bb->stmts[i];if(s->loan_flow!=nullptr)sc_apply_loan_flow(st,n_locals,s->loan_flow);switch(s->kind){")) return false;
    bool seen[MIR_RULES]={};
    size_t cursor[MIR_RULES]={};
    unsigned active=0, gains=0;
    int depth=0;
    while (!s.rejected) {
        if (!depth && take(&s,"}")) break;
        if (!depth && take(&s,"case")) {
            int id=mir_index(token(&s.next));
            if (id<0 || seen[id] || !need(&s,":")) return false;
            seen[id]=true;
            active|=1u<<id;
            continue;
        }
        if (take(&s,"{")) { depth++; continue; }
        if (take(&s,"}")) { depth--; continue; }
        /* The conditional REF exit and invalid-site exit have no effects.
         * A top-level break closes a simple arm. Braced arms close at
         * their final break. Inner witness breaks stay in the same arm. */
        if (take(&s,"break")) {
            need(&s,";");
            Source look=s;
            if ((depth==1 && take(&look,"}")) ||
                (!depth && (take(&look,"case")||take(&look,"}")))) active=0;
            continue;
        }
        char op=0;
        if (take(&s,"growth")) {
            if (!need(&s,"|=")) return false;
            op=take(&s,"sc_age_loan")?'G':'A';
            if (op=='A' && !take(&s,"sc_extend_ancestry") && !need(&s,"sc_apply_loan_call")) return false;
            if (!need(&s,"(")) return false;
            ++gains;
        } else if (take(&s,"sc_report_if_invalid")) op='D';
        else if (take(&s,"sc_bitset_clear_all")) op='C';
        else if (take(&s,"sc_bitset_set")) op='S';
        else if (take(&s,"sc_bitset_union_with")||take(&s,"sc_loan_assign")) op='U';
        else if (take(&s,"sc_write_through_holders")) op='W';
        else if (take(&s,"sc_bitset_test")) op='M';
        else if (take(&s,"sc_ancestor_in_region")) op='E';
        else if (take(&s,"sc_invalidate_conflicting")) {
            need(&s,"(st,n_locals,loans,n_loans,");
            if (take(&s,"loans")) need(&s,"[k].place");
            else if (take(&s,"s")) {
                need(&s,"->");
                if (!take(&s,"src")) need(&s,"dst");
            } else if (take(&s,"ln")) need(&s,"->place");
            else need(&s,"through");
            need(&s,",");
            if (take(&s,"ln")) { need(&s,"->is_mut"); op='I'; }
            else op=loan_literal(&s)?'W':'R';
        } else if (take(&s,"invalid")) {
            need(&s,"[");
            while (!take(&s,"]")) if (!token(&s.next).size) return false;
            if (take(&s,"=")) op='V';
        } else if (!token(&s.next).size) return false;
        if (op) {
            if (!active || !effect_step(op)) return false;
            for (int i=0;i<MIR_RULES;i++) if (active&(1u<<i))
                if (mir_rules[i].word[cursor[i]++]!=op) return false;
        }
    }
    for (int i=0;i<MIR_RULES;i++)
        if (!seen[i] || mir_rules[i].word[cursor[i]]) return false;
    return !active && gains==5 && need(&s,"} return growth;}");
}

typedef struct { bool fill, strict, flip; } IssueCode;

static bool issue_decode(const BuUnits *bits,IssueCode *p) {
    Source s={.next=strstr(bits->host.text,"void sc_bitset_clear_all (")};
    if (!s.next || !need(&s,"void sc_bitset_clear_all(ScBitSet *bs){sc_bitset_core_clear_all(words_of(bs));}"
        "void sc_bitset_set(ScBitSet *bs,uint32_t bit){sc_bitset_core_set(words_of(bs),bs->num_bits,bit);}")) return false;
    s=(Source){.next=strstr(bits->core.text,"static uint64_t mask_of (")};
    if (!s.next || !need(&s,"static uint64_t mask_of(uint32_t bit){return (((uint64_t)(1))<<(bit&63));}")) return false;
    s=(Source){.next=strstr(bits->core.text,BU_CLEAR_ALL)};
    if (!s.next) return false;
    need(&s,BU_CLEAR_ALL "{for(size_t i=0;(i<words.len);++i)words.ptr[i]=");
    p->fill=borrow_choice(&s,"1","0");
    need(&s,";}" BU_SET "{if((bit");
    p->strict=borrow_choice(&s,">",">=");
    need(&s,"num_bits))return;words[(bit>>6)]");
    p->flip=borrow_choice(&s,"^","|");
    return need(&s,"=(uint64_t)(mask_of(bit));}");
}

/* The loop over the length writes every initialized word once, with
 * the decoded literal. Quotient inequality frames every other word of
 * set. Within the addressed word check all shift residues, including
 * padding. */
static bool issue_bits(IssueCode p) {
    for (unsigned i=0;i<64;i++) for (unsigned j=0;j<64;j++) {
        uint64_t mask=1ULL<<i, pivot=1ULL<<j;
        if (p.fill && j==0) return false;
        for (unsigned prior=0;prior<2;prior++) {
            uint64_t old=prior?pivot:0;
            uint64_t set=p.flip?(old^mask):(old|mask);
            if (((set&pivot)!=0)!=(prior||i==j)) return false;
        }
    }
    /* The only differing comparison class is equality with the length. */
    return !p.strict;
}

/* Check the algebra for a generic statement prefix. 'other' denotes
 * any addition outside the pivot. The transfer word supplies positive
 * premise atoms. Holders can be overwritten, ancestry cannot shrink. */
static bool prefix_steps(const char *unit) {
    const char *body=strstr(unit,"static bool sc_transfer_borrow_block(");
    if (!body) return false;
    Source begin={.next=strstr(body,"bool growth =")};
    Source issue={.next=strstr(body,"growth |= sc_extend_ancestry(loans, lid")};
    Source call={.next=strstr(body,"growth |= sc_extend_ancestry(loans, site")};
    Source activate={.next=strstr(body,"if (sc_bitset_test(&st->loans[arg], k)")};
    Source copy={.next=strstr(body,"if (s->ref_kind")};
    if (!begin.next || !issue.next || !call.next || !activate.next || !copy.next) return false;
    need(&begin,"bool growth=");
    if (loan_literal(&begin) || begin.rejected) return false;
    if (!need(&issue,"growth|=sc_extend_ancestry(loans,lid,&st->loans[parent]);") ||
        !need(&call,"growth|=sc_extend_ancestry(loans,site,&st->loans[src]);}sc_bitset_clear_all(&st->loans[dst]);")) return false;
    need(&activate,"if(sc_bitset_test(&st->loans[arg],k)");
    bool disjoin=borrow_choice(&activate,"||","&&");
    need(&copy,"if(s->ref_kind");
    bool reversed=borrow_choice(&copy,"==","!=");
    if (!need(&activate,"loans[k].is_two_phase){") || !need(&copy,"SC_REF_COPY)break;")) return false;
    for (unsigned v=0;v<512;v++) {
        bool prior=v&1, add=v&2, other=v&4, prefix=v&8;
        bool held=v&16,reserved=v&32,invalid=v&64,conflict=v&128,mut=v&256;
        /* Extend an ancestry row by a direct or inherited witness. */
        bool next=prior||add, delta=(next!=prior)||other;
        bool growth=prefix|delta;
        if (growth!=(prefix||other||(!prior&&add)) || (!growth && next!=prior)) return false;
        /* A guarded REF falls through exactly on a copy. A distinct row
         * is cleared first. Unrelated rows are arbitrary and untouched. */
        bool falls=(held!=reversed), writes=falls&&reserved;
        bool after=writes?(false|add):prior;
        if (after!=((held&&reserved)?add:prior)) return false;
        /* One reservation in the argument prefix. The observation of the
         * current argument precedes its activation. Continuation effects
         * have no influence on this or any earlier observation. */
        bool enabled=disjoin?(held||reserved):(held&&reserved);
        bool active=invalid;
        if (enabled && conflict) active=true;
        if (active!=(invalid||(held&&reserved&&conflict))) return false;
        bool continuation=active||(mut&&add);
        if (continuation!=(invalid||(held&&reserved&&conflict)||(mut&&add))) return false;
    }
    return true;
}

/* Affine inventory invariant for both materialization passes. */
/* Coordinates (1, K, lid, remaining statements with sites, remaining
 * parameters with seeds, maximum count). Remaining counts include the
 * current item. Check equality in both directions and strict room for
 * the next write without choosing a size for a function. */
static bool site_rank(int issue,int parameter,int increment) {
    Form inv={{0,1,-1,-1,-1,0}}, reverse={{0,-1,1,1,1,0}};
    Form premises[]={inv,reverse,{{-issue,0,0,1,0,0}},
                    {{-parameter,0,0,0,1,0}},{{0,-1,0,0,0,1}}};
    int step=issue+parameter;
    Form post={{step-increment,1,-1,-1,-1,0}};
    Form neg={{increment-step,-1,1,1,1,0}};
    return consequence(post,premises,(unsigned[]){1,0,0,0,0},5) &&
        consequence(neg,premises,(unsigned[]){0,1,0,0,0},5) &&
        consequence((Form){{-increment,1,-1,0,0,0}},premises,(unsigned[]){1,0,1,1,0},5) &&
        consequence((Form){{-increment,0,-1,0,0,1}},premises,(unsigned[]){1,0,1,1,1},5);
}

/* Arbitrary flattened statement prefix. Counting, mapping and creation use one
 * function for the loans of a statement, and it depends on nothing that they
 * change. The rank is affine in that number, so it is enough to check it for
 * two values. The parameter suffix uses the same test in count and seed passes. */
static bool caller_steps(const char *unit) {
    const char *fn=strstr(unit,"static void sc_check_borrows_func(");
    if (!fn) return false;
    Source stride={.next=strstr(unit,"static uint32_t sc_loan_stride(")};
    Source create={.next=strstr(unit,"static void sc_create_loans(")};
    Source count={.next=strstr(fn,"uint32_t issued = sc_issued_loans(fn, stmt)")};
    Source map={.next=strstr(fn,"uint32_t issued = sc_issued_loans(fn, &bb->stmts[i])")};
    Source seed={.next=strstr(fn,"if (!local->is_param")};
    Source result={.next=strstr(fn,"return regions_ok")};
    if (!stride.next||!create.next||!count.next||!map.next||!seed.next||!result.next) return false;
    if (!need(&stride,"static uint32_t sc_loan_stride(const ScMirFunc *fn,const ScMirStmt *s){return fn->has_loop&&"
        "(s->kind==SC_MIR_CALL||s->arena_region!=nullptr)?2:1;}static uint32_t sc_issued_loans(const ScMirFunc *fn,const ScMirStmt *s){"
        "uint32_t count=s->kind==SC_MIR_BORROW||sc_call_issues_loan(s);if(s->kind==SC_MIR_CALL&&s->loan_call!=nullptr){"
        "if(s->loan_call->issued>(4294967295U)/2-1)abort();count+=s->loan_call->issued;}return count*sc_loan_stride(fn,s);}")) return false;
    create.next=strstr(create.next,"for (uint32_t k = 0; k <");
    if (!create.next) return false;
    need(&create,"for(uint32_t k=0;k<stride;++k){loan.id=first+n");
    bool packed=borrow_choice(&create,"+","*");
    if (!need(&create,"stride+k;")) return false;
    need(&count,"uint32_t issued=sc_issued_loans(fn,stmt);if(issued");
    bool under=borrow_choice(&count,"<",">");
    need(&map,"uint32_t issued=sc_issued_loans(fn,&bb->stmts[i]);stmt_maps[b][i]=issued");
    bool map_none=borrow_choice(&map,"==","!=");
    need(&seed,"if(!local->is_param");
    bool seed_and=borrow_choice(&seed,"&&","||");
    need(&result,"return regions_ok");
    bool accept_or=borrow_choice(&result,"||","&&");
    if (under || !need(&count,"(4294967295U)-n_loans)abort();n_loans+=issued;}}") ||
        !need(&map,"0?lid:(4294967295U);sc_create_loans(arena,fn,&bb->stmts[i],loans,n_loans,lid);lid+=issued;}}") ||
        !need(&seed,"!sc_type_is_reference(local->type))continue;") ||
        !need(&result,"!sc_diag_has_errors(diag);}")) return false;
    /* The ids that creation writes are those that the statement counts. */
    for (unsigned rows=0;rows<16;rows++) for (unsigned step=1;step<=2;step++) {
        uint64_t written=0;
        for (unsigned n=0;n<rows;n++) for (unsigned k=0;k<step;k++) {
            unsigned id=packed?n+step+k:n*step+k;
            if (written>>id&1) return false;
            written|=1ULL<<id;
        }
        if (written!=(1ULL<<(rows*step))-1) return false;
    }
    for (unsigned issued=0;issued<=4;issued++) {
        if ((issued?!map_none:map_none)!=(issued!=0)) return false;
        if (!site_rank((int)issued,0,(int)issued)) return false;
    }
    for (unsigned v=0;v<32;v++) {
        bool param=v&1,reference=v&2,ok=v&4,errors=v&8,emits=v&16;
        bool skip=seed_and?(!param&&!reference):(!param||!reference);
        if ((!skip)!=(param&&reference)) return false;
        if (!site_rank(0,param&&reference,!skip)) return false;
        /* Errors at entry include region diagnostics. Extend by the
         * next function, including skipped and empty functions. */
        bool has=errors||emits;
        bool accept=accept_or?(ok||!has):(ok&&!has);
        if (accept!=(ok&&!errors&&!emits)) return false;
    }
    return true;
}

/* Block and caller proof entry follows the local obligations. */
/* Lift the one-premise rules to dependent witnesses. Each pair of
 * arguments denotes the same pivot in an ordered pair of input states.
 * Products combine independently growing coordinates, not fixed masks.
 * A scan is a disjunction of these contributions. */
static bool nested_witnesses(void) {
    for (unsigned bits=0;bits<4096;bits++) {
        unsigned last=0;
        for (unsigned side=0;side<2;side++) {
            unsigned row=(bits&63u)|(side?bits>>6:0);
            bool held=row&1, ancestor=row&2, origin=row&4, inherited=row&8;
            bool reservation=row&16, invalid=row&32;
            bool overlap=ancestor&&origin;
            bool path=origin&&inherited;
            bool activate=reservation&&held&&overlap;
            bool alarm=invalid||activate;
            bool arena=invalid||(held&&ancestor);
            unsigned out=overlap|(path<<1)|(activate<<2)|(alarm<<3)|(arena<<4);
            if (last&~out) return false;
            last=out;
            /* One output bit in a growing ancestry row. Old facts from
             * the prefix plus one source row. Source can alias the row
             * itself. Extending by self adds no inherited fact. */
            bool installed=ancestor;
            if (origin) installed|=inherited;
            if (installed!=(ancestor||path)) return false;
            bool self=ancestor;
            if (origin) self|=ancestor;
            if (self!=ancestor) return false;
        }
    }
    return true;
}

/* Telescoping change detection and silence. Start <= prefix <= final
 * applies ONLY to ancestry. Diagnostic steps append an event or epsilon
 * to a separate word. A call may observe a newly invalid later actual. */
static bool replay_step(void) {
    for (unsigned v=0;v<256;v++) {
        bool start=v&1,middle=v&2,end=v&4,earlier=v&8,later=v&16;
        bool bad=v&32,activate=v&64,implicit=v&128;
        if (start>middle || middle>end) continue;
        bool changed=(start!=middle)||earlier;
        changed|=(middle!=end)||later;
        if (changed!=((start!=end)||earlier||later)) return false;
        if (!changed && middle!=start) return false;
        /* Silence erases the trace, not the activation. */
        bool final[2]={};
        for (unsigned diag=0;diag<2;diag++) {
            bool state=bad;
            unsigned events=diag&&state;
            state|=activate;
            events+=diag&&state;
            state|=implicit;
            final[diag]=state;
            if (events!=(diag?(unsigned)bad+(bad||activate):0u)) return false;
        }
        if (final[0]!=final[1] || final[0]!=(bad||activate||implicit)) return false;
    }
    return true;
}

/* Exchange a complete binary operator and require semantic rejection. */
static bool caller_mutant(char *unit,const char *anchor,const char *op) {
    char *start=strstr(unit,anchor);
    if (!start) return false;
    char *position=start+strlen(anchor);
    char old[2];
    if (strlen(position)<2 || !memcmp(position,op,2)) return false;
    memcpy(old,position,2);
    memcpy(position,op,2);
    bool rejected=!caller_steps(unit);
    memcpy(position,old,2);
    return rejected;
}

/* The same for one operand of the bit operations. */
static bool issue_mutant(BuUnits *bits,const char *anchor,const char *op,const char *with) {
    char *at=bitset_change(bits,bits->core_raw,anchor,op,with);
    if (!at) return false;
    IssueCode p={};
    bool rejected=issue_decode(bits,&p) && !issue_bits(p);
    return bitset_restore(bits,at,op) && rejected;
}

static int block_proof(BuUnits *bits,const char *unit_path) {
    static char unit[512*1024];
    IssueCode issue={};
    if (!read_preprocessed(unit_path,unit,sizeof unit)
        || !admit_solver(unit) || !issue_decode(bits,&issue) || !issue_bits(issue) || !block_word(unit)
        || !nested_witnesses() || !replay_step() || !prefix_steps(unit) || !caller_steps(unit)) return 1;
    if (site_rank(1,0,0) || site_rank(0,1,2)) return 1;
    if (!issue_mutant(bits,"void sc_bitset_core_clear_all(","(words.ptr[i] = 0)","(words.ptr[i] = 1)") ||
        !issue_mutant(bits,"void sc_bitset_core_set(","(*_sc_p) | _sc_b","(*_sc_p) ^ _sc_b") ||
        !reject_cleanup_mutation(unit,"growth |= sc_extend_ancestry(loans, lid",7,' ',block_word) ||
        !reject_cleanup_mutation(unit,"SC_MIR_NONNULL_STORE,",7,'X',block_word) ||
        !reject_cleanup_mutation(unit,"s->ref_kind !=",12,'=',prefix_steps) ||
        !caller_mutant(unit,"stmt_maps[b][i] = issued ","==") ||
        !caller_mutant(unit,"return regions_ok ","||")) return 1;
    puts("PASS borrow composition: 25 MIR kinds, block prefix, site mapping, program decision, 7 rejected mutations");
    return 0;
}
