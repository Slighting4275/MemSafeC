#define main auxiliary_main
#include "gd18_source.c"
#undef main
#define CHECK25(e) do { if(!(e)){fprintf(stderr,"consumer premise %d\n",__LINE__);return false;} }while(0)
static const char *read_unit25(const char *path){
    static char u[4000000];
    FILE *f=fopen(path,"rb");
    if(!f)exit(4);
    size_t n=fread(u,1,sizeof u,f);
    if(!n || n==sizeof u || memchr(u,0,n) || ferror(f) || fclose(f))exit(4);
    u[n]=0;
    return u;
}
static const char *const spell[]={"defined","__VA_ARGS__","__VA_OPT__","__SAFEC23__","__STDC_VERSION__","define","X"};
bool cuts25(void){
    const char *s=read_unit25("build/gd20/front/lex.i");
    const char *p=locate(s,"static ScTokKind sc_lookup_keyword(",1);
    EXPECT(static ScTokKind sc_lookup_keyword(const char *s,size_t len){
        size_t n=sizeof(SC_KEYWORDS)/sizeof(SC_KEYWORDS[0]);
        for(size_t i=0;i<n;++i){
            if(strlen(SC_KEYWORDS[i].text)==len && memcmp(SC_KEYWORDS[i].text,s,len)==0){
                return SC_KEYWORDS[i].kind;}}return SC_TOK_IDENT;});
    const char *table=locate(s,"static const ScKwEntry SC_KEYWORDS[]",1);
    const char *end=strstr(table,"};");
    CHECK25(end&&end<p);
    for(const char *q=table;q<end;++q)if(*q=='"'){
        const char *z=strchr(++q,'"');
        CHECK25(z&&z<end);
        for(unsigned k=0;k<7;k++)
            CHECK25((size_t)(z-q)!=strlen(spell[k])||memcmp(q,spell[k],(size_t)(z-q)));
        q=z;
    }
    p=locate(s,"if (c == '\\\\' && i + 1 < len",1);
    EXPECT(if(c=='\\' && i+1<len && src[i+1]=='\n'){i+=2;continue;}
       if(c=='/'&&i+1<len&&src[i+1]=='/'){i+=2;while(i<len&&src[i]!='\n'){i++;}
          leading_space=true;continue;}
       if(c=='/'&&i+1<len&&src[i+1]=='*'){size_t start=i;i+=2;bool closed=false;
          while(i+1<len){if(src[i]=='*'&&src[i+1]=='/'){i+=2;closed=true;break;}i++;}
          if(!closed){sc_diag_error(diag,"SC0101",sc_span_make(file_id,(uint32_t)start,2),
            "unterminated block comment");return false;}
          leading_space=true;continue;}size_t start=i;);
    p=locate(s,"case '#':",1);
    EXPECT(case '#':if(c2=='#'){tok.kind=SC_TOK_HASH2;i+=2;}
           else{tok.kind=SC_TOK_HASH;i++;}break;);
    p=locate(s,"case '.':",1);
    EXPECT(case '.':if(c2=='.'&&c3=='.'){tok.kind=SC_TOK_ELLIPSIS;i+=3;}
           else if(c2=='.'){tok.kind=SC_TOK_DOTDOT;i+=2;}
           else{tok.kind=SC_TOK_DOT;i++;}break;);
    p=locate(s,"case '(': tok.kind",1);
    EXPECT(case '(':tok.kind=SC_TOK_LPAREN;i++;break;
           case ')':tok.kind=SC_TOK_RPAREN;i++;break;);
    s=read_unit25("build/gd20/front/pp.i");
    p=locate(s,"ScToken tok = raw.data[i];",1);
    EXPECT(ScToken tok=raw.data[i];if(tok.kind==SC_TOK_HASH&&tok.at_bol){i++;
        size_t line_start=i;
        while(i<raw.len&&raw.data[i].kind!=SC_TOK_EOF&&!raw.data[i].at_bol){i++;}
        size_t line_end=i;if(line_start==line_end){continue;}ScToken dir=raw.data[line_start];);
    p=locate(s,"if (strcmp(dir_name, \"define\")",1);
    EXPECT(if(strcmp(dir_name,"define")==0){
        ok=sc_pp_parse_define(pp,dir.span,raw.data+line_start+1,line_end-line_start-1);
        if(!ok)break;});
    p=locate(s,"ScMacro macro = { .name = line[0].sym };",1);
    EXPECT(ScMacro macro={.name=line[0].sym};size_t pos=1;
        if(pos<count&&line[pos].kind==SC_TOK_LPAREN&&!line[pos].has_leading_space){
            macro.function_like=true;
            ScSymId *params=((ScSymId*)sc_arena_calloc_aligned((pp->arena),(count-pos),sizeof(ScSymId),alignof(ScSymId)));
            macro.params=params;++pos;if(pos<count&&line[pos].kind!=SC_TOK_RPAREN){
            for(;;){if(pos<count&&line[pos].kind==SC_TOK_ELLIPSIS){
            macro.variadic=true;++pos;break;});
    p=locate(s,"macro.body = line + pos;",1);
    EXPECT(macro.body=line+pos;macro.body_len=count-pos;
        if(macro.body_len!=0&&(line[pos].kind==SC_TOK_HASH2||line[count-1].kind==SC_TOK_HASH2)){
           return sc_pp_macro_error(pp,directive,"'##' requires tokens on both sides");}
        for(;pos<count;++pos){
            if(sc_pp_identifier(line[pos])&&(line[pos].sym==pp->va_args||line[pos].sym==pp->va_opt)&&
               !macro.variadic){
                return sc_pp_macro_error(pp,line[pos].span,"variadic substitution requires a variadic macro");}}
        sc_pp_define(pp,macro);return true;});
    return true;
}

/* Decode the punctuation decision list. Missing lookahead is the byte
   zero. Only a test against a nonzero byte can pay for an extra step. */
#include "gd26_wire.h"
static unsigned literal26(const char **p){
    match(p,"'");
    const char *s=*p;
    if(!s[0]||s[1]!='\''||s[0]=='\\')exit(2);
    *p=s+2;
    return (unsigned char)*s;
}
static bool operators26(const char *s){
    const char *p=locate(s,"char c2 = (i + 1 < len)",1);
    EXPECT(char c2=(i+1<len)?src[i+1]:'\0';char c3=(i+2<len)?src[i+2]:'\0';switch(c){);
    unsigned seen[256]={},classes=0,cases=0;
    while(take(&p,"case")){
        unsigned c=literal26(&p);
        CHECK25(!seen[c]++);
        ++cases;
        EXPECT(:);
        bool branch=false,more;
        do{
            unsigned available=1;
            more=take(&p,"if");
            if(more){
                match(&p,"(c2==");
                CHECK25(literal26(&p));
                available++;
                if(take(&p,"&&")){
                    EXPECT(c3==);
                    CHECK25(literal26(&p));
                    available++;
                }
                match(&p,"){");
            }
            bool nested=branch||more;
            if(nested&&!more)EXPECT({);
            EXPECT(tok.kind=);
            p+=strspn(p," \t\n");
            CHECK25(!strncmp(p,"SC_TOK_",7));
            p+=token(p);
            EXPECT(;i);
            unsigned advance=1;
            if(!take(&p,"++")){
                EXPECT(+=);
                advance=choice(&p,"2","3")?2:3;
            }
            CHECK25(advance==available);
            classes|=1u<<advance;
            EXPECT(;);
            if(nested)EXPECT(});
            if(more)EXPECT(else);
            branch=more;
        }while(more);
        EXPECT(break;);
    }
    EXPECT(default:sc_diag_error(diag,"SC0104",sc_span_make(file_id,(uint32_t)start,1),
        "unexpected character in source");return false;}
        tok.span.len=(uint32_t)(i-start);sc_tokvec_push(out_tokens,tok);});
    return classes==14 && cases==25;
}
bool decode26(const Lexer26 *w){
    const char *s=read_unit25("build/gd20/front/lex.i");
    if(!operators26(s))return false;
    const char *p=locate(s,"static size_t sc_scan_pp_number_tail(",1);
    EXPECT(static size_t sc_scan_pp_number_tail(const char *text,size_t len,size_t pos,bool stop_at_range){
        while(pos<len){unsigned char c=(unsigned char)text[pos];
        if(stop_at_range&&c=='.'&&pos+1<len&&text[pos+1]=='.')break;
        if(sc_is_ident_cont(c)||c=='.'){++pos;}
        else if((c=='+'||c=='-')&&strchr("eEpP",text[pos-1])!=nullptr){++pos;}
        else if(c=='\''&&pos+1<len&&sc_is_ident_cont((unsigned char)text[pos+1])){++pos;}
        else{break;}}return pos;});
    p=locate(s,"static uint64_t sc_parse_escape(",1);
    EXPECT(static uint64_t sc_parse_escape(const char *src,size_t len,size_t *pos){
        if(*pos>=len){return 0;}char c=src[(*pos)++];switch(c){);
    p=locate(p,"while (*pos < len",1);
    locate(p,"char h = src[(*pos)++];",1);
    p=locate(p,"char fbuf[128]",1);
    EXPECT(char fbuf[128]={};size_t fi=0;
        for(size_t k=start;k<i&&fi+1<sizeof(fbuf);++k){
        if(src[k]!='\''){fbuf[fi++]=src[k];}}fbuf[fi]='\0';);
    p=locate(p,"size_t end = sc_scan_pp_number_tail",1);
    EXPECT(size_t end=sc_scan_pp_number_tail(src,len,i,true);
        if(end>i)tok.kind=SC_TOK_PP_NUMBER;i=end;
        tok.span.len=(uint32_t)(i-start);tok.spelling_len_hi=(uint32_t)((i-start)>>32);
        sc_tokvec_push(out_tokens,tok);continue;});
    p=locate(p,"uint64_t ch_val = 0;",1);
    EXPECT(uint64_t ch_val=0;if(i<len&&src[i]=='\\'){i++;ch_val=sc_parse_escape(src,len,&i);}
        else if(i<len&&src[i]!='\''){ch_val=(unsigned char)src[i++];}
        if(i>=len||src[i]!='\''){sc_diag_error(diag,"SC0102",
        sc_span_make(file_id,(uint32_t)start,(uint32_t)(i-start)),
        "unterminated character literal");return false;}i++;tok.kind=SC_TOK_CHAR_LIT;
        tok.int_val=ch_val;tok.span.len=(uint32_t)(i-start);
        tok.spelling_len_hi=(uint32_t)((i-start)>>32);sc_tokvec_push(out_tokens,tok);continue;});
    p=locate(read_unit25("build/gd20/common/span.i"),"uint32_t lo = 0;",1);
    EXPECT(uint32_t lo=0;uint32_t hi=f->line_count;
        while(lo+1<hi){uint32_t mid=lo+(hi-lo)/2;
        if(f->line_starts[mid]<=off){lo=mid;}else{hi=mid;}}
        return(ScLineCol){.line=lo+1,.col=(off-f->line_starts[lo])+1,};});
    p=locate(p,"uint32_t start = f->line_starts",1);
    EXPECT(uint32_t start=f->line_starts[line-1];
        uint32_t end=(line<f->line_count)?f->line_starts[line]:(uint32_t)f->len;
        while(end>start&&(f->content[end-1]=='\n'||f->content[end-1]=='\r')){end--;}
        *out_len=end-start;return f->content+start;});
    s=read_unit25("build/gd20/common/diag.i");
    p=locate(s,"uint32_t col0 = lc.col",1);
    EXPECT(uint32_t col0=lc.col>0?lc.col-1:0;
        for(uint32_t i=0;i<col0&&i<line_len;++i){fputc(line_text[i]=='\t'?'\t':' ',out);});
    s=read_unit25("build/gd20/front/pp.i");
    p=locate(s,"typedef struct ScPpToken {",1);
    EXPECT(typedef struct ScPpToken{ScToken token;ScSpan spelling;ScSymId generated_spelling;
        const ScPpHide *hide;bool paste_operator;}ScPpToken;);
    p=locate(s,"if (arg->expanded) return true;",1);
    EXPECT(if(arg->expanded)return true;if(!sc_recursion_enter(pp->diag,span))return false;
        bool ok=sc_pp_expand(pp,sc_pp_arg_tokens(raw,*arg),arg->count,&arg->expansion);
        sc_recursion_leave(pp->diag);arg->expanded=true;return ok;});
    p=locate(s,"ScPpTokens input = {};",1);
    EXPECT(ScPpTokens input={};for(size_t i=count;i>0;--i)sc_pp_push(&input,tokens[i-1]);
        bool ok=true;while(input.len>0&&ok){ScPpToken item=input.data[--input.len];
        ScToken tok=item.token;const ScMacro *m=sc_pp_identifier(tok)?sc_pp_find_macro(pp,tok.sym):nullptr;
        if(m!=nullptr&&!sc_pp_hidden(item.hide,m->name)&&
        (!m->function_like||(input.len>0&&input.data[input.len-1].token.kind==SC_TOK_LPAREN))){
        ok=sc_pp_expand_macro(pp,m,item,&input);}else{sc_pp_push(out,item);}}
        free(input.data);return ok;});
    p=locate(s,"while (count != 0 && (!sc_pp_identifier",1);
    EXPECT(while(count!=0&&(!sc_pp_identifier(*raw)||sc_pp_find_macro(pp,raw->sym)==nullptr)){
        ScPpToken token={.token=*raw++};if(!sc_pp_push_source_token(pp,out,&token))return false;
        --count;}if(count==0)return true;);
    p=locate(s,"size_t start = i++;",1);
    EXPECT(size_t start=i++;while(i<raw.len&&raw.data[i].kind!=SC_TOK_EOF&&
        !(raw.data[i].kind==SC_TOK_HASH&&raw.data[i].at_bol))++i;
        if(currently_active&&!sc_pp_expand_source(pp,raw.data+start,i-start,out)){ok=false;break;}});
    p=locate(s,"size_t used = 0;\n        for (size_t i = 1; i + 1 < expanded.len;",1);
    EXPECT(size_t used=0;for(size_t i=1;i+1<expanded.len;++i){
        size_t len;const char *text=sc_pp_text(pp,&expanded.data[i],&len);
        if(len>=sizeof(angle)-used||expanded.data[i].token.kind==SC_TOK_GT){ok=false;break;}
        memcpy(angle+used,text,len);used+=len;}angle[used]='\0';if(ok)header=angle;}
        free(expanded.data););
    p=locate(s,"++pp->include_depth;",1);
    EXPECT(++pp->include_depth;ok=sc_pp_process_file(pp,file,out);--pp->include_depth;return ok;});
    locate(s,"SC_PP_MAX_INCLUDE_DEPTH = 64;",1);
    locate(s,"SC_PP_MAX_EXPANSION_WORK = 1000000;",1);
    s=read_unit25("build/gd20/front/parse.i");
    locate(s,"size_t long_count = 0;",1);
    p=locate(s,"long_count++;",1);
    EXPECT(long_count++;sc_advance(p););
    p=locate(s,"const char *name = sc_intern_str(intern, t->sym);",1);
    EXPECT(const char *name=sc_intern_str(intern,t->sym);
        if(strncmp(name,"_sc_",4)!=0)continue;bool reported=false;
        for(size_t k=0;k<seen_count&&!reported;++k)reported=seen[k]==t->sym;
        if(reported)continue;ScSymId *grown=realloc(seen,(seen_count+1)*sizeof(*seen));
        if(grown==nullptr)abort();seen=grown;seen[seen_count++]=t->sym;);
    p=locate(s,"char unique[80];",1);
    EXPECT(char unique[80];ScFileId root=p->toks[p->len-1].span.file_id;
        if(p->local_tag_count==(18446744073709551615UL))abort();
        snprintf(unique,sizeof(unique),"_sc_local_tag_%u_%zu",root,p->local_tag_count++););
    s=read_unit25("build/gd20/tools/bindgen.i");
    p=locate(s,"const ScAstType *outer = t;",1);
    EXPECT(const ScAstType *outer=t;
        while(t!=nullptr&&t->kind==SC_AST_TY_PTR)t=t->ptr.inner;
        if(t==nullptr){fputs("void",out);}else switch(t->kind){);
    p=locate(s,"case SC_AST_TY_NAMED:",1);
    EXPECT(case SC_AST_TY_NAMED:
        if(t->is_const)fputs("const ",out);
        if(t->named.is_struct_tag)fputs("struct ",out);
        else if(t->named.is_enum_tag)fputs("enum ",out);
        fputs(sc_intern_str(in,t->named.name),out);break;
        default:fputs("void *",out);break;}
        while(outer!=t){fputs(" *_Nullable /* TODO: review non-null / _Owned */",out);
        outer=outer->ptr.inner;}});
    FILE *f=fopen("build/gd20/effects.tsv","r");
    if(!f)exit(4);
    char line[16384],fn[160],effect[64],op[64],name[160];
    const char *names[]={"aggregate","assign","call","control","increment","init","update"};
    unsigned counts[7]={},push=0,intern=0,diag=0,loops=0,ct=0,br=0,ret=0;
    while(fgets(line,sizeof line,f)){
        int n=sscanf(line,"%*s%*s%*s%159s%63s%63s%159s",fn,effect,op,name);
        if(n<3||strcmp(fn,"sc_lex_file"))continue;
        unsigned j=0;
        while(j<7&&strcmp(names[j],effect))j++;
        CHECK25(j<7);
        counts[j]++;
        if(j==2){
            CHECK25(n==4);
            push+=!strcmp(name,"sc_tokvec_push");
            intern+=!strcmp(name,"sc_intern_n");
            diag+=!strcmp(name,"sc_diag_error");
        }
        if(j==3){
            loops+=!strcmp(op,"WhileStmt")||!strcmp(op,"ForStmt");
            ct+=!strcmp(op,"ContinueStmt");br+=!strcmp(op,"BreakStmt");ret+=!strcmp(op,"ReturnStmt");
        }
    }
    if(ferror(f)||fclose(f))exit(4);
    for(unsigned i=0;i<7;i++)if(counts[i]!=w->writes[i])return false;
    return push==7&&intern==3&&diag==5&&loops==11&&ct==11&&br==30&&ret==6;
}
