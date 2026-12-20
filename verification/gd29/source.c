#include "gd28/paste_source.c"
/* Closed token grammar, including the abort arms and the source of every
   temporary used by the append interpreter. */
bool source29(void){
    if(!cuts27()||!syntax_paste()||!directive_source())return false;
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"typedef struct ScPpToken {",1);
    EXPECT(typedef struct ScPpToken{
        ScToken token;ScSpan spelling;ScSymId generated_spelling;const ScPpHide *hide;bool paste_operator;
      }ScPpToken;
      typedef struct ScPpTokens{ScPpToken *data;size_t len,cap;}ScPpTokens;);
    p=locate(s,"static void sc_pp_push(",1);
    EXPECT(static void sc_pp_push(ScPpTokens *tokens,ScPpToken tok){
      if(tokens->len==tokens->cap){
        if(tokens->cap>(18446744073709551615UL)/sizeof(ScPpToken)/2)abort();
        size_t cap=tokens->cap==0?16:tokens->cap*2;
        ScPpToken *data=realloc(tokens->data,cap*sizeof(*data));
        if(data==nullptr)abort();
        tokens->data=data;tokens->cap=cap;}
      tokens->data[tokens->len++]=tok;}
      static bool sc_pp_charge_expansion(ScPpState *pp,ScSpan span,size_t count){
        if(count>SC_PP_MAX_EXPANSION_WORK-pp->expansion_work){
          return sc_pp_macro_error(pp,span,"macro expansion exceeds the preprocessing token limit");}
        pp->expansion_work+=count;return true;}
      static bool sc_pp_add_replacement(ScPpState *pp,ScPpTokens *out,ScPpToken token){
        if(!sc_pp_charge_expansion(pp,token.token.span,1))return false;
        sc_pp_push(out,token);return true;});
    p=locate(s,"static size_t sc_pp_macro_param(",1);
    EXPECT(static size_t sc_pp_macro_param(const ScPpState *pp,const ScMacro *m,ScToken token){
        if(!sc_pp_identifier(token))return (18446744073709551615UL);
        for(size_t p=0;p<m->param_count;++p){
          if(m->params[p]==token.sym)return p;}
        return m->variadic&&token.sym==pp->va_args?m->param_count:(18446744073709551615UL);});
    p=locate(s,"ScPpTokens input = {};",1);
    EXPECT(ScPpTokens input={};
      for(size_t i=count;i>0;--i)sc_pp_push(&input,tokens[i-1]);
      bool ok=true;
      while(input.len>0&&ok){
        ScPpToken item=input.data[--input.len];ScToken tok=item.token;
        const ScMacro *m=sc_pp_identifier(tok)?sc_pp_find_macro(pp,tok.sym):nullptr;
        if(m!=nullptr&&!sc_pp_hidden(item.hide,m->name)&&
         (!m->function_like||(input.len>0&&input.data[input.len-1].token.kind==SC_TOK_LPAREN))){
          ok=sc_pp_expand_macro(pp,m,item,&input);}
        else{sc_pp_push(out,item);}}
      free(input.data);return ok;});
    p=locate(s,"const ScPpHide *hide = macro->function_like",1);
    EXPECT(const ScPpHide *hide=macro->function_like?sc_pp_intersect(pp,name.hide,closing_hide):name.hide;
      hide=sc_pp_hide(pp,hide,macro->name);size_t used=0;bool gap=false;
      for(size_t i=0;i<body.len;++i){
        ScPpToken sub=body.data[i];gap|=sub.token.has_leading_space;
        if(sub.token.kind==SC_TOK_EOF)continue;
        sub.token.has_leading_space=used==0?name.token.has_leading_space:gap;
        sub.hide=sc_pp_union(pp,hide,sub.hide);body.data[used++]=sub;gap=false;}
      if(used==0&&input->len!=0){
        input->data[input->len-1].token.has_leading_space|=name.token.has_leading_space;}
      for(size_t i=used;i>0;--i)sc_pp_push(input,body.data[i-1]);}
      for(size_t i=0;i<count;++i)free(args[i].expansion.data);
      free(args);free(raw.data);free(body.data);return ok;});
    p=locate(s,"bool ok = sc_pp_expand_line(pp, raw,",1);
    EXPECT(bool ok=sc_pp_expand_line(pp,raw,count,&expanded);
      if(ok){for(size_t i=0;i<expanded.len;++i){
        ok=sc_pp_push_source_token(pp,out,&expanded.data[i]);if(!ok)break;}}
      free(expanded.data);return ok;});
    p=locate(s,"bool ok = sc_pp_expand_line(pp, line,",1);
    EXPECT(bool ok=sc_pp_expand_line(pp,line,count,&expanded);
      for(size_t i=0;ok&&i<expanded.len;++i)ok=sc_pp_validate_source_token(pp,&expanded.data[i]);
      if(ok){ScPpIntegerExpr expr={.pp=pp,.tokens=expanded.data,.count=expanded.len,.span=span,.valid=true};
        *result=sc_pp_parse_integer_expr(&expr,0,true);
        if(expr.pos!=expr.count){sc_pp_expected_token(&expr,"unexpected token in preprocessing integer expression",
          "Add an operator between operands or remove the extra token.");}ok=expr.valid;}
      free(expanded.data);return ok;});
    s=read_unit25("build/gd20/common/diag.i");
    p=locate(s,"size_t line_len = 0;",1);
    EXPECT(size_t line_len=0;
      const char *line_text=sc_srcmgr_line_slice(sm,span.file_id,lc.line,&line_len);
      fprintf(out,"  --> %s:%u:%u\n",f->path,lc.line,lc.col);
      fprintf(out,"   |\n");fprintf(out,"%3u | %.*s\n",lc.line,(int)line_len,line_text);
      fprintf(out,"   | ");
      uint32_t col0=lc.col>0?lc.col-1:0;
      for(uint32_t i=0;i<col0&&i<line_len;++i){fputc(line_text[i]=='\t'?'\t':' ',out);}
      uint32_t caret_len=span.len>0?span.len:1;
      if(col0+caret_len>line_len&&line_len>col0){
        caret_len=(uint32_t)(line_len-col0);if(caret_len==0){caret_len=1;}}
      char ch=is_primary?'^':'-';
      for(uint32_t i=0;i<caret_len;++i){fputc(ch,out);});
    s=read_unit25("build/gd20/tools/bindgen.i");
    p=locate(s,"const ScAstType *outer = t;",1);
    EXPECT(const ScAstType *outer=t;
      while(t!=nullptr&&t->kind==SC_AST_TY_PTR)t=t->ptr.inner;
      if(t==nullptr){fputs("void",out);}
      else switch(t->kind){
        case SC_AST_TY_PRIM:if(t->is_const)fputs("const ",out);
        switch(t->prim){);
    const char *const cases[][2]={
      {"VOID","void"},{"BOOL","bool"},{"CHAR","char"},{"I8","int8_t"},{"U8","uint8_t"},
      {"I16","int16_t"},{"U16","uint16_t"},{"I32","int32_t"},{"U32","uint32_t"},
      {"LONG","long"},{"ULONG","unsigned long"},{"LLONG","long long"},{"ULLONG","unsigned long long"},
      {"I64","int64_t"},{"U64","uint64_t"},{"ISIZE","ssize_t"},{"USIZE","size_t"},
      {"F32","float"},{"F64","double"}
    };
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
        char q[128];
        int n=snprintf(q,sizeof q,"case SC_PRIM_%s:fputs(\"%s\",out);break;",cases[i][0],cases[i][1]);
        if(n<0||(size_t)n>=sizeof q)return false;
        match(&p,q);
    }
    EXPECT(}break;
      case SC_AST_TY_NAMED:
        if(t->is_const)fputs("const ",out);
        if(t->named.is_struct_tag)fputs("struct ",out);
        else if(t->named.is_enum_tag)fputs("enum ",out);
        fputs(sc_intern_str(in,t->named.name),out);break;
      default:fputs("void *",out);break;}
      while(outer!=t){fputs(" *_Nullable /* TODO: review non-null / _Owned */",out);
        outer=outer->ptr.inner;}});
    return true;
}
