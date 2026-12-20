/* Arithmetic for arbitrary lengths, then check the capability operation
   at each equality class of old/new, protected/selected, and generation.
   Sizes used in the latter are representatives, never loop bounds. */
static enum Error31 ranges31(void){
    /* 1, start, count, raw, k. start+count<=raw and k<count.
       This also proves a legal interior pointer for count>0, k=0.
       Empty selects nullptr. Commits preserve earlier slices because
       len grows by one and separation is by offset, not data address. */
    if(!plus25(F(-1,-1,0,1,-1),F(0,-1,-1,1),F(-1,0,1,0,-1)))return Range31;
    /* 1, selected, larger, count. For two different descriptors the
       smaller one's end is at or below the larger one's start. */
    if(!consequence(F(-48,-48,48),(Form[]){F(-1,-1,1)},(unsigned[]){48},1)||
       !plus25(F(-2,-1,0,1),F(-1,-1,1),F(-1,0,-1,1)))return Range31;
    /* 1, used, i, n, other. If other is unread after a plain step,
       used < other. After paste, used-1 < i+2 <= other. */
    if(!plus25(F(-1,-1,0,0,1),F(0,-1,1),F(-1,0,-1,0,1))||
       !plus25(F(-2,-1,0,0,1),F(0,-1,1),F(-2,0,-1,0,1)))return Range31;
    if(sizeof(Layout27)!=48||offsetof(Layout27,v)!=16||offsetof(Layout27,expanded)!=40||
       sizeof(ScInternEntry)!=24||sizeof(ScSymId)!=4)return Range31;
    return Good31;
}
static enum Error31 cache31(const Proof27 *h){
    unsigned arms=0;
    for(unsigned j=0;j<5;j++){
        Return27 p=h->path[j];
        for(unsigned other=0;other<2;other++)for(unsigned nonempty=0;nonempty<2;nonempty++){
            /* The selected descriptor is opened for updates. Modeling the
               entire descriptor as writable overapproximates the effect.
               Protect an arbitrary distinct descriptor on either side. */
            Object31 desc={1,1,96,96,48,8,Descriptor31};
            View31 sibling={{1,1,48*other,48},{7,2}};
            View31 target={{1,1,48*(1-other),48},{3,2}};
            Action31 update={.op=Store31,.operand=target};
            if(apply31(&desc,update,&sibling,1,nullptr,0))return Alias31;
            unsigned arm=p.hit?0:!p.entered?1:!p.returned?4:p.ok?2:3;
            arms|=1u<<arm;
            if(p.hit){if(!p.marked||!p.resume||p.entered)return Cache31;continue;}
            if(!p.entered){if(p.resume||p.marked)return Cache31;continue;}
            if(!p.returned){if(p.leave||p.marked||p.resume)return Cache31;continue;}
            /* A prefix may be present on either returning arm. The saved
               caller owns its raw slice. The child can publish in the
               selected allocation, retaining immutable arena references. */
            Object31 v={2,2,16*88,0,88,8,Token31};
            Ref31 refs[]={{3,3,0,88},{4,4,0,16}};
            if(nonempty){
                View31 first={{2,2,0,88},{11,2}};
                if(apply31(&v,(Action31){.op=Store31,.operand=first},nullptr,0,refs,2))return Partial31;
                if(v.initialized!=88)return Partial31;
            }
            if(!p.marked||!p.leave||p.resume!=p.ok)return Cache31;
            if(p.resume&&nonempty&&access31(v,(View31){{2,2,0,88},{11,1}},false))return Uninit31;
            View31 all={{2,2,0,16*88},{11,2}};
            if(apply31(&v,(Action31){Drop31,all,true,0,0},nullptr,0,refs,2)||v.event)return Retire31;
        }
    }
    return arms==31?Good31:Path31;
}
