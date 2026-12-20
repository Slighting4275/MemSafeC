#include "gd27_source.c"
bool trace27(void){
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"const ScPpHide *hide = macro->function_like",1);
    EXPECT(const ScPpHide *hide=macro->function_like?sc_pp_intersect(pp,name.hide,closing_hide):name.hide;
        hide=sc_pp_hide(pp,hide,macro->name);
        size_t used=0;bool gap=false;
        for(size_t i=0;i<body.len;++i){
          ScPpToken sub=body.data[i];gap|=sub.token.has_leading_space;
          if(sub.token.kind==SC_TOK_EOF)continue;
          sub.token.has_leading_space=used==0?name.token.has_leading_space:gap;
          sub.hide=sc_pp_union(pp,hide,sub.hide);body.data[used++]=sub;gap=false;}
        if(used==0&&input->len!=0){
          input->data[input->len-1].token.has_leading_space|=name.token.has_leading_space;});
    p=locate(s,"if (a == b) return a;",1);
    EXPECT(if(a==b)return a;const ScPpHide *result=nullptr;
       for(;a!=nullptr&&b!=nullptr;a=a->next){
         if(sc_pp_hidden(b,a->name))result=sc_pp_hide(pp,result,a->name);}
       return result;}
       static const ScPpHide *sc_pp_union(ScPpState *pp,const ScPpHide *a,const ScPpHide *b){
         for(;b!=nullptr;b=b->next){
           if(!sc_pp_hidden(a,b->name))a=sc_pp_hide(pp,a,b->name);}
         return a;});
    p=locate(s,"return m->variadic &&",1);
    EXPECT(return m->variadic&&token.sym==pp->va_args?m->param_count:(18446744073709551615UL);});
    p=locate(s,"if (macro->variadic && sc_pp_identifier",1);
    EXPECT(if(macro->variadic&&sc_pp_identifier(tok)&&tok.sym==pp->va_opt){
        if(++i==count||body[i].kind!=SC_TOK_LPAREN){
          return sc_pp_macro_error(pp,call,"expected '(' after __VA_OPT__");}
        size_t first=i+1,depth=1;
        while(++i<count){
          if(body[i].kind==SC_TOK_LPAREN)++depth;
          if(body[i].kind==SC_TOK_RPAREN&&--depth==0)break;
          if(sc_pp_identifier(body[i])&&body[i].sym==pp->va_opt){
            return sc_pp_macro_error(pp,call,"__VA_OPT__ cannot contain another __VA_OPT__");}});
    s=read_unit25("build/gd20/front/parse.i");
    p=locate(s,"else if (saw_int || saw_signed)",1);
    EXPECT(else if(saw_int||saw_signed)ty->prim=SC_PRIM_I32;);
    p=locate(s,"ScAstType *result = sc_parse_type_with_declarator_impl",1);
    EXPECT(ScAstType *result=sc_parse_type_with_declarator_impl(p,out_name);
           sc_recursion_leave(p->diag);return result;});
    p=locate(s,"ScAstType *ret_or_var_ty =",1);
    EXPECT(ScAstType *ret_or_var_ty=sc_parse_type_with_declarator(p,&name);
        if(ret_or_var_ty==nullptr)return nullptr;
        if(name==SC_SYM_NONE){
            sc_diag_error(p->diag,"SC0121",sc_peek(p).span,"expected declaration name");
            return nullptr;}
        if(sc_match(p,SC_TOK_LPAREN)){
            ScParam *params=nullptr;size_t count=0;size_t cap=0;bool is_variadic=false;);
    p=locate(s,"d->kind = SC_DECL_FUNC;",1);
    EXPECT(d->kind=SC_DECL_FUNC;d->name=name;d->span=sc_span_merge(start,end_span);
        d->func.ret_type=ret_or_var_ty;d->func.param_count=count;
        d->func.body=body;d->func.is_extern=is_extern;d->func.is_static=is_static;
        d->func.is_variadic=is_variadic;d->func.requires_lock=attrs.requires_lock;
        if(count>0){
          d->func.params=((ScParam *)sc_arena_calloc_aligned((p->arena),(count),sizeof(ScParam),alignof(ScParam)));
          memcpy(d->func.params,params,count*sizeof(ScParam));}
        free(params);return d;});
    s=read_unit25("build/gd20/tools/bindgen.i");
    p=locate(s,"for (size_t i = 0; i < tu.decl_count;",1);
    EXPECT(for(size_t i=0;i<tu.decl_count;++i){
        const ScDecl *d=tu.decls[i];if(d->kind!=SC_DECL_FUNC)continue;
        fputs("[[sc::ffi_contract(\"draft_review_required\")]]\n",out);
        fputs("__unsafe extern ",out);
        sc_bindgen_emit_type(&intern,d->func.ret_type,out);
        fprintf(out," %s(",sc_intern_str(&intern,d->name));
        if(d->func.param_count==0&&!d->func.is_variadic){fputs("void",out);});
    p=locate(s,"case SC_PRIM_I32:",1);
    EXPECT(case SC_PRIM_I32:fputs("int32_t",out);break;);
    return true;
}
