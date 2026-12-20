/* Extra cut decoders: an unbounded successful path family exercises the
   whole lifetime. Other lexer and preprocessor cases remain obligations. */
static void walk25(void){
    const char *u=subject22("build/gd20/front/lex.i");
    const char *p=locate(u,"void sc_tokvec_push(ScTokenVec *v, ScToken tok) {",1);
    EXPECT(void sc_tokvec_push(ScTokenVec *v,ScToken tok){
        if(v->len>=v->cap){size_t new_cap=v->cap==0?128:v->cap>(18446744073709551615UL)/sizeof(ScToken)/2?0:v->cap*2;
        ScToken *nd=new_cap==0?nullptr:realloc(v->data,new_cap*sizeof(ScToken));
        if(nd==nullptr){fputs("safec23: fatal: out of memory in token vector\n",stderr);abort();}
        v->data=nd;v->cap=new_cap;}v->data[v->len++]=tok;});
    p=locate(u,"bool at_bol = true;",1);
    EXPECT(bool at_bol=true;bool leading_space=false;
        while(i<len){char c=src[i];
            if(c==' '||c=='\t'||c=='\r'||c=='\f'||c=='\v'){
                leading_space=true;i++;continue;}
            if(c=='\n'){at_bol=true;leading_space=true;i++;continue;});
    p=locate(u,"ScToken eof = {",1);
    EXPECT(ScToken eof={.kind=SC_TOK_EOF,.span=sc_span_make(file_id,(uint32_t)len,0),
           .at_bol=at_bol,};sc_tokvec_push(out_tokens,eof);return true;});
    p=locate(u,"size_t slen = 0;",1);
    EXPECT(size_t slen=0;char *buf=malloc(cap);if(buf==nullptr){abort();}
        bool closed=false;while(i<len){if(src[i]=='"'){i++;closed=true;break;}
        if(src[i]=='\n'){break;}char out_c=0;
        if(src[i]=='\\'){i++;out_c=(char)sc_parse_escape(src,len,&i);}
        else{out_c=src[i++];}
        if(slen+1>=cap){cap*=2;char *nb=realloc(buf,cap);if(nb==nullptr){
            free(buf);abort();}buf=nb;}buf[slen++]=out_c;}
        if(!closed){free(buf);sc_diag_error(diag,"SC0103",
            sc_span_make(file_id,(uint32_t)start,(uint32_t)(i-start)),"unterminated string literal");
            return false;}tok.kind=SC_TOK_STR_LIT;tok.sym=sc_intern_n(intern,buf,slen);
        tok.span.len=(uint32_t)(i-start);tok.spelling_len_hi=(uint32_t)((i-start)>>32);
        free(buf);sc_tokvec_push(out_tokens,tok);continue;);
    locate(u,"size_t cap = 64;",1);
    u=subject22("build/gd20/front/pp.i");
    p=locate(u,"bool active_stack[SC_PP_MAX_IF_DEPTH]",1);
    EXPECT(bool active_stack[SC_PP_MAX_IF_DEPTH]={};bool taken_stack[SC_PP_MAX_IF_DEPTH]={};
        uint32_t if_depth=0;size_t i=0;bool ok=true;
        while(i<raw.len&&raw.data[i].kind!=SC_TOK_EOF){);
    p=locate(u,"if (ok && if_depth > 0)",1);
    EXPECT(if(ok&&if_depth>0){sc_diag_error(pp->diag,"SC0026",sc_span_make(file_id,0,1),
        "unterminated #if/#ifdef directive");ok=false;}sc_tokvec_destroy(&raw);return ok;});
    u=subject22("build/gd20/front/parse.i");
    p=locate(u,"static ScToken sc_peek(",1);
    EXPECT(static ScToken sc_peek(const ScParser *p){
        if(p->pos>=p->len){return p->toks[p->len-1];}return p->toks[p->pos];});
    p=locate(u,"ScSymId *seen = nullptr;",1);
    EXPECT(ScSymId *seen=nullptr;size_t seen_count=0;for(size_t i=0;i<tokens->len;++i){
        const ScToken *t=&tokens->data[i];
        if(t->kind==SC_TOK_KW_UNSAFE){
            sc_diag_error(diag,"SC0241",t->span,"__unsafe is disabled; use checked operations");
            sc_diag_suggest_edit(diag,t->span,"Remove the retired __unsafe keyword","");continue;}
        if(t->kind!=SC_TOK_IDENT)continue;);
    p=locate(u,"sc_check_source_tokens(intern, diag, tokens);",1);
    EXPECT(sc_check_source_tokens(intern,diag,tokens);if(sc_diag_has_errors(diag))return false;
        ScParser p={.arena=arena,.intern=intern,.diag=diag,.toks=tokens->data,.len=tokens->len,.pos=0,};
        ScDecl **decls=nullptr;size_t count=0;size_t cap=0;bool ok=true;
        while(sc_peek(&p).kind!=SC_TOK_EOF){);
    p=locate(u,"if (p.local_tag_count >",1);
    EXPECT(if(p.local_tag_count>(18446744073709551615UL)-count)abort();
        out_tu->decl_count=count+p.local_tag_count;if(out_tu->decl_count>0){);
    p=locate(u,"out_tu->decls = nullptr;",1);
    EXPECT(out_tu->decls=nullptr;}free(decls);free(p.typedefs);return ok&&!sc_diag_has_errors(diag);});
    u=subject22("build/gd20/driver/frontend.i");
    p=locate(u,"*fe = (ScFrontend){ .options = *options };",1);
    EXPECT(*fe=(ScFrontend){.options=*options};sc_arena_init(&fe->arena,64*1024);
        sc_intern_init(&fe->intern,&fe->arena,256);sc_srcmgr_init(&fe->sources);
        sc_diag_init(&fe->diag,&fe->sources,options->diagnostics);
        fe->diag.warnings_as_errors=options->werror;
        fe->diag.recursion_limit=options->recursion_limit!=0?options->recursion_limit:SC_DEFAULT_RECURSION_LIMIT;
        sc_tokvec_init(&fe->tokens);});
    p=locate(u,"ScFileId file = source->text",1);
    EXPECT(ScFileId file=source->text!=nullptr?
        sc_srcmgr_add_buffer(&fe->sources,source->path,source->text,source->length):
        sc_srcmgr_load_file(&fe->sources,source->path);
        if(file==SC_FILE_NONE){sc_diag_error(&fe->diag,"SC0005",sc_span_make(SC_FILE_NONE,0,0),
            "failed to open input source file");return false;}
        fe->tokens.len=0;return sc_preprocess_file(&fe->arena,&fe->sources,&fe->intern,
            &fe->diag,file,pp,&fe->tokens)&&sc_parse(&fe->arena,&fe->intern,&fe->diag,&fe->tokens,out);});
    p=locate(u,"ScTranslationUnit *units = calloc(",1);
    EXPECT(ScTranslationUnit *units=calloc(o->source_count!=0?o->source_count:1,sizeof *units);
        if(units==nullptr)abort();size_t total=0;bool ok=true;
        for(size_t i=0;ok&&i<o->source_count;++i){ok=frontend_parse_source(fe,&o->sources[i],&pp,&units[i]););
}
