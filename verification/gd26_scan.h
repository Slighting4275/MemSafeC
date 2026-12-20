/* Replay GD25 supplemental free-position transfers. Production subject cuts are
   those checked by import25 (including walk25, origin23) and cuts25.
   The type contains no raw address or token-array pointer. */
bool cuts25(void);
#define EXPECT25(x) do{if(!(x)){fprintf(stderr,"scan premise %d\n",__LINE__);return false;}}while(0)
static bool plus25(Form goal,Form a,Form b){
    return consequence(goal,(Form[]){a,b},(unsigned[]){1,1},2);
}
/* Free start s, exclusive cursor i, file extent F, token count m and
   arbitrary query byte j. Row constants are in the first position.
   At the top m<=s. The scanner consumes at least one byte. A successful
   push makes m'=m+1<=i. No 32-bit span is reused as a byte count. */
static bool progress25(int shift){
    Form consumed=F(-1,-1,1),bounded=F(0,0,-1,1),prior=F(0,1,0,0,-1);
    if(!plus25(F(-1,0,1,0,-1),prior,consumed))return false;
    if(!plus25(F(-1,0,0,1,-1),bounded,F(-1,0,1,0,-1)))return false;
    for(int d=0;d<=1;d++){
        Form inside=F(-1-d,-1,1,0,0,-1);
        if(!plus25(F(-1-d-shift,-1,0,1,0,-1),inside,bounded))return false;
        if(!plus25(F(0,-1,1),consumed,F(1)))return false;
        /* s+d>=0. n=i-s-d<=i<=F<=LONG_MAX, n+1 fits. */
        if(!plus25(F(d,1,-1,1),bounded,F(d,1)))return false;
    }
    /* identifier tail and escape tail increment only at i<F.
       Re-entering the outer loop decreases F-s by i-s >= 1. */
    return SIZE_MAX-LONG_MAX>=3 && plus25(F(-1,-1,0,1),consumed,bounded);
}
/* A fresh allocation has an event name different from every live
   name. Pre and post use distinct symbols even for in-place realloc.
   A table entry contains an arena address, never a token array borrow.
   Check a free stored bit at any old position, and the appended bit. */
static bool append25(bool move,unsigned replacement,unsigned transport,int displacement){
    unsigned old=1,current=move?2:1;
    if(replacement!=current || (move&&replacement==old))return false;
    /* 1,m,cap,j. j<m and m<=cap imply an old in-bounds element.
       m<cap implies m+1<=cap. If full with positive cap, m+1<=2cap. */
    Form before=F(-1,1,0,-1),extent=F(0,-1,1),positive=F(-1,0,1);
    if(!plus25(F(-1,0,1,-1),before,extent)||
       !plus25(F(-1,-1,2),extent,positive))return false;
    for(unsigned flags=0;flags<4;flags++)for(unsigned existing=0;existing<2;existing++){
        unsigned k=(flags>>1),sym=(flags&1);
        unsigned after=existing?(move?(k&transport):k):sym;
        if(after!=(existing?k:sym))return false;
    }
    return displacement==0;
}
static bool capacity25(size_t *limit){
    if(alignof(max_align_t)%alignof(ScToken)||128>SIZE_MAX/sizeof(ScToken))return false;
    for(size_t cap=128;;cap*=2){
        if(cap>SIZE_MAX/sizeof(ScToken)||cap>SIZE_MAX/2)return false;
        if(cap*2>SIZE_MAX/sizeof(ScToken)){
            *limit=cap;
            /* Size after modulo reduction does not contain the previous
               prefix plus one more element. No growth is credited here. */
            size_t bytes=(cap*2)*sizeof(ScToken);
            return bytes/sizeof(ScToken)<cap && cap<=LONG_MAX;
        }
        if(2*cap<=cap || 2*cap*sizeof(ScToken)/sizeof(ScToken)!=2*cap)return false;
    }
}
/* Use event names from the prefix for the initial frame, alpha-renaming
   current E,B and the chunk list on subsequent calls. File storage and
   raw vector generation are independent of the interner. A string query
   uses a temporary buffer, independently of file and raw vector. */
static bool transfer25(const Proof25 *p,const State25 *s,unsigned origin,unsigned leak){
    Heap25 g=s->graph;
    unsigned query=R25(origin),owner=R25(ROwner),source=R25(RManager),raw=R25(RRaw);
    if(origin==RTemp&&!fresh25(&g,RTemp))return false;
    if(!fresh25(&g,RRaw))return false;
    g.edge[ROwner]|=leak;
    unsigned protected=source|query|raw;
    if(!separate25(&g,owner,reach25(&g,owner),protected))return false;
    if(!separate25(&g,raw,raw,source|query|owner))return false;
    /* Closure at an arbitrary represented count with this separation.
       Name and epoch change together. The predecessor variables here
       remain symbolic, including the length and fold of the same key. */
    for(unsigned branch=0;branch<2;branch++){
        Lemma24 lemma;
        const Edge24 *edge=p->parent.arms+branch;
        if(!edge24(&p->parent.src,edge,branch,&lemma)||
           !splice24(edge,&lemma.after))return false;
        const Cut24 *cut=&lemma.after;
        for(unsigned v=0;v<Variables;v++){
            unsigned name=v+1;
            if(branch&&v>=ExtentB&&v<=EpochB)name=15+v-ExtentB;
            if(cut->term[v]!=name)return false;
        }
        for(unsigned path=0;path<3;path++){
            const U25 *post=p->join.continuation[branch][path];
            if(!continuation24(edge,&lemma,post,path,path==0))return false;
            if(post[0]!=1+branch||post[1]!=1+(unsigned)(path==2)||post[2]!=(path!=0))return false;
            if(post[3]!=(path==0?1:2))return false;
            if(post[4]!=(path==0?0:path==1?6:7))return false;
        }
    }
    if(origin==RTemp&&!drop25(&g,RTemp))return false;
    return separate25(&g,raw,raw,source|owner);
}
static bool run25(const Proof25 *prior){
    Proof25 p=*prior;Prefix25 a;Lifetime25 b;State25 states[6];
    EXPECT25(cuts25());
    binary24("build/tests/gd25_prefix.cert",&a,sizeof a);
    binary24("build/tests/gd25_lifetime.cert",&b,sizeof b);
    sc_sha256((U25*)&a,sizeof a,p.left);
    EXPECT25(orders25(&p,&a,states,false)&&lifetime_proof25(&p,states,&b,false));
    size_t limit=0;
    EXPECT25(capacity25(&limit)&&progress25(0)&&!progress25(1));
    EXPECT25(append25(false,1,1,0)&&append25(true,2,1,0));
    EXPECT25(!append25(true,1,1,0)&&!append25(true,2,0,0)&&!append25(false,1,1,1));
    for(unsigned i=0;i<6;i++){
        State25 *s=states+i;
        for(unsigned k=3;k<5;k++)EXPECT25(builtin25(&p,s,b.order[i].builtin+k-3,k));
        EXPECT25(s->count==5 && s->bc==512 && s->ec==256 && 10u*(s->count+1)<7u*s->bc);
        EXPECT25(transfer25(&p,s,RCopy,0)&&transfer25(&p,s,RTemp,0));
        EXPECT25(!transfer25(&p,s,RCopy,R25(RCopy))&&!transfer25(&p,s,RTemp,R25(RRaw)));
        printf("root-scan\t%u\tC=5\tfirst=keep\tfields=%u,%u,%u\n",i,s->fields[0],s->fields[1],s->fields[2]);
    }
    printf("push\twidth=%zu\tlast-safe-cap=%zu\thistorical-wrap-at=%zu\tresidue=%zu\n",
           sizeof(ScToken),limit,limit*2,limit*2*sizeof(ScToken));
    puts("scan\tidentifier and tick interval, decoded-string substitution, historical push under extent\tB-open");
    return true;
}
