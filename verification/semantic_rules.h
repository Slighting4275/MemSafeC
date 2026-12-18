/* Positive Horn sequents. Each symbol stands for membership at an arbitrary
 * point, holder and site. A derivation may use only earlier facts. There is
 * no bound on path length in the base and step obligations. */
typedef struct { unsigned need, give; } MembershipRule;

static bool derives(unsigned given, const MembershipRule *rules, size_t n, unsigned goal) {
    unsigned old;
    do {
        old=given;
        for (size_t i=0;i<n;i++)
            if (!(rules[i].need & ~given)) given|=rules[i].give;
    } while (old!=given);
    return !(goal & ~given);
}

/* Check preservation of a Horn constructor with arbitrary premise
 * witnesses. Lower-case predicates occupy the low byte, their upper
 * approximations the next. A conjunction may include two independent
 * memberships, as at activation or summary substitution. */
static bool preserves(unsigned body, unsigned abstract_body) {
    MembershipRule rules[10]={};
    unsigned head=1u<<16;
    rules[0]=(MembershipRule){body,head};
    for (unsigned i=0;i<8;i++) rules[i+1]=(MembershipRule){1u<<i,256u<<i};
    rules[9]=(MembershipRule){abstract_body<<8,head<<1};
    return derives(body,rules,10,head|(head<<1));
}

static void symbolic_paths(void) {
    enum { Origin=1, Invalid=2, Conflict=4, Activation=8, Input=16,
           Summary=32, Edge=64, Demand=128 };
    const unsigned constructors[]={
        0, Origin, Invalid, Origin|Conflict, Origin|Activation|Conflict,
        Input|Summary, Origin|Edge, Invalid|Edge, Demand|Edge, Invalid|Demand
    };
    for (size_t i=0;i<sizeof constructors/sizeof constructors[0];i++) {
        unsigned p=constructors[i];
        CHECK(preserves(p,p));
        CHECK(!preserves(p,p|255u));
    }
    /* Reachability induction. An arbitrary next fact has one witness for
     * each antecedent. The solution contains seeds and is closed under
     * every generator. This also proves leastness against any such bound. */
    enum { Seed=1, Here=2, Next=4, Link=8, Use=16, NeededNext=32,
           NeededHere=64, Alarm=128, Partner=256, Enabled=512 };
    MembershipRule path[]={{Seed,Here},{Here|Link|Partner,Next},
                           {Use,NeededNext},{NeededNext|Link|Partner,NeededHere},
                           {Next|Use,Alarm},{Link|Partner,Enabled}};
    CHECK(derives(Seed,path,6,Here));
    CHECK(derives(Here|Link|Partner,path,6,Next));
    CHECK(derives(Use,path,6,NeededNext));
    CHECK(derives(NeededNext|Link|Partner,path,6,NeededHere));
    CHECK(derives(Here|Link|Partner|Use,path,6,NeededHere|Alarm));
    CHECK(!derives(Here|Link|Use,path,6,Alarm|NeededHere));
    CHECK(!derives(Here|Partner|Use,path,6,Alarm|NeededHere));
    /* Conditional join: an activation from one path and a conflicting
     * holder from another may meet. Distributivity would be unsound. */
    MembershipRule activate[]={{Origin|Activation|Conflict,Invalid}};
    CHECK(!derives(Origin|Conflict,activate,1,Invalid));
    CHECK(!derives(Activation,activate,1,Invalid));
    CHECK(derives(Origin|Conflict|Activation,activate,1,Invalid));
}

static void semantic_rules(ScArena *arena) {
    symbolic_paths();
    const unsigned sizes[]={0,1,63,64,65,127,128,129};
    for (size_t s=0;s<sizeof sizes/sizeof sizes[0];s++) {
        unsigned n=sizes[s];
        ScBorrowState a={},b={},saved={};
        sc_bstate_alloc(arena,&a,3,n);
        sc_bstate_alloc(arena,&b,3,n);
        sc_bstate_alloc(arena,&saved,3,n);
        for (unsigned i=0;i<=n;i++) {
            unsigned h=i%3;
            if (i==n) b.invalid[h]=true;
            else sc_bitset_set(&b.loans[h],i);
            sc_bstate_copy(&saved,&a,3);
            CHECK(!sc_bstate_equals(&saved,&b,3));
            CHECK(sc_bstate_join(&a,&b,3));
            CHECK(!sc_bstate_join(&a,&b,3));
            CHECK(sc_bstate_equals(&a,&b,3));
            CHECK(!sc_bstate_equals(&a,&saved,3));
            for (unsigned l=0;l<3;l++) {
                CHECK(a.invalid[l]==(i==n && h==l));
                for (unsigned j=0;j<n;j++)
                    CHECK(sc_bitset_test(&a.loans[l],j)==(j<=i && j%3==l));
            }
        }
    }
    puts("PASS symbolic lifetime induction obligations and production joins");
}
