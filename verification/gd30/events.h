/* Observation build only. Reference words are in consumption order.
   Histories use value copies, never saved entry or bucket pointers. */
#define CHECK(e) do{if(!(e)){fprintf(stderr,"trace %s %d\n",__FILE__,__LINE__);exit(1);}}while(0)
static unsigned scans30,accepted30,fallback30,invalid30,hit30,true30,false30;
static unsigned returns30,pops30,exits30,failed30,relocated30,empty30,hidden30;
static unsigned threshold30;
static bool member30(const ScPpHide *h,ScSymId k){
    while(h&&h->name!=k)h=h->next;
    return h!=nullptr;
}
typedef struct {size_t n;char *s;} Bytes30;
typedef struct {unsigned count;Bytes30 *bytes;} Keys30;
static Bytes30 duplicate30(const char *s,size_t n){
    char *p=malloc(n+1);CHECK(p);
    memcpy(p,s,n);p[n]=0;
    return (Bytes30){n,p};
}
static Keys30 keys30(const ScInterner *in){
    Keys30 r={in->count,calloc(in->count+1,sizeof(Bytes30))};CHECK(r.bytes);
    for(unsigned i=1;i<=in->count;i++)r.bytes[i]=duplicate30(in->entries[i].str,in->entries[i].len);
    return r;
}
static void stable30(ScPpState *p,Keys30 r){
    const ScInterner *in=p->intern;
    CHECK(in->arena==p->arena&&in->count>=r.count&&in->count<in->entry_cap);
    CHECK(10ULL*in->count<7ULL*in->bucket_cap);
    for(unsigned i=1;i<=r.count;i++){
        CHECK(sc_intern_len(in,i)==r.bytes[i].n&&!memcmp(sc_intern_str(in,i),r.bytes[i].s,r.bytes[i].n+1));
        free(r.bytes[i].s);
    }
    free(r.bytes);
    /* Rebuild occupied slots from the logical history, including
       embedded zeros and collisions. */
    unsigned *b=calloc(in->bucket_cap,sizeof(unsigned));CHECK(b);
    for(unsigned i=1;i<=in->count;i++){
        const ScInternEntry *e=&in->entries[i];
        uint64_t h=UINT64_C(14695981039346656037);
        for(size_t j=0;j<e->len;j++)h=(h^(unsigned char)e->str[j])*UINT64_C(1099511628211);
        CHECK(e->str[e->len]==0&&h==e->hash);
        unsigned slot=h%in->bucket_cap;
        while(b[slot])slot=(slot+1)%in->bucket_cap;
        b[slot]=i;
    }
    CHECK(!memcmp(b,in->buckets,sizeof *b*in->bucket_cap));free(b);
}
static Bytes30 spelling30(const ScPpState *p,ScPpToken t){
    if(t.generated_spelling){
        unsigned k=t.generated_spelling;CHECK(k<=p->intern->count);
        return duplicate30(sc_intern_str(p->intern,k),sc_intern_len(p->intern,k));
    }
    if(t.spelling.file_id){
        const ScSourceFile *f=sc_srcmgr_get(p->srcmgr,t.spelling.file_id);
        size_t off=((size_t)t.token.spelling_offset_hi<<32)+t.spelling.offset;
        size_t len=((size_t)t.token.spelling_len_hi<<32)+t.spelling.len;
        CHECK(f&&off<=f->len&&len<=f->len-off);
        return duplicate30(f->content+off,len);
    }
    CHECK(t.token.kind==SC_TOK_INT_LIT);
    char digits[32];size_t n=sizeof digits;uint64_t v=t.token.int_val;
    do{digits[--n]=(char)('0'+v%10);v/=10;}while(v);
    return duplicate30(digits+n,sizeof digits-n);
}
static struct {
    Keys30 old;
    Bytes30 text;
    unsigned errors;
    const ScPpHide *left,*right;
    ScSymId published;
} scan30;
static void enter_scan(ScPpState *p,ScSourceManager *s,ScDiagEngine *d,ScFileId id,
                       const char *text,size_t a,size_t b,ScPpToken x,ScPpToken y){
    CHECK(!scan30.text.s&&p->intern->count>=5&&p->srcmgr!=s&&p->diag!=d);
    CHECK(id==1&&s->count==1&&s->files[id].len==a+b&&text[a+b]==0);
    CHECK(s->files[id].content!=text&&!memcmp(s->files[id].content,text,a+b+1));
    CHECK(d->srcmgr==s&&!d->out&&!d->error_count);
    Bytes30 l=spelling30(p,x),r=spelling30(p,y);
    CHECK(l.n==a&&r.n==b&&!memcmp(l.s,text,a)&&!memcmp(r.s,text+a,b));
    free(l.s);free(r.s);
    scan30.text=duplicate30(text,a+b);scan30.old=keys30(p->intern);
    scan30.left=x.hide;scan30.right=y.hide;scan30.errors=p->diag->error_count;
    if(threshold30)CHECK(threshold30==scan30.old.count);
    scans30++;
}
static void selected_scan(ScPpState *p,ScTokenVec *v,ScDiagEngine *d,bool ok,bool pp,ScPpToken *out){
    CHECK(v->len<=v->cap&&(!v->len||v->data));
    if(ok){
        CHECK(!pp&&!d->error_count&&v->len==2&&v->data[1].kind==SC_TOK_EOF);
        CHECK(v->data[0].span.offset==0&&v->data[0].span.len==scan30.text.n);
        CHECK(out->token.kind==v->data[0].kind&&out->token.sym==v->data[0].sym);
        accepted30++;
    }else if(pp){CHECK(out->token.kind==SC_TOK_PP_NUMBER);fallback30++;}
    else invalid30++;
    if(ok||pp){
        scan30.published=out->generated_spelling;
        CHECK(scan30.published&&scan30.published<=p->intern->count);
        for(unsigned k=1;k<=p->intern->count;k++)
            CHECK(member30(out->hide,k)==(member30(scan30.left,k)&&member30(scan30.right,k)));
    }
}
static void retired_scan(ScPpState *p,ScSourceManager *s,ScTokenVec *v,bool result,ScPpToken *out){
    CHECK(!s->files&&!s->count&&!v->data&&!v->len&&!v->cap&&p->diag->error_count==scan30.errors);
    stable30(p,scan30.old);
    if(result){
        CHECK(out->generated_spelling==scan30.published);
        Bytes30 now=spelling30(p,*out);
        CHECK(now.n==scan30.text.n&&!memcmp(now.s,scan30.text.s,now.n+1));
        free(now.s);
    }
    printf("scan\t%u\t%u\t%u\t%u\t%zu\n",scan30.old.count,p->intern->count,
           p->intern->bucket_cap,result,scan30.text.n);
    free(scan30.text.s);scan30.text.s=nullptr;
}
static void seen_arg(ScMacroArg *a){
    CHECK(a->expansion.len<=a->expansion.cap);
    if(a->expanded)hit30++;
    else CHECK(!a->expansion.len&&!a->expansion.data);
}
static void built_arg(ScMacroArg *a,bool ok){
    CHECK(!a->expanded&&a->expansion.len<=a->expansion.cap);
    if(ok)true30++;else false30++;
}
typedef struct Expect30 {
    struct Expect30 *parent;
    ScPpTokens *stack,*output;
    ScPpTokens saved;
    const ScMacro *dictionary,*selected;
    size_t count,rem,n,cap;
    ScPpToken *remain,*values,*prior;
    ScPpToken name;
    const ScPpHide *closing;
    Keys30 keys;
    bool scheduled;
} Expect30;
static Expect30 *top30,*pending30;
static bool spans30(ScSpan a,ScSpan b){
    return a.file_id==b.file_id&&a.offset==b.offset&&a.len==b.len&&a.macro_origin==b.macro_origin;
}
static bool equal30(ScPpToken a,ScPpToken b){
    ScToken t=a.token,u=b.token;
    return t.kind==u.kind&&spans30(t.span,u.span)&&t.sym==u.sym&&
        (t.kind==SC_TOK_FLOAT_LIT?!memcmp(&t.float_val,&u.float_val,sizeof(double)):t.int_val==u.int_val)&&
        t.spelling_len_hi==u.spelling_len_hi&&t.spelling_offset_hi==u.spelling_offset_hi&&
        t.float_is_f32==u.float_is_f32&&t.int_is_unsigned==u.int_is_unsigned&&
        t.int_long_count==u.int_long_count&&t.int_is_decimal==u.int_is_decimal&&
        t.at_bol==u.at_bol&&t.has_leading_space==u.has_leading_space&&
        spans30(a.spelling,b.spelling)&&a.generated_spelling==b.generated_spelling&&a.paste_operator==b.paste_operator;
}
static ScPpToken *snapshot30(ScPpTokens *v){
    CHECK(v->len<=v->cap);
    ScPpToken *r=calloc(v->len+1,sizeof *r);CHECK(r);
    for(size_t j=0;j<v->len;j++)r[j]=v->data[j];
    return r;
}
static void freeze30(ScPpState *p,ScPpTokens *in,const ScMacro *m,ScPpToken name,ScPpTokens *out){
    Expect30 *r=calloc(1,sizeof *r);CHECK(r&&!pending30&&in!=out);
    r->parent=top30;top30=r;r->stack=in;r->output=out;r->saved=*out;r->prior=snapshot30(out);
    r->dictionary=p->macros;r->selected=m;r->count=p->macro_count;r->keys=keys30(p->intern);
    r->remain=snapshot30(in);r->rem=in->len;r->cap=in->cap;r->name=name;
    CHECK(m->name==name.token.sym&&!member30(name.hide,m->name));
    if(!m->function_like)return;
    CHECK(r->rem&&r->remain[r->rem-1].token.kind==SC_TOK_LPAREN);
    size_t depth=0;
    do{
        ScPpToken t=r->remain[--r->rem];
        if(t.token.kind==SC_TOK_LPAREN)depth++;
        else if(t.token.kind==SC_TOK_RPAREN&&!--depth){r->closing=t.hide;return;}
    }while(r->rem);
}
static void schedule30(ScPpState *p,ScPpTokens *in,ScPpTokens *body,ScPpToken name,
                       const ScMacro *m,const ScPpHide *closing){
    Expect30 *r=top30;
    CHECK(r&&r->stack==in&&r->rem==in->len&&m==r->selected&&r->closing==closing);
    CHECK(p->macros==r->dictionary&&equal30(name,r->name)&&!r->scheduled);
    r->scheduled=true;r->values=calloc(body->len+1,sizeof *r->values);CHECK(r->values);
    /* Specification: take each maximal marker run and its following
       token. A trailing run contributes no output. */
    for(size_t i=0;i<body->len;){
        bool gap=false;
        while(i<body->len&&body->data[i].token.kind==SC_TOK_EOF)
            gap|=body->data[i++].token.has_leading_space;
        if(i==body->len)break;
        ScPpToken v=body->data[i++];
        v.token.has_leading_space=r->n?(gap||v.token.has_leading_space):name.token.has_leading_space;
        r->values[r->n++]=v;
    }
    if(!r->n){
        empty30++;
        if(r->rem)r->remain[r->rem-1].token.has_leading_space|=name.token.has_leading_space;
    }
}
static void verify_word30(ScPpState *p,Expect30 *r,ScPpTokens *in){
    CHECK(r->stack==in&&in->len==r->rem+r->n&&in->len<=in->cap);
    for(size_t i=0;i<r->rem;i++)CHECK(equal30(in->data[i],r->remain[i])&&in->data[i].hide==r->remain[i].hide);
    for(size_t i=0;i<r->n;i++){
        ScPpToken v=in->data[in->len-1-i],want=r->values[i];
        CHECK(equal30(v,want));
        Bytes30 a=spelling30(p,v);free(a.s);
        for(unsigned k=1;k<=p->intern->count;k++){
            bool h=member30(r->name.hide,k)&&(!r->selected->function_like||member30(r->closing,k));
            CHECK(member30(v.hide,k)==(h||k==r->selected->name||member30(want.hide,k)));
        }
        if(v.token.sym&&member30(v.hide,v.token.sym))hidden30++;
    }
}
static void returned30(ScPpState *p,ScPpTokens *in,bool ok,ScPpTokens *out){
    Expect30 *r=top30;
    CHECK(r&&r->stack==in&&!pending30&&r->scheduled==ok);
    CHECK(p->macros==r->dictionary&&p->macro_count==r->count&&out==r->output);
    CHECK(out->data==r->saved.data&&out->len==r->saved.len&&out->cap==r->saved.cap);
    for(size_t i=0;i<out->len;i++)CHECK(equal30(out->data[i],r->prior[i])&&out->data[i].hide==r->prior[i].hide);
    stable30(p,r->keys);
    if(ok){
        verify_word30(p,r,in);
        if(in->cap!=r->cap)relocated30++;
    }else failed30++;
    returns30++;pending30=r;top30=r->parent;
}
static void resume30(ScPpState *p,ScPpTokens *in,bool pop){
    Expect30 *r=pending30;
    if(!r)return;
    CHECK(in==r->stack&&pop==(r->scheduled&&in->len!=0));
    if(r->scheduled)verify_word30(p,r,in);
    if(pop)pops30++;else exits30++;
    free(r->prior);free(r->remain);free(r->values);free(r);pending30=nullptr;
}
