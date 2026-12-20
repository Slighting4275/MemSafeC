#include "gd27_source.c"
bool syntax_paste(void){
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"static bool sc_pp_hidden(",1);
    EXPECT(static bool sc_pp_hidden(const ScPpHide *hide,ScSymId name){
        for(;hide!=nullptr;hide=hide->next){if(hide->name==name)return true;}return false;}
      static const ScPpHide *sc_pp_hide(ScPpState *pp,const ScPpHide *hide,ScSymId name){
        ScPpHide *entry=((ScPpHide *)sc_arena_calloc_aligned((pp->arena),1,sizeof(ScPpHide),alignof(ScPpHide)));
        *entry=(ScPpHide){.name=name,.next=hide};return entry;}
      static const ScPpHide *sc_pp_intersect(ScPpState *pp,const ScPpHide *a,const ScPpHide *b){
        if(a==b)return a;const ScPpHide *result=nullptr;
        for(;a!=nullptr&&b!=nullptr;a=a->next){
          if(sc_pp_hidden(b,a->name))result=sc_pp_hide(pp,result,a->name);}
        return result;}
      static const ScPpHide *sc_pp_union(ScPpState *pp,const ScPpHide *a,const ScPpHide *b){
        for(;b!=nullptr;b=b->next){
          if(!sc_pp_hidden(a,b->name))a=sc_pp_hide(pp,a,b->name);}
        return a;});
    p=locate(s,"static bool sc_pp_paste(",1);
    EXPECT(static bool sc_pp_paste(ScPpState *pp,const ScPpToken *paste,ScPpToken left,ScPpToken right,ScPpToken *out){
      if(left.token.kind==SC_TOK_EOF||right.token.kind==SC_TOK_EOF){
        *out=left.token.kind==SC_TOK_EOF?right:left;
        out->token.has_leading_space=left.token.has_leading_space;return true;}
      ScSpan span=paste->token.span;size_t a,b;
      const char *first=sc_pp_text(pp,&left,&a);
      const char *second=sc_pp_text(pp,&right,&b);
      if(a>SC_PP_MAX_GENERATED_SPELLING||b>SC_PP_MAX_GENERATED_SPELLING-a){
        return sc_pp_macro_error(pp,span,"token pasting exceeds the generated spelling limit");}
      char *text=malloc(a+b+1);if(text==nullptr)abort();
      memcpy(text,first,a);memcpy(text+a,second,b);text[a+b]='\0';
      ScSourceManager source={};sc_srcmgr_init(&source);
      ScFileId file=sc_srcmgr_add_buffer(&source,"<macro paste>",text,a+b);
      ScTokenVec tokens={};ScDiagEngine diag=*pp->diag;
      diag.srcmgr=&source;diag.out=nullptr;diag.error_count=0;
      bool ok=sc_lex_file(&source,pp->intern,&diag,file,&tokens)&&!sc_diag_has_errors(&diag)&&
        tokens.len==2&&tokens.data[0].span.len==a+b;
      bool pp_number=!ok&&sc_lex_is_pp_number(text,a+b);
      if(ok||pp_number){
        ScToken lexed=ok?tokens.data[0]:(ScToken){.kind=SC_TOK_PP_NUMBER};
        *out=(ScPpToken){.token=lexed,.spelling=paste->spelling,
          .generated_spelling=sc_intern_n(pp->intern,text,a+b),
          .hide=sc_pp_intersect(pp,left.hide,right.hide)};
        out->token.span=span;out->token.has_leading_space=left.token.has_leading_space;}
      free(text);sc_srcmgr_destroy(&source);sc_tokvec_destroy(&tokens);
      return ok||pp_number||sc_pp_macro_error(pp,span,"'##' must produce a single valid token");});
    s=read_unit25("build/gd20/common/diag.i");
    p=locate(s,"FILE *out = diag->out;",1);
    EXPECT(FILE *out=diag->out;if(out==nullptr)return;);
    p=locate(s,"return diag->error_count > 0;",1);
    EXPECT(return diag->error_count>0;});
    s=read_unit25("build/gd20/common/span.i");
    p=locate(s,"sm->count = 0;",2);
    EXPECT(sm->count=0;sm->cap=8;sm->files=calloc(sm->cap,sizeof(ScSourceFile));
           if(sm->files==nullptr){sc_span_oom();}});
    p=locate(s,"if (path_copy == nullptr",1);
    EXPECT(if(path_copy==nullptr||buf_copy==nullptr){
        free(path_copy);free(buf_copy);sc_span_oom();}
      memcpy(path_copy,path,path_len+1);
      if(len>0){memcpy(buf_copy,content,len);}buf_copy[len]='\0';
      sm->files[id]=(ScSourceFile){.path=path_copy,.content=buf_copy,.len=len,.line_starts=nullptr,.line_count=0,};
      sc_build_line_index(&sm->files[id]);return id;});
    return true;
}
