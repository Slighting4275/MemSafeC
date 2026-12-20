/* Substitution at the two production integer macros. After the call,
   the one token has been copied into a new aligned arena reservation.
   The pointer to the automatic tok is absent from the macro table. */
static bool builtin25(const Proof25 *p,State25 *t,const Call25 *c,unsigned k){
    if(t->macro_count!=k-3 || !call25(p,t,c,k) || p->source.macro_cap!=32)return false;
    size_t a=alignof(ScToken),r=t->cursor%a;
    size_t offset=t->cursor+(r?a-r:0);
    if(alignof(max_align_t)%a || offset<t->cursor || offset%a ||
       offset+sizeof(ScToken)>sizeof t->data || offset+sizeof(ScToken)>t->capacity)return false;
    t->cursor=offset+sizeof(ScToken);
    for(unsigned j=0;j<t->macro_count;j++)if(t->fields[3+j]==t->fields[k])return false;
    if(!t->macro_count){
        /* realloc(NULL, 32*sizeof(ScMacro)) fails terminally after id 4
           is published, or returns a fresh disjoint live array. */
        if(!(c->failure&4) || !fresh25(&t->graph,RMacro))return false;
        t->graph.edge[RPP]|=R25(RMacro);
        t->graph.edge[RMacro]=R25(RData);
    }
    if(++t->macro_count>p->source.macro_cap || t->fields[k]!=k+1)return false;
    return represented25(&p->source,t);
}
/* Free k in the old prefix. Induction over arbitrary finite histories of
   admitted operations, including recursive calls. Preserve entry values
   under movement, never the address of a replaced entry. */
static bool step25(const Proof25 *p,const Lifetime25 *w){
    for(unsigned branch=0;branch<2;branch++)for(unsigned path=0;path<3;path++){
        const U25 *a=w->step[branch][path];
        const U25 *post=p->join.continuation[branch][path];
        if(!continuation24(&p->parent.arms[branch],&p->parent.lemma[branch],post,path,!path) ||
           a[0]+1!=post[0] || a[1]+1!=post[1] || a[2]!=post[2] || a[3]!=post[4])return false;
        /* 1,K,C,EC. At any such K, C'-K >= 0. The new index
           C+1 differs strictly from K. K always fits in the old extent
           retained by realloc. Failure has no subsequent observation. */
        Form old=F(0,-1,1),room=F(-1,0,-1,1);
        unsigned pair[]={1,1};
        if(!consequence(F(a[2],-1,1),(Form[]){old,F(path!=0)},pair,2) ||
           !consequence(F(-1,-1,0,1),(Form[]){old,room},pair,2))return false;
        for(unsigned bit=0;bit<4;bit++){
            unsigned retained=w->retain[bit];
            if(retained!=bit/2)return false;
            /* Rehash changes only B. On replacement use the copied
               prefix of E', then an append affects only E[C+1].
               The same argument applies to a bit of a live old string. */
            if((a[1]?retained:bit/2)!=bit/2)return false;
        }
        if(!frame24(p->parent.arms+branch,OldB|OldE|Header|Allocator|SplitStore,Reserved))
            return false;
        /* A later equal key cannot stop at a vacancy before K when all
           probes to K are occupied. For each earlier occupied index an
           unequal key continues; a matching key would violate uniqueness
           in the old prefix. At K, equality of bytes implies equal fold. */
        for(unsigned x=0;x<8;x++){
            bool equal=x&1,len=x&2,hash=x&4;
            if(equal&&!(hash&&len))continue;
            unsigned bits=1+2*hash+4*len+16*equal;
            if(p->join.outcomes[bits][1]!=(equal?1:2))return false;
        }
    }
    return reservation24();
}
static bool final25(const Lifetime25 *w){
    /* Successive tests for load, preprocess, parse. A successful parse
       iterates over valid declarations, each output borrow ends at its
       own call. File and chunk teardown are list inductions. */
    for(unsigned mask=0;mask<8;mask++){
        unsigned path=!(mask&1)?0:!(mask&2)?1:!(mask&4)?2:3;
        if(w->exits[path]!=(path==3))return false;
        unsigned live=0x3e;
        for(unsigned i=0;i<5;i++){
            /* token, manager, entries, buckets, arena */
            unsigned k=w->retire[i];
            if(k!=i+1 || !(live&(1u<<k)))return false;
            if(k==5 && (live&((1u<<3)|(1u<<4))))return false;
            live&=~(1u<<k);
        }
        if(live)return false;
    }
    /* 1,i,n. For the one-based file loop require n<cap<=UINT32_MAX.
       For nonempty arena suffix of length n, pop leaves n-1. */
    Form ix=F(0,-1,1),room=F(-1,0,-1,1),pos=F(-1,0,1);
    return consequence(F(-1,-1,0,1),(Form[]){ix,room},(unsigned[]){1,1},2) &&
        consequence(F(0,0,1),(Form[]){pos,F(1)},(unsigned[]){1,1},2);
}
static bool suffix25(const Proof25 *p,const State25 *state,const Suffix25 *w,
                     const Lifetime25 *life,bool report){
    State25 t=*state;
    if(!boundary25(&t,&w->entry) || !represented25(&p->source,&t))return false;
    for(unsigned j=0;j<2;j++)if(!builtin25(p,&t,w->builtin+j,3+j))return false;
    for(unsigned j=0;j<10;j++){
        unsigned k=life->read[j];
        if(k>=3 || k!=p->source.use[j] || !t.fields[k] || t.entries[t.fields[k]].key!=k)return false;
    }
    if(!whitespace25(p,t,life))return false;
    if(report)printf("partial-path\tblank file family to return under service contracts\n");
    if(report)printf("before-lexer\tA=%u\tB=%u\tC=%u\tbuiltins=4,5\tused=%u\tmacro-count=%u\n",
        t.fields[0],t.fields[1],t.fields[2],t.cursor,t.macro_count);
    return true;
}
static bool lifetime_proof25(const Proof25 *p,const State25 *states,const Lifetime25 *w,bool report){
    if(memcmp(w->input,p->digest,32)||memcmp(w->left,p->left,32)||
       !step25(p,w)||!final25(w))return false;
    for(unsigned i=0;i<6;i++)if(!suffix25(p,states+i,w->order+i,w,report))return false;
    /* These are the unchanged permanent leaves of GD22, not invented
       new assumptions. No rule turns a frame implication into its antecedent. */
    unsigned unresolved=p->parent.history[260];
    return unresolved==7 && w->gaps==unresolved && w->promote==0;
}
static bool lifetime_replay25(Proof25 *p,const State25 *states,const Prefix25 *a){
    Lifetime25 b;
    binary24("build/tests/gd25_lifetime.cert",&b,sizeof b);
    sc_sha256((const U25*)a,sizeof *a,p->left);
    if(!frontend25(p,a) || !lex25(0) || lex25(1))return false;
    puts("reuse25\tfrontend_parse_source first fresh path 6 orders\tlexer interval and decoded buffer under cursor invariant");
    if(!graph25() || !writers25() || !lifetime_proof25(p,states,&b,true))return false;
    for(size_t i=0;i<sizeof b;i++){
        Lifetime25 bad=b;
        ((U25*)&bad)[i]^=255;
        if(lifetime_proof25(p,states,&bad,false)){fprintf(stderr,"unconstrained suffix %zu\n",i);return false;}
    }
    /* Every suffix has just passed with its own input. Change only the
       connection. Even two states with identical count/capacity fail. */
    for(unsigned i=0;i<6;i++)for(unsigned j=0;j<6;j++)if(i!=j)
        if(suffix25(p,states+i,b.order+j,&b,false))return false;
    Lifetime25 empty={};
    memcpy(empty.input,p->digest,32);
    memcpy(empty.left,p->left,32);
    empty.promote=1;
    if(lifetime_proof25(p,states,&empty,false))return false;
    printf("negative25\tlifetime-octets=%zu\tcrossed-valid-suffixes=30\tprefix-as-complete=refused\n",sizeof b);
    puts("B\tframed-history-only\tinternal-open=external-writers,caller-inputs,last-uses\t"
         "C=0/40\tlocal-writer-frames=6/52\tclass6=0\tclass7=0\th=31");
    return true;
}
