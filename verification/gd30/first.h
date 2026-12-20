/* Specialize the entry to the actual dictionary at the first ordinary
   window. No user definition can precede the first dispatch. This is
   a branch lemma only. It does not replace the other service premises. */
enum Stage30 { Plain30, Expanded30, Publish30, Invalid30, Limit30, Finished30 };
typedef struct {unsigned charges,body,output;enum Stage30 stage;} Step30;
static Step30 builtin30(unsigned slot,bool bad_number,bool suffix,unsigned work,
                        const unsigned value[2],enum Fault30 fault){
    Step30 r={.stage=suffix?Expanded30:Plain30};
    if(slot){
        r.stage=Expanded30;
        if(work>=1000000){r.stage=Limit30;return r;}
        work++;r.charges++;
        if(work>=1000000){r.stage=Limit30;return r;}
        r.charges++;
        r.body=value[slot-1];
        /* A builtin has no parameters, one integer body token, no
           paste and no leading gap. Its sole rescan fails identifier
           selection, and appends the captured integer exactly once. */
        if(fault==Cycle30)r.stage=Plain30;
    }
    if(!suffix&&!slot&&bad_number)r.stage=Invalid30;
    else r.output=1;
    return r;
}
static enum Fault30 first30(const Base26 *t,const Lexer26 *w,const Route26 *r,
                            const unsigned values[2],enum Fault30 fault,bool report){
    if(!source_run26(r)||!vector26(&w->raw,false)||!vector26(&w->pp,true))return Join30;
    /* Prefix and remainder of the same initialized raw vector. The
       suffix copy only runs for positive count. k < n-i, i <= n <= N
       gives i+k<N. Reversal uses the word rule, not index wrapping. */
    if(!plus25(F(-1,-1,0,1,-1),F(-1,-1,1,0,-1),F(0,0,-1,1)))return Join30;
    unsigned work[]={0,999998,999999,1000000};
    unsigned steps=0,observed=0;
    for(unsigned order=0;order<6;order++){
        const State25 *state=&t->states[order];
        if(state->macro_count!=2||!lift26(&t->p,state,w,order))return Join30;
        for(unsigned slot=0;slot<3;slot++){
            if(slot){
                unsigned k=slot+2,id=state->fields[k];
                if(!id||id>state->count||state->entries[id].key!=k)return Join30;
            }
            for(unsigned phase=0;phase<2;phase++)for(unsigned j=0;j<4;j++)
            for(unsigned bad=0;bad<=(slot==0);bad++){
                Step30 a=builtin30(slot,bad,phase,work[j],values,fault);
                unsigned remain=1000000-work[j];
                if(slot&&remain<2){
                    if(a.stage!=Limit30||a.charges!=remain||a.output)return Fail30;
                    observed|=1u<<remain;
                }else if(!phase&&!slot&&bad){
                    if(a.stage!=Invalid30||a.output)return Fail30;
                    observed|=4;
                }else{
                    if(a.body!=(slot==1?1u:slot==2?202311u:0u)||a.output!=1||
                       a.charges!=2u*!!slot)return Join30;
                    if((a.stage==Expanded30)!=(phase||slot))return Cycle30;
                    observed|=8u<<slot;
                }
                steps++;
            }
        }
    }
    /* On a failed expansion no part of the temporary output reaches
       the consumer. On true, publish until the first invalid number.
       The outer output may already have a nonempty plain prefix. */
    for(unsigned mask=0;mask<16;mask++){
        bool expanded=mask&1,more=mask&2,valid=mask&4,prior=mask&8;
        enum Stage30 pc=expanded?Publish30:Limit30;
        Seq30 emitted=prior?seq30(Prefix30):(Seq30){},before=emitted;
        if(pc==Publish30){
            if(!more)pc=Finished30;
            else if(!valid)pc=Invalid30;
            else emitted=concat30(emitted,seq30(First30));
        }
        if(!expanded&&fault==Escape30)emitted=concat30(emitted,seq30(First30));
        if(eq30(emitted,before)==(expanded&&more&&valid))return Escape30;
        if((pc==Invalid30)!=(expanded&&more&&!valid))return Fail30;
    }
    /* At entry to the parser's source check, seen_count<=i<len.
       Its temporary reallocation cannot retire a token backing and
       exactly one new ID fits. The diagnostic edit callback is null
       in the private initialization. The stream contract is inherited. */
    if(!plus25(F(-1,-1,0,1),F(0,-1,1),F(-1,0,-1,1))||
       sizeof(ScSymId)>w->raw.width||w->raw.last_power>=63)return Join30;
    if(report)printf("first ordinary\torders=6\tsteps=%u\tclasses=%x\tpublication=16\tparser precheck conditional\n",
                     steps,observed);
    return observed==63?Clean30:Join30;
}
