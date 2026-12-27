/* Syntax-directed prefix induction in the validator input kernel. Decode
 * the source operators (including legal but wrong alternatives) before
 * checking semantics. A fact about "other" bits is an existential summary,
 * independent of bit or word count. See LOAN_AUTHORITY.md. */
typedef struct {
    bool skip_nonempty, copy_old;
    bool intersect, word_equal, equal_lengths, equal_words, stop_at_equal, stopped, scanned;
    bool union_update, invalid_update, invalid_change;
    bool initial, word_initial, fail_set, fail_invalid, success;
    bool invert_set, equal_invalid, disjoin, negate_old;
} LoanProgram;

static bool loan_literal(Source *s) {
    if (take(s,"true")) return true;
    need(s,"false");
    return false;
}
static bool loan_decode(const BuUnits *bits,const char *borrow,LoanProgram *p) {
    const char *copy=strstr(borrow,"static void sc_bstate_copy(ScBorrowState *dst,");
    if (!copy) return false;
    Source d={.next=copy};
    need(&d,"static void sc_bstate_copy(ScBorrowState *dst,const ScBorrowState *src,uint32_t n_locals){"
            "for(uint32_t l=0;l<n_locals;++l){if(dst->loans[l].num_words");
    p->skip_nonempty=take(&d,"==");
    if (!p->skip_nonempty) need(&d,">");
    need(&d,"0){memcpy(dst->loans[l].words,src->loans[l].words,dst->loans[l].num_words*sizeof(uint64_t));}"
            "dst->invalid[l]=");
    p->copy_old=take(&d,"dst");
    if (!p->copy_old) need(&d,"src");
    if (!need(&d,"->invalid[l];dst->invalid_is_arena[l]=src->invalid_is_arena[l];"
              "dst->invalid_span[l]=src->invalid_span[l];dst->invalid_msg[l]=src->invalid_msg[l];}}")) return false;
    const char *e=strstr(bits->core.text,BU_EQUALS);
    const char *lengths=strstr(bits->host.text,"bool sc_bitset_equals (");
    const char *u=strstr(bits->core.text,BU_UNION);
    const char *shim=strstr(bits->host.text,"bool sc_bitset_union_with (");
    const char *j=strstr(borrow,"static bool sc_bstate_join(ScBorrowState *dst,");
    const char *q=strstr(borrow,"static bool sc_bstate_equals(const ScBorrowState *a,");
    if (!u || !shim || !e || !lengths || !j || !q) return false;
    Source s={.next=shim};
    if (!need(&s,"bool sc_bitset_union_with(ScBitSet *dst, const ScBitSet *src) {"
        "return sc_bitset_core_union_with(words_of(dst),const_words_of(src)); }")) return false;
    s=(Source){.next=u};
    if (!need(&s,BU_UNION "{ size_t n=shorter(dst.len,src.len); bool changed =")) return false;
    p->word_initial=loan_literal(&s);
    need(&s,"; for (size_t i=0; (i<n); ++i) { uint64_t old=dst[i]; uint64_t updated=(old");
    p->intersect=take(&s,"&");
    if (!p->intersect) need(&s,"|");
    need(&s,"src[i]); if ((updated");
    p->word_equal=take(&s,"==");
    if (!p->word_equal) need(&s,"!=");
    if (!need(&s,"old)) {dst.ptr[i]=updated; changed=true;} } return changed; }")) return false;
    s=(Source){.next=lengths};
    need(&s,"bool sc_bitset_equals(const ScBitSet *a,const ScBitSet *b) {if (a->num_bits");
    p->equal_lengths=take(&s,"==");
    if (!p->equal_lengths) need(&s,"!=");
    if (!need(&s,"b->num_bits) return false; return sc_bitset_core_equals(const_words_of(a),const_words_of(b)); }")) return false;
    s=(Source){.next=e};
    need(&s,BU_EQUALS "{if ((a.len");
    p->equal_words=take(&s,"==");
    if (!p->equal_words) need(&s,"!=");
    need(&s,"b.len)) return false; for (size_t i=0; (i<a.len); ++i) {if ((a.ptr[i]");
    p->stop_at_equal=take(&s,"==");
    if (!p->stop_at_equal) need(&s,"!=");
    need(&s,"b.ptr[i])) return");
    p->stopped=loan_literal(&s);
    need(&s,";} return");
    p->scanned=loan_literal(&s);
    if (!need(&s,";}")) return false;
    s=(Source){.next=j};
    need(&s,"static bool sc_bstate_join(ScBorrowState *dst,const ScBorrowState *src,uint32_t n_locals){bool changed=");
    p->initial=loan_literal(&s);
    need(&s,"; for(uint32_t l=0;l<n_locals;++l){"
            "if(sc_bitset_union_with(&dst->loans[l],&src->loans[l])){changed=");
    p->union_update=loan_literal(&s);
    need(&s,";} if(src->invalid[l]");
    p->disjoin=take(&s,"||");
    if (!p->disjoin) need(&s,"&&");
    p->negate_old=take(&s,"!");
    need(&s,"dst->invalid[l]){dst->invalid[l]=");
    p->invalid_update=loan_literal(&s);
    need(&s,";dst->invalid_is_arena[l]=src->invalid_is_arena[l];"
            "dst->invalid_span[l]=src->invalid_span[l];dst->invalid_msg[l]=src->invalid_msg[l];changed=");
    p->invalid_change=loan_literal(&s);
    if (!need(&s,";} }return changed;}")) return false;
    s=(Source){.next=q};
    need(&s,"static bool sc_bstate_equals(const ScBorrowState *a,const ScBorrowState *b,uint32_t n_locals){"
            "for(uint32_t l=0;l<n_locals;++l){if(");
    p->invert_set=take(&s,"!");
    need(&s,"sc_bitset_equals(&a->loans[l],&b->loans[l]))return");
    p->fail_set=loan_literal(&s);
    need(&s,";if(a->invalid[l]");
    p->equal_invalid=take(&s,"==");
    if (!p->equal_invalid) need(&s,"!=");
    need(&s,"b->invalid[l])return");
    p->fail_invalid=loan_literal(&s);
    need(&s,";}return");
    p->success=loan_literal(&s);
    return need(&s,";}");
}

static bool loan_row_induction(LoanProgram p) {
    /* Empty prefixes. Equal lengths are required for state rows. */
    if (p.initial || p.word_initial || !p.success || p.equal_lengths || p.equal_words) return false;
    for (unsigned v=0;v<128;v++) {
        bool a=v&1,b=v&2,c=v&4,other=v&8,prior=v&16,x=v&32,y=v&64;
        /* Copy extends an equal prefix. A zero row never calls memcpy.
         * For a nonempty row, a and b denote any old and source bit. */
        bool nonempty=c, copies=nonempty!=p.skip_nonempty;
        if ((!nonempty && copies) || (nonempty && (copies?b:a)!=b) ||
            (p.copy_old?x:y)!=y) return false;
        /* Arbitrary word pivot. 'other' witnesses any other changed bit.
         * At row level it witnesses a gain elsewhere in the set. */
        bool bit=p.intersect?(a&&b):(a||b);
        bool word_changed=other || bit!=a;
        bool store=word_changed!=p.word_equal;
        if ((store?bit:a)!=(a||b) || (prior||store)!=(prior||other||(!a&&b))) return false;
        /* Join prefix invariant: prior iff a previous row gained a fact.
         * x and y are the two invalidity markers at this row. */
        bool gained=other||(!a&&b);
        bool changed=gained?p.union_update:prior;
        bool guard=x!=p.negate_old;
        bool copy=p.disjoin?(y||guard):(y&&guard);
        if (copy) changed=p.invalid_change;
        if (copy!=(y&&!x) || (copy?p.invalid_update:x)!=(x||y) ||
            changed!=(prior||gained||(!x&&y))) return false;
        /* Equality reaches this word iff the words before it matched. 'c'
         * says that a later word differs, in which case the scan returns
         * there. The rest of the row has the same length on both sides. */
        bool word_differs=other || a!=b;
        bool equal=!word_differs && !c;
        bool set_result=word_differs!=p.stop_at_equal?p.stopped:(c?false:p.scanned);
        if (set_result!=equal) return false;
        bool result=(set_result!=p.invert_set)?p.fail_set:
                    (((x==y)==p.equal_invalid)?p.fail_invalid:p.success);
        if (result!=(equal && x==y)) return false;
        /* Algebra of the decoded pointwise join. */
        bool ab=p.intersect?(a&&b):(a||b);
        bool bc=p.intersect?(b&&c):(b||c);
        if (ab!=(b||a) || (a||a)!=a || (ab||c)!=(a||bc) ||
            (a&&!ab) || (a<=b && (a||c)>(b||c))) return false;
    }
    return true;
}

static int loan_state_proof(BuUnits *bits,const char *borrow) {
    static char b[512*1024];
    LoanProgram p={};
    if (!read_preprocessed(borrow,b,sizeof b) ||
        !loan_decode(bits,b,&p) || !loan_row_induction(p)) return 1;
    /* Mutants remain syntactically admissible and must fail semantically. */
    char *op=bitset_change(bits,bits->core_raw,"bool sc_bitset_core_union_with(","(old | ","(old & ");
    char *cmp=strstr(b,"a->invalid[l] != b->invalid[l]");
    if (!op || !cmp) return 1;
    if (!loan_decode(bits,b,&p) || loan_row_induction(p) || !bitset_restore(bits,op,"(old | ")) return 1;
    char *comparison=strchr(cmp,'!');
    *comparison='=';
    if (!loan_decode(bits,b,&p) || loan_row_induction(p)) return 1;
    *comparison='!';
    if (!loan_decode(bits,b,&p) || !loan_row_induction(p)) return 1;
    char *rhs=strstr(b,"dst->invalid[l] = src->invalid[l]");
    if (!rhs) return 1;
    memcpy(strstr(rhs,"src"),"dst",3);
    if (!loan_decode(bits,b,&p) || loan_row_induction(p)) return 1;
    puts("PASS loan state source induction: 5 bodies, 3 semantic mutants rejected");
    return 0;
}
