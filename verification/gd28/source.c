#include "paste_source.c"
/* Complete statement sequence including both length observations and all
   exits. Decode the branch bytes from this unit, not the proposal. */
bool syntax28(unsigned char *ops){
    if(!syntax_paste()||!cuts27()||!directive_source())return false;
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"static bool sc_pp_stringize(",1);
    EXPECT(static bool sc_pp_stringize(ScPpState *pp,ScToken marker,const ScPpToken *raw,
             size_t count,ScPpToken *out){
      size_t size=0;
      for(size_t i=0;i<count;++i){
        if(raw[i].token.kind==SC_TOK_EOF)continue;
        size_t len;(void)sc_pp_text(pp,&raw[i],&len);
        if(len>=SC_PP_MAX_GENERATED_SPELLING-size){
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
        for(size_t c=0;c<len;++c){
          value[used++]=text[c];);
    match(&p,"if(text[c]==");
    ops[0]=literal26(&p);
    EXPECT(||text[c]==);
    match(&p,"'\\\\'");
    ops[1]='\\';
    match(&p,")");
    EXPECT(spelling[spelled++]='\\';spelling[spelled++]=text[c];}}
      spelling[spelled++]='"';marker.kind=SC_TOK_STR_LIT;
      marker.sym=sc_intern_n(pp->intern,value,used);
      *out=(ScPpToken){.token=marker,.generated_spelling=sc_intern_n(pp->intern,spelling,spelled)};
      free(spelling);free(value);return true;});
    p=locate(s,"static bool sc_pp_finish_pastes(",1);
    EXPECT(static bool sc_pp_finish_pastes(ScPpState *pp,ScSpan call,ScPpTokens *tokens){
      size_t used=0;for(size_t i=0;i<tokens->len;++i){
        ScPpToken current=tokens->data[i];
        if(current.paste_operator){
          if(used==0||i+1==tokens->len||tokens->data[i+1].paste_operator){
            return sc_pp_macro_error(pp,call,"'##' requires tokens on both sides");}
          if(!sc_pp_paste(pp,&current,tokens->data[used-1],tokens->data[++i],&tokens->data[used-1])){
            return false;}
        }else{tokens->data[used++]=current;}}
      tokens->len=used;return true;});
    p=locate(s,"bool stringify = macro->function_like",1);
    EXPECT(bool stringify=macro->function_like&&body[i].kind==SC_TOK_HASH;
        if(stringify&&++i==count)return sc_pp_macro_error(pp,call,"'#' requires a macro parameter");
        ScToken tok=body[i];ScPpToken replacement={.token=tok,.spelling=tok.span,
            .paste_operator=tok.kind==SC_TOK_HASH2};
        replacement.token.span=call;size_t p=sc_pp_macro_param(pp,macro,tok););
    p=locate(s,"if (i == count) return sc_pp_macro_error(pp, call, \"unterminated __VA_OPT__",1);
    EXPECT(if(i==count)return sc_pp_macro_error(pp,call,"unterminated __VA_OPT__"););
    p=locate(s,"} else if (stringify) {",1);
    EXPECT(}else if(stringify){return sc_pp_macro_error(pp,call,"'#' requires a macro parameter");}
        replacement.token.has_leading_space=body[start].has_leading_space;
        if(!sc_pp_add_replacement(pp,out,replacement))return false;}return true;});
    p=locate(s,"bool ok = sc_pp_expand_line(pp, raw,",1);
    EXPECT(bool ok=sc_pp_expand_line(pp,raw,count,&expanded);
      if(ok){for(size_t i=0;i<expanded.len;++i){
        ok=sc_pp_push_source_token(pp,out,&expanded.data[i]);if(!ok)break;}}
      free(expanded.data);return ok;});
    s=read_unit25("build/gd20/front/lex.i");
    p=locate(s,"if (len == 0) return false;",1);
    EXPECT(if(len==0)return false;size_t first=text[0]=='.'?1:0;);
    locate(s,"sc_scan_pp_number_tail(text, len, first + 1, false) == len;",1);
    s=read_unit25("build/gd20/front/parse.i");
    locate(s,"p->local_tag_count",2);locate(s,"p->all_local_tags",2);
    locate(s,"->ptr.inner =",1);
    p=locate(s,"char unique[80];",1);
    EXPECT(char unique[80];ScFileId root=p->toks[p->len-1].span.file_id;
      if(p->local_tag_count==(18446744073709551615UL))abort();
      snprintf(unique,sizeof(unique),"_sc_local_tag_%u_%zu",root,p->local_tag_count++);
      ScDecl *decl=((ScDecl*)sc_arena_calloc_aligned((p->arena),1,sizeof(ScDecl),alignof(ScDecl)));
      *decl=(ScDecl){.kind=SC_DECL_STRUCT,.name=sc_intern(p->intern,unique),
         .span=name.span,.tag_input=root,.record={.is_forward=true,.is_union=is_union}};
      ScLocalTag *tag=((ScLocalTag*)sc_arena_calloc_aligned((p->arena),1,sizeof(ScLocalTag),alignof(ScLocalTag)));
      *tag=(ScLocalTag){.name=name.sym,.decl=decl,.in_scope=p->local_tags,.all=p->all_local_tags};
      p->local_tags=p->all_local_tags=tag;});
    return true;
}

#include "escape.h"
/* Extract from the same source a second time, without the proposal.
   At each successful match record exactly the operation just consumed. */
bool decode_escape28(Code28 *c){
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"for (size_t c = 0; c < len;",1);
    match(&p,"for(size_t c=0;");c->op[0]=Init28;
    match(&p,"c<len;");c->op[1]=Guard28;
    match(&p,"++c){");c->op[8]=Next28;
    match(&p,"value[used++]=text[c];");c->op[2]=Read28;c->op[3]=PutValue28;
    match(&p,"if(text[c]==");c->quote=literal26(&p);c->op[4]=Quote28;
    match(&p,"||text[c]=='\\\\')");c->slash='\\';c->op[5]=Slash28;
    EXPECT(spelling[spelled++]='\\';);c->escape='\\';c->op[6]=PutEscape28;
    EXPECT(spelling[spelled++]=text[c];}});c->op[7]=PutText28;
    return true;
}
