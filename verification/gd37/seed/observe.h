/* Included inside the verification-only copy of pp.c. A watched spelling
 * is identified by its lexical position, never by a copied token address. */
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"seed observation failed at %d\n",__LINE__); exit(1); } } while (0)
static unsigned event;
static const ScSourceManager *manager;
static const ScSourceFile *owner;
static const char *bytes;
static ScToken lexical;
static const ScPpTokens *retained, *loan;
static const ScPpToken *loan_base;
static size_t source_index, loan_index;
static bool read_done;

static ScFileId load_seed(ScSourceManager *sm,const char *path) {
    ScFileId id=sc_srcmgr_load_file(sm,path);
    CHECK(!manager && id==1 && sm->count==1);
    manager=sm;
    owner=sc_srcmgr_get(sm,id);
    CHECK(owner && owner->content);
    bytes=owner->content;
    ++event;
    printf("load %u %u %zu\n",event,id,owner->len);
    fwrite(bytes,1,owner->len,stdout);
    return id;
}

static void lexical_seed(ScPpState *pp,ScFileId id,const ScTokenVec *raw) {
    CHECK(pp->srcmgr==manager && sc_srcmgr_get(manager,id)==owner);
    const char *p=strstr(bytes,"wid");
    CHECK(p && !strstr(p+3,"wid"));
    size_t i=0;
    while (i<raw->len && raw->data[i].span.offset!=(size_t)(p-bytes)) ++i;
    CHECK(i<raw->len && raw->data[i].kind==SC_TOK_IDENT);
    lexical=raw->data[i];
    printf("lex %zu %zu %u\n",i,raw->len,lexical.sym);
}

static void verify_view(ScPpState *pp,const ScPpToken *v) {
    CHECK(!v->token.at_bol && v->token.has_leading_space &&
          pp->srcmgr==manager && sc_srcmgr_get(manager,v->spelling.file_id)==owner &&
          owner->content==bytes && v->token.kind==SC_TOK_IDENT && v->token.sym==lexical.sym &&
          v->token.span.file_id==lexical.span.file_id && v->token.span.offset==lexical.span.offset &&
          v->token.span.len==lexical.span.len && !v->token.span.macro_origin &&
          v->token.spelling_offset_hi==lexical.spelling_offset_hi &&
          v->token.spelling_len_hi==lexical.spelling_len_hi &&
          v->spelling.offset==lexical.span.offset && v->spelling.len==lexical.span.len &&
          !v->spelling.macro_origin && !v->hide && !v->paste_operator && !v->generated_spelling);
    ScInterner *in=pp->intern;
    CHECK(in->bucket_cap==512 && lexical.sym && lexical.sym<=in->count);
    ScInternEntry e=in->entries[lexical.sym];
    CHECK(e.len==3 && !memcmp(e.str,"wid",3) && !e.str[3]);
    /* The pinned examples have no collision for this spelling. */
    CHECK(in->buckets[e.hash%512]==lexical.sym);
}

static void check_retained(ScPpState *pp) {
    CHECK(retained && source_index<retained->len);
    verify_view(pp,retained->data+source_index);
    if (loan) {
        CHECK(loan->data==loan_base && loan_index<loan->len);
        verify_view(pp,loan->data+loan_index);
    }
}

static void capture_seed(ScPpState *pp,unsigned site,ScPpToken v,size_t index,size_t limit) {
    if (read_done || v.spelling.offset!=lexical.span.offset) return;
    verify_view(pp,&v);
    if (site==610) source_index=index;
    else check_retained(pp);
    printf("view %u %zu %zu %u %u %u %u %u %u %u %d %u\n",site,index,limit,event,
        v.spelling.file_id,v.token.spelling_offset_hi,v.spelling.offset,v.token.spelling_len_hi,
        v.spelling.len,v.token.sym,v.hide!=nullptr,v.generated_spelling);
    ScInterner *in=pp->intern;
    ScInternEntry e=in->entries[v.token.sym];
    printf("inverse %u %llu %zu %s %u\n",in->bucket_cap,(unsigned long long)e.hash,
           e.len,e.str,in->buckets[e.hash%in->bucket_cap]);
}

static void lend_seed(ScPpState *pp,const ScPpTokens *raw,const ScMacroArg *arg) {
    CHECK(!loan && !arg->expanded && !arg->start && arg->count==raw->len);
    loan=raw;
    loan_base=raw->data;
    loan_index=0;
    while (loan_index<raw->len && raw->data[loan_index].spelling.offset!=lexical.span.offset)
        ++loan_index;
    check_retained(pp);
    printf("lend %zu %zu\n",loan_index,raw->len);
}

static void restore_seed(ScPpState *pp,const ScPpTokens *raw,const ScMacroArg *arg,bool ok) {
    CHECK(loan==raw && !arg->start && arg->count==raw->len);
    check_retained(pp);
    CHECK(arg->expansion.len && arg->expansion.data &&
          arg->expansion.data[0].token.kind==SC_TOK_KW_INT);
    printf("restore %zu %zu %d %d %zu\n",loan_index,raw->len,ok,arg->expanded,arg->expansion.len);
    fputs("cache",stdout);
    for (size_t i=0;i<arg->expansion.len;i++) {
        ScPpToken v=arg->expansion.data[i];
        if (v.generated_spelling) {
            CHECK(v.generated_spelling<=pp->intern->count);
            printf(" %s",pp->intern->entries[v.generated_spelling].str);
        } else {
            CHECK(sc_srcmgr_get(manager,v.spelling.file_id)==owner &&
                  !v.token.spelling_offset_hi && !v.token.spelling_len_hi &&
                  v.spelling.offset<=owner->len && v.spelling.len<=owner->len-v.spelling.offset);
            putchar(' ');
            fwrite(bytes+v.spelling.offset,1,v.spelling.len,stdout);
        }
    }
    putchar('\n');
    loan=nullptr;
    loan_base=nullptr;
}

static void read_seed(ScPpState *pp,ScPpToken v,const char *s,size_t n,
                      ScPpToken right,const char *other,size_t width) {
    CHECK(!read_done && n==3 && owner->len>=n && lexical.span.offset<=owner->len-n &&
          s==bytes+lexical.span.offset && !memcmp(s,"wid",n));
    capture_seed(pp,313,v,(size_t)(s-bytes),n);
    CHECK(!right.generated_spelling && !right.token.spelling_offset_hi &&
          !right.token.spelling_len_hi && sc_srcmgr_get(manager,right.spelling.file_id)==owner &&
          width==1 && right.spelling.len==width && right.spelling.offset<owner->len &&
          other==bytes+right.spelling.offset);
    printf("right %u %u %u %zu %c\n",event,right.spelling.file_id,right.spelling.offset,width,*other);
    read_done=true;
}
