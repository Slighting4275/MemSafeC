#include "gd26_cuts.c"
/* Additional review boundary. Reject any different short circuit,
   iteration, lifetime or update at these cuts. */
bool directive_source(void){
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"typedef uint32_t ScSymId;",1);
    EXPECT(typedef uint32_t ScSymId;);
    p=locate(s,"typedef struct ScMacro {",1);
    EXPECT(typedef struct ScMacro {ScSymId name;const ScToken *body;size_t body_len;
       const ScSymId *params;size_t param_count;bool function_like;bool variadic;} ScMacro;);
    p=locate(s,"static constexpr uint32_t SC_PP_MAX_IF_DEPTH",1);
    EXPECT(static constexpr uint32_t SC_PP_MAX_IF_DEPTH=64;
       static ScMacro *sc_pp_find_macro(ScPpState *pp,ScSymId name){
         for(size_t i=0;i<pp->macro_count;++i){
           if(pp->macros[i].name==name){return &pp->macros[i];}}return nullptr;}
       static void sc_pp_define(ScPpState *pp, ScMacro macro){
         if(macro.body_len>0){
           ScToken *copy=((ScToken*)sc_arena_calloc_aligned((pp->arena),(macro.body_len),sizeof(ScToken),alignof(ScToken)));
           memcpy(copy,macro.body,macro.body_len*sizeof(*copy));macro.body=copy;
         }else{macro.body=nullptr;}
         ScMacro *existing=sc_pp_find_macro(pp,macro.name);
         if(existing!=nullptr){*existing=macro;return;}
         if(pp->macro_count>=pp->macro_cap){
           size_t new_cap=pp->macro_cap==0?32:pp->macro_cap*2;
           ScMacro *nm=realloc(pp->macros,new_cap*sizeof(ScMacro));
           if(nm==nullptr){abort();}
           pp->macros=nm;pp->macro_cap=new_cap;}
         pp->macros[pp->macro_count++]=macro;}
       static void sc_pp_undef(ScPpState *pp,ScSymId name){
         for(size_t i=0;i<pp->macro_count;++i){
           if(pp->macros[i].name==name){pp->macros[i]=pp->macros[pp->macro_count-1];pp->macro_count--;return;}}});
    p=locate(s,"static bool sc_pp_identifier(",1);
    EXPECT(static bool sc_pp_identifier(ScToken token){
        return token.kind==SC_TOK_IDENT||(token.kind>=SC_TOK_KW_AUTO&&token.kind<=SC_TOK_KW_BIT_CAST);}
        static bool sc_pp_macro_error(ScPpState *pp,ScSpan span,const char *message){
        sc_diag_error(pp->diag,"SC0029",span,message);return false;});
    p=locate(s,"static bool sc_pp_eval_if_expr(",1);
    EXPECT(static bool sc_pp_eval_if_expr(ScPpState *pp,ScSpan span,const ScToken *line,size_t count,bool *result){
        ScTokenVec prepared={};bool ok=true;
        for(size_t i=0;i<count;++i){
          ScToken tok=line[i];
          if(tok.kind==SC_TOK_IDENT&&tok.sym==pp->defined){
            ++i;
            bool parens=i<count&&line[i].kind==SC_TOK_LPAREN;
            if(parens)++i;
            if(i==count||!sc_pp_identifier(line[i])||
               (parens&&(i+1==count||line[i+1].kind!=SC_TOK_RPAREN))){
               ok=sc_pp_macro_error(pp,tok.span,"'defined' requires a macro name");break;}
            tok.kind=SC_TOK_INT_LIT;tok.int_val=sc_pp_find_macro(pp,line[i].sym)!=nullptr;
            if(parens)++i;}
          sc_tokvec_push(&prepared,tok);}
        ScPpValue value={};
        if(ok)ok=sc_pp_eval_integer_expr(pp,span,prepared.data,prepared.len,&value);
        *result=value.bits!=0;sc_tokvec_destroy(&prepared);return ok;});
    p=locate(s,"static bool sc_pp_expand_line(",1);
    EXPECT(static bool sc_pp_expand_line(ScPpState *pp,const ScToken *raw,size_t count,ScPpTokens *out){
       ScPpTokens source={};
       for(size_t i=0;i<count;++i){sc_pp_push(&source,(ScPpToken){.token=raw[i],.spelling=raw[i].span});}
       bool ok=sc_pp_expand(pp,source.data,source.len,out);free(source.data);return ok;});
    p=locate(s,"static bool sc_pp_eval_integer_expr(",1);
    EXPECT(static bool sc_pp_eval_integer_expr(ScPpState *pp,ScSpan span,const ScToken *line,size_t count,ScPpValue *result){
       ScPpTokens expanded={};bool ok=sc_pp_expand_line(pp,line,count,&expanded);
       for(size_t i=0;ok&&i<expanded.len;++i)ok=sc_pp_validate_source_token(pp,&expanded.data[i]););
    p=locate(s,"if (strcmp(dir_name, \"if\")",1);
    EXPECT(if(strcmp(dir_name,"if")==0){
       if(if_depth>=SC_PP_MAX_IF_DEPTH){sc_diag_error(pp->diag,"SC0021",dir.span,"#if nesting too deep");ok=false;break;}
       bool cond=false;
       if(currently_active&&!sc_pp_eval_if_expr(pp,dir.span,raw.data+line_start+1,line_end-line_start-1,&cond)){
          ok=false;break;}
       active_stack[if_depth]=cond;taken_stack[if_depth]=cond;if_depth++;});
    return true;
}

/* Check the sequencing restrictions used in the frame judgement,
   especially the paths on which expanded is true but ok is false. */
bool cuts27(void){
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"typedef struct ScMacroArg {",1);
    EXPECT(typedef struct ScMacroArg{size_t start,count;ScPpTokens expansion;bool expanded;}ScMacroArg;
       static constexpr size_t SC_PP_MAX_EXPANSION_WORK=1000000;
       static constexpr size_t SC_PP_MAX_GENERATED_SPELLING=1048576;);
    p=locate(s,"if (count > SC_PP_MAX_EXPANSION_WORK",1);
    EXPECT(if(count>SC_PP_MAX_EXPANSION_WORK-pp->expansion_work){
        return sc_pp_macro_error(pp,span,"macro expansion exceeds the preprocessing token limit");}
        pp->expansion_work+=count;return true;});
    p=locate(s,"return arg.count != 0",1);
    EXPECT(return arg.count!=0?raw->data+arg.start:nullptr;}
        static bool sc_pp_expand_arg(ScPpState *pp,ScSpan span,const ScPpTokens *raw,ScMacroArg *arg){
        if(arg->expanded)return true;
        if(!sc_recursion_enter(pp->diag,span))return false;
        bool ok=sc_pp_expand(pp,sc_pp_arg_tokens(raw,*arg),arg->count,&arg->expansion);
        sc_recursion_leave(pp->diag);arg->expanded=true;return ok;});
    p=locate(s,"--input->len;",1);
    EXPECT(--input->len;size_t index=0,depth=0;
        while(input->len>0){
        ScPpToken current=input->data[--input->len];ScTokKind kind=current.token.kind;
        if(depth==0&&kind==SC_TOK_RPAREN){
            *closing_hide=current.hide;
            if((!m->variadic&&m->param_count==0&&raw->len!=0)||
               (m->param_count!=0&&index+1<m->param_count)){
              return sc_pp_macro_error(pp,span,"wrong number of macro arguments");}
            return true;}
        if(depth==0&&kind==SC_TOK_COMMA&&(!m->variadic||index<m->param_count)){
            ++index;if(!m->variadic&&index>=m->param_count){
              return sc_pp_macro_error(pp,span,"wrong number of macro arguments");}
            args[index].start=raw->len;
        }else{
            if(kind==SC_TOK_LPAREN)++depth;
            if(kind==SC_TOK_RPAREN)--depth;
            if(args!=nullptr)++args[index].count;
            sc_pp_push(raw,current);}}
        return sc_pp_macro_error(pp,span,"unterminated function-like macro invocation");});
    p=locate(s,"ScMacroArg *variadic =",1);
    EXPECT(ScMacroArg *variadic=&args[macro->param_count];
        if(!sc_pp_expand_arg(pp,call,raw,variadic))return false;
        ScPpTokens optional={};
        bool ok=variadic->expansion.len==0||
          (sc_pp_substitute(pp,macro,body+first,i-first,call,raw,args,&optional)&&
           sc_pp_finish_pastes(pp,call,&optional));
        if(ok&&stringify){
           ok=sc_pp_stringize(pp,replacement.token,optional.data,optional.len,&replacement);
        }else if(ok&&optional.len!=0){
           optional.data[0].token.has_leading_space=tok.has_leading_space;
           for(size_t j=0;j<optional.len&&ok;++j){
             ok=sc_pp_add_replacement(pp,out,optional.data[j]);}
           free(optional.data);if(!ok)return false;continue;
        }else{replacement.token.kind=SC_TOK_EOF;}
        free(optional.data);if(!ok)return false;
      }else if(p!=(18446744073709551615UL)){
        ScMacroArg *arg=&args[p];
        const ScPpToken *data=sc_pp_arg_tokens(raw,*arg);
        size_t len=arg->count;
        if(stringify){
            if(!sc_pp_stringize(pp,replacement.token,data,len,&replacement))return false;
        }else{
            bool adjacent_paste=(i>0&&body[i-1].kind==SC_TOK_HASH2)||
              (i+1<count&&body[i+1].kind==SC_TOK_HASH2);
            if(!adjacent_paste){
                if(!sc_pp_expand_arg(pp,call,raw,arg))return false;
                data=arg->expansion.data;len=arg->expansion.len;}
            if(len!=0){for(size_t j=0;j<len;++j){
                ScPpToken sub=data[j];if(j==0)sub.token.has_leading_space=tok.has_leading_space;
                if(!sc_pp_add_replacement(pp,out,sub))return false;}continue;});
    p=locate(s,"size_t count = macro->param_count",1);
    EXPECT(size_t count=macro->param_count+macro->variadic;
        ScMacroArg *args=count!=0?calloc(count,sizeof(*args)):nullptr;
        if(count!=0&&args==nullptr)abort();
        ScPpTokens raw={},body={};const ScPpHide *closing_hide=nullptr;
        bool ok=sc_pp_charge_expansion(pp,call,1)&&
          (!macro->function_like||sc_pp_read_args(pp,macro,input,call,&raw,args,&closing_hide))&&
          sc_pp_substitute(pp,macro,macro->body,macro->body_len,call,&raw,args,&body)&&
          sc_pp_finish_pastes(pp,call,&body);
        if(ok){);
    p=locate(s,"for (size_t i = used; i > 0;",1);
    EXPECT(for(size_t i=used;i>0;--i)sc_pp_push(input,body.data[i-1]);}
       for(size_t i=0;i<count;++i)free(args[i].expansion.data);
       free(args);free(raw.data);free(body.data);return ok;});
    p=locate(s,"if (ok && if_depth > 0)",1);
    EXPECT(if(ok&&if_depth>0){
        sc_diag_error(pp->diag,"SC0026",sc_span_make(file_id,0,1),"unterminated #if/#ifdef directive");
        ok=false;}sc_tokvec_destroy(&raw);return ok;});
    s=read_unit25("build/gd20/front/parse.i");
    p=locate(s,"ptr->kind = SC_AST_TY_PTR;",1);
    EXPECT(ptr->kind=SC_AST_TY_PTR;ptr->span=ty->span;ptr->ptr.inner=ty;);
    p=locate(s,"p->local_tags = p->all_local_tags",1);
    EXPECT(p->local_tags=p->all_local_tags=tag;);
    p=locate(s,"if (p.local_tag_count >",1);
    EXPECT(if(p.local_tag_count>(18446744073709551615UL)-count)abort();
        out_tu->decl_count=count+p.local_tag_count;
        if(out_tu->decl_count>0){
        out_tu->decls=((ScDecl **)sc_arena_calloc_aligned((arena),(out_tu->decl_count),sizeof(ScDecl *),alignof(ScDecl *)));
        size_t index=p.local_tag_count;
        for(const ScLocalTag *tag=p.all_local_tags;tag!=nullptr;tag=tag->all){
            out_tu->decls[--index]=tag->decl;}
        if(count>0)memcpy(out_tu->decls+p.local_tag_count,decls,count*sizeof(ScDecl *));
        }else{out_tu->decls=nullptr;}
        free(decls);free(p.typedefs);return ok&&!sc_diag_has_errors(diag);});
    return true;
}
