/* Natural coordinates 1,s,i,F,m,j. The free scanner facts are
   0<=m<=s<=F, and e.g. a guarded unit read i<F. A row deriving
   an unchanged fact cannot pay for a strict decrease. */
static bool loops26(const Lexer26 *w){
    /* Loop heads in scanner order, then keyword, escape and number
       tail helpers (outer head separately). Comment close consumes
       two and breaks. The other breaks do not form back edges. */
    static const char *const names[]={"line","block","name","digits","fraction","exponent",
        "fbuf","suffix","tick","decode","keyword","hex","pp-tail"};
    for(unsigned j=0;j<sizeof names/sizeof *names;j++){
        int guard=j==1?2:1,step=w->loop[j];
        if(step!=1||!plus25(F(-step,-1,1),F(-guard,-1,1),F(guard-step)))return false;
    }
    /* Remaining outer rank decreases by at least one. Fraction and
       exponent tests can both fail. The initial digit is consumed
       either by a two-byte prefix or by the first base-10 iteration. */
    for(unsigned d=0;d<10;d++)for(unsigned prefix=0;prefix<3;prefix++){
        if(prefix&&d)continue;
        unsigned base=prefix==1?16:prefix==2?2:10;
        unsigned radix=!d&&base==10?8:base;
        if((prefix?2:d<base)<1||!radix||radix>16)return false;
        for(unsigned digit=0;digit<base;digit++){
            uint64_t top=(UINT64_MAX-digit)/radix;
            if(top*radix>UINT64_MAX-digit||UINT64_MAX-digit-top*radix>=radix)return false;
        }
    }
    /* Free suffix cursor k<n=i-a implies a+k<i<=F. Tail pos-1
       requires the already consumed digit. fbuf[fi] is live for the
       terminator both at early EOF and at the first failed guard. */
    if(!progress25(0)||!cursors25(0)||!lex25(0)||
       !plus25(F(0,0,1),F(-1,-1,1),F(1,1)))return false;
    for(unsigned fi=0;fi<128;fi++)for(unsigned keep=0;keep<2;keep++)
        if(fi+1<128&&fi+keep>=128)return false;
    /* Decoding: j=slen<=i-s-1, a back edge consumes at least one
       input byte, including a final backslash with no escape suffix.
       +1 before writing does not use an unterminated string as a C
       string. cap>=slen+1; capacity doubles only if cap<=F-1. */
    if(!plus25(F(-2,-1,0,1,0,-1),F(-1,-1,1,0,0,-1),F(-1,0,-1,1))||
       !plus25(F(-1,-1,0,1,0,-1),F(-1,-1,1,0,0,-1),F(0,0,-1,1)))return false;
    if(w->temporary[0]!=1||w->temporary[1]!=2||w->temporary[2]!=1||w->temporary[3]!=1)return false;
    for(unsigned k=6;k<64;k++){
        size_t cap=(size_t)1<<k;
        if(cap>=(size_t)LONG_MAX)continue;
        if(cap>SIZE_MAX/w->temporary[1]||cap*w->temporary[1]<=cap)return false;
    }
    return render26(w);
}
static bool step26(const Lexer26 *w,const Edge26 *e){
    unsigned k=e->rule;
    if(k>=Cases26)return false;
    unsigned need=1,look=0,diagnostic=0,query=0,offset=0;
    switch(k){
    case Space26: case Newline26:break;
    case Splice26:case Line26:need=2;look=1;break;
    case Block26:need=4;look=1;break; /* separate opener and closer */
    case BrokenBlock26:need=2;look=1;diagnostic=1;break;
    case Name26:query=9;break;
    case Integer26:case Float26:look=1;break;
    case Overflow26:look=1;diagnostic=5;break; /* also invalid octal */
    case Tick26:look=need=2;offset=1;query=10;break;
    case Character26:look=need=2;break;
    case BrokenChar26:look=2;diagnostic=2;break;
    case String26:need=2;query=11;break;
    case BrokenString26:diagnostic=3;break;
    case Single26:case Double26:case Triple26:look=2;need=k-Single26+1;break;
    case Unexpected26:need=0;look=2;diagnostic=4;break;
    case Eof26:need=0;break;
    default:return false;
    }
    bool stop=diagnostic&&diagnostic!=5,eof=k==Eof26;
    if(e->minimum!=need||e->look!=look||e->diagnostic!=diagnostic||
       e->query!=query||e->offset!=offset||e->append!=(!stop&&k>=Name26)||
       e->successor!=(stop?2:eof?3:1))return false;
    for(unsigned j=0;j<=look;j++){
        /* A missing lookahead yields the fallback or short-circuits.
           A used one implies i+j+1<=F. */
        if(SIZE_MAX-LONG_MAX<2||!plus25(F(-1,-1,1),F(-1-(int)j,-1,1),F(j)))return false;
    }
    if(stop)return !e->append&&!query;
    if(eof)return w->eof==1&&e->append==1&&SIZE_MAX-LONG_MAX>=1;
    int d=e->offset,advance=e->minimum;
    Form consumed=F(-advance,-1,1),prior=F(0,1,0,0,-1),bound=F(0,0,-1,1);
    unsigned rank[]={w->rank[0],w->rank[1],w->rank[2]};
    if(advance<1||!consequence(F(-1,0,1,0,-1),
            (Form[]){prior,consumed,F(advance-1)},rank,3))return false;
    /* Both m and m+1 fit at the successor. The same s,i witness
       supplies source-spelling provenance, before low-word truncation. */
    if(!plus25(F(-(int)e->append,0,1,0,-1),F(-1,0,1,0,-1),F(1-e->append))||
       !plus25(F(-advance,-1,0,1),consumed,bound))return false;
    if(query){
        if(query==11)return !offset&&w->temporary[2]&&w->temporary[3];
        Form inside=F(-1-d,-1,1,0,0,-1);
        unsigned mult[]={w->cursor[0],w->cursor[1]};
        return advance>d&&consequence(F(-1-d,-1,0,1,0,-1),(Form[]){inside,bound},mult,2);
    }
    return true;
}
/* Lift a concrete prefix state to the arbitrary-state hypothesis.
   A generation variable names the current object, not a saved address.
   Non-address fields carry values. The graph is the quotient by owner
   regions; the only new dynamic edges are fresh allocation events. */
static bool lift26(const Proof25 *p,const State25 *t,const Lexer26 *w,unsigned index){
    if(!represented25(&p->source,t)||t->owner!=w->owner||t->count!=5||
       t->cursor!=168||t->macro_count!=2||t->bc!=512||t->ec!=256)return false;
    Heap25 g=t->graph;
    if(g.edge[RVec]||!fresh25(&g,RRaw)||!fresh25(&g,RTemp))return false;
    unsigned private=R25(ROwner)|R25(RMacro)|R25(RManager);
    if(!separate25(&g,R25(RRaw),R25(RRaw),private|R25(RTemp))||
       !separate25(&g,R25(RTemp),R25(RTemp),private|R25(RRaw))||
       !separate25(&g,R25(RDiag),R25(RDiag)|R25(RService),private|R25(RRaw)|R25(RTemp)))return false;
    /* Snapshots retain IDs only. The contents reached by an old
       E[k].str and the macro body are in used ranges, not the new
       reservation; preserve the whole used prefix at every append. */
    for(unsigned i=0;i<5;i++){
        unsigned id=w->fields[index][i];
        if(!id||id!=t->fields[i]||t->entries[id].key!=i)return false;
    }
    return transfer25(p,t,RCopy,0)&&transfer25(p,t,RTemp,0);
}

/* Product closure. Instantiate the observation at an arbitrary OLD id
   and an arbitrary position in a token. Rebind E,B and vector together
   after each possible replacement. Later observations use these new
   terms. Allocation outcome terms refer to this single step only. */
static bool close26(const Proof25 *p,const Lifetime25 *b,const Lexer26 *w){
    unsigned arms=0,origins=0,exits=0;
    if(!step25(p,b))return false;
    for(unsigned i=0;i<Cases26;i++){
        const Edge26 *e=w->path+i;
        /* Diagnosing a number does not change the prepared value.
           A lexical error has no append and its prefix is disposable. */
        if(e->successor==2){
            if(e->append||e->query||!e->diagnostic)return false;
            exits|=2;
            continue;
        }
        for(unsigned g=0;g<(e->query?2u:1u);g++)
        for(unsigned mode=0;mode<(e->query?3u:1u);mode++){
            const U25 *post=p->join.continuation[g][mode];
            unsigned owner=w->owner,bucket=1,entry=1;
            bool decoded=e->query==11;
            if(e->query){
                if(e->query<9||e->query>11||!e->append)return false;
                origins|=1u<<(e->query-9);
                unsigned query=decoded?RTemp:RCopy;
                if(query==RE||query==RB||query==RRaw||query==owner)return false;
                if(!continuation24(p->parent.arms+g,p->parent.lemma+g,post,mode,!mode))return false;
                arms|=1u<<(3*g+mode);
                bucket=post[0];entry=post[1];
                if(post[2]!=(mode!=0)||post[3]!=(mode?2:1))return false;
                /* Hit K or published C+1. Compare the true successful
                   query bit and the entry bit, including empty-string
                   vacuity. No argument buffer is retained. */
                for(unsigned bits=0;bits<4;bits++){
                    unsigned old=bits>>1,key=bits&1;
                    if(!mode&&old!=key)continue;
                    unsigned copied=mode?key:old;
                    if(copied!=key)return false;
                }
                if(decoded&&w->temporary[3]!=1)return false;
            }
            for(unsigned move=0;move<2;move++){
                /* Old token prefix and newly returned ID are observed
                   after any vector movement; old names no longer usable. */
                unsigned epoch=move?w->raw.next_epoch:w->raw.old_epoch;
                if(epoch!=1+move||entry!=1+(mode==2)||bucket!=1+g||owner!=ROwner)return false;
                for(unsigned bits=0;bits<4;bits++){
                    unsigned token_bit=bits>>1,other=bits&1;
                    unsigned observed=move?w->raw.retain[2*token_bit+other]:token_bit;
                    if(observed!=token_bit)return false;
                    unsigned name_bit=entry==2?w->old_symbols[2*observed+other]:observed;
                    if(name_bit!=token_bit)return false;
                }
                if(e->successor==3){
                    if(!e->append||e->rule!=Eof26)return false;
                    exits|=4;
                }else exits|=1;
            }
        }
    }
    return exits==7&&origins==7&&arms==63;
}
