/* Interpret the parent observations that can cross a lexical or hide
   allocation. The arbitrary old live arena interval is [x,y). Its
   position in the chain is either head or strictly older. */
static enum Fault30 intervals30(enum Fault30 fault){
    /* 1,y,used,start,end,cap. For successful same-head reservation,
       y<=used<=start and start<end<=cap. A different chunk has a
       fresh backing and the previous head becomes its unchanged tail.
       The stop arms do not produce a result pointer. */
    if(!plus25(F(0,-1,0,1),F(0,-1,1),F(0,0,-1,1))||
       !plus25(F(-1,0,0,-1,0,1),F(-1,0,0,-1,1),F(0,0,0,0,-1,1)))return Lifetime30;
    /* A new tail is strictly older. Integer rank is allocation order,
       independent of offset and address reuse. */
    for(unsigned prior=0;prior<2;prior++)for(unsigned same=0;same<2;same++){
        bool prior_head=prior,older=!prior_head;
        bool retained=(older||same||fault!=Lifetime30);
        if(!retained)return Lifetime30;
    }
    /* Argument i's selected descriptor starts at 48i+16. Its last
       byte is 48i+39, before the flag. For i<j the gap to the next
       expansion is 48(j-i)-24 >=24. 1,i,j. */
    if(sizeof(Layout27)!=48||offsetof(Layout27,v)!=16||sizeof(((Layout27*)0)->v)!=24||
       offsetof(Layout27,expanded)!=40)return Join30;
    if(!consequence(F(-24,-48,48),(Form[]){F(-1,-1,1),F(1)},(unsigned[]){48,24},2))return Join30;
    /* Raw interval [s,s+c) lies in a frozen backing of length n.
       For k<c, s+k<n. Empty slices do not evaluate raw->data+s. */
    return plus25(F(-1,-1,0,1,-1),F(0,-1,-1,1),F(-1,0,1,0,-1))?Clean30:Join30;
}
/* Reachability of *payload* references, independent of backing
   addresses. The traversal is over pointer fields, including the
   hidden tail in by-value tokens. E and B are current array names.
   An arena string or a stored ID does not keep an entry pointer. */
enum Node30 {
    Pp30, Dict30, Definition30, Input30, Output30, Other30, Selected30,
    Links30, Key30, Entries30, Buckets30, Source30, Scratch30, Nodes30
};
#define BIT30(n) (1u<<(n))
static enum Fault30 frame30(const Proof27 *p,const Lexer26 *w,enum Fault30 fault,bool report){
    enum Fault30 interval=intervals30(fault);
    if(interval)return interval;
    unsigned edges[Nodes30]={};
    edges[Pp30]=BIT30(Dict30)|BIT30(Entries30)|BIT30(Buckets30)|BIT30(Source30);
    edges[Dict30]=BIT30(Definition30);
    edges[Entries30]=BIT30(Key30);
    edges[Links30]=BIT30(Links30);
    for(unsigned a=Input30;a<=Selected30;a++)edges[a]=BIT30(Links30);
    if(fault==Escape30)edges[Links30]|=BIT30(Scratch30);
    if(fault==Join30)edges[Other30]|=BIT30(Selected30);
    for(unsigned k=0;k<Nodes30;k++)for(unsigned i=0;i<Nodes30;i++)
        if(edges[i]&BIT30(k))edges[i]|=edges[k];
    unsigned cases=0;
    for(unsigned x=0;x<5;x++)for(unsigned grow=0;grow<2;grow++)
    for(unsigned g=0;g<2;g++)for(unsigned m=0;m<3;m++){
        Return27 path=p->path[x];
        if(!path.entered&&(grow||g||m))continue;
        /* Only a selected member is an output root at occurrence 48.
           E and B are replaced through pp; starts, counts and the
           owning argument array are not reallocated. Reacquisition
           through Pp30 is after the service, on either returned arm. */
        unsigned replaced=(grow?BIT30(Selected30):0)|
            (g?BIT30(Buckets30):0)|(m==2?BIT30(Entries30):0);
        unsigned dead=BIT30(Scratch30)|replaced;
        if(w->retained[g][m]!=p->retained[g][m]||p->buckets[g]!=1+g)return Generation30;
        for(unsigned j=Dict30;j<=Links30;j++){
            if(edges[j]&BIT30(Scratch30))return Escape30;
            if(j!=Selected30&&((BIT30(j)|edges[j])&dead))return Join30;
        }
        if((edges[Pp30]&replaced)!=(replaced&~BIT30(Selected30)))return Join30;
        if(path.entered&&!path.returned)continue;
        if(path.resume&&(!path.marked||!path.ok))return Cache30;
        if(!path.resume&&path.marked&&(!path.returned||path.ok))return Cache30;
        cases++;
    }
    if(report)printf("ownership\t%u returning substitutions\tintervals, typed links, current owners\tconditional on role binding\n",cases);
    return cases==26?Clean30:Join30;
}
#undef BIT30
