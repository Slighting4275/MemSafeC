/* The GD20/GD21 replay validates the complete preprocessed-unit manifest
 * and the private parser grammar before this checker runs. Require the
 * pinned replay records as well as decoding the particular arguments. */
static const char *unit22(const char *path) {
    static char buffer[4000000];
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(4); }
    size_t n = fread(buffer, 1, sizeof buffer, f);
    if (ferror(f) || fclose(f)) exit(4);
    if (n == sizeof buffer) exit(3);
    if (!n || memchr(buffer, 0, n)) exit(2);
    buffer[n] = 0;
    return buffer;
}

static void imports22(void) {
    const char *old = unit22("build/gd20/result.tsv");
    locate(old,"local\t25\t151\t988\t0\n",1);
    locate(old,"strict\t27\t153\t1018\t2\n",1);
    locate(old,"h\tdirect=36\tpairs=114\topen=5\tuniversal=0",1);
    locate(old,"write candidates=6723",1);
    const char *typed = unit22("build/gd21/result.tsv");
    locate(typed,"support\tdirect=23\tpairs=110\topen-mask=31\tuniversal=0",1);
    locate(typed,"GD21\tconditional replay\t315 bytes\t955 refusals",1);
    locate(typed,"rule\ttyped-frame\tlocal\t0",1);
    locate(typed,"rule\tsuffix\tlocal\t0",1);
}

static void decode22(Transfer *op) {
    const char *unit = unit22("build/gd20/common/intern.i");
    interner_source(unit,op);
    const char *p = locate(unit,"typedef uint32_t ScSymId;",1);
    EXPECT(typedef uint32_t ScSymId;
        static constexpr ScSymId SC_SYM_NONE = 0;
        typedef struct ScInternEntry {const char *str; size_t len; uint64_t hash;} ScInternEntry;
        typedef struct ScInterner {ScArena *arena; ScInternEntry *entries; uint32_t count;
            uint32_t entry_cap; ScSymId *buckets; uint32_t bucket_cap;} ScInterner;);
    p = locate(unit,"void sc_intern_destroy(ScInterner *intern) {",1);
    EXPECT(void sc_intern_destroy(ScInterner *intern) {
        free(intern->entries); free(intern->buckets);
        intern->entries=nullptr; intern->buckets=nullptr; intern->count=0;
        intern->entry_cap=0; intern->bucket_cap=0;
    });
    p = locate(unit,"const char *sc_intern_str(const ScInterner *intern, ScSymId id) {",1);
    EXPECT(const char *sc_intern_str(const ScInterner *intern, ScSymId id) {
        if (id==SC_SYM_NONE || id>intern->count) {return "";}
        return intern->entries[id].str;
    }
    size_t sc_intern_len(const ScInterner *intern, ScSymId id) {
        if (id==SC_SYM_NONE || id>intern->count) {return 0;}
        return intern->entries[id].len;
    });
    unit = unit22("build/gd20/common/arena.i");
    p = locate(unit,"char *sc_arena_strndup(ScArena *arena, const char *s, size_t len) {",1);
    EXPECT(char *sc_arena_strndup(ScArena *arena,const char *s,size_t len){
        size_t alloc_len=0;
        if(__builtin_add_overflow((len),(1),(&alloc_len))){sc_arena_oom();}
        char *dst=sc_arena_alloc_aligned(arena,alloc_len,alignof(char));
        if(len>0){memcpy(dst,s,len);} dst[len]='\0'; return dst;
    });
    unit = unit22("build/gd20/driver/frontend.i");
    p = locate(unit,"*fe = (ScFrontend){ .options = *options };",1);
    EXPECT(*fe=(ScFrontend){.options=*options}; sc_arena_init(&fe->arena,64*1024);
        sc_intern_init(&fe->intern,&fe->arena,256););
    p = locate(unit,"sc_intern_destroy(&fe->intern);",1);
    EXPECT(sc_intern_destroy(&fe->intern);sc_arena_destroy(&fe->arena););
    merge_source(unit,op);
    unit = unit22("build/gd20/tools/bindgen.i");
    p = locate(unit,"sc_arena_init(&arena, 64 * 1024);",1);
    EXPECT(sc_arena_init(&arena,64*1024);ScInterner intern={};
        sc_intern_init(&intern,&arena,256););
    p = locate(unit,"sc_intern_destroy(&intern);",1);
    EXPECT(sc_intern_destroy(&intern);sc_arena_destroy(&arena););
    unit = unit22("build/gd20/backend/dwarf.i");
    p = locate(unit,"sc_arena_init(&d.arena, 0);",1);
    EXPECT(sc_arena_init(&d.arena,0);sc_intern_init(&d.strings,&d.arena,64););
    locate(unit,"sc_intern_destroy(&d.strings);",1);
    if (locate(unit,"sc_arena_destroy(&d.arena);",1) <
        locate(unit,"sc_intern_destroy(&d.strings);",1)) exit(2);
    p = locate(unit,"uint32_t count = d->strings.count;",1);
    EXPECT(uint32_t count=d->strings.count; ScSymId id=sc_intern(&d->strings,s););
    unit = unit22("build/gd20/sema/typeck.i");
    p = locate(unit,"uint32_t before = in->count;",1);
    EXPECT(uint32_t before=in->count;char buf[64];
        for(uint32_t suffix=0;;++suffix){
        snprintf(buf,sizeof buf,"_sc_local_%u_%u",entry->decl_id,suffix);
        s->var.name=sc_intern(in,buf);if(s->var.name>before)break;
        if(suffix==(4294967295U))abort();});
    locate(unit22("build/gd20/backend/enc_driver.i"),"ScArena *arena = f->intern->arena;",1);
    parse_source(unit22("build/gd20/front/parse.i"),op);
}

static void callers22(void) {
    const char *unit = unit22("build/gd20/front/pp.i");
    const char *p = locate(unit,"ScPpState pp = {",1);
    EXPECT(ScPpState pp={.arena=arena,.srcmgr=srcmgr,.intern=intern,.diag=diag,.opts=opts,
        .defined=sc_intern(intern,"defined"),.va_args=sc_intern(intern,"__VA_ARGS__"),
        .va_opt=sc_intern(intern,"__VA_OPT__"),};
        sc_pp_define_int(&pp,"__SAFEC23__",1);sc_pp_define_int(&pp,"__STDC_VERSION__",202311);
        bool ok=sc_pp_process_file(&pp,root_file,out_tokens);free(pp.macros););
    locate(unit,"sc_intern(pp->intern, name)",1);
    locate(unit,"static constexpr size_t SC_PP_MAX_GENERATED_SPELLING = 1048576;",1);
    p = locate(unit,"if (token->generated_spelling != SC_SYM_NONE)",1);
    EXPECT(if(token->generated_spelling!=SC_SYM_NONE){
        *len=sc_intern_len(pp->intern,token->generated_spelling);
        return sc_intern_str(pp->intern,token->generated_spelling);}
        const ScSourceFile *file=sc_srcmgr_get(pp->srcmgr,token->spelling.file_id);
        if(file!=nullptr){*len=((size_t)token->token.spelling_len_hi<<32)|token->spelling.len;
            return file->content+(((size_t)token->token.spelling_offset_hi<<32)|token->spelling.offset);}
        char number[32];
        *len=(size_t)snprintf(number,sizeof(number),"%llu",(unsigned long long)token->token.int_val);
        return sc_intern_str(pp->intern,sc_intern_n(pp->intern,number,*len)););
    p = locate(unit,"if (a > SC_PP_MAX_GENERATED_SPELLING",1);
    EXPECT(if(a>SC_PP_MAX_GENERATED_SPELLING||b>SC_PP_MAX_GENERATED_SPELLING-a){
        return sc_pp_macro_error(pp,span,"token pasting exceeds the generated spelling limit");}
        char *text=malloc(a+b+1);if(text==nullptr)abort();
        memcpy(text,first,a);memcpy(text+a,second,b);text[a+b]='\0';);
    locate(p,"sc_intern_n(pp->intern, text, a + b)",1);
    p = locate(unit,"if (len >= SC_PP_MAX_GENERATED_SPELLING - size)",1);
    EXPECT(if(len>=SC_PP_MAX_GENERATED_SPELLING-size){
        return sc_pp_macro_error(pp,marker.span,"stringification exceeds the generated spelling limit");}
        size+=len+1;}
        char *value=malloc(size+1);char *spelling=malloc(2*size+3);
        if(value==nullptr||spelling==nullptr)abort();
        size_t used=0,spelled=0;bool space=false;spelling[spelled++]='"';
        for(size_t i=0;i<count;++i){
            const ScPpToken *tok=&raw[i];space|=tok->token.has_leading_space;
            if(tok->token.kind==SC_TOK_EOF)continue;
            if(used!=0&&space){value[used++]=' ';spelling[spelled++]=' ';}
            space=false;size_t len;const char *text=sc_pp_text(pp,tok,&len);
            for(size_t c=0;c<len;++c){value[used++]=text[c];
                if(text[c]=='"'||text[c]=='\\')spelling[spelled++]='\\';
                spelling[spelled++]=text[c];}}
        spelling[spelled++]='"';marker.kind=SC_TOK_STR_LIT;
        marker.sym=sc_intern_n(pp->intern,value,used);
        *out=(ScPpToken){.token=marker,.generated_spelling=sc_intern_n(pp->intern,spelling,spelled)};
        free(spelling);free(value););
    unit = unit22("build/gd20/front/lex.i");
    p = locate(unit,"size_t tok_len = i - start;",1);
    EXPECT(size_t tok_len=i-start;tok.span.len=(uint32_t)tok_len;
        tok.spelling_len_hi=(uint32_t)(tok_len>>32);
        tok.kind=sc_lookup_keyword(src+start,tok_len);
        tok.sym=sc_intern_n(intern,src+start,tok_len););
    locate(unit,"sc_intern_n(intern, src + start + 1, (i - start) - 1)",1);
    locate(unit,"sc_intern_n(intern, buf, slen)",1);
}

/* For each emitted token, budget += len+1. The ordinary output advances
 * by len+optional_space, the spelling by at most 2*len+optional_space.
 * Its initial quote costs one, the final quote one. Each byte consumes
 * at most one additional escape. This needs equal lengths across passes. */
static bool arguments22(Transfer op) {
    if (2*UINT64_C(1048576)+3 > UINT32_MAX || 20+1 > 32 ||
        sizeof("_sc_local_tag_") + 10 + 1 + 20 > 80) return false;
    for (int space = 0; space <= 1; ++space) {
        for (int escaped = 0; escaped <= 1; ++escaped) {
            Form nonnegative[] = {ROW22(1),ROW22(0,1)};
            if (!consequence(ROW22(1-space), nonnegative, (unsigned[]){1-space,0},2) ||
                !consequence(ROW22(2-space,1-escaped), nonnegative,
                             (unsigned[]){2-space,1-escaped},2)) return false;
        }
    }
    /* Lexer interval: start<=i<=len. Lifetime tokens skip the initial
       quote. Sum of prefix and selected length must recover the end. */
    for (int skip = 0; skip <= 1; ++skip) {
        if (!consequence(ROW22(0,0,0,1), (Form[]){ROW22(skip,1),ROW22(-skip,-1,1),
                         ROW22(0,0,-1,1)}, (unsigned[]){1,1,1},3)) return false;
    }
    return op.count == 1 && op.declaration && op.head && op.link == 6 &&
           op.destination && op.decrement == 1 && op.step == 11 && op.merge == 1;
}
