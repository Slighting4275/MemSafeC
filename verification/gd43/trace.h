/* Only the finite, successful identifier examples in observe.c use these
 * hooks. All ordinals are local to one run. No observer facts enter replay. */
#define EXPECT(c) do { if (!(c)) { fprintf(stderr,"GD43 %s %s:%d %s\n", \
    example,__FILE__,__LINE__,#c); exit(1); } } while (0)
static const char *example;
enum { Slots43=64, Members43=2, Levels43=4 };
typedef struct {
    ScPpToken value[Slots43];
    unsigned birth[Slots43];
    size_t len,cap;
    unsigned event;
} Word43;
typedef struct {
    unsigned id,macro,capture;
    const ScPpTokens *input,*out;
    Word43 pending;
    ScPpToken item;
    const ScMacroArg *args;
    size_t arity;
    const ScPpTokens *raw,*body;
    Word43 collected,cache[Members43];
    ScMacroArg waiting[Members43];
    const ScMacroArg *loan;
    const ScPpToken *sealed;
    size_t start,count,prefix;
    ScPpToken saved[Slots43];
} Frame43;
static struct {
    Frame43 frame[Levels43];
    unsigned depth,expansions,macros,births,loans,pastes,generated,pairs;
    unsigned stack_moves,raw_moves,nodes;
    const ScPpHide *node[Slots43];
    ScPpHide links[Slots43];
    const char *canonical[Slots43];
    char joined[Slots43];
} trace;

static Frame43 *active43(void) {
    EXPECT(trace.depth && trace.depth<=Levels43);
    return &trace.frame[trace.depth-1];
}
static unsigned ordinal43(const ScPpHide *p) {
    if (!p) return 0;
    for (unsigned i=1;i<=trace.nodes;i++) if (trace.node[i]==p) return i;
    EXPECT(false);
    return 0;
}
static void cons43(const ScPpHide *p) {
    EXPECT(p && trace.nodes+1<Slots43);
    for (unsigned i=1;i<=trace.nodes;i++) EXPECT(trace.node[i]!=p);
    unsigned tail=ordinal43(p->next);
    trace.node[++trace.nodes]=p;
    trace.links[trace.nodes]=*p;
    printf("%s\t270\t%u\t%u\t%u\t%u\t%u\n",example,active43()->id,active43()->macro,
           trace.nodes,p->name,tail);
}
static bool span43(ScSpan a,ScSpan b) {
    return a.file_id==b.file_id && a.offset==b.offset && a.len==b.len && a.macro_origin==b.macro_origin;
}
/* Identifiers and punctuation only. None of these kinds use a literal payload. */
static bool same43(ScPpToken a,ScPpToken b) {
    ScToken t=a.token,u=b.token;
    return t.kind==u.kind && t.sym==u.sym && t.at_bol==u.at_bol &&
        t.has_leading_space==u.has_leading_space && span43(t.span,u.span) &&
        t.spelling_len_hi==u.spelling_len_hi && t.spelling_offset_hi==u.spelling_offset_hi &&
        span43(a.spelling,b.spelling) && a.generated_spelling==b.generated_spelling &&
        a.paste_operator==b.paste_operator && a.hide==b.hide;
}
/* Check the current inverse each time. Only arena views survive a call. */
static const char *key43(const ScPpState *pp,ScSymId id) {
    EXPECT(id && id<Slots43 && id<=pp->intern->count);
    const char *s=sc_intern_str(pp->intern,id);
    EXPECT(strlen(s)==sc_intern_len(pp->intern,id));
    if (!trace.canonical[id]) trace.canonical[id]=s;
    EXPECT(trace.canonical[id]==s);
    return s;
}
static void token43(const ScPpState *pp,unsigned site,unsigned birth,size_t rank,
                    size_t slot,unsigned event,ScPpToken item) {
    Frame43 *f=active43();
    ScToken t=item.token;
    EXPECT(t.kind==SC_TOK_IDENT || t.kind==SC_TOK_LPAREN ||
           t.kind==SC_TOK_RPAREN || t.kind==SC_TOK_COMMA);
    const char *text=t.sym ? key43(pp,t.sym) : sc_tok_kind_name(t.kind);
    EXPECT(!item.paste_operator && !t.spelling_len_hi && !t.spelling_offset_hi);
    if (item.generated_spelling) EXPECT(item.generated_spelling==t.sym && t.at_bol);
    else {
        const ScSourceFile *file=sc_srcmgr_get(pp->srcmgr,item.spelling.file_id);
        size_t o=item.spelling.offset,n=item.spelling.len;
        EXPECT(file && o<=file->len && n<=file->len-o && n==strlen(text) &&
               !memcmp(file->content+o,text,n));
    }
    printf("%s\t%u\t%u\t%u\t%u\t%zu\t%zu\t%u\t%u/%u\t%s\t%u+%u\t%u+%u\t%d/%d",
           example,site,f->id,f->macro,birth,rank,slot,event,t.sym,item.generated_spelling,text,
           t.span.offset,t.span.len,item.spelling.offset,item.spelling.len,t.at_bol,t.has_leading_space);
    unsigned prev=trace.nodes+1;
    for (const ScPpHide *h=item.hide;h;h=h->next) {
        unsigned id=ordinal43(h);
        EXPECT(id<prev && h->name==trace.links[id].name && h->next==trace.links[id].next);
        printf("\t%s@%u",key43(pp,h->name),id);
        prev=id;
    }
    puts("");
}
static void check43(const Word43 *w,const ScPpTokens *v) {
    EXPECT(w->len==v->len && w->cap==v->cap && v->len<=v->cap &&
           (v->data!=nullptr)==(v->cap!=0));
    for (size_t i=0;i<w->len;i++) EXPECT(same43(w->value[i],v->data[i]));
}
/* No stale backing is saved across a push. A capacity change on the actual
 * production append counts a new event even when the allocator reuses bytes. */
static void append43(Word43 *w,const ScPpTokens *v,ScPpToken value,unsigned birth) {
    EXPECT(w->len<Slots43 && birth);
    if (w->len==w->cap) {
        w->cap=w->cap ? 2*w->cap : 16;
        w->event++;
    }
    w->value[w->len]=value;
    w->birth[w->len++]=birth;
    check43(w,v);
}
static void preserved43(const Frame43 *f) {
    EXPECT(f->loan && f->loan->start==f->start && f->loan->count==f->count &&
           f->sealed==f->raw->data && f->body->len==f->prefix);
    for (size_t j=0;j<f->prefix;j++) EXPECT(same43(f->saved[j],f->body->data[j]));
    check43(&f->pending,f->input);
    check43(&f->collected,f->raw);
    for (size_t j=0;j<f->arity;j++) {
        const ScMacroArg *a=&f->args[j],*old=&f->waiting[j];
        if (a!=f->loan)
            EXPECT(a->start==old->start && a->count==old->count && a->expanded==old->expanded &&
                   a->expansion.data==old->expansion.data);
        check43(&f->cache[j],&a->expansion);
    }
}
static void suspended43(void) {
    for (unsigned i=0;i+1<trace.depth;i++) {
        Frame43 *f=&trace.frame[i];
        preserved43(f);
        EXPECT(!f->loan->expanded);
    }
}
static void start43(const ScPpTokens *input,const ScPpToken *tokens,size_t n,const ScPpTokens *out) {
    EXPECT(trace.depth<Levels43 && n && n<=Slots43 && !out->data && !out->len && !out->cap);
    if (trace.depth) {
        Frame43 *f=active43();
        EXPECT(f->loan && out==&f->loan->expansion && n==f->count && tokens==f->sealed+f->start);
    }
    Frame43 *f=&trace.frame[trace.depth++];
    f->id=++trace.expansions;
    f->input=input;
    f->out=out;
    suspended43();
}
static void push43(const ScPpState *pp,const ScPpTokens *input,ScPpToken item,size_t j,unsigned site) {
    Frame43 *f=active43();
    EXPECT(input==f->input && ((site==579 && f->macro) || (site==590 && !f->macro)));
    Word43 *w=&f->pending;
    if (w->len && w->len==w->cap) trace.stack_moves++;
    append43(w,input,item,++trace.births);
    token43(pp,site,trace.births,j,w->len-1,w->event,item);
}
static void pop43(const ScPpState *pp,const ScPpTokens *input,ScPpToken item,unsigned site) {
    Frame43 *f=active43();
    Word43 *w=&f->pending;
    EXPECT(input==f->input && w->len && same43(w->value[w->len-1],item));
    EXPECT(site!=422 || item.token.kind==SC_TOK_LPAREN);
    f->capture=w->birth[--w->len];
    f->item=item;
    check43(w,input);
    token43(pp,site,f->capture,0,w->len,w->event,item);
}
static void macro43(const ScPpState *pp,const ScPpTokens *input,const ScMacroArg *args,size_t count,
                    const ScPpTokens *raw,const ScPpTokens *body,ScPpToken name) {
    Frame43 *f=active43();
    EXPECT(!f->macro && input==f->input && count<=Members43 && same43(f->item,name));
    f->macro=++trace.macros;
    f->raw=raw;
    f->body=body;
    f->args=args;
    f->arity=count;
    token43(pp,598,f->capture,count,input->len,f->pending.event,name);
}
static void collect43(const ScPpState *pp,const ScPpTokens *raw,const ScMacroArg *args,
                      size_t p,ScPpToken item) {
    Frame43 *f=active43();
    Word43 *w=&f->collected;
    EXPECT(f->macro && f->raw==raw && f->args==args && p<f->arity && same43(f->item,item));
    EXPECT(args[p].count && args[p].start+args[p].count==raw->len);
    if (w->len && w->len==w->cap) trace.raw_moves++;
    if (item.generated_spelling) {
        trace.generated++;
        for (size_t j=0;j<w->len;j++) if (w->value[j].generated_spelling==item.generated_spelling) {
            const ScPpHide *a=item.hide,*b=w->value[j].hide;
            EXPECT(w->birth[j]!=f->capture && a && b && a!=b && a->name==b->name &&
                   a->next && a->next==b->next);
            trace.pairs++;
        }
    }
    append43(w,raw,item,f->capture);
    token43(pp,445,f->capture,p,w->len-1,w->event,item);
}
static void select43(const ScPpState *pp,const ScPpTokens *raw,const ScMacroArg *arg,
                     const ScPpToken *data,size_t p) {
    Frame43 *f=active43();
    EXPECT(f->raw==raw && p<f->arity && arg==&f->args[p] && arg->count &&
           arg->start<raw->len && arg->count<=raw->len-arg->start && data==raw->data+arg->start);
    check43(&f->collected,raw);
    printf("%s\t520\t%u\t%u\t%zu\t%zu+%zu\t%zu/%zu\t%d\n",example,f->id,f->macro,
           p,arg->start,arg->count,raw->len,raw->cap,arg->expanded);
    for (size_t j=0;j<arg->count;j++) {
        size_t q=arg->start+j;
        token43(pp,408,f->collected.birth[q],j,q,f->collected.event,data[j]);
    }
}
static void lend43(const ScPpTokens *raw,const ScMacroArg *arg) {
    Frame43 *f=active43();
    EXPECT(f->raw==raw && !f->loan && !arg->expanded && !arg->expansion.data &&
           !arg->expansion.len && !arg->expansion.cap && f->body->len<=Slots43);
    size_t p=0;
    while (p<f->arity && &f->args[p]!=arg) p++;
    EXPECT(p<f->arity && arg->start<raw->len && arg->count<=raw->len-arg->start);
    f->loan=arg;
    for (size_t j=0;j<f->arity;j++) f->waiting[j]=f->args[j];
    f->start=arg->start;
    f->count=arg->count;
    f->sealed=raw->data;
    f->prefix=f->body->len;
    for (size_t j=0;j<f->prefix;j++) f->saved[j]=f->body->data[j];
    trace.loans++;
    printf("%s\t414\t%u\t%u\t%zu\t%zu+%zu\t%zu\t%zu/%zu\n",example,f->id,f->macro,
           p,f->start,f->count,f->prefix,f->input->len,f->input->cap);
}
static void restore43(const ScPpTokens *raw,const ScMacroArg *arg,bool ok) {
    Frame43 *f=active43();
    EXPECT(ok && arg==f->loan && arg->expanded && raw==f->raw && raw->data==f->sealed &&
           arg->start==f->start && arg->count==f->count && f->body->len==f->prefix);
    preserved43(f);
    printf("%s\t416\t%u\t%u\t%zu+%zu\t%zu/%zu\n",example,f->id,f->macro,
           f->start,f->count,arg->expansion.len,arg->expansion.cap);
    f->loan=nullptr;
    f->sealed=nullptr;
}
static void emit43(const ScPpState *pp,const ScPpTokens *out,ScPpToken item) {
    Frame43 *f=active43();
    EXPECT(out==f->out && out->len && same43(f->item,item) && same43(out->data[out->len-1],item));
    if (trace.depth>1) {
        Frame43 *parent=&trace.frame[trace.depth-2];
        size_t p=0;
        while (p<parent->arity && &parent->args[p]!=parent->loan) p++;
        EXPECT(p<parent->arity && out==&parent->loan->expansion);
        append43(&parent->cache[p],out,item,f->capture);
    }
    token43(pp,600,f->capture,trace.depth-1,out->len-1,0,item);
    suspended43();
}
static void copy43(const ScPpState *pp,const ScPpTokens *out,const ScPpToken *data,
                   size_t p,size_t j,bool raw,bool space) {
    Frame43 *f=active43();
    EXPECT(p<f->arity && out==f->body && out->len);
    const ScMacroArg *a=&f->args[p];
    const Word43 *source=raw ? &f->collected : &f->cache[p];
    size_t index=raw ? a->start+j : j;
    EXPECT(index<source->len && (raw ? data==f->raw->data+a->start :
           a->expanded && data==a->expansion.data));
    ScPpToken sub=source->value[index];
    EXPECT(same43(sub,data[j]));
    token43(pp,534,source->birth[index],p,index,source->event,sub);
    if (!j) sub.token.has_leading_space=space;
    EXPECT(same43(sub,out->data[out->len-1]));
    printf("%s\t536\t%u\t%u\t%u\t%s\t%zu\t%zu\t%d\n",example,f->id,f->macro,
           source->birth[index],raw ? "raw" : "cache",j,out->len-1,sub.token.has_leading_space);
}
static void operands43(const ScPpState *pp,ScPpToken left,ScPpToken right,
                       const char *first,size_t a,const char *second,size_t b) {
    suspended43();
    EXPECT(a && b && a<Slots43 && b<Slots43-a);
    token43(pp,313,0,0,0,0,left);
    token43(pp,314,0,0,0,0,right);
    const char *l=key43(pp,left.token.sym),*r=key43(pp,right.token.sym);
    EXPECT(a==strlen(l) && b==strlen(r) && !memcmp(l,first,a) && !memcmp(r,second,b));
    if (left.generated_spelling) EXPECT(first==l);
    memcpy(trace.joined,first,a);
    memcpy(trace.joined+a,second,b);
    trace.joined[a+b]=0;
}
static void pasted43(const ScPpState *pp,ScPpToken op,ScPpToken out,bool ok) {
    EXPECT(ok && op.paste_operator && span43(op.spelling,out.spelling) &&
           span43(op.token.span,out.token.span) && out.generated_spelling && !out.hide &&
           !strcmp(key43(pp,out.generated_spelling),trace.joined));
    token43(pp,347,0,++trace.pastes,0,0,out);
    suspended43();
}
static void retired43(const ScPpTokens *input,bool ok) {
    Frame43 *f=active43();
    /* Cache, family, raw and body data are already gone. Read only the
     * surviving input, its saved values and still suspended ancestors. */
    EXPECT(ok && input==f->input && f->macro && !f->loan);
    check43(&f->pending,input);
    printf("%s\t584\t%u\t%u\t%zu/%zu\t%u\n",example,f->id,f->macro,
           input->len,input->cap,f->pending.event);
    f->args=nullptr;
    f->raw=f->body=nullptr;
    f->macro=0;
    f->collected=(Word43){};
    memset(f->cache,0,sizeof f->cache);
    suspended43();
}
static void end43(const ScPpTokens *input,bool ok) {
    Frame43 *f=active43();
    EXPECT(ok && f->input==input && !input->len && !f->macro && !f->loan);
    check43(&f->pending,input);
    suspended43();
    *f=(Frame43){};
    trace.depth--;
}
