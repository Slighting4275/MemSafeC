/* Least may-depend closure for the payload of one live token. Regions
   describe what must remain valid to OBSERVE that token again. Thus
   generated IDs depend on the logical map, never its old physical base.
   local references such as data+j are intentionally different from
   dependencies inside a copied token. */
enum Need32 {File32=1, Symbols32=2, Hides32=4, Vector32=8, Table32=16,
             Temporary32=32, Persistent32=7};
enum At32 { FromLine32, Stack32, Raw32, Cache32, FromBody32, Optional32,
            Body32, FoldedOpt32, FoldedBody32, Output32, Sites32 };
typedef struct {enum At32 from,to;unsigned line;} Copy32;
static const Copy32 copies32[]={
    {FromLine32,Stack32,590},{Stack32,Raw32,445},{Raw32,Stack32,590},
    {Stack32,Output32,600},{Output32,Cache32,414},
    {Raw32,Body32,536},{Cache32,Body32,536},{FromBody32,Body32,546},
    {Raw32,Optional32,536},{Cache32,Optional32,536},{FromBody32,Optional32,546},
    {Optional32,FoldedOpt32,502},{FoldedOpt32,Body32,508},
    {Body32,FoldedBody32,561},{FoldedBody32,Stack32,579}
};
enum Cause32 { Safe32, Interior32, Ephemeral32, OldMap32, AbsentHide32, LostUse32 };
static enum Cause32 lifetime32(enum Cause32 change){
    /* At each cut a token may need ANY combination of these stores.
       File views preserve both original high words. An integer builtin
       needs none. Transient text in 301,318,363,364 is consumed on the
       publishing side of a fresh logical symbol. */
    unsigned may[Sites32]={},before[Sites32];
    may[FromLine32]=File32|Symbols32;
    may[FromBody32]=File32|Symbols32;
    do{
        memcpy(before,may,sizeof may);
        for(size_t i=0;i<sizeof copies32/sizeof *copies32;i++){
            Copy32 c=copies32[i];
            unsigned added=0;
            if(c.line==579)added=Hides32; /* union and macro head */
            if(c.line==546)added=Symbols32; /* stringize */
            if(c.line==502||c.line==561){
                /* Left/right retained on placemarkers, otherwise
                   intersect plus generated spelling after scan. */
                added=Symbols32|Hides32;
                if(change==Ephemeral32)added|=Temporary32;
                if(change==OldMap32)added|=Table32;
            }
            if(c.line==536&&change==Interior32)added|=Vector32;
            may[c.to]|=before[c.from]|added;
        }
    }while(memcmp(before,may,sizeof may));
    for(unsigned k=Stack32;k<Sites32;k++){
        if(k==FromBody32)continue;
        if(may[k]&Vector32)return Interior32;
        if(may[k]&Temporary32)return Ephemeral32;
        if(may[k]&Table32)return OldMap32;
        if(may[k]!=Persistent32)return LostUse32;
    }
    /* Actual observer obligations at the release edges. Every spelling
       reference to a file or symbol is resolved by stable owner. The
       right to retire local storage remains with the creating activation.
       No observer crosses a stop. */
    const struct {unsigned line;enum At32 protected;unsigned killed;} cut[]={
        {347,FoldedOpt32,Temporary32},{347,FoldedBody32,Temporary32},
        {510,Body32,Vector32},{516,Body32,Vector32},{581,Stack32,Vector32},
        {583,Stack32,Vector32},{584,Stack32,Vector32},{603,Output32,Vector32},
        {613,Output32,Vector32},{302,Raw32,Table32},{340,Cache32,Table32},
        {388,Body32,Table32},{389,Optional32,Table32}
    };
    for(size_t j=0;j<sizeof cut/sizeof *cut;j++){
        unsigned removed=cut[j].killed;
        if(change==AbsentHide32&&cut[j].line==584)removed|=Hides32;
        if(may[cut[j].protected]&removed)return AbsentHide32;
    }
    return Safe32;
}
static bool lifetimes32(void){
    if(lifetime32(Safe32)!=Safe32)return false;
    const char *names[]={"","interior escape","temporary spelling","physical table dependency","hide retirement"};
    for(enum Cause32 c=Interior32;c<=AbsentHide32;c++){
        if(lifetime32(c)!=c)return false;
        printf("reject\t%s\n",names[c]);
    }
    puts("payload\tlogical dependencies at 13 cuts\tconditional on provider histories");
    return true;
}
