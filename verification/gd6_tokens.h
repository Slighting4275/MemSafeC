/* Linear move rule. A bit names a unique, opaque non-null allocation.
 * Zero denotes null. The caller never gets a copy of the residual root. */
static unsigned take(unsigned *from){
    unsigned token=*from;
    *from=0;
    return token;
}
static bool partition(const unsigned *slots,unsigned n,unsigned all){
    unsigned seen=0;
    for(unsigned i=0;i<n;i++){
        if(slots[i]&seen)return false;
        seen|=slots[i];
    }
    return seen==all;
}
static bool tokens(unsigned fault){
    enum { First,Other,Local,New,Old,Ret,Freed,N };
    for(unsigned all=0;all<4;all++)for(unsigned path=0;path<3;path++){
        unsigned r[N]={[First]=all&1,[Other]=all&2};
        if(path){
            r[Local]=take(&r[fault==1?Other:First]);
            if(!partition(r,N,all)||r[First]||r[Other]!=(all&2))return false;
            if(path==2){
                r[New]=take(&r[Local]);
                r[Old]=r[First];
                r[First]=fault==2?r[New]:take(&r[New]);
                if(!partition(r,N,all)||r[Old]||r[First]!=(all&1)||r[Other]!=(all&2))return false;
                continue;
            }
        }
        r[Ret]=take(&r[path?Local:Other]);
        if(fault==3)r[Other]=all&2;
        r[Freed]=take(&r[Other]);
        if(!partition(r,N,all))return false;
        r[Freed]|=take(&r[First]);
        if(!partition(r,N,all)||r[Ret]!=(all&(path?1u:2u))||r[Freed]!=(all^r[Ret]))return false;
    }
    /* A distinguished responsibility at any recursive depth. On a
     * nonbase call substitute the induction hypothesis for child exit. */
    for(unsigned base=0;base<=1;base++){
        unsigned stack[3]={1,0,0};
        if(base)stack[2]=take(stack);
        else{
            stack[1]=fault==4?stack[0]:take(stack);
            if(!partition(stack,3,1)||stack[0])return false;
            stack[2]=take(stack+1);
        }
        if(!partition(stack,3,1)||stack[2]!=1)return false;
    }
    return true;
}
