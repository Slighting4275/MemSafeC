#ifndef MSC_VERIFICATION_DEPTH_RULES_H
#define MSC_VERIFICATION_DEPTH_RULES_H

/* Rules for references that calls hand out and for loans of earlier loop runs
 * (ADR 0010). The operators are read from the source. Premises: the relation
 * of two reference types is right, a loan is the same reference in all places
 * that have it, and an access can only reach memory at or below its object. */
typedef struct {
    bool known_and, visit_and, may_and, held_and, self_and, wide;
} DepthCode;

static bool depth_decode(const char *unit,DepthCode *d) {
    Source s={.next=strstr(unit,"static bool sc_step_conflict(")};
    if (!s.next) return false;
    need(&s,"static bool sc_step_conflict(const ScLoan *step,const ScType *type,ScMirPlace access){"
        "if(step->base!=nullptr");
    d->known_and=!borrow_choice(&s,"||","&&");
    if (!need(&s,"type!=nullptr && step->base!=type){ScRefRelation in=sc_type_ref_relation(type,step->base);"
        "if(!in.copied)return in.derived||sc_type_ref_relation(step->base,type).derived;}"
        "ScMirPlace path=step->through!=nullptr?*step->through:step->place;path.local=access.local;"
        "return sc_place_conflicts(path,access);}")) return false;
    s=(Source){.next=strstr(unit,"static void sc_copied_loans(")};
    if (!s.next) return false;
    need(&s,"static void sc_copied_loans(ScBitSet *copied,const ScLoan *loans,uint32_t n_loans,uint32_t from,uint32_t avoided){"
        "sc_bitset_clear_all(copied);(void)sc_bitset_union_with(copied,&loans[from].parents);bool changed;"
        "do{changed=false;for(uint32_t k=0;k<n_loans;++k){if(k==avoided");
    d->visit_and=borrow_choice(&s,"&&","||");
    need(&s,"!loans[k].may_copy");
    d->may_and=borrow_choice(&s,"&&","||");
    if (!need(&s,"!sc_bitset_test(copied,k))continue;changed|=sc_bitset_union_with(copied,&loans[k].parents);}}while(changed);}")) return false;
    s=(Source){.next=strstr(unit,"static bool sc_loans_apart(")};
    if (!s.next) return false;
    need(&s,"static bool sc_loans_apart(ScBorrowState *st,uint32_t n_locals,const ScLoan *loans,uint32_t n_loans,ScMirPlace access){"
        "if(!access.has_deref||access.local>=n_locals)return false;const ScBitSet *own=&st->loans[access.local];"
        "bool found=false;for(uint32_t j=0;j<n_loans;++j){if(!loans[j].may_copy");
    d->held_and=borrow_choice(&s,"&&","||");
    need(&s,"!sc_bitset_test(own,j))continue;if(!found)sc_bitset_clear_all(&st->apart);found=true;"
        "sc_copied_loans(&st->sources,loans,n_loans,j,SC_LOCAL_NONE);for(uint32_t k=0;k<n_loans;++k){if(k==j");
    d->self_and=borrow_choice(&s,"&&","||");
    need(&s,"loans[k].parents.words==nullptr||sc_bitset_test(&st->apart,k))continue;const ScBitSet *around=&st->sources;if(");
    d->wide=take(&s,"!");
    return need(&s,"sc_bitset_test(around,k)){sc_copied_loans(&st->around,loans,n_loans,j,k);around=&st->around;}"
        "if(sc_bitset_intersects(&loans[k].parents,around))sc_bitset_set(&st->apart,k);}}return found;}"
        "static bool sc_apart_conflict(const ScBorrowState *st,const ScLoan *loans,uint32_t site){"
        "const ScBitSet *row=&loans[site].ancestors;return sc_bitset_test(&st->apart,site)||"
        "(row->words!=nullptr&&sc_bitset_intersects(row,&st->apart));}");
}

/* A shared byte of two references from one parent. If neither type can be the
 * other, one object is inside the other, so a relation holds. Otherwise both
 * are the same object, and paths that part before the byte cannot meet. */
static bool depth_types(DepthCode d) {
    for (unsigned v=0;v<128;v++) {
        bool base=v&1,type=v&2,equal=v&4,copied=v&8,inside=v&16,around=v&32,parted=v&64;
        if (equal&&!(base&&type)) continue;
        bool compare=(d.known_and?(base&&type):(base||type))&&!equal;
        /* The relation may only be asked about two known types. */
        if (compare&&!(base&&type)) return false;
        bool related=compare&&!copied;
        bool result=related?(inside||around):!parted;
        bool shared=related?(inside||around):!parted;
        if (shared&&!result) return false;
    }
    return true;
}

enum { DEPTH_LOANS=4 };

/* The decoded search, on rows of DEPTH_LOANS bits. */
static unsigned depth_copied(DepthCode d,const unsigned *parents,unsigned may,unsigned from,unsigned avoided) {
    unsigned set=parents[from];
    for (bool changed=true;changed;) {
        changed=false;
        for (unsigned k=0;k<DEPTH_LOANS;k++) {
            bool avoid=k==avoided,no_copy=!(may>>k&1),absent=!(set>>k&1);
            bool second=d.may_and?(no_copy&&absent):(no_copy||absent);
            if (d.visit_and?(avoid&&second):(avoid||second)) continue;
            unsigned next=set|parents[k];
            changed|=next!=set;
            set=next;
        }
    }
    return set;
}

static unsigned depth_apart(DepthCode d,const unsigned *parents,unsigned may,unsigned own) {
    unsigned apart=0;
    for (unsigned j=0;j<DEPTH_LOANS;j++) {
        bool no_copy=!(may>>j&1),absent=!(own>>j&1);
        if (d.held_and?(no_copy&&absent):(no_copy||absent)) continue;
        unsigned sources=depth_copied(d,parents,may,j,DEPTH_LOANS);
        for (unsigned k=0;k<DEPTH_LOANS;k++) {
            bool self=k==j,empty=!parents[k];
            if (d.self_and?(self&&empty):(self||empty)) continue;
            unsigned around=((sources>>k&1)!=d.wide)?depth_copied(d,parents,may,j,k):sources;
            if (parents[k]&around) apart|=1u<<k;
        }
    }
    return apart;
}

/* What the search has to find, by paths and not by a fixed point: the loans
 * that `from` reaches over loans that may be copies, without `avoided`. */
static unsigned depth_paths(const unsigned *parents,unsigned may,unsigned from,unsigned seen,unsigned avoided) {
    unsigned found=parents[from];
    for (unsigned k=0;k<DEPTH_LOANS;k++)
        if ((parents[from]>>k&1)&&(may>>k&1)&&!(seen>>k&1)&&k!=avoided)
            found|=depth_paths(parents,may,k,seen|1u<<k,avoided);
    return found;
}

/* Take a real access through j and a real borrow y whose histories part. Let c
 * be the first loan that they share, and s the loan of y's history that came
 * from c. The history of j reaches c without s, since s is not shared, and c is
 * a parent of s. So s is apart, and y conflicts by itself or by an ancestor.
 * The search has to find each such s, whatever else the rows contain, and no
 * loan may leave the answer when the rows or the holder grow. This holds for
 * any number of loans. All graphs of DEPTH_LOANS loans run the decoded code. */
static bool depth_graphs(DepthCode d) {
    enum { EDGES=DEPTH_LOANS*DEPTH_LOANS };
    static unsigned char answer[1u<<EDGES];
    for (unsigned may=0;may<(1u<<DEPTH_LOANS);may++) {
        /* By symmetry the access has loan 0. Other holders are unions. */
        for (unsigned g=0;g<(1u<<EDGES);g++) {
            unsigned parents[DEPTH_LOANS];
            for (unsigned k=0;k<DEPTH_LOANS;k++) parents[k]=g>>(k*DEPTH_LOANS)&((1u<<DEPTH_LOANS)-1);
            unsigned apart=depth_apart(d,parents,may,1);
            answer[g]=(unsigned char)apart;
            unsigned wanted=0;
            for (unsigned k=1;(may&1)&&k<DEPTH_LOANS;k++)
                if (parents[k]&depth_paths(parents,may,0,1,k)) wanted|=1u<<k;
            if (apart!=wanted) return false;
            for (unsigned e=0;e<EDGES;e++)
                if ((g>>e&1)&&(answer[g&~(1u<<e)]&~apart)) return false;
        }
    }
    /* A holder with several loans gets the union of the answers for each. */
    for (unsigned g=0;g<(1u<<EDGES);g+=37) for (unsigned own=1;own<(1u<<DEPTH_LOANS);own++) {
        unsigned parents[DEPTH_LOANS],each=0;
        for (unsigned k=0;k<DEPTH_LOANS;k++) parents[k]=g>>(k*DEPTH_LOANS)&((1u<<DEPTH_LOANS)-1);
        unsigned may=g*7u>>3&((1u<<DEPTH_LOANS)-1);
        for (unsigned j=0;j<DEPTH_LOANS;j++) if (own>>j&1) each|=depth_apart(d,parents,may,1u<<j);
        if (depth_apart(d,parents,may,own)!=each) return false;
    }
    return true;
}

/* An issue site inside a loop. All references that have its loan are from
 * earlier runs, so their loan is renamed before the site issues it again.
 * x and y are the concrete facts for the site and for its earlier runs. */
static bool depth_ageing(unsigned fault) {
    for (unsigned v=0;v<64;v++) {
        bool site=v&1,earlier=v&2,x=v&4,y=v&8,holds=v&16,row=v&32;
        if ((x&&!site)||(y&&!earlier)) continue;
        /* A holder row is replaced, an ancestry row can only grow. */
        bool renamed=x||y;
        bool new_site=row||fault==1?site:false;
        bool new_earlier=earlier||(site&&fault!=2);
        if (renamed&&!new_earlier) return false;
        if (!row&&new_site) return false;
        /* The next issue sets the site for one holder only. */
        if (!row&&(new_site||holds)!=holds) return false;
        bool growth=row&&site&&!earlier&&fault!=3;
        if (row&&growth!=(new_earlier!=earlier||new_site!=site)) return false;
    }
    return true;
}

static bool depth_mutant(char *unit,const char *anchor,const char *op,const char *with) {
    char *at=strstr(unit,anchor);
    if (!at||!(at=strstr(at,op))||strlen(op)!=strlen(with)) return false;
    memcpy(at,with,strlen(with));
    DepthCode d={};
    bool rejected=depth_decode(unit,&d)&&!(depth_types(d)&&depth_graphs(d));
    memcpy(at,op,strlen(op));
    return rejected;
}

static bool depth_proof(char *unit) {
    DepthCode d={};
    if (!admit_loan_depth(unit)||!depth_decode(unit,&d)||!depth_types(d)||!depth_graphs(d)||!depth_ageing(0)) return false;
    for (unsigned i=1;i<=3;i++) if (depth_ageing(i)) return false;
    if (!depth_mutant(unit,"if (step->base != nullptr ","&&","||")||
        !depth_mutant(unit,"if (k == avoided ","||","&&")||
        !depth_mutant(unit,"if (k == avoided || !loans[k].may_copy ","may_copy ||","may_copy &&")||
        !depth_mutant(unit,"if (!loans[j].may_copy ","||","&&")||
        !depth_mutant(unit,"if (k == j ","||","&&")) return false;
    puts("PASS references at depth: types, all graphs of 4 loans, growth and ageing, 5 source and 3 rule mutants rejected");
    return true;
}

#endif
