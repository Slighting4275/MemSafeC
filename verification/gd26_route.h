/* Lengths here count tokens, never bytes. current is the unconsumed
   suffix, so a read requires current>0 even for the last item. */
static bool source_run26(const Route26 *r){
    /* 1,start,i,L,k. A non-directive run consumes its first token.
       For k<i-start the copied token is inside [start,L). */
    Form slice=F(-1,-1,1,0,-1),bound=F(0,0,-1,1);
    if(!plus25(F(-1,-1,0,1,-1),slice,bound))return false;
    /* Stack-free plain path. On PP_NUMBER, no push. Bad input is
       diagnosed, raw and partial output have distinct generations.
       A macro match transfers to the expansion premise instead. */
    for(unsigned cls=0;cls<4;cls++){
        bool directive=cls==0,macro=cls==1,invalid=cls==2;
        if(directive||macro)continue;
        if(!plus25(F(0,-1,1),F(-1,-1,1),F(1)))return false;
        if(invalid&&r->release[0]!=1)return false;
    }
    /* Angle include uses source spans, no generated spelling or
       synthetic file. 1,u,l,z. z is the local buffer capacity.
       Guard l<z-u gives u+l<z, including the terminator. */
    Form fit=F(-1,-1,-1,1);
    return consequence(F(-1,-1,0,1),(Form[]){fit,F(0,0,1)},
             (unsigned[]){r->angle[0],r->angle[1]},2)&&
           consequence(fit,&fit,(unsigned[]){r->angle[2]},1);
}
/* Recursive restricted grammar: every nonempty line is a direct
   include, an empty directive, or an ordinary run without a macro
   match. Includes recurse on the same grammar. Name resolution and
   manager changes precede depth increment. A failed child is never
   followed by a read of a token from its raw vector. */
static bool files26(const Proof25 *p,const Route26 *r){
    if(r->file[0]!=8||r->file[1]!=31||r->file[2]!=2||
       !text24(&p->parent,&p->join)||!source_run26(r))return false;
    uint64_t cap=r->file[0];
    for(;;){
        if(cap>SIZE_MAX/sizeof(ScSourceFile)||cap>UINT32_MAX)return false;
        /* count < cap. If count+1==cap use a fresh allocation or
           stop before publishing. The last slot is always spare for
           the increment in the one-based destructor. */
        if(cap>UINT32_MAX/2){
            if(cap!=(UINT64_C(1)<<r->file[1]))return false;
            break;
        }
        if(cap+1>cap*r->file[2])return false;
        cap*=r->file[2];
    }
    /* One free older file ID k. Reuse leaves the epoch unchanged;
       relocation transports pointers into distinct unretired storage.
       The caller holds an ID, never a pointer to files[k] across load. */
    if(!plus25(F(-1,-1,0,1),F(0,-1,1),F(-1,0,-1,1)))return false;
    if(r->recursive[0]!=64||r->recursive[3])return false;
    for(unsigned d=0;d<r->recursive[0];d++){
        unsigned child=d+r->recursive[1];
        if(child<=d||child>64||r->recursive[2]!=1||child-r->recursive[2]!=d)return false;
        /* Base at 64: SC0020 before raw acquisition. Below 64:
           child must release its own raw before resuming parent. */
        for(unsigned ok=0;ok<2;ok++){
            unsigned live=1;
            if(child<64){
                live|=2;
                if(!r->release[0])return false;
                live&=~2u;
            }
            if(live!=1)return false;
            if(!ok&&r->release[1]!=2)return false;
        }
    }
    return true;
}
/* Necessary sublemmas for the general expansion. They do not imply
   all callers construct the required argument slices or hide lists. */
static bool arguments26(const Route26 *r){
    /* At a raw argument boundary start+count<=len. For a new token
       appended to both lengths the difference is unchanged. For
       comma, the next empty slice starts at the current length. */
    Form interval=F(0,-1,-1,1),element=F(-1,0,1,0,-1);
    if(!plus25(F(-1,-1,0,1,-1),interval,element))return false;
    for(unsigned cached=0;cached<=1;cached++)for(unsigned allow=0;allow<=1;allow++)
    for(unsigned child=0;child<=1;child++){
        unsigned depth=0,expanded=cached;
        bool ok=cached;
        if(!cached&&allow){
            depth+=r->arg[1];
            if(depth!=1)return false;
            ok=child;
            depth-=r->arg[2];
            expanded=r->arg[3];
        }
        if(depth!=r->arg[0]||depth||expanded!=(cached||allow)||ok!=(cached||(allow&&child)))return false;
    }
    /* Lexicographic (work budget, stack length). A successful
       expansion charges before recursively inspecting arguments.
       Other pushes to input are only in that charged branch. */
    Form enough=F(0,-1,1),charge=F(-1,1);
    if(!consequence(F(-1,0,1),(Form[]){enough,charge},
                     (unsigned[]){r->expand[0],r->expand[1]},2))return false;
    /* Compaction: used<=i<n, so used++ writes inside the prefix
       already read; reverse pushes read i-1 when i>0. */
    return consequence(F(-1,-1,0,1),(Form[]){F(0,-1,1),F(-1,0,-1,1)},
                       (unsigned[]){r->expand[2],r->expand[3]},2);
}
static bool cleanup26(const Lifetime25 *life,const Lexer26 *w,const Route26 *r){
    if(!final25(life))return false;
    /* free raw on the lexical false arm even for empty-prefix errors.
       The successful arm releases it after processing. On lexical
       failure no parser or output is entered. SC0105 is not false. */
    unsigned found=0;
    for(unsigned i=0;i<Cases26;i++){
        const Edge26 *e=w->path+i;
        if(!e->diagnostic)continue;
        unsigned d=e->diagnostic-1;
        if(d>=5||r->failure[d]!=e->successor)return false;
        found|=1u<<d;
    }
    if(found!=31)return false;
    for(unsigned n=0;n<4;n++){
        /* lex false / pp false / parse false / output attempted */
        unsigned live=127;
        for(unsigned j=0;j<7;j++){
            unsigned k=r->release[j];
            if(!k||k>7||k!=(j<2?j+1:life->retire[j-2]+2u))return false;
            unsigned bit=1u<<(k-1);
            if(!(live&bit))return false;
            if(j==2){
                /* raw and macro storage are dead. Any actual later
                   read must be justified from remaining regions. */
                if(live!=124||life->exits[n==0?1:n]!=(n==3))return false;
            }
            live&=~bit;
        }
        if(live)return false;
    }
    return true;
}

/* Re-establish the borrowed parser vector and name-read contract.
   In sc_check_source_tokens: 1,s,i,n,j. s<=i<n, seen[0..s)
   initialized. Name lookup always obtains the current E. Diagnostic
   writes cannot mutate either vector. In the tag-copy loop, use the
   same slice lemma at a parser-supplied interval. */
static bool parse26(const Lexer26 *w){
    size_t max=(size_t)1<<w->raw.last_power;
    if(!max||max>SIZE_MAX/sizeof(ScSymId)||max>SIZE_MAX/sizeof(ScToken))return false;
    Form prefix=F(0,-1,1),more=F(-1,0,-1,1),item=F(-1,1,0,0,-1);
    if(!plus25(F(-1,-1,0,1),prefix,more)||
       !plus25(F(-1,0,1,0,-1),item,prefix)||
       !plus25(F(0,-1,0,1),F(-1,-1,0,1),F(1)))return false;
    /* A long keyword increases pos and long_count together. The EOF
       sentinel cannot be long. At most n-1 increments per specifier.
       Generated local-tag name contains 14 prefix chars, separator
       and two decimal fields followed by the NUL. */
    unsigned width=sizeof "_sc_local_tag__";
    for(uint64_t m=UINT32_MAX;m;m/=10)width++;
    for(size_t m=SIZE_MAX;m;m/=10)width++;
    if(width>80||!w->eof)return false;
    /* Naming is conditional on successful formatting. Reuse on
       the private stack and reacquire the interner generation. */
    for(unsigned g=0;g<2;g++)for(unsigned path=0;path<3;path++){
        unsigned epoch=w->retained[g][path];
        View supplied={1,epoch==2?18:4,epoch,ElementK,1,31};
        View needed={1,path==2?18:4,1+(path==2),ElementK,1,Live|Readable|Initialized};
        if(!supplies(supplied,needed))return false;
    }
    return true;
}
/* Output conditional on a live TU. For all declaration and parameter
   indices j<n, j+1<=n. Type induction has a strict inner-type descent
   and an outstanding return per star. No arena/table write on unwind. */
static bool emit26(const Route26 *r){
    Form less=F(-1,-1,1),positive=F(-1,1);
    if(!plus25(F(0,-1,1),less,F(1))||!plus25(F(0,1),positive,F(1)))return false;
    /* At height h>0 each of the two walks reads one inner link,
       decreasing h by one. The second emits one suffix per step.
       Named leaves need E and
       arena bytes until fputs returns. Null, primitive and default
       leaves have no identifier borrow. The emission call graph
       contains no insertion, reset, free or replacement in this arm. */
    Form descent=F(-1,1,-1),child=F(0,0,1);
    if(!plus25(positive,descent,child))return false;
    unsigned protected=R25(ROwner)|R25(RE)|R25(RArena)|R25(RData);
    Heap25 g={.live=protected|R25(RService)};
    g.edge[ROwner]=R25(RE)|R25(RArena);
    g.edge[RArena]=R25(RData);
    g.edge[RE]=R25(RData);
    unsigned outputs=R25(RService);
    if(!separate25(&g,outputs,outputs,protected))return false;
    /* The final borrowed name is dead before even the first free
       in done. Test both file and entry retirements before arena. */
    return r->release[3]<r->release[6]&&r->release[4]<r->release[6]&&
           drop25(&g,RE)&&drop25(&g,RData);
}
