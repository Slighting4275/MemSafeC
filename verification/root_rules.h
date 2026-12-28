/* The region and solver grammars are admitted by storage_proof. Bind
 * the additional early returns and prefix scan in the same language. */
static bool root_body(const char *b){
    return admit_loan_depth(b)&&cleanup_body(b,"static bool sc_projected_conflict(const ScLoan *loans, const ScLoan *child,",
        "const ScBitSet *parents, const ScType *type, ScMirPlace access) { "
        "if ((child->parents.words == nullptr || sc_bitset_intersects(&child->parents, parents)) && "
        "sc_step_conflict(child, type, access)) return true; "
        "for (uint32_t w = 0; w < child->ancestors.num_words; ++w) { "
        "uint64_t pending = child->ancestors.words[w]; "
        "for (uint32_t k = 64 * w; pending != 0; ++k, pending >>= 1) { if (!(pending & 1)) continue; "
        "const ScBitSet *row = &loans[k].parents; "
        "if (row->words == nullptr || !sc_bitset_intersects(row, parents)) continue; "
        "if (sc_step_conflict(&loans[k], type, access)) return true; } } return false; }");
}

/* Symbolic coordinate of a seed row, then of a possibly self-aliased
 * image. The processed prefix denotes an existential quantifier. */
static bool root_image(const char *r,unsigned fault){
    const char *storage=strstr(r,"static uint32_t sc_region_storage(");
    const char *address=strstr(r,"static void sc_region_address(");
    const char *seed=strstr(r,"static void sc_region_seed_arguments(");
    if(!storage||!address||!seed)return false;
    Source a={.next=strstr(address,"sc_region_copy(&check->targets, address)")};
    Source s={.next=strstr(storage,"return view.layout")};
    Source m={.next=strstr(seed,"sc_bitset_clear_all(value)")};
    if(!a.next||!s.next||!m.next||
       !need(&m,"sc_bitset_clear_all(value);sc_bitset_set(value,parameter->origin);")||
       !need(&s,"return view.layout")||!need(&a,"sc_region_copy(&check->targets,address);"
       "address=&check->targets;ScBitSet *value=&state[dst.slot];sc_bitset_clear_all(value);"
       /* This only adds the unknown origin to the empty prefix. */
       "if(owned)sc_bitset_set(value,SC_REGION_UNKNOWN);"
       "for(uint32_t id=0;id<check->origin_count;++id){if(!sc_bitset_test(address,id))continue;"
       "ScRegionView projected=sc_region_target_view(check,id,stmt->src);sc_bitset_set(value,projected.layout"))return false;
    bool reverse=borrow_choice(&s,"!=","=="),flip=borrow_choice(&a,"==","!=");
    if(!need(&s,"nullptr?root:view.origin;")||!need(&a,"nullptr?projected.origin:id);"))return false;
    /* p+j < p+w <= end, and p+j < next+k for disjoint ranges. */
    Form disjoint[]={{{-1,0,-1,1,0,0}},{{0,-1,0,-1,1,0}},{{0,0,0,0,0,1}}};
    unsigned weights[]={1,fault!=1,1};
    if(!consequence((Form){{-1,-1,-1,0,1,1}},disjoint,weights,3))return false;
    for(unsigned bits=0;bits<256;bits++){
        bool old=bits&1,match=bits&2,inside=bits&4,selected=bits&8;
        bool layout=bits&16,projected=bits&32,prefix=bits&64,self=bits&128;
        /* An arbitrary scalar or pointee member is written exactly once.
         * Other slots are untouched. Match is equality to its formal ID. */
        bool post=inside?((fault==2&&old)||match):old;
        if(post!=(inside?match:old))return false;
        /* For the local branch only. Three sentinel branches are
         * checked separately by the concrete guard partition below. */
        bool local=(layout==reverse)?match:projected;
        bool emit=(layout!=flip)?projected:match;
        bool entry=selected&&!(self&&fault==3);
        bool result=(prefix&&fault!=4)||(entry&&emit);
        bool wanted=(layout&&projected)||(!layout&&match);
        if(local!=wanted||result!=(prefix||(selected&&wanted)))return false;
    }
    /* A reserved local cannot be a valid index. Partition arbitrary
     * uint32 indices by sentinel, bound and special root class. */
    for(unsigned i=0;i<32;i++){
        bool none=i&1,in=i&2,special=i&4,layout=i&8,known=i&16;
        if(none&&in)continue;
        enum {STATIC_ID,UNKNOWN_ID,ROOT_ID,VIEW_ID};
        unsigned out=none?STATIC_ID:!in?UNKNOWN_ID:special||!layout?ROOT_ID:VIEW_ID;
        if(none&&out!=STATIC_ID)return false;
        if(!none&&!in&&out!=UNKNOWN_ID)return false;
        if(in&&((out==VIEW_ID)!=(layout&&!special)))return false;
        /* An unresolved target has a weak summary, never a fresh
         * strong cell. Its bit survives both kinds of alternative. */
        bool old=i&1,source=i&2,weak=i&4;
        bool updated=source||(old&&(weak||(!known&&fault!=5)));
        if(!known&&old&&!updated)return false;
    }
    return true;
}

/* Fix a concrete parent P and its first derived site F on one dynamic
 * chain. Saturate the quotient (current=F witness, F in row, P in row,
 * direct P edge at F). All extra may bits are allowed at joins. */
static bool root_chain(unsigned fault){
    unsigned states=1u<<(1|(fault==1?0:8)|(fault==2?0:4));
    for(;;){
        unsigned next=states;
        for(unsigned x=0;x<16;x++)if(states&(1u<<x)){
            bool first=x&1,ancestor=x&2,parent=x&4,direct=x&8;
            if(!parent||!direct||!(first||ancestor))return false;
            unsigned child=(x&8)|((first||(ancestor&&fault!=3))?2:0)|
                           (parent&&fault!=4?4:0);
            for(unsigned extra=0;extra<16;extra+=2){
                next|=1u<<(child|extra);
                next|=1u<<(x|extra);
            }
        }
        if(states==next)break;
        states=next;
    }
    /* Prefix invariant for two aligned paths: until the first differing
     * selector, a shared byte rules out separated children (interval
     * lemma). Overlapping representations must stop before divergence. */
    for(unsigned bits=0;bits<512;bits++){
        bool variant=bits&1,different=bits&2,shared=bits&4,prior=bits&8;
        bool edge=bits&16,member=bits&32,write=bits&64,mut=bits&128,phase=bits&256;
        if(shared&&different&&!variant)continue;
        bool compatible=!different||(variant&&fault!=5);
        if(shared&&!compatible)return false;
        bool hit=prior||(member&&edge&&compatible&&fault!=6);
        if(hit!=(prior||(member&&edge&&(!different||variant))))return false;
        bool invalid=hit&&!(!write&&phase)&&(write||mut);
        if(invalid!=(hit&&(write||(mut&&!phase))))return false;
        for(unsigned x=0;x<16;x++)if(states&(1u<<x)){
            bool immediate=(x&1)&&(x&8)&&compatible&&fault!=7;
            bool inherited=(x&2)&&(x&8)&&compatible&&fault!=8;
            if(shared&&!(immediate||inherited))return false;
        }
    }
    return true;
}

static bool root_proof(char *r,char *b){
    if(!root_body(b)||!root_image(r,0)||!root_chain(0))return false;
    for(unsigned i=1;i<=5;i++)if(root_image(r,i))return false;
    for(unsigned i=1;i<=8;i++)if(root_chain(i))return false;
    if(!reject_cleanup_mutation(b,"path.local = access.local",0,'X',root_body)||
       !reject_cleanup_mutation(r,"sc_bitset_set(member, parameter->first_input",0,'X',admit_region_inputs)||
       !reject_cleanup_mutation(r,"address = &check->targets;",0,'X',admit_aliases))return false;
    puts("PASS canonical roots: seed, target image, first edge and conflict induction");
    return true;
}
