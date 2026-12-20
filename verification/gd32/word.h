/* raw = A . B where A comprises the closed descriptors and B is the
   current segment. Observe a free j of an arbitrary open/closed segment.
   Separators close B and open epsilon. A missing variadic argument keeps
   its calloc pair (0,0), not necessarily (len,0). */
static bool slices32(void){
    /* coordinates 1,start,count,len,j. Bound read, extend current, preserve
       closed, move start to old len. count cannot wrap before a push abort
       since len <= SIZE_MAX/88. Parentheses depth <= consumed input. */
    if(!plus25(F(-1,-1,0,1,-1),F(0,-1,-1,1),F(-1,0,1,0,-1))||
       !plus25(F(1,-1,-1,1),F(0,-1,-1,1),F(1))||
       SIZE_MAX/88>=SIZE_MAX-1)return false;
    /* 1,index,param_count,V. A separator before a variadic tail requires
       index < param_count. After increment it is still below param_count+1.
       Nonvariadic checks the new index before *forming* args+index. */
    if(!plus25(F(-2,-1,1,1),F(-1,-1,1),F(-1,0,0,1)))return false;
    /* Counter update proof by symbolic lengths (constant,A,B). */
    for(unsigned sep=0;sep<2;sep++){
        int start[]={0,1,0},count[]={0,0,1},len[]={0,1,1};
        if(sep){memcpy(start,len,sizeof len);memset(count,0,sizeof count);}
        else{count[0]++;len[0]++;}
        for(unsigned j=0;j<3;j++)if(start[j]+count[j]!=len[j])return false;
    }
    return true;
}

/* Free token generators are whole field tuples. No hash or origin-class
   equality. A space override leaves the rest of the tuple (including both
   high words, spelling, sym, generated spelling and hide head) alone.
   Seq30 negative letters denote reversed word variables. */
enum { Earlier32=1, Batch32, Later32, Processed32, Unseen32,
       Head32=8, Edited32, Left32, Operator32, Right32, Product32, Old32 };
enum Test32 { Normal32, Stale32, Excess32, Escape32, Wrong32, Lost32, Suffix32,
              Early32, Swapped32, Ghost32, Alias32 };
static enum Test32 publish32(enum Test32 fault){
    for(unsigned src=0;src<4;src++) /* raw, cache, optional, single */
    for(unsigned first=0;first<2;first++)for(unsigned grow=0;grow<2;grow++){
        /* Rename the arbitrary active source slot and output prefix slot.
           The scoped borrower returns the same ticket before advancing.
           The parent retains the ownership token and cannot read or write
           on behalf of a suspended activation. */
        Object31 input={1,1,88,88,88,8,Token31};
        Object31 dest={2,1,176,88,88,8,Token31};
        if(fault==Alias32)dest.owner=input.owner;
        if(input.owner==dest.owner)return Alias32;
        View31 half={{1,1,0,88},{Head32,1}},other=half;
        if(fault==Excess32)other.cell.share++;
        if(apply31(&input,(Action31){.op=Read31,.operand=half},&other,1,nullptr,0))return Excess32;
        Cell31 whole;
        if(!join31(half.cell,other.cell,&whole)||whole.share!=2)return Excess32;
        /* Ghost view equality at an arbitrary component. 0 is the only
           editable component. Distinct terms for arbitrary previous fields. */
        bool override=first||src==3;
        for(unsigned space=0;space<2;space++)for(unsigned lead=0;lead<2;lead++)
        for(unsigned field=0;field<2;field++){
            unsigned got=field?whole.value:space;
            if(!field&&override)got=lead;
            if(fault==Ghost32&&field)got=Old32;
            if(got!=(field?Head32:override?lead:space))return Ghost32;
        }
        Ref31 retained[]={{1,1,0,88},{3,1,0,16},{4,1,0,1}};
        View31 all={{2,1,0,176},{Earlier32,2}};
        if(grow){
            if(fault==Escape32)retained[1].owner=2;
            if(apply31(&dest,(Action31){Move31,all,true,2,352},nullptr,0,retained,3))
                return Escape32;
        }
        View31 put={{2,fault==Stale32?1:dest.event,88,88},{override?Edited32:Head32,2}};
        View31 prev={{2,dest.event,0,88},{Earlier32,1}};
        if(apply31(&dest,(Action31){.op=Store31,.operand=put},&prev,1,retained,3)||
           dest.initialized!=176||access31(dest,prev,false))return Stale32;
        /* At j the already transformed word B[:j] is complete. At j=0
           it is epsilon. The unconsumed suffix is in the source object. */
        Seq30 prefix=seq30(Earlier32),tail=seq30(Later32);
        if(!first)prefix=concat30(prefix,seq30(Batch32));
        Seq30 captured=seq30(put.cell.value);
        Seq30 written=concat30(prefix,captured);
        if(fault==Wrong32)written=concat30(captured,prefix);
        Seq30 spec=concat30(prefix,concat30(seq30(override?Edited32:Head32),tail));
        if(!eq30(concat30(written,tail),spec))return Wrong32;
    }
    return Normal32;
}

/* Physical split [folded | dead | unread]. The dead region is existential,
   so an assignment may leave any initialized token there. A guard failure
   or scanner failure has no successful back edge. No rollback of the gap. */
static enum Test32 fold32(enum Test32 fault){
    /* 1,used,i,n,k. For any unread k after a plain store: used < k.
       Paste: used-1 < i, and i+1 < n. The left and right are distinct. */
    if(!plus25(F(-1,-1,0,0,1),F(0,-1,1),F(-1,0,-1,0,1))||
       !plus25(F(-2,-1,0,1),F(0,-1,1),F(-2,0,-1,1)))return Suffix32;
    for(unsigned fold=0;fold<2;fold++)for(unsigned paste=0;paste<2;paste++)
    for(unsigned gap=0;gap<2;gap++)for(unsigned markers=0;markers<4;markers++){
        /* One representative per equality class. The dead zone has no
           observers. Arithmetic above removes its length. */
        int store[]={Processed32,Left32,Old32,Operator32,Right32,Unseen32};
        unsigned u=2,i=u+gap;
        store[i]=paste?Operator32:Head32;store[i+1]=paste?Right32:Unseen32;
        store[i+2]=Unseen32;
        if(fault==Early32&&!gap&&!paste)store[u]=Old32;
        int cur=store[i];
        if(cur!=(paste?Operator32:Head32))return Early32;
        if(paste){
            int a=store[u-1],b=store[++i];
            if(fault==Swapped32){int t=a;a=b;b=t;}
            if(a!=Left32||b!=Right32)return Swapped32;
            store[u-1]=(markers&1)?b:(markers&2)?a:Product32;
        }else store[u++]=cur;
        if(fault==Suffix32)store[i+1]=Old32;
        if(store[++i]!=Unseen32)return Suffix32;
        if(fault==Lost32)store[0]=Old32;
        Seq30 observed={};
        for(unsigned j=0;j<u;j++)observed=concat30(observed,seq30(store[j]));
        const int reduce[]={Product32,Right32,Left32,Right32};
        Seq30 spec=seq30(Processed32);
        if(!paste)spec=concat30(spec,seq30(Left32));
        spec=concat30(spec,seq30(paste?reduce[markers]:Head32));
        if(!eq30(observed,spec))return Lost32;
    }
    return Normal32;
}
static bool words32(void){
    if(publish32(Normal32)||fold32(Normal32))return false;
    const char *why[]={"","stale backing","excess share","escaped allocation",
        "reordered publication","lost prefix","overwritten suffix","late capture",
        "swapped operands","altered ghost","aliased source"};
    for(enum Test32 f=Stale32;f<=Alias32;f++){
        if((f>=Lost32&&f<=Swapped32?fold32(f):publish32(f))!=f)return false;
        printf("reject\t%s\n",why[f]);
    }
    puts("word\t520 raw / 529 cache -> 536, 508, 546 -> 502 / 561 -> 462");
    return true;
}
/* Rank is (MAX - expansion_work, phase, remaining). Phase descends
   S -> Arg -> X -> M. The only ascending phase pays a charge at 558.
   Optional descent reduces the body, ordinary pop reduces stack length.
   On successful M return the stack may grow but work has increased.
   Calls of unmodeled leaf services still need their own progress proofs. */
static bool progress32(bool eraseCharge){
    enum { Macro, Expand, Argument, Substitution };
    const struct {int from,to,charge,drop;} step[]={
        {Expand,Macro,0,0},{Macro,Substitution,eraseCharge?0:1,0},
        {Substitution,Argument,0,0},{Argument,Expand,0,0},
        {Expand,Expand,0,1},{Expand,Expand,1,0},
        {Substitution,Substitution,0,1}
    };
    /* 1,first,i,count. count-(i-first)>=1. A plain step advances
       by at least one. The body interval is never widened by a child. */
    if(!plus25(F(-1,1,-1,1),F(-1,0,-1,1),F(0,1)))return false;
    for(size_t i=0;i<sizeof step/sizeof *step;i++){
        if(step[i].charge>0||step[i].from>step[i].to)continue;
        if(step[i].from!=step[i].to||step[i].drop<=0)return false;
    }
    return true;
}
