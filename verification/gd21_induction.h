/* Quantified power-of-two capacities. For fixed B and E the admissible
 * counts are the integer interval [0,min(E-1,floor((7B-1)/10))].
 * Every inequality below is monotone in count on each half interval.
 * Only the boundary count E-1 can grow entries. */
static bool tables21(const Octet *w,Transfer op) {
    unsigned v=256-1;
    for(unsigned j=1;j<=16;j*=2)v|=v>>j;
    if(w[0]>=32||w[1]>=32||(1u<<w[0])!=v+1||(1u<<w[1])!=2*(v+1)||
       w[2]!=op.stride||op.stride!=1||w[3]!=op.numerator||w[4]!=op.denominator||
       !w[3]||w[3]>=w[4]||op.bucket_factor!=2||op.entry_factor!=2)return false;
    for(unsigned b=w[1];b<=31;b++){
        uint64_t B=1ULL<<b,mask=B-1,limit=(B*w[3]-1)/w[4];
        /* x & mask is the low b bits. A pass visits [s,B), then
         * [0,s), with no duplicate. At most count of these slots are
         * occupied. During rehash exactly id-1 slots have been written. */
        for(unsigned k=0;k<32;k++)if(((mask>>k)&1)!=(k<b))return false;
        if(((mask+op.stride)&mask)||limit+1>=B||limit+1>UINT32_MAX)return false;
        for(unsigned e=w[0];e<=31;e++){
            uint64_t E=1ULL<<e,c=limit<E?limit:E-1;
            if(c>=E||c>=B||c*w[4]>=B*w[3]||c+1>UINT32_MAX)return false;
            for(unsigned grow=0;grow<2;grow++){
                uint64_t next=c+1;
                if(!grow&&next>limit)next=limit;
                if(grow&&next<=limit)continue;
                if(grow&&B>UINT32_MAX/2)continue; /* decoded terminal guard */
                uint64_t capacity=grow?B*op.bucket_factor:B;
                if(capacity>UINT32_MAX||next*w[4]>=capacity*w[3]||next>=capacity)return false;
                uint64_t entries=next>=E?E*op.entry_factor:E;
                if(next>=entries||entries>UINT32_MAX||entries>SIZE_MAX/sizeof(ScInternEntry))return false;
                /* On hit count remains unchanged. Realloc preserves all
                 * entries [1,c]. On miss next indexes a fresh free slot. */
            }
        }
    }
    return true;
}
#define FORM21(...) ((Form){{__VA_ARGS__}})
static bool sum21(const Octet *w,Form goal,Form a,Form b) {
    return consequence(goal,(Form[]){a,b},(unsigned[]){w[0],w[1]},2);
}
static bool induction21(const Octet *c,const Octet *u,Transfer op) {
    /* Empty parser from designated initialization. Ghost length L, old
     * reverse rank i, successor i+1. Push maps i to i+k including sentinel
     * L. The counter is L+d from increment to publication. */
    int k=u[0],d=u[1],dec=u[3],advance=u[4],join=u[7];
    if(u[8]||d!=op.count||!op.declaration||!op.head||op.link!=6||
       k!=d||k!=1||op.step!=u[2]||u[2]!=11||advance!=k||!op.destination||
       dec!=op.decrement||dec!=advance||half(u+5)!=sizeof(ScDecl *)||
       join!=op.merge||join!=1)return false;
    /* q<used<=aligned<=start of any field. Frame the arbitrary old byte. */
    if(!consequence(FORM21(-1,-1,0,0,1),
        (Form[]){FORM21(-1,-1,1),FORM21(0,0,-1,1),FORM21(0,0,0,-1,1)},
        (unsigned[]){c[0],c[1],c[2]},3))return false;
    /* i+k >= 1 and L+d-(i+k) = L-i. Thus old order, all
     * old successors, acyclicity and the terminal sentinel survive. */
    if(!sum21(c+3,FORM21(k,1),FORM21(0,1),FORM21(1))||
       !sum21(c+5,FORM21(d-k-1,-1,1,1),FORM21(-1,-1,1),FORM21(0,0,0,1)))return false;
    /* T = r+w (remaining + written), N=T+ordinary. For a nonempty
     * list the next store must be exactly at r-1. At rank w its
     * declaration has insertion ordinal T-1-w = r-1. */
    Form nonempty=FORM21(-1,1), written=FORM21(0,0,1),ordinary=FORM21(0,0,0,1);
    if(!sum21(c+7,FORM21(-dec,1,1),nonempty,written)||
       !sum21(c+9,FORM21(dec-1,0,1,1),written,ordinary))return false;
    if(dec<=0||dec!=1||advance-dec!=0)return false;
    /* r decreases by one. The new suffix [r-1,T) abuts [T,N).
     * Arbitrary element j<n copied at at+j. total=at+n+rest.
     * New prefix at+join*n leaves exactly rest. Handles n=0. */
    if(!sum21(c+11,FORM21(-1,-1,1,1),FORM21(-1,-1,1),FORM21(0,0,0,1)))return false;
    int before[]={0,1,1,1},after[]={0,1,join,1};
    if(memcmp(before,after,sizeof before))return false;
    /* Temporary count==cap growth. For cap>0, 2*cap-count>=1.
       The production guard bounds the product, including the initial 16. */
    size_t limit=SIZE_MAX/half(u+5);
    return limit>=16&&limit/2*2<=limit&&sizeof(ScToken)>2 &&
        14+10+1+20+1<=80;
}

/* A free query falls in exactly one of old, current or later slices.
 * Enumerate abstract transfer classes, never histories or byte addresses.
 * A fresh allocation either extends a disjoint service generation or
 * starts at/after used. Equality is an alias even for distinct formals.
 * A controlled replacement needs the exact same field, not mere overlap. */
static bool actions21(const Octet *w){
    enum { OTHER,BEFORE,AFTER,EQUAL,PARTIAL };
    enum { REFUSE,KEEP,DEFINE,REPLACE,END };
    for(unsigned relation=OTHER;relation<=PARTIAL;relation++)
        for(unsigned mode=0;mode<4;mode++){
            unsigned action=w[4*relation+mode];
            if(relation<EQUAL){
                if(action!=KEEP)return false;
            }else if(relation==PARTIAL){
                if(action!=REFUSE)return false;
            }else{
                /* Immutable, uninitialized, exact metadata, last use. */
                if((mode==0&&action!=REFUSE)||(mode==1&&action!=DEFINE)||
                   (mode==2&&action!=REPLACE)||(mode==3&&action!=END))return false;
            }
        }
    return true;
}
/* Inductive simulation of the gap between increment and publication.
 * Rows encode (count-length, initialized declaration, initialized node,
 * linked head). A service failure terminates the trace at the current
 * row. On a hit, miss, or rehash, the call frame above preserves the
 * pending difference and the unmodified old head. */
static bool pending21(const Octet *w,Transfer op) {
    int delta=0;
    bool decl=false,node=false,linked=false;
    for(unsigned cut=0;cut<6;cut++){
        if(w[cut]!=(unsigned)delta+2*decl+4*node+8*linked)return false;
        switch(cut){
        case 0: delta+=op.count;break;
        case 1: if(delta!=1||linked)return false;break; /* alloc and intern */
        case 2: decl=op.declaration;break;
        case 3: if(!decl||op.link!=6)return false;node=true;break;
        case 4: if(!node||!op.head)return false;linked=true;delta--;break;
        }
    }
    return linked&&delta==0;
}
/* Prefix and reverse-suffix updates are dual. Select arbitrary slot j.
 * For forward fill the defined predicate is j<b. For backward fill
 * it is j>=b. Splitting on distance to the one store proves extension
 * by exactly that slot for all cursors, including empty base and exit.
 * Block copy uses j<at, at<=j<at+n, j>=at+n. */
static bool ranges21(const Octet *w,Transfer op) {
    for(unsigned direction=0;direction<3;direction++){
        for(unsigned order=0;order<3;order++){
            bool backward=direction==1;
            bool prior=backward?order==2:order==0;
            bool hit=order==1;
            bool after=backward?order!=0:order!=2;
            unsigned source=w[3*direction+order]; /* hole, old, new */
            if((source!=0)!=after||source>2||(source==1)!=prior||(source==2)!=hit)return false;
            if(prior&&hit)return false;
        }
    }
    /* Free coefficients (1,r,w,ordinary). Insertion ordinal is
       (r+w)-1-w. Store index and successor invariant agree exactly. */
    int ordinal[]={-1,1,0,0},index[]={-op.decrement,1,0,0};
    int invariant[]={0,1,1,1},next[]={1-op.decrement,1,1,1};
    return !memcmp(ordinal,index,sizeof index)&&!memcmp(invariant,next,sizeof next)&&op.merge==1;
}
