/* Supplemental replay of the parameter and declaration storage rules.
   The subject and its predecessors are checked by offline-gd27. */
#include "gd27_source.c"
#include "front/ast.h"
static bool sources(void){
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"ScMacro macro = { .name = line[0].sym };",1);
    EXPECT(ScMacro macro={.name=line[0].sym};size_t pos=1;
        if(pos<count&&line[pos].kind==SC_TOK_LPAREN&&!line[pos].has_leading_space){
          macro.function_like=true;
          ScSymId *params=((ScSymId *)sc_arena_calloc_aligned((pp->arena),(count-pos),sizeof(ScSymId),alignof(ScSymId)));
          macro.params=params;++pos;
          if(pos<count&&line[pos].kind!=SC_TOK_RPAREN){
            for(;;){
              if(pos<count&&line[pos].kind==SC_TOK_ELLIPSIS){
                macro.variadic=true;++pos;break;}
              if(pos==count||!sc_pp_identifier(line[pos])||
                line[pos].sym==pp->va_args||line[pos].sym==pp->va_opt){
                return sc_pp_macro_error(pp,directive,"expected a macro parameter name or '...'");}
              for(size_t p=0;p<macro.param_count;++p){
                if(params[p]==line[pos].sym){
                  return sc_pp_macro_error(pp,line[pos].span,"duplicate macro parameter");}}
              params[macro.param_count++]=line[pos++].sym;
              if(pos==count||line[pos].kind!=SC_TOK_COMMA)break;
              ++pos;}}
          if(pos==count||line[pos++].kind!=SC_TOK_RPAREN){
            return sc_pp_macro_error(pp,directive,"expected ')' after macro parameters");}}
        macro.body=line+pos;macro.body_len=count-pos;
        if(macro.body_len!=0&&(line[pos].kind==SC_TOK_HASH2||line[count-1].kind==SC_TOK_HASH2)){
          return sc_pp_macro_error(pp,directive,"'##' requires tokens on both sides");}
        for(;pos<count;++pos){
          if(sc_pp_identifier(line[pos])&&(line[pos].sym==pp->va_args||line[pos].sym==pp->va_opt)&&
               !macro.variadic){
            return sc_pp_macro_error(pp,line[pos].span,"variadic substitution requires a variadic macro");}}
        sc_pp_define(pp,macro);return true;});
    s=read_unit25("build/gd20/front/parse.i");
    p=locate(s,"ScParam *np = realloc(params",1);
    EXPECT(ScParam *np=realloc(params,cap*sizeof(ScParam));
           if(np==nullptr)abort();params=np;}
           params[count++]=(ScParam){.name=pname,.type=pty,.span=pstart,};
           if(!sc_match(p,SC_TOK_COMMA))break;);
    p=locate(s,"ScDecl **nd = realloc(decls",1);
    EXPECT(ScDecl **nd=realloc(decls,cap*sizeof(ScDecl *));
       if(nd==nullptr)abort();decls=nd;}decls[count++]=d;});
    return true;
}
/* Homogeneous integer inequalities over 1,n,pos,k,j. Check
   postcondition composed with an affine update against an explicit
   nonnegative linear combination of preconditions. */
typedef struct {int c[5];} Inequality;
#define ROW(...) ((Inequality){{__VA_ARGS__}})
static bool step(Inequality goal,int pos,int k,Inequality a,Inequality b,int slack){
    if(slack<0)return false;
    goal.c[0]+=goal.c[2]*pos+goal.c[3]*k;
    for(int i=0;i<5;i++){
        if(goal.c[i]!=a.c[i]+b.c[i]+(!i?slack:0))return false;
    }
    return true;
}
static bool definition(unsigned defect){
    /* Caller only enters the body with n>=1. params[n-1] allocated
       for the full suffix, first possible write at pos=2 with k=0.
       At each head k<=pos-2. */
    Inequality remaining=ROW(0,1,-1),item=ROW(-1,1,-1),prior=ROW(-2,0,1,-1);
    Inequality old=ROW(-1,0,0,1,-1),zero=ROW(0);
    if(!step(prior,2,0,ROW(0,0,1,-1),zero,0))return false;
    if(!step(prior,1,defect==1?2:1,prior,zero,0)||
       !step(prior,1,0,prior,zero,1)||
       !step(remaining,1,0,item,zero,0))return false;
    /* k < n-1 and j<k entails j<n-1. */
    Inequality slot=ROW(-2,1,0,-1);
    if(!step(slot,0,0,prior,item,1)||
       !step(ROW(-2,1,0,0,-1),0,0,slot,old,1))return false;
    /* Param payload injection. Split on the chosen old key K and
       equality to the next identifier. Duplicate comparison rejects
       exactly the already occupied equal case. */
    for(unsigned bits=0;bits<4;bits++){
        bool stored=bits&1,equal=bits&2;
        if(stored&&equal&&defect!=2)continue;
        unsigned copies=(unsigned)stored+(unsigned)equal;
        if(copies!=(unsigned)(stored||equal))return false;
    }
    /* j<n-pos implies pos+j<n for arbitrary suffix and file
       position. Body zero publishes null, one past not read. */
    Inequality part=ROW(-1,1,-1,0,-1);
    if(!step(part,defect==3,0,part,zero,0))return false;
    /* k+variadic slots cannot exceed n. For the free chosen
       parameter j, actual j<k or j=k and variadic. */
    for(int v=0;v<2;v++){
        if(!step(ROW(-v,1,0,-1),0,0,prior,remaining,2-v))return false;
        if(!step(ROW(v-1,0,0,1,-1),0,0,old,zero,v))return false;
    }
    return true;
}
bool match_frontier(void){
    if(!sources()||!definition(0)||!directive_source()||!cuts27())return false;
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"static bool sc_pp_parent_active(",1);
    EXPECT(static bool sc_pp_parent_active(const bool *active_stack,uint32_t depth){
      for(uint32_t i=0;i<depth;++i){if(!active_stack[i])return false;}return true;});
    p=locate(s,"ScTokenVec raw = {};",1);
    EXPECT(ScTokenVec raw={};sc_tokvec_init(&raw);
      if(!sc_lex_file(pp->srcmgr,pp->intern,pp->diag,file_id,&raw)){
          sc_tokvec_destroy(&raw);return false;}
      bool active_stack[SC_PP_MAX_IF_DEPTH]={};
      bool taken_stack[SC_PP_MAX_IF_DEPTH]={};uint32_t if_depth=0;
      size_t i=0;bool ok=true;
      while(i<raw.len&&raw.data[i].kind!=SC_TOK_EOF){
        bool currently_active=sc_pp_parent_active(active_stack,if_depth);
        ScToken tok=raw.data[i];
        if(tok.kind==SC_TOK_HASH&&tok.at_bol){
          i++;size_t line_start=i;
          while(i<raw.len&&raw.data[i].kind!=SC_TOK_EOF&&!raw.data[i].at_bol){i++;}
          size_t line_end=i;
          if(line_start==line_end){continue;}
          ScToken dir=raw.data[line_start];
          const char *dir_name=(dir.kind==SC_TOK_IDENT||dir.kind==SC_TOK_KW_IF||
            dir.kind==SC_TOK_KW_ELSE)?sc_intern_str(pp->intern,dir.sym):"";);
    p=locate(s,"size_t start = i++;",1);
    EXPECT(size_t start=i++;
      while(i<raw.len&&raw.data[i].kind!=SC_TOK_EOF&&
          !(raw.data[i].kind==SC_TOK_HASH&&raw.data[i].at_bol))++i;
      if(currently_active&&!sc_pp_expand_source(pp,raw.data+start,i-start,out)){
        ok=false;break;}}
      if(ok&&if_depth>0){sc_diag_error(pp->diag,"SC0026",sc_span_make(file_id,0,1),
        "unterminated #if/#ifdef directive");ok=false;}
      sc_tokvec_destroy(&raw);return ok;});
    p=locate(s,"bool ok = sc_pp_process_file(&pp",1);
    EXPECT(bool ok=sc_pp_process_file(&pp,root_file,out_tokens);free(pp.macros);
      if(ok){ScToken eof={.kind=SC_TOK_EOF,.span=sc_span_make(root_file,0,0),};
        sc_tokvec_push(out_tokens,eof);}return ok;});
    p=locate(s,"static bool sc_pp_expand_source(",1);
    EXPECT(static bool sc_pp_expand_source(ScPpState *pp,const ScToken *raw,size_t count,ScTokenVec *out){
      while(count!=0&&(!sc_pp_identifier(*raw)||sc_pp_find_macro(pp,raw->sym)==nullptr)){
          ScPpToken token={.token=*raw++};
          if(!sc_pp_push_source_token(pp,out,&token))return false;
          --count;}
      if(count==0)return true;
      ScPpTokens expanded={};
      bool ok=sc_pp_expand_line(pp,raw,count,&expanded););
    s=read_unit25("build/gd20/common/intern.i");
    p=locate(s,"if (id == SC_SYM_NONE || id > intern->count)",2);
    EXPECT(if(id==SC_SYM_NONE||id>intern->count){return "";}return intern->entries[id].str;});
    s=read_unit25("build/gd20/front/parse.i");
    p=locate(s,"static ScToken sc_peek(",1);
    EXPECT(static ScToken sc_peek(const ScParser *p){
      if(p->pos>=p->len){return p->toks[p->len-1];}return p->toks[p->pos];});
    p=locate(s,"sc_check_source_tokens(intern, diag, tokens);",1);
    EXPECT(sc_check_source_tokens(intern,diag,tokens);
       if(sc_diag_has_errors(diag))return false;
       ScParser p={.arena=arena,.intern=intern,.diag=diag,.toks=tokens->data,.len=tokens->len,.pos=0,};
       ScDecl **decls=nullptr;size_t count=0;size_t cap=0;bool ok=true;
       while(sc_peek(&p).kind!=SC_TOK_EOF){size_t start=p.pos;);
    p=locate(s,"ScSymId *seen = nullptr;",1);
    EXPECT(ScSymId *seen=nullptr;size_t seen_count=0;
        for(size_t i=0;i<tokens->len;++i){
            const ScToken *t=&tokens->data[i];
            if(t->kind==SC_TOK_KW_UNSAFE){
                sc_diag_error(diag,"SC0241",t->span,"__unsafe is disabled; use checked operations");
                sc_diag_suggest_edit(diag,t->span,"Remove the retired __unsafe keyword","");
                continue;}
            if(t->kind!=SC_TOK_IDENT)continue;);
    p=locate(s,"free(seen);",1);
    EXPECT(free(seen);}bool sc_parse);
    p=locate(s,"if (p.local_tag_count >",1);
    EXPECT(if(p.local_tag_count>(18446744073709551615UL)-count)abort();
        out_tu->decl_count=count+p.local_tag_count;if(out_tu->decl_count>0){);
    p=locate(s,"out_tu->decls = nullptr;",1);
    EXPECT(out_tu->decls=nullptr;}free(decls);free(p.typedefs);return ok&&!sc_diag_has_errors(diag);});
    return SC_TOK_EOF!=SC_TOK_IDENT&&SC_TOK_EOF!=SC_TOK_KW_UNSAFE;
}
