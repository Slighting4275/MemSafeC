/* Finite checks in a separate translation of the pinned procedure. */
#define EXPECT(x) do { if (!(x)) { fprintf(stderr,"GD41 observation line %d\n",__LINE__); exit(1); } } while(0)
typedef struct {
    const ScPpTokens *raw;
    const ScPpToken *data;
    const ScMacroArg *record;
    size_t start,count;
} Waiting;
static Waiting stack[SC_MAX_RECURSION_LIMIT];
static size_t depth,peak,calls,retired,partial,empty;
static void enter41(const ScPpTokens *raw,ScMacroArg *arg) {
    EXPECT(depth<SC_MAX_RECURSION_LIMIT && !arg->expanded && !arg->expansion.data &&
           !arg->expansion.cap && !arg->expansion.len);
    for (size_t i=0;i<depth;i++) EXPECT(stack[i].record!=arg && stack[i].raw!=raw);
    stack[depth++]=(Waiting){raw,raw->data,arg,arg->start,arg->count};
    calls++;
    if (depth>peak) peak=depth;
}
static void leave41(ScPpState *pp,const ScPpTokens *raw,ScMacroArg *arg,bool ok) {
    EXPECT(depth);
    Waiting w=stack[--depth];
    stack[depth]=(Waiting){};
    EXPECT(w.record==arg && w.raw==raw && w.data==raw->data && w.start==arg->start &&
           w.count==arg->count && arg->expanded);
    ScPpTokens v=arg->expansion;
    EXPECT(v.len<=v.cap && (!v.len || v.data));
    if (ok && !v.len) empty++;
    if (!ok) partial=v.len;
    printf("return %zu %zu %d %zu/%zu",depth,arg->count,ok,v.len,v.cap);
    for (size_t i=0;i<v.len;i++) {
        ScPpToken s=v.data[i];
        printf(" %s@%u",s.token.sym?sc_intern_str(pp->intern,s.token.sym):".",s.spelling.offset);
        for (const ScPpHide *h=s.hide;h;h=h->next) printf("/%s",sc_intern_str(pp->intern,h->name));
    }
    puts("");
}
static void cleanup41(ScMacroArg *args,size_t n) {
    for (size_t i=0;i<n;i++) {
        for (size_t j=0;j<depth;j++) EXPECT(stack[j].record!=args+i);
        retired+=args[i].expanded;
    }
    printf("retire %zu %zu\n",depth,n);
}
