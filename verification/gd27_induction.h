/* The state is projected at an arbitrary invocation, argument index
   and old key. Nonlocal effects of the external services remain explicit
   premises. No bit represents equality of physical addresses. */
enum Rule27 { Valid27, Link27, Borrow27, Epoch27, Index27, Cache27, Balance27,
    Child27, Dispose27, Rank27, Path27, Branch27, Symbol27, Retire27, Scope27 };
typedef struct {size_t start,count;struct {void *p;size_t len,cap;} v;bool expanded;} Layout27;
static bool arguments27(const Lexer26 *w,const Proof27 *p){
    /* Definition construction. The parameter list cannot contain
       more entries than its suffix. Inserting a nonvariadic parameter
       consumes its identifier before another write. The closing paren
       consumes one further slot. n+variadic fits even ignoring that. */
    size_t nmax=(size_t)1<<w->raw.last_power;
    if(p->width!=sizeof(Layout27)||alignof(max_align_t)%alignof(Layout27)||
       nmax>=SIZE_MAX/sizeof(Layout27)||nmax>SIZE_MAX/sizeof(ScToken))return false;
    /* 1,n,pos,count. n<=pos<count, consumed pos' = pos+1,
       initialized n' = n+1. A body suffix is copied before publication. */
    if(!plus25(F(-1,-1,0,1),F(0,-1,1),F(-1,0,-1,1)))return false;
    /* Active suffix of raw. 1,start,len,count. start+count=len
       is invariant under both increments. Separator commits the old
       slice and installs start'=len with count'=0. A variadic tail
       never separated has start=count=0 from calloc. */
    Form suffix=F(0,-1,1,-1);
    if(!plus25(suffix,F(1,-1,1,-1),F(-1))||!slices(0))return false;
    /* k<arg.count gives start+k<raw.len, including after each
       subsequent push. The zero case selects nullptr without addition.
       After popping the opener, depth+remaining<=old_len. A right
       paren at depth zero returns before subtraction. */
    if(!plus25(F(0,-1,1,0,-1),F(-1,-1,1,0,-1),F(1))||
       !plus25(F(-1,-1,0,1),F(0,-1,-1,1),F(-1,0,1)))return false;
    for(int variadic=0;variadic<2;variadic++){
        /* 1,i,n. Advancing index is either guarded by i<n or
           checked after increment. Accesses at i=0 require args. */
        Form post=F(variadic-2,-1,1);
        if(!plus25(post,variadic?F(-1,-1,1):F(-2,-1,1),F(0)))return false;
    }
    return vector26(&w->pp,true)&&dictionary(1,1);
}
static enum Rule27 objects27(const Lexer26 *w,const Proof27 *p){
    /* Distinct live allocations by owner, activation and member.
       A child has its own reverse stack. Of the eight parent regions,
       only the selected output may be replaced. The allocation is
       fresh w.r.t. every live origin. The invariant quantifies over
       every i!=selected, rather than enumerating a particular arity. */
    for(unsigned i=0;i<8;i++){
        if(p->roots[i]!=i+1)return Borrow27;
        for(unsigned j=0;j<i;j++)if(p->roots[i]==p->roots[j])return Borrow27;
        if(i!=1&&p->current[i]!=p->roots[i])return Borrow27;
    }
    if(p->current[1]!=9)return Epoch27;
    /* A symbolic edge can be iterated by renaming the post generation
       to the next pre generation. Old K survives all paired B,E moves,
       also on the false arm with an already committed prefix. */
    for(unsigned g=0;g<2;g++){
        if(p->buckets[g]!=1+g||w->branches[g]!=(g?80:78))return Branch27;
        for(unsigned m=0;m<3;m++){
            if(p->retained[g][m]!=w->retained[g][m])return Epoch27;
            for(unsigned k=0;k<4;k++)
                if(p->symbols[k]!=w->old_symbols[k]||p->symbols[k]!=(k>>1))return Symbol27;
        }
    }
    return Valid27;
}
/* Eliminate each child postcondition against the calling continuation.
   The graph has a hit and a denial edge and three outcomes of an entered
   child. Reachable loop heads have fresh or complete caches only. */
static enum Rule27 return27(const Proof27 *p){
    unsigned seen=0;
    for(int i=0;i<5;i++){
        Return27 c=p->path[i];
        if(c.hit>1||c.entered>1||c.returned>1||c.ok>1||c.leave>1||c.marked>1||c.resume>1||
           (c.hit&&c.entered)||(c.returned&&!c.entered)||(!c.entered&&c.ok!=c.hit))return Child27;
        unsigned k=c.hit?0:!c.entered?1:!c.returned?4:c.ok?2:3;
        if(seen&(1u<<k))return Child27;
        seen|=1u<<k;
        if(c.leave!=c.returned)return Balance27;
        if(c.marked!=(c.hit||c.returned)||c.resume!=(c.hit||(c.returned&&c.ok)))return Cache27;
        if(k==4){if(c.ok||c.resume||c.leave||c.marked)return Child27;continue;}
        /* Recursion limit is 128 at private entry. Depth denial can
           also come from an earlier diagnostic or the stack floor.
           Consume one ticket per ordinary entered return, even false. */
        for(unsigned d=0;d<=128;d++){
            if(c.entered&&d==128)continue;
            if(d+c.entered-c.leave!=d)return Balance27;
        }
        /* Both call sites test false before loading the selected
           data/len pair. First or repeated access, empty or nonempty,
           sibling cache hit or fresh, optional owner or direct owner. */
        for(unsigned bits=0;bits<32;bits++){
            bool nonempty=bits&1,replaced=bits&2,optional=bits&4,other=bits&8,prior=bits&16;
            if(!c.entered&&replaced)continue;
            if(!c.entered&&!c.hit&&nonempty)continue;
            unsigned owner=other?2:1;
            unsigned before=p->roots[owner];
            unsigned live=replaced?p->current[owner]:before;
            unsigned loaded=other||!replaced?before:p->current[1];
            bool usable=other?prior:c.hit||c.ok;
            bool marked=other?prior:c.marked;
            if(loaded!=live)return Epoch27;
            if(c.resume&&usable!=marked)return Cache27;
            if(!other&&c.resume){
                if(!usable)return Cache27;
                /* A nonempty completed result permits all j<len reads.
                   Empty VA_OPT skips recursive substitution. */
                if(nonempty&&!plus25(F(-1,-1,0,1),F(-1,-1,1),F(0,0,-1,1)))return Index27;
                if(optional&&!nonempty&&c.entered&&!c.returned)return Cache27;
            }
            if(!c.resume&&c.marked&&usable&&!other)return Cache27;
        }
    }
    if(seen!=31)return Child27;
    /* Disposal of an arbitrary partial prefix. Optional scratch on
       unwind, cache entries by index, args, raw, body, reverse stack.
       The caller owns the output even after failure. Nulls are legal.
       The bit for an arbitrary cache j switches at i==j exactly once. */
    for(unsigned mask=0;mask<64;mask++){
        unsigned live=mask|64u;
        for(unsigned i=0;i<6;i++){
            if(p->disposal[i]!=i+1)return Dispose27;
            unsigned bit=1u<<(p->disposal[i]-1);
            if(bit==2&&!(live&4)&&(mask&2))break; /* no backing args */
            if((mask&bit)&&!(live&bit))return Dispose27;
            live&=~bit;
        }
        if((!(mask&2)||(mask&4))&&live!=64)return Dispose27;
    }
    /* j<i retired, i<=j<n live. On i<n, i+1<=n. */
    for(int rel=-1;rel<=1;rel++){
        bool live=rel>=0,release=rel==0;
        if((live&&!release)!=(rel>0))return Dispose27;
    }
    return Valid27;
}
static bool rank27(const Proof27 *p){
    /* Expand decreases (remaining work, pending tokens) lexicographically.
       A charged macro can add any finite number of tokens. Every cycle
       via expand_arg crosses the charge. The uncharged self edge of
       substitute takes a proper interior. 1,first,i,n. */
    if(p->charge!=1||p->pop!=1||p->interior!=2)return false;
    Form start=F(-1,1),end=F(-1,0,-1,1);
    if(!plus25(F(-(int)p->interior,1,-1,1),start,end))return false;
    if(!plus25(F(0,0,-1,1),end,F(p->pop))||
       !plus25(F(-1,-1,1),F(-(int)p->charge,-1,1),F(0)))return false;
    /* At fixed budget no internal expansion SCC cycle remains:
       Expand -> Macro [charge] Sub -> Arg -> Expand. Heights
       order all edges after removing the strict ones. */
    unsigned h[]={2,1,4,3};
    for(unsigned j=0;j<4;j++)if(j!=1&&h[j]<=h[(j+1)%4])return false;
    return true;
}
static bool loop27(const Proof27 *p){
    /* 0 empty, 1..3 ifdef/ifndef/if, 4..5 elif/else, 6 endif,
       7 inactive, 8..11 define/undef/embed/include, 12 ignored,
       13 ordinary. Delta encoded with offset one. Conditional on
       the respective service postcondition where a body is entered. */
    unsigned seen=0;
    if(p->limits[0]!=64||p->limits[1]!=64)return false;
    for(unsigned j=0;j<14;j++){
        unsigned k=p->directives[j];
        if(k>=14||seen&(1u<<k))return false;
        seen|=1u<<k;
        bool push=k>=1&&k<=3,top=k>=4&&k<=6;
        for(int d=0;d<=64;d++){
            if((push&&d==64)||(top&&!d))continue; /* SC0021,22,23 */
            int next=d+p->delta[j]-1;
            if(next<0||next>64||next!=d+push-(k==6))return false;
            for(int i=0;i<64;i++){
                bool init=i<d;
                if((push&&i==d)||(top&&k!=6&&i==d-1))init=true;
                if(i<next&&!init)return false;
            }
        }
        /* 1,i,line_end,L. Both collection loops start at i+1.
           They consume until EOF or a boundary, with end<=L-1.
           next position increases even for the empty directive. */
        if(!plus25(F(-2,-1,0,1),F(-1,-1,1),F(-1,0,-1,1)))return false;
    }
    return seen==16383;
}
static bool last27(const Route26 *r,const Proof27 *p){
    /* Given a tag-list length equal to local_tag_count, the first
       destination for a nonempty suffix is index-1, and traversal
       consumes one node per decrement. 1,k,local,count,total.
       For j<count the copied tail [local,local+count) is disjoint. */
    if(!plus25(F(-1,1),F(-1,1,-1),F(0,0,1))||
       !plus25(F(-1,0,0,0,1,-1),F(-1,0,0,1,0,-1),F(0,0,0,-1,1)))return false;
    /* A pointer node is allocated after its inner node and stores
       that older link. Following inner strictly decreases birth order.
       Actual formation of every starting type remains an obligation. */
    if(!plus25(F(-1,1),F(-1,1,-1),F(0,0,1))||!emit26(r))return false;
    unsigned live=127;
    for(unsigned j=0;j<7;j++){
        if(p->release[j]!=r->release[j])return false;
        unsigned bit=1u<<(p->release[j]-1);
        if(!(live&bit))return false;
        live^=bit;
    }
    return !live;
}
static enum Rule27 prove27(const Proof27 *p,const Lexer26 *w,const Route26 *r){
    U25 h[32];sc_sha256((const U25*)r,sizeof *r,h);
    if(memcmp(p->predecessor,h,32)||memcmp(p->fields,w->fields,sizeof p->fields))return Link27;
    enum Rule27 q=objects27(w,p);
    if(q)return q;
    if(!arguments27(w,p))return Index27;
    if(!rank27(p))return Rank27;
    q=return27(p);
    if(q)return q;
    if(!loop27(p))return Path27;
    if(!last27(r,p))return Retire27;
    for(unsigned i=0;i<sizeof p->claims;i++)if(p->claims[i])return Scope27;
    return Valid27;
}
#define REJECT27(change,code,why) do{ Proof27 x=*p;change;enum Rule27 q=prove27(&x,w,r); \
    if(q!=code)return false;printf("reject\t%s\t%s\n",#code,why); }while(0)
static bool refuse27(const Proof27 *p,const Lexer26 *w,const Route26 *r){
    REJECT27(x.roots[1]=1,Borrow27,"invented separation");
    REJECT27(x.current[0]=9,Borrow27,"raw overwritten");
    REJECT27(x.current[2]=9,Borrow27,"sibling alias");
    REJECT27(x.current[1]=2,Epoch27,"stale cache allocation");
    REJECT27(x.width=40,Index27,"incorrect cache stride");
    REJECT27(x.path[3].resume=1,Cache27,"partial hit");
    REJECT27(x.path[2].marked=0,Cache27,"stale flag");
    REJECT27(x.path[1].marked=1,Cache27,"premature publication");
    REJECT27(x.path[3].leave=0,Balance27,"failure depth leak");
    REJECT27(x.path[3]=x.path[2],Child27,"missing false");
    REJECT27(x.path[4]=x.path[1],Child27,"missing stop");
    REJECT27(x.disposal[1]=3,Dispose27,"premature args retirement");
    REJECT27(x.disposal[4]=4,Dispose27,"duplicate destruction");
    REJECT27(x.charge=0,Rank27,"circular induction");
    REJECT27(x.interior=0,Rank27,"unchanged optional interval");
    REJECT27(x.directives[13]=12,Path27,"missing ordinary run");
    REJECT27(x.delta[6]=1,Path27,"lost endif");
    REJECT27(x.buckets[1]=1,Branch27,"skipped migration");
    REJECT27(x.retained[1][2]=1,Epoch27,"retired entry address");
    REJECT27(x.symbols[2]=0,Symbol27,"old spelling changed");
    REJECT27(x.release[2]=7,Retire27,"arena before tokens");
    REJECT27(x.claims[0]=1,Scope27,"prefix as B");
    REJECT27(x.claims[1]=1,Scope27,"B as C");
    REJECT27(x.claims[2]=1,Scope27,"Class 6");
    REJECT27(x.claims[3]=1,Scope27,"Class 7");
    REJECT27(x.claims[4]=1,Scope27,"executable");
    if(slices(1))return false;
    puts("reject\tslice\textra query element");
    for(unsigned a=0;a<6;a++)for(unsigned b=0;b<6;b++)if(a!=b){
        Proof27 x=*p;
        memcpy(x.fields[a],r->fields[b],5);
        if(prove27(&x,w,r)!=Link27)return false;
    }
    puts("reject\tLink27\t30 valid orders joined to a different valid state");
    return true;
}
