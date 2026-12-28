/* Restricted source semantics for prefix scans. Reject unknown statements.
 * Vary operators independently of the mathematical result. Each induction
 * step selects an arbitrary coordinate and summarizes the processed prefix. */
typedef struct {
    bool test_zero, test_out, intersect_or, intersect_hit, intersect_end;
    bool missing, different, diverged, complete, equal_field;
    bool parent_or, replace_gain, region_or, region_hit, region_end;
    bool alias_and, alias_hit, root_or, root_hit, root_end, empty;
    bool skip_and, conflict_or, apart_or, phase_or, mode_and, invalid, arena;
} BorrowCode;

static bool borrow_choice(Source *s,const char *alternate,const char *normal) {
    if (take(s,alternate)) return true;
    need(s,normal);
    return false;
}

static bool borrow_decode(const BuUnits *bits,const char *unit,BorrowCode *p) {
    Source s={.next=strstr(bits->host.text,"bool sc_bitset_test (")};
    if (!s.next || !need(&s,"bool sc_bitset_test(const ScBitSet *bs,uint32_t bit){"
        "return sc_bitset_core_test(const_words_of(bs),bs->num_bits,bit);}")) return false;
    s=(Source){.next=strstr(bits->core.text,BU_TEST)};
    if (!s.next) return false;
    need(&s,BU_TEST "{if((bit>=num_bits))return");
    p->test_out=loan_literal(&s);
    need(&s,";return ((words[(bit>>6)] & mask_of(bit))");
    p->test_zero=borrow_choice(&s,"==","!=");
    if (!need(&s,"0);}")) return false;
    s=(Source){.next=strstr(bits->host.text,"bool sc_bitset_intersects (")};
    if (!s.next || !need(&s,"bool sc_bitset_intersects(const ScBitSet *a,const ScBitSet *b){"
        "return sc_bitset_core_intersects(const_words_of(a),const_words_of(b));}")) return false;
    s=(Source){.next=strstr(bits->core.text,BU_INTERSECTS)};
    if (!s.next) return false;
    need(&s,BU_INTERSECTS "{size_t n=shorter(a.len,b.len);for(size_t i=0;(i<n);++i){if(((a[i]");
    p->intersect_or=borrow_choice(&s,"|","&");
    need(&s,"b[i])!=0))return");
    p->intersect_hit=loan_literal(&s);
    need(&s,";}return");
    p->intersect_end=loan_literal(&s);
    if (!need(&s,";}")) return false;
    s=(Source){.next=strstr(unit,"static inline bool sc_place_conflicts(")};
    if (!s.next) return false;
    need(&s,"static inline bool sc_place_conflicts(ScMirPlace a,ScMirPlace b){"
        "if(a.local==SC_LOCAL_NONE || b.local==SC_LOCAL_NONE){return");
    p->missing=loan_literal(&s);
    need(&s,";}if(a.local!=b.local){return");
    p->different=loan_literal(&s);
    need(&s,";}uint8_t min_d=a.field_depth<b.field_depth?a.field_depth:b.field_depth;"
        "for(uint8_t i=0;i<min_d;++i){if(a.overlap_at==i+1||b.overlap_at==i+1)return true;if(a.fields[i]");
    p->equal_field=borrow_choice(&s,"==","!=");
    need(&s,"b.fields[i]){return");
    p->diverged=loan_literal(&s);
    need(&s,";}}return");
    p->complete=loan_literal(&s);
    if (!need(&s,";}")) return false;
    s=(Source){.next=strstr(unit,"static bool sc_extend_ancestry(")};
    if (!s.next) return false;
    need(&s,"static bool sc_extend_ancestry(ScLoan *loans,uint32_t site,const ScBitSet *parents){"
        "ScBitSet *row=&loans[site].ancestors;bool changed=sc_bitset_union_with(row,parents);"
        "if(loans[site].parents.words!=nullptr)changed|=sc_bitset_union_with(&loans[site].parents,parents);"
        "for(uint32_t k=0;k<parents->num_bits;++k){if(sc_bitset_test(parents,k)");
    p->parent_or=borrow_choice(&s,"||","&&");
    need(&s,"loans[k].ancestors.words!=nullptr){changed");
    p->replace_gain=!take(&s,"|");
    need(&s,"=sc_bitset_union_with(row,&loans[k].ancestors);}}return changed;}");
    s=(Source){.next=strstr(unit,"static bool sc_ancestor_conflict(")};
    if (!s.next) return false;
    need(&s,"static bool sc_ancestor_conflict(const ScLoan *loans,const ScLoan *child,"
        "const ScBorrowState *st,uint32_t count,ScMirPlace access){"
        "const ScBitSet *row=&child->ancestors;if(row->words==nullptr)return");
    p->empty=loan_literal(&s);
    need(&s,";if(access.has_deref && access.local<count && sc_bitset_intersects(row,&st->loans[access.local])){"
        "if(sc_place_conflicts(child->place,access)");
    p->alias_and=borrow_choice(&s,"&&","||");
    need(&s,"sc_projected_conflict(loans,child,&st->loans[access.local],st->types[access.local],access))return");
    p->alias_hit=loan_literal(&s);
    need(&s,";}for(uint32_t w=0;w<row->num_words;++w){uint64_t pending=row->words[w];"
        "for(uint32_t k=64*w;pending!=0;++k,pending>>=1){if((pending&1)");
    p->root_or=borrow_choice(&s,"||","&&");
    need(&s,"sc_place_conflicts(loans[k].place,access))return");
    p->root_hit=loan_literal(&s);
    need(&s,";}}return");
    p->root_end=loan_literal(&s);
    need(&s,";}static bool sc_ancestor_in_region(const ScLoan *loans,const ScLoan *child,const ScStmt *region){"
        "const ScBitSet *row=&child->ancestors;for(uint32_t k=0;k<row->num_bits;++k){if(sc_bitset_test(row,k)");
    p->region_or=borrow_choice(&s,"||","&&");
    need(&s,"loans[k].arena_region==region)return");
    p->region_hit=loan_literal(&s);
    need(&s,";}return");
    p->region_end=loan_literal(&s);
    if (!need(&s,";}")) return false;
    s=(Source){.next=strstr(unit,"static void sc_invalidate_conflicting(")};
    if (!s.next) return false;
    need(&s,"static void sc_invalidate_conflicting(ScBorrowState *st,uint32_t n_locals,const ScLoan *loans,"
        "uint32_t n_loans,ScMirPlace access_place,bool is_write,uint32_t skip_local,ScSpan conflict_span,"
        "const char *reason){if(!access_place.has_deref&&access_place.local<n_locals&&st->roots&&!st->roots[access_place.local])return;"
        "if(!is_write&&st->roots&&!st->derived_mutable&&access_place.local<n_locals&&!(st->roots[access_place.local]&2))return;"
        "bool apart=sc_loans_apart(st,n_locals,loans,n_loans,access_place);"
        "for(uint32_t w=0;w<(n_loans/64+(n_loans%64!=0));++w){uint64_t present=0;"
        "for(uint32_t l=0;l<n_locals;++l){if(l==skip_local");
    p->skip_and=borrow_choice(&s,"&&","||");
    need(&s,"st->invalid[l])continue;present|=st->loans[l].words[w];}uint64_t conflicts=0;"
        "for(uint32_t k=w*64;present!=0&&k<n_loans;++k,present>>=1){if(!(present&1))continue;"
        "const ScLoan *ln=&loans[k];if(!is_write");
    p->phase_or=borrow_choice(&s,"||","&&");
    need(&s,"ln->is_two_phase)continue;if(is_write");
    p->mode_and=borrow_choice(&s,"&&","||");
    need(&s,"ln->is_mut){if(!sc_place_conflicts(ln->place,access_place)");
    p->conflict_or=borrow_choice(&s,"||","&&");
    need(&s,"!sc_ancestor_conflict(loans,ln,st,n_locals,access_place)&&!(apart");
    p->apart_or=borrow_choice(&s,"||","&&");
    need(&s,"sc_apart_conflict(st,loans,k)))continue;conflicts|=(uint64_t)1<<(k%64);}}"
        "if(!conflicts)continue;for(uint32_t l=0;l<n_locals;++l){if(l==skip_local||st->invalid[l])continue;"
        "if(!(st->loans[l].words[w]&conflicts))continue;st->invalid[l]=");
    p->invalid=loan_literal(&s);
    need(&s,";st->invalid_is_arena[l]=");
    p->arena=loan_literal(&s);
    return need(&s,";st->invalid_span[l]=conflict_span;st->invalid_msg[l]=reason;}}}");
}

static bool borrow_steps(BorrowCode p) {
    /* Empty scans and base cases. */
    if (p.test_out || p.intersect_end || p.missing || p.different || !p.complete ||
        p.region_end || p.empty || p.root_end) return false;
    for (unsigned v=0;v<1024;v++) {
        bool a=v&1,b=v&2,other=v&4,prior=v&8,member=v&16,allocated=v&32;
        bool distinct=v&64,deref_match=v&128;
        bool found=v&256,left=v&512;
        /* For bit=64q+r the decoded mask has just r set. For the word
         * scan, other summarizes intersection at all remaining positions. */
        if ((a!=p.test_zero)!=a) return false;
        bool nonzero=other || (p.intersect_or?(a||b):(a&&b));
        if ((nonzero?p.intersect_hit:p.intersect_end)!=(other||(a&&b))) return false;
        /* A processed field prefix is equal. At its next position a is
         * equality, b is the recursively computed suffix decision. */
        bool path=(a==p.equal_field)?p.diverged:b;
        if (path!=(a&&b)) return false;
        /* a is membership in the accumulated row, b in the parent row.
         * prior and other witness earlier gains and other-coordinate gains. */
        bool visit=p.parent_or?(member||allocated):(member&&allocated);
        if (visit && !allocated) return false;
        bool gained=other || (!a&&b);
        bool result=visit?(p.replace_gain?gained:(prior||gained)):prior;
        if ((a||(visit&&b))!=(a||(member&&allocated&&b)) ||
            result!=(prior||(member&&allocated&&gained))) return false;
        /* Region and root loops reduce one existential at a time.
         * b now denotes a witness in the suffix. */
        bool region=(p.region_or?(member||a):(member&&a))?p.region_hit:b;
        bool root=(p.root_or?(member||a):(member&&a))?p.root_hit:b;
        if (region!=((member&&a)||b) || root!=((member&&a)||b)) return false;
        /* Here distinct and other stand for the direct and projected hits. */
        bool early=deref_match && (p.alias_and?(distinct&&other):(distinct||other));
        if ((early?p.alias_hit:root)!=((deref_match&&(distinct||other))||root)) return false;

        /* One inner step for any holder. a=direct, b=inherited, other=write,
         * prior=already invalid, allocated=phase, distinct=skip, deref_match=mutable.
         * Invalid holders are skipped on all later words. */
        bool skip=p.skip_and?(distinct&&prior):(distinct||prior);
        bool parted=p.apart_or?(found||left):(found&&left);
        bool separated=(p.conflict_or?(!a||!b):(!a&&!b)) && !parted;
        bool reserved=p.phase_or?(!other||allocated):(!other&&allocated);
        bool mode=p.mode_and?(other&&deref_match):(other||deref_match);
        bool writes=!skip && member && !reserved && mode && !separated;
        bool witness=!distinct && member && (a||b||(found&&left)) && (other||(!allocated&&deref_match));
        if (writes!=(!prior&&witness) || (writes?p.invalid:prior)!=(prior||witness) ||
            (writes&&p.arena)) return false;
    }
    return true;
}

/* Decode each syntactically valid mutant from the original start, and
 * distinguish semantic rejection from failure to parse. */
static bool borrow_mutant(BuUnits *bits,char *unit,char *source,const char *anchor,
                          const char *op,const char *replacement) {
    char *at=bitset_change(bits,source,anchor,op,replacement);
    if (!at) return false;
    BorrowCode p={};
    bool rejected=borrow_decode(bits,unit,&p) && !borrow_steps(p);
    return bitset_restore(bits,at,op) && rejected;
}

#include "depth_rules.h"

static int borrow_transfer_proof(BuUnits *bits,const char *borrow_path) {
    static char unit[512*1024];
    BorrowCode p={};
    LoanProgram rows={};
    if (!read_preprocessed(borrow_path,unit,sizeof unit) ||
        !loan_decode(bits,unit,&rows) || !loan_row_induction(rows) ||
        !borrow_decode(bits,unit,&p) || !borrow_steps(p) ||
        !verify_borrow_projection_source(unit) || !admit_solver(unit) || !depth_proof(unit)) return 1;
    if (!borrow_mutant(bits,unit,bits->core_raw,"bool sc_bitset_core_test(","_sc_cmp_x != ","_sc_cmp_x == ") ||
        !borrow_mutant(bits,unit,bits->core_raw,"bool sc_bitset_core_intersects("," & (*({"," | (*({") ||
        !borrow_mutant(bits,unit,unit,"if (a.fields[i]","!=","==") ||
        !borrow_mutant(bits,unit,unit,"changed |= sc_bitset_union_with(row","|="," =") ||
        !borrow_mutant(bits,unit,unit,"static bool sc_ancestor_in_region(","&&","||") ||
        !borrow_mutant(bits,unit,unit,"sc_place_conflicts(child->place, access)","||","&&") ||
        !borrow_mutant(bits,unit,unit,"if (is_write || ln->is_mut)","||","&&") ||
        !borrow_mutant(bits,unit,unit,"!(apart ","&&","||")) return 1;
    puts("PASS borrow transfer induction: 7 source bodies, 8 semantic mutants rejected");
    return 0;
}
