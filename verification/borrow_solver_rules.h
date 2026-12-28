/* The source decoder admits an arena of disjoint zero-filled arrays,
 * parameterized by dimensions H and K. The allocator contract and
 * size/representation premises are in BORROW_REFINEMENT.md. */
typedef struct {
    bool round_down, allocate_empty, wrong_size, square, short_rows;
    bool run, reset, accumulate, different, reschedule;
} SweepCode;

static bool sweep_decode(const BuUnits *bits,const char *unit,SweepCode *p) {
    Source s={.next=strstr(bits->host.text,"static uint32_t sc_words_for_bits (")};
    if (!s.next) return false;
    need(&s,"static uint32_t sc_words_for_bits(uint32_t num_bits){return (uint32_t)(((uint64_t)num_bits +");
    p->round_down=borrow_choice(&s,"62U","63U");
    if (!need(&s,")/64U);}")) return false;
    s=(Source){.next=strstr(bits->host.text,"ScBitSet sc_bitset_new (")};
    if (!s.next) return false;
    need(&s,"ScBitSet sc_bitset_new(ScArena *arena,uint32_t num_bits){"
        "uint32_t nw=sc_words_for_bits(num_bits);uint64_t *words=nw");
    p->allocate_empty=borrow_choice(&s,">=",">");
    need(&s,"0?((uint64_t *)sc_arena_calloc_aligned((arena),(nw),sizeof(uint64_t),alignof(uint64_t))):nullptr;"
        "return (ScBitSet){.words=words,.num_bits=");
    p->wrong_size=borrow_choice(&s,"nw","num_bits");
    if (!need(&s,",.num_words=nw,};}")) return false;
    s=(Source){.next=strstr(unit,"static void sc_bstate_alloc(")};
    if (!s.next) return false;
    need(&s,"static void sc_bstate_alloc(ScArena *arena,ScBorrowState *bs,uint32_t n_locals,uint32_t n_loans){"
        "bs->roots=nullptr;bs->types=nullptr;bs->derived_mutable=false;bs->sources=sc_bitset_new(arena,n_loans);"
        "bs->around=sc_bitset_new(arena,n_loans);bs->apart=sc_bitset_new(arena,n_loans);bs->loans=((ScBitSet *)sc_arena_calloc_aligned((arena),(n_locals),sizeof(ScBitSet),alignof(ScBitSet)));"
        "for(uint32_t l=0;l<");
    p->short_rows=borrow_choice(&s,"n_loans","n_locals");
    need(&s,";++l){bs->loans[l]=sc_bitset_new(arena,");
    p->square=borrow_choice(&s,"n_locals","n_loans");
    if (!need(&s,");}bs->invalid=((bool *)sc_arena_calloc_aligned((arena),(n_locals),sizeof(bool),alignof(bool)));"
        "bs->invalid_is_arena=((bool *)sc_arena_calloc_aligned((arena),(n_locals),sizeof(bool),alignof(bool)));"
        "bs->invalid_span=((ScSpan *)sc_arena_calloc_aligned((arena),(n_locals),sizeof(ScSpan),alignof(ScSpan)));"
        "bs->invalid_msg=((const char * *)sc_arena_calloc_aligned((arena),(n_locals),sizeof(const char *),alignof(const char *)));}"))
        return false;
    s=(Source){.next=strstr(unit,"static void sc_solve_borrow_states(")};
    if (!s.next) return false;
    need(&s,"static void sc_solve_borrow_states(const ScMirFunc *fn,ScLoan *loans,uint32_t n_loans,"
        "uint32_t **stmt_maps,ScBorrowState *in_st,ScBorrowState *out_st,ScBorrowState *tmp){"
        "uint32_t n_blocks=fn->block_count;uint32_t n_locals=fn->local_count+fn->loan_slots;bool changed=");
    p->run=loan_literal(&s);
    need(&s,";bool refresh=true;while(changed){changed=");
    p->reset=loan_literal(&s);
    need(&s,";bool growth=false;for(uint32_t b=0;b<n_blocks;++b){const ScMirBlock *bb=&fn->blocks[b];"
        "bool dirty=refresh||growth;for(size_t p=0;p<bb->pred_count;++p){if(!refresh&&!out_st[bb->preds[p]].output_changed)continue;dirty|=sc_bstate_join(&in_st[b],&out_st[bb->preds[p]],n_locals);}"
        "out_st[b].output_changed=false;if(!dirty)continue;sc_bstate_copy(tmp,&in_st[b],n_locals);growth");
    p->accumulate=take(&s,"|");
    need(&s,"=sc_transfer_borrow_block(fn,bb,loans,n_loans,stmt_maps[b],tmp,nullptr);if(");
    p->different=take(&s,"!");
    need(&s,"sc_bstate_equals(&out_st[b],tmp,n_locals)){ScBorrowState *dst=&out_st[b];for(uint32_t l=0;l<n_locals;++l){uint64_t *old=dst->loans[l].words;dst->loans[l].words=tmp->loans[l].words;tmp->loans[l].words=old;dst->invalid[l]=tmp->invalid[l];dst->invalid_is_arena[l]=tmp->invalid_is_arena[l];dst->invalid_span[l]=tmp->invalid_span[l];dst->invalid_msg[l]=tmp->invalid_msg[l];}out_st[b].output_changed=true;changed=");
    p->reschedule=loan_literal(&s);
    return need(&s,";}}refresh=growth;changed|=growth;}}");
}

static bool sweep_induction(SweepCode p) {
    if (UINT64_MAX - UINT32_MAX < 63U || ((uint64_t)UINT32_MAX + 63U) / 64U > UINT32_MAX) return false;
    /* For K=64q+r, addition of the decoded literal contributes this
     * carry, independent of q. The decoded cast precedes addition. In the new row, dimension
     * expressions are either H, K or W. Compare as formal identifiers. */
    for (unsigned r=0;r<64;r++)
        if ((r+(p.round_down?62u:63u))/64u!=(r!=0)) return false;
    enum { H, K, W };
    unsigned rows=p.short_rows?K:H, width=p.square?H:K;
    if (rows!=H || width!=K || (p.wrong_size?W:width)!=K || p.allocate_empty) return false;
    if (!p.run || p.reset) return false;
    for (unsigned v=0;v<128;v++) {
        bool old=v&1, next=v&2, elsewhere=v&4, ancestry=v&8, prefix=v&16;
        bool upper=v&32, pred=v&64;
        /* One predecessor of a fixed block, arbitrary fact and closed
         * upper bound. Product order and join leastness. */
        bool joined=old||pred;
        /* Unchanged predecessor facts have already joined this input. */
        if (pred<=old && joined!=old) return false;
        if (joined<old || joined<pred || ((old<=upper && pred<=upper)!=(joined<=upper)) ||
            (old<=pred && pred<=next && old>next) || (old<=pred && pred<=old && old!=pred)) return false;
        /* For an arbitrary repeat visit, transfer monotonicity gives
         * old <= next. 'elsewhere' witnesses any other differing output.
         * The prefix includes earlier blocks, even if this one is quiet. */
        if (old && !next) continue;
        bool same=old==next && !elsewhere;
        bool changed=p.accumulate?(prefix||ancestry):ancestry;
        bool copy=same!=p.different;
        if (copy) changed=p.reschedule;
        bool stored=copy?next:old;
        if (copy==same || stored!=next || stored<old ||
            changed!=(prefix||ancestry||elsewhere||(!old&&next))) return false;
        if (old<=upper && next<=upper && stored>upper) return false;
        if (!changed && (!same || ancestry || prefix)) return false;
    }
    return true;
}

static int sweep_proof(BuUnits *bits,const char *borrow_path) {
    static char unit[512*1024];
    static const char EXTENT[]="static uint32_t sc_words_for_bits(";
    SweepCode p={};
    if (!read_preprocessed(borrow_path,unit,sizeof unit) ||
        !sweep_decode(bits,unit,&p) || !sweep_induction(p) || !loan_induction() || !admit_solver(unit)) return 1;
    char *gain=strstr(unit,"growth |= sc_transfer_borrow_block");
    if (!gain) return 1;
    char *wide=bitset_change(bits,bits->host_raw,EXTENT,"(uint64_t)num_bits + 63U","(uint32_t)num_bits + 63U");
    if (!wide || sweep_decode(bits,unit,&p) || !bitset_restore(bits,wide,"(uint64_t)num_bits + 63U")) return 1;
    char *carry=bitset_change(bits,bits->host_raw,EXTENT,"63U","62U");
    if (!carry || !sweep_decode(bits,unit,&p) || sweep_induction(p) || !bitset_restore(bits,carry,"63U")) return 1;
    *strchr(gain,'|')=' ';
    if (!sweep_decode(bits,unit,&p) || sweep_induction(p)) return 1;
    puts("PASS borrow initialization and solver: 4 source bodies, 2 semantic mutants rejected");
    puts("PASS bitset extent: widened count and narrowing rejection");
    return 0;
}

/* Restricted semantics of sc_report_if_invalid. admit_solver also
 * binds every string and the label payloads in the release body. */
typedef struct {
    bool silent_and, bounds_and, negate, invert_member, invert_file, invert_kind;
    bool first_arena, second_arena;
} DecisionCode;

static bool decision_decode(const char *unit,DecisionCode *d) {
    Source s={.next=strstr(unit,"static void sc_report_if_invalid(")};
    if (!s.next) return false;
    need(&s,"static void sc_report_if_invalid(ScDiagEngine *diag,const ScBorrowState *st,const ScLoan *loans,"
        "uint32_t n_loans,uint32_t ptr_local,uint32_t n_locals,ScSpan use_span){if(diag==nullptr");
    d->silent_and=borrow_choice(&s,"&&","||");
    need(&s,"ptr_local>=n_locals");
    d->bounds_and=borrow_choice(&s,"&&","||");
    d->negate=take(&s,"!");
    need(&s,"st->invalid[ptr_local]){return;} ScDiagLabel labels[2]={};size_t lcount=0;"
        "for(uint32_t k=0;k<n_loans;++k){if(");
    d->invert_member=take(&s,"!");
    need(&s,"sc_bitset_test(&st->loans[ptr_local],k)){labels[lcount++]=(ScDiagLabel){"
        ".span=loans[k].origin_span,.message=loans[k].is_mut?\"mutable borrow created here\":"
        "\"shared borrow created here\",.is_primary=false,};break;}}if(st->invalid_span[ptr_local].file_id");
    d->invert_file=borrow_choice(&s,"==","!=");
    need(&s,"SC_FILE_NONE){labels[lcount++]=(ScDiagLabel){.span=st->invalid_span[ptr_local],"
        ".message=st->invalid_msg[ptr_local]!=nullptr?st->invalid_msg[ptr_local]:\"conflicting access occurs here\","
        ".is_primary=false,};}if(");
    d->invert_kind=take(&s,"!");
    need(&s,"st->invalid_is_arena[ptr_local]){sc_diag_emit(diag,SC_DIAG_ERROR,");
    d->first_arena=borrow_choice(&s,"\"SC0403\"","\"SC0401\"");
    need(&s,",use_span,\"arena pointer cannot escape its lexical arena scope\",labels,lcount,"
        "\"arena memory is freed when leaving the arena block\","
        "\"keep arena-allocated pointers strictly within their arena block\");}else{sc_diag_emit(diag,SC_DIAG_ERROR,");
    d->second_arena=borrow_choice(&s,"\"SC0403\"","\"SC0401\"");
    return need(&s,",use_span,\"cannot use borrow because it was invalidated by a conflicting access\",labels,lcount,"
        "\"Safe C23 enforces Aliasing XOR Mutability (Polonius NLL)\","
        "\"finish using the borrow before mutating or re-borrowing the underlying value\");}}");
}

static bool decision_steps(DecisionCode d) {
    /* Both short circuits are necessary to guard the indexed load.
     * The decoded alternatives with && are inadmissible for all inputs. */
    if (d.silent_and || d.bounds_and) return false;
    for (unsigned v=0;v<128;v++) {
        bool silent=v&1,bad_index=v&2,invalid=v&4,member=v&8,later=v&16,file=v&32,arena=v&64;
        bool skip=silent || bad_index || (invalid!=d.negate);
        if (skip==(!silent&&!bad_index&&invalid)) return false;
        if (skip) continue;
        /* At k no earlier site matched. If this site misses, use the
         * first witness of the suffix by induction. Empty suffix has none. */
        bool current=member!=d.invert_member;
        unsigned origin=current?1u:later?2u:0u;
        unsigned count=(origin!=0)+(file!=d.invert_file);
        if (origin!=(member?1u:later?2u:0u) || count>2 || count!=(unsigned)(member||later)+file) return false;
        bool tag=(arena!=d.invert_kind)?d.first_arena:d.second_arena;
        if (tag!=arena) return false;
    }
    return true;
}

/* A direct block is a composition of relations on the augmented facts
 * (constant, membership, invalidity, alarm). Check the transpose for
 * arbitrary witnesses. Calls with dynamic activation are nonlinear. */
static bool block_duality(void) {
    for (unsigned op=ISSUE;op<=LOAN_USE;op++) {
        if (op==ACTIVATE) continue;
        for (unsigned v=0;v<512;v++) {
            unsigned old=v&3u,src=(v>>2)&3u;
            bool dst=v&16,id=v&32,alias=v&64,mut=v&128,phase=v&256;
            unsigned post=loan_transfer(op,old,src,dst,id,alias,mut,phase);
            bool bind=dst && (op==ISSUE || op==ISSUE_MUT || op==RESERVE);
            bool copy=dst && op==LOAN_COPY;
            bool blocks=alias && (op==ISSUE_MUT || op==WRITE_ACCESS || op==EXIT_REGION ||
                ((op==READ_ACCESS || op==ISSUE) && mut && !phase));
            for (unsigned q=0;q<4;q++) {
                unsigned before=bind||copy?0:q;
                if (!bind && (q&INVALID) && blocks) before|=MEMBER;
                bool demanded=(before&old) || (copy && (q&src)) || (bind && id && (q&MEMBER));
                if (demanded!=!!(q&post)) return false;
            }
        }
    }
    return true;
}

static int decision_proof(const char *path) {
    static char unit[512*1024];
    DecisionCode d={};
    if (!read_preprocessed(path,unit,sizeof unit) || !decision_decode(unit,&d) ||
        !decision_steps(d) || !block_duality()) return 1;
    char *branch=strstr(unit,"if (st->invalid_is_arena[ptr_local])");
    char *tag=branch?strstr(branch,"SC0403"):nullptr;
    if (!tag) return 1;
    tag[5]='1';
    if (!decision_decode(unit,&d) || decision_steps(d)) return 1;
    puts("PASS borrow diagnostic induction and direct block transpose, wrong identifier rejected");
    return 0;
}

/* One arbitrary caller argument. Every selected formal leaf contributes
 * by existential projection, even if other leaves map to this argument. */
typedef struct {
    bool noncall, nonref, single, reverse, unknown, either, loaded, selected, fallback;
} ReturnCode;

static bool return_decode(const char *unit,ReturnCode *p) {
    Source s={.next=strstr(unit,"static void sc_region_return_sources(")};
    if (!s.next) return false;
    need(&s,"static void sc_region_return_sources(ScArena *storage,ScRegionProgram *program,const ScMirFunc *fn){"
        "for(uint32_t b=0;b<fn->block_count;++b){ScMirBlock *block=&fn->blocks[b];"
        "for(size_t i=0;i<block->stmt_count;++i){ScMirStmt *s=&block->stmts[i];if(s->kind");
    p->noncall=borrow_choice(&s,"==","!=");
    need(&s,"SC_MIR_CALL || !s->call_arg_count || s->dst.local>=fn->local_count ||");
    p->nonref=!take(&s,"!");
    need(&s,"sc_type_is_reference(fn->locals[s->dst.local].type))continue;"
        "s->return_sources=((bool *)sc_arena_calloc_aligned((storage),(s->call_arg_count),sizeof(bool),alignof(bool)));"
        "const ScRegionCheck *callee=sc_region_callee(program,s->callee_name);"
        "const ScRegionSummary *summary=callee?&callee->summary:nullptr;"
        "bool unknown=!summary || summary->return_count");
    p->single=borrow_choice(&s,"==","!=");
    need(&s,"1;if(");
    p->reverse=!take(&s,"!");
    need(&s,"unknown){const ScBitSet *result=&summary->returns[0];unknown=");
    p->unknown=take(&s,"!");
    need(&s,"sc_bitset_test(result,SC_REGION_UNKNOWN);for(uint32_t j=0;j<summary->input_count;++j){"
        "uint32_t arg=summary->inputs[j].arg;if(arg<s->call_arg_count");
    p->either=borrow_choice(&s,"||","&&");
    need(&s,"summary->inputs[j].member");
    p->loaded=borrow_choice(&s,"!=","==");
    need(&s,"SC_LOCAL_NONE&&sc_bitset_test(result,SC_REGION_NULL+1+j))s->return_sources[arg]=");
    p->selected=loan_literal(&s);
    need(&s,";}}if(unknown){for(size_t a=0;a<s->call_arg_count;++a)s->return_sources[a]=");
    p->fallback=loan_literal(&s);
    return need(&s,";}}}}");
}

/* An input that is a reference loaded from an argument is not a source by that
 * argument: the exported row for the result names the holder it was loaded
 * from. Mask and rows together have to cover each selected input. */
static bool return_induction(ReturnCode p) {
    if (p.either || p.reverse || p.single) return false; /* bounds, null and cardinality */
    for (unsigned v=0;v<512;v++) {
        bool call=v&1,ref=v&2,summary=v&4,opaque=v&8,formal=v&16,arg=v&32,prefix=v&64,actual=v&128,loaded=v&256;
        bool export_mask=(call!=p.noncall)&&(ref!=p.nonref);
        if (export_mask!=(call&&ref)) return false;
        if (!export_mask) continue;
        /* Prefix is false at j=0. A formal outside the actual range
         * has arg=false for every queried valid destination. */
        bool named=arg&&formal&&loaded==p.loaded, row=arg&&formal&&loaded;
        bool mask=named?p.selected:prefix, next=mask||row;
        if (next!=(prefix||(arg&&formal)) || next<prefix) return false;
        bool unknown=!summary || (opaque!=p.unknown);
        bool selected=unknown?p.fallback:next;
        if (selected!=(!summary||opaque||prefix||(arg&&formal))) return false;
        /* Distribute snapshot membership through the projected union. */
        if ((selected&&actual)!=(((!summary||opaque)&&actual)||(prefix&&actual)||(arg&&formal&&actual))) return false;
    }
    return true;
}

static int return_proof(const char *path) {
    static char unit[1024*1024];
    ReturnCode p={};
    if (!read_preprocessed(path,unit,sizeof unit) || !return_decode(unit,&p) ||
        !return_induction(p) || !admit_origin_creation(unit)) return 1;
    char *start=strstr(unit,"static void sc_region_return_sources(");
    char *cmp=start?strstr(start,"summary->return_count != 1"):nullptr;
    if (!cmp) return 1;
    *strchr(cmp,'!')='=';
    if (!return_decode(unit,&p) || return_induction(p)) return 1;
    puts("PASS returned origin projection: prefix union and unknown fallback, cardinality mutant rejected");
    return 0;
}
