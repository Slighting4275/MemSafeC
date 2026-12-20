/* Included only by the generated observation copy of pp.c. The first
   argument selected in each test is PICK's sole parameter. */
#define ASSERT29(c) do {if(!(c)){fprintf(stderr,"trace %d\n",__LINE__);exit(3);}}while(0)
static struct {
    ScMacroArg *slot;
    size_t pairs,committed,cap,events,hits,raw,epochs;
    bool fail,started,returned,released,pending;
} watch;
static void inspect29(ScPpToken item,size_t i){
    if(i%2==0)ASSERT29(item.token.kind==SC_TOK_PLUS);
    else ASSERT29(item.token.kind==SC_TOK_INT_LIT&&item.token.int_val==i/2+1);
}
static void start29(const ScPpTokens *raw,ScMacroArg *arg){
    if(!watch.started){
        ASSERT29(!arg->expanded&&!arg->expansion.data&&!arg->expansion.len&&!arg->expansion.cap);
        ASSERT29(!arg->start&&arg->count==raw->len);
        watch.slot=arg;watch.started=true;watch.raw=arg->count;
    }else if(arg==watch.slot){
        ASSERT29(!watch.fail&&watch.returned&&arg->expanded&&arg->expansion.len==watch.committed);
        watch.hits++;
    }
}
static void checkpoint(ScPpTokens *v,ScPpToken t,bool done){
    if(!watch.slot||v!=&watch.slot->expansion)return;
    ASSERT29(!watch.returned&&watch.pending==done&&!watch.slot->expanded);
    size_t n=watch.committed;
    inspect29(t,n);
    if(!done){
        ASSERT29(v->len==n&&v->cap==watch.cap);
        watch.pending=true;
        return;
    }
    if(n==watch.cap){watch.cap=n?2*n:16;watch.epochs++;}
    ASSERT29(v->len==n+1&&v->cap==watch.cap);
    for(size_t j=0;j<=n;j++)inspect29(v->data[j],j);
    watch.events+=n+1;watch.committed++;watch.pending=false;
}
static void end29(ScMacroArg *arg,bool ok){
    if(arg!=watch.slot)return;
    ASSERT29(!watch.pending&&!watch.returned&&arg->expanded&&ok!=watch.fail);
    ASSERT29(watch.committed==2*watch.pairs&&arg->expansion.len==watch.committed);
    watch.returned=true;
}
static void retire29(ScMacroArg *args,size_t n,bool ok){
    if(!watch.slot||watch.slot!=args)return;
    ASSERT29(n==1&&watch.returned&&ok!=watch.fail&&args->expansion.len==watch.committed);
    for(size_t i=0;i<watch.committed;i++)inspect29(args->expansion.data[i],i);
    watch.slot=nullptr;watch.released=true;
}
