/* Grammar for the selected cuts in pinned preprocessed units. Branches
 * leaving the grammar have explicit continuation obligations. */
typedef struct {
    int count, step, decrement, head, link, declaration, destination;
    int stride, numerator, denominator, bucket_factor, entry_factor, merge;
} Transfer;

static void interner_source(const char *s, Transfer *op) {
    const char *p=locate(s,"static void sc_intern_oom(void) {",1);
    EXPECT(static void sc_intern_oom(void){
        fputs("safec23: fatal: out of memory in string interner\n",stderr);abort();}
        static uint64_t sc_fnv1a(const char *s,size_t len){
        uint64_t h=14695981039346656037ULL;
        for(size_t i=0;i<len;++i){h^=(uint8_t)s[i];h*=1099511628211ULL;}return h;}
        static uint32_t sc_next_pow2(uint32_t v){
        if(v<=16){return 16;}v--;v|=v>>1;v|=v>>2;v|=v>>4;v|=v>>8;v|=v>>16;return v+1;}
        static void sc_intern_rehash(ScInterner *intern,uint32_t new_bucket_cap){
        ScSymId *new_buckets=calloc(new_bucket_cap,sizeof(ScSymId));
        if(new_buckets==nullptr){sc_intern_oom();}
        uint32_t mask=new_bucket_cap-1;
        for(uint32_t id=1;id<=intern->count;++id){
            uint32_t slot=(uint32_t)intern->entries[id].hash&mask;
            while(new_buckets[slot]!=SC_SYM_NONE){slot=(slot+1)&mask;}
            new_buckets[slot]=id;}
        free(intern->buckets);intern->buckets=new_buckets;intern->bucket_cap=new_bucket_cap;}
        void sc_intern_init(ScInterner *intern,ScArena *arena,uint32_t initial_cap){
        uint32_t cap=sc_next_pow2(initial_cap);intern->arena=arena;intern->count=0;
        intern->entry_cap=cap;intern->entries=calloc(cap,sizeof(ScInternEntry));
        intern->bucket_cap=cap*2;intern->buckets=calloc(intern->bucket_cap,sizeof(ScSymId));
        if(intern->entries==nullptr||intern->buckets==nullptr){sc_intern_oom();}});
    p=locate(s,"ScSymId sc_intern_n(ScInterner *intern, const char *s, size_t len) {",1);
    EXPECT(ScSymId sc_intern_n(ScInterner *intern,const char *s,size_t len){
        uint64_t h=sc_fnv1a(s,len);); match(&p,"if((uint64_t)(intern->count+1)*");
    op->denominator=choice(&p,"10","9")?10:9;
    EXPECT(>=(uint64_t)intern->bucket_cap*);
    op->numerator=choice(&p,"7","8")?7:8;
    match(&p,"){if(intern->bucket_cap>(4294967295U)/2)sc_intern_oom();sc_intern_rehash(intern,intern->bucket_cap*");
    op->bucket_factor=choice(&p,"2","1")?2:1;
    match(&p,");}"); EXPECT(uint32_t mask=intern->bucket_cap-1;uint32_t slot=(uint32_t)h&mask;
        while(intern->buckets[slot]!=SC_SYM_NONE){
        ScSymId existing=intern->buckets[slot];const ScInternEntry *e=&intern->entries[existing];
        if(e->hash==h&&e->len==len&&(len==0||memcmp(e->str,s,len)==0)){return existing;}
        );match(&p,"slot=(slot+");
    op->stride=choice(&p,"1","2")?1:2;
    match(&p,")&mask;}"); EXPECT(if(intern->count+1>=intern->entry_cap){
        uint32_t new_cap=intern->entry_cap*);
    op->entry_factor=choice(&p,"2","1")?2:1;
    EXPECT(;ScInternEntry *new_entries=realloc(intern->entries,new_cap*sizeof(ScInternEntry));
        if(new_entries==nullptr){sc_intern_oom();}
        intern->entries=new_entries;intern->entry_cap=new_cap;}
        ScSymId id=++intern->count;char *copy=sc_arena_strndup(intern->arena,s,len);
        intern->entries[id]=(ScInternEntry){.str=copy,.len=(uint32_t)len,.hash=h,};
        intern->buckets[slot]=id;return id;}
        ScSymId sc_intern(ScInterner *intern,const char *s){return sc_intern_n(intern,s,strlen(s));});
}
static void parse_source(const char *s, Transfer *op) {
    const char *p=locate(s,"static const ScLocalTag *sc_find_local_tag(",1);
    EXPECT(static const ScLocalTag *sc_find_local_tag(const ScParser *p,ScSymId name,const ScLocalTag *stop){
        for(const ScLocalTag *tag=p->local_tags;tag!=stop;tag=tag->in_scope){
        if(tag->name==name)return tag;}return nullptr;}
        static ScToken sc_peek(const ScParser *p){
        if(p->pos>=p->len){return p->toks[p->len-1];}return p->toks[p->pos];}
        static ScToken sc_peek_at(const ScParser *p,size_t offset){
        if(p->pos+offset>=p->len){return p->toks[p->len-1];}return p->toks[p->pos+offset];}
        static ScToken sc_advance(ScParser *p){ScToken t=sc_peek(p);
        if(p->pos+1<p->len){p->pos++;}return t;});
    p=locate(s,"static ScStmt *sc_parse_block_item(ScParser *p) {",1);
    EXPECT(static ScStmt *sc_parse_block_item(ScParser *p){
        ScToken kind=sc_peek(p);
        if((kind.kind!=SC_TOK_KW_STRUCT&&kind.kind!=SC_TOK_KW_UNION)||
        sc_peek_at(p,1).kind!=SC_TOK_IDENT||sc_peek_at(p,2).kind!=SC_TOK_SEMI){
        return sc_parse_stmt(p);}
        sc_advance(p);ScToken name=sc_advance(p);ScToken semi=sc_advance(p);
        bool is_union=kind.kind==SC_TOK_KW_UNION;
        const ScLocalTag *prior=sc_find_local_tag(p,name.sym,p->block_tags);
        if(prior!=nullptr&&prior->decl->record.is_union!=is_union){
        sc_diag_error(p->diag,"SC0227",name.span,"forward declaration conflicts with the kind of this tag");
        return nullptr;}
        if(prior==nullptr){char unique[80];ScFileId root=p->toks[p->len-1].span.file_id;
        if(p->local_tag_count==(18446744073709551615UL))abort(););
    match(&p,"snprintf(unique,sizeof(unique),\"_sc_local_tag_%u_%zu\",root,p->local_tag_count");
    op->count=choice(&p,"++","--")?1:-1;
    match(&p,");");
    EXPECT(ScDecl *decl=((ScDecl *)sc_arena_calloc_aligned((p->arena),1,sizeof(ScDecl),alignof(ScDecl)));
        *decl=(ScDecl){.kind=SC_DECL_STRUCT,.name=sc_intern(p->intern,unique),
        .span=name.span,.tag_input=root,.record={.is_forward=true,.is_union=is_union}};
        ScLocalTag *tag=((ScLocalTag *)sc_arena_calloc_aligned((p->arena),1,sizeof(ScLocalTag),alignof(ScLocalTag)));
        *tag=(ScLocalTag){.name=name.sym,.decl=);
    op->declaration=choice(&p,"decl","nullptr");
    EXPECT(,.in_scope=p->local_tags,.all=);
    op->link=choice(&p,"p->all_local_tags","p->local_tags")?6:5;
    EXPECT(};p->local_tags=p->all_local_tags=);
    op->head=choice(&p,"tag","prior");
    EXPECT(;}ScStmt *empty=((ScStmt *)sc_arena_calloc_aligned((p->arena),1,sizeof(ScStmt),alignof(ScStmt)));
        empty->kind=SC_STMT_BLOCK;empty->span=sc_span_merge(kind.span,semi.span);return empty;});
    locate(s,"const ScLocalTag *outer = p->block_tags;",2);
    locate(s,"p->block_tags = p->local_tags;",2);
    locate(s,"ScStmt *st = sc_parse_block_item(p);",2);
    locate(s,"p->local_tags = p->block_tags;",2);
    locate(s,"p->block_tags = outer;",2);
    p=locate(s,"ScParser p = {",1);
    EXPECT(ScParser p={.arena=arena,.intern=intern,.diag=diag,.toks=tokens->data,.len=tokens->len,.pos=0,};
        ScDecl **decls=nullptr;size_t count=0;size_t cap=0;bool ok=true;
        while(sc_peek(&p).kind!=SC_TOK_EOF){
        size_t start=p.pos;ScDecl *d=sc_parse_top_decl(&p);
        if(d==nullptr||diag->recursion_limit_exceeded){ok=false;break;}
        if(d->kind==SC_DECL_STRUCT||d->kind==SC_DECL_ENUM){
        size_t length=p.pos-start;
        ScToken *definition=((ScToken *)sc_arena_calloc_aligned((arena),(length),sizeof(ScToken),alignof(ScToken)));
        memcpy(definition,p.toks+start,length*sizeof(*definition));
        d->tag_tokens=definition;d->tag_token_count=length;d->tag_input=p.toks[p.len-1].span.file_id;}
        if(count>=cap){
        if(cap>(18446744073709551615UL)/sizeof(*decls)/2)abort();
        cap=cap==0?16:cap*2;ScDecl **nd=realloc(decls,cap*sizeof(ScDecl *));
        if(nd==nullptr)abort();decls=nd;}decls[count++]=d;}
        if(p.local_tag_count>(18446744073709551615UL)-count)abort();
        out_tu->decl_count=count+p.local_tag_count;
        if(out_tu->decl_count>0){
        out_tu->decls=((ScDecl **)sc_arena_calloc_aligned((arena),(out_tu->decl_count),sizeof(ScDecl *),alignof(ScDecl *)));
        size_t index=);
    op->destination=choice(&p,"p.local_tag_count","count");
    match(&p,";for(const ScLocalTag *tag=p.all_local_tags;tag!=nullptr;tag=");
    op->step=choice(&p,"tag->all","tag->in_scope")?11:10;
    match(&p,"){out_tu->decls[");
    op->decrement=choice(&p,"--index","index--");
    EXPECT(]=tag->decl;}
        if(count>0)memcpy(out_tu->decls+p.local_tag_count,decls,count*sizeof(ScDecl *));}
        else{out_tu->decls=nullptr;}free(decls);free(p.typedefs);return ok&&!sc_diag_has_errors(diag);});
}
static void merge_source(const char *s,Transfer *op) {
    const char *p=locate(s,"return sc_preprocess_file(&fe->arena",1);
    EXPECT(return sc_preprocess_file(&fe->arena,&fe->sources,&fe->intern,&fe->diag,file,pp,&fe->tokens)&&
        sc_parse(&fe->arena,&fe->intern,&fe->diag,&fe->tokens,out);}
        static bool frontend_parse(ScFrontend *fe){
        const ScFrontendOptions *o=&fe->options;
        const ScPpOptions pp={.include_dirs=o->include_dirs,.include_dir_count=o->include_dir_count};
        ScTranslationUnit *units=calloc(o->source_count!=0?o->source_count:1,sizeof *units);
        if(units==nullptr)abort();size_t total=0;bool ok=true;
        for(size_t i=0;ok&&i<o->source_count;++i){
        ok=frontend_parse_source(fe,&o->sources[i],&pp,&units[i]);
        if(units[i].decl_count>(18446744073709551615UL)-total)abort();
        total+=units[i].decl_count;}
        if(ok){fe->tu=(ScTranslationUnit){.decl_count=total,
        .decls=total>0?((ScDecl **)sc_arena_calloc_aligned((&fe->arena),(total),sizeof(ScDecl *),alignof(ScDecl *))):nullptr,};
        size_t at=0;for(size_t i=0;i<o->source_count;++i){
        if(units[i].decl_count>0)memcpy(fe->tu.decls+at,units[i].decls,units[i].decl_count*sizeof(ScDecl *));
        at);
    op->merge=choice(&p,"+=","-=")?1:-1;
    EXPECT(units[i].decl_count;}}free(units);return ok;});
}
