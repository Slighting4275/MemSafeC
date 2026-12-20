/* The true start/end are S,E with 0<=S<=E<=file length. Let B=2^32,
   s=S mod B, e=E mod B. If e<s, the high words must differ and a
   whole B is available in file length. Otherwise e-s<=E-S too.
   Trimming only decrements e while e>s. The location search does not
   require sorted low words for memory safety. */
static enum Reason spans29(bool assume_sorted){
    uint64_t radix=UINT64_C(1)<<32;
    if(sizeof(uint32_t)!=4||SIZE_MAX!=UINT64_MAX)return Diagnostic;
    /* Affine extrema in each low-word triangle. With different high
       words test the least possible gap. Larger gaps add multiples of
       B to the bound and do not change the subscript. */
    uint64_t m=radix-1;
    uint64_t corners[][2]={{0,0},{0,m},{m,m},{1,0},{m,0},{m,m-1}};
    for(unsigned i=0;i<6;i++)for(unsigned gap=i<3?0:1;gap<=1;gap++){
        uint64_t s=corners[i][0],e=corners[i][1],extent=gap*radix+e;
        if(assume_sorted&&s>e)return Diagnostic;
        uint32_t length=(uint32_t)e-(uint32_t)s;
        if(s>extent||length>extent-s)return Diagnostic;
        if(e>s){
            /* Bound for the loop head with e reduced to any e' in
               [s,e]. The end-1 read happens only on (s,e]. */
            if(e-1>=extent||e-s!=length)return Diagnostic;
        }
    }
    return Valid;
}
/* With d pointer constructors, the specification emits the leaf and
   d copies of a constant suffix. At a descent step the unvisited
   segment loses one node, the pending segment gains it. On replay
   replace exactly one pending unit by one observed stream call. */
static enum Reason emit29(const char *suffix,unsigned multiplicity){
    const char expected[]=" *_Nullable /* TODO: review non-null / _Owned */";
    if(strcmp(expected,suffix))return TypeWord;
    Word leaf=unit29(One),done=unit29(Emitted),pending=unit29(Remaining),one=unit29(Pop);
    Word next=cat29(leaf,done);
    if(multiplicity>2)return TypeWord;
    for(unsigned i=0;i<multiplicity;i++)next=cat29(next,one);
    if(!same29(cat29(next,pending),cat29(leaf,cat29(done,cat29(one,pending)))))return TypeWord;
    return Valid;
}
/* Preprocessing expression preparation. Enumerate at most four tokens
   because the longest defined form reads four. 'remaining == 4'
   represents every longer suffix too. */
static enum Reason prepared29(bool missing_arm){
    unsigned modes=0;
    for(unsigned n=1;n<=4;n++)for(unsigned bits=0;bits<16;bits++){
        bool special=bits&1,open=bits&2,name=bits&4,close=bits&8;
        unsigned i=0;
        if(special){
            ++i;
            bool parens=i<n&&open;
            if(parens)++i;
            if(i==n||!name||(parens&&(i+1==n||!close))){modes|=8;continue;}
            if(parens)++i;
            if(parens&&missing_arm)continue;
            modes|=parens?4:2;
        }else modes|=1;
        if(i>=n||i+1!=(special?(open?4u:2u):1u))return Service;
    }
    return modes==15?Valid:Service;
}
static enum Reason claims29(bool route,bool universal){
    if(universal)return Universal;
    if(route)return Route;
    return Valid;
}
static void consumers29(Plan p){
    NEED(!arithmetic(p,(Layout){sizeof(ScDecl *),alignof(ScDecl *)}));
    NEED(!spans29(false)&&!prepared29(false)&&!claims29(false,false));
    const char *suffix=" *_Nullable /* TODO: review non-null / _Owned */";
    NEED(!emit29(suffix,1));
    REJECT(emit29(suffix,2),TypeWord);
    REJECT(emit29(" *_Nonnull",1),TypeWord);
    REJECT(spans29(true),Diagnostic);
    REJECT(prepared29(true),Service);
    REJECT(claims29(true,false),Route);
    REJECT(claims29(false,true),Universal);
    puts("conditional\tdefined windows\tdeclaration growth\tdiagnostic extent\t19 primitive names and suffix");
}
