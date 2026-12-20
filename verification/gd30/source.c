#include "gd29/source.c"
/* Independently decode the previously open ordinary handoff, scanner
   alternative, and parser input checker in the installed configuration. */
bool source30(unsigned values[2]){
    if(!source29())return false;
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"static void sc_pp_define_int(",1);
    EXPECT(static void sc_pp_define_int(ScPpState *pp,const char *name,uint64_t val){
        ScToken tok={.kind=SC_TOK_INT_LIT,.span=sc_span_make(SC_FILE_NONE,0,0),.int_val=val,};
        sc_pp_define(pp,(ScMacro){.name=sc_intern(pp->intern,name),.body=&tok,.body_len=1});}
        static bool sc_pp_identifier(ScToken token){
        return token.kind==SC_TOK_IDENT||(token.kind>=SC_TOK_KW_AUTO&&token.kind<=SC_TOK_KW_BIT_CAST);});
    p=locate(s,"sc_pp_define_int(&pp, \"__SAFEC23__\"",1);
    if(sscanf(p,"sc_pp_define_int(&pp, \"__SAFEC23__\", %u); sc_pp_define_int(&pp, \"__STDC_VERSION__\", %u);",
       values,values+1)!=2)return false;
    EXPECT(sc_pp_define_int(&pp,"__SAFEC23__",1);
      sc_pp_define_int(&pp,"__STDC_VERSION__",202311);
      bool ok=sc_pp_process_file(&pp,root_file,out_tokens);free(pp.macros);
      if(ok){ScToken eof={.kind=SC_TOK_EOF,.span=sc_span_make(root_file,0,0),};
          sc_tokvec_push(out_tokens,eof);}
      return ok;});
    p=locate(s,"static bool sc_pp_finish_pastes(",1);
    EXPECT(static bool sc_pp_finish_pastes(ScPpState *pp,ScSpan call,ScPpTokens *tokens){
        size_t used=0;for(size_t i=0;i<tokens->len;++i){
        ScPpToken current=tokens->data[i];if(current.paste_operator){
          if(used==0||i+1==tokens->len||tokens->data[i+1].paste_operator){
            return sc_pp_macro_error(pp,call,"'##' requires tokens on both sides");}
          if(!sc_pp_paste(pp,&current,tokens->data[used-1],tokens->data[++i],&tokens->data[used-1])){
            return false;}
        }else{tokens->data[used++]=current;}}
        tokens->len=used;return true;});
    p=locate(s,"static bool sc_pp_validate_source_token(",1);
    EXPECT(static bool sc_pp_validate_source_token(ScPpState *pp,const ScPpToken *token){
        if(token->token.kind==SC_TOK_PP_NUMBER){
            sc_pp_token_error(pp,token,"invalid numeric literal after preprocessing",
               "Check the literal's digits, separators, and suffix after macro expansion.");return false;}
        return true;}
      static bool sc_pp_push_source_token(ScPpState *pp,ScTokenVec *out,const ScPpToken *token){
        if(!sc_pp_validate_source_token(pp,token))return false;
        sc_tokvec_push(out,token->token);return true;}
      static bool sc_pp_expand_source(ScPpState *pp,const ScToken *raw,size_t count,ScTokenVec *out){
        while(count!=0&&(!sc_pp_identifier(*raw)||sc_pp_find_macro(pp,raw->sym)==nullptr)){
            ScPpToken token={.token=*raw++};
            if(!sc_pp_push_source_token(pp,out,&token))return false;
            --count;}
        if(count==0)return true;
        ScPpTokens expanded={};bool ok=sc_pp_expand_line(pp,raw,count,&expanded);
        if(ok){for(size_t i=0;i<expanded.len;++i){
            ok=sc_pp_push_source_token(pp,out,&expanded.data[i]);if(!ok)break;}}
        free(expanded.data);return ok;});
    s=read_unit25("build/gd20/front/lex.i");
    p=locate(s,"size_t first = text[0]",1);
    EXPECT(size_t first=text[0]=='.'?1:0;);
    p=locate(s,"ScToken eof = {",1);
    EXPECT(ScToken eof={.kind=SC_TOK_EOF,.span=sc_span_make(file_id,(uint32_t)len,0),.at_bol=at_bol,};
        sc_tokvec_push(out_tokens,eof);return true;});
    s=read_unit25("build/gd20/front/parse.i");
    p=locate(s,"static void sc_check_source_tokens(",1);
    EXPECT(static void sc_check_source_tokens(ScInterner *intern,ScDiagEngine *diag,const ScTokenVec *tokens){
        ScSymId *seen=nullptr;size_t seen_count=0;
        for(size_t i=0;i<tokens->len;++i){
            const ScToken *t=&tokens->data[i];
            if(t->kind==SC_TOK_KW_UNSAFE){
                sc_diag_error(diag,"SC0241",t->span,"__unsafe is disabled; use checked operations");
                sc_diag_suggest_edit(diag,t->span,"Remove the retired __unsafe keyword","");continue;}
            if(t->kind!=SC_TOK_IDENT)continue;
            const char *name=sc_intern_str(intern,t->sym);
            if(strncmp(name,"_sc_",4)!=0)continue;
            bool reported=false;
            for(size_t k=0;k<seen_count&&!reported;++k)reported=seen[k]==t->sym;
            if(reported)continue;
            ScSymId *grown=realloc(seen,(seen_count+1)*sizeof(*seen));
            if(grown==nullptr)abort();
            seen=grown;seen[seen_count++]=t->sym;
            char msg[256];
            snprintf(msg,sizeof msg,"`%s` is in the `_sc_` prefix the compiler reserves for its hidden names; rename it",name);
            sc_diag_error(diag,"SC0240",t->span,msg);}
        free(seen);}
      bool sc_parse(ScArena *arena,ScInterner *intern,ScDiagEngine *diag,const ScTokenVec *tokens,
                    ScTranslationUnit *out_tu){
        sc_check_source_tokens(intern,diag,tokens);
        if(sc_diag_has_errors(diag))return false;
        ScParser p={.arena=arena,.intern=intern,.diag=diag,.toks=tokens->data,.len=tokens->len,.pos=0,};);
    return true;
}
