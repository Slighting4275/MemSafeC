#include "gd30/source.c"
/* source30 -> source29 -> cuts27 binds the guards and the two call
   continuations. Match the remaining generator and the entire VA_OPT
   descent here, including the forbidden nested case. */
bool source31(void){
    unsigned builtin[2];
    if(!source30(builtin)||builtin[0]!=1||builtin[1]!=202311)return false;
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"size_t start = i;\n        bool stringify",1);
    EXPECT(size_t start=i;
        bool stringify=macro->function_like&&body[i].kind==SC_TOK_HASH;
        if(stringify&&++i==count)return sc_pp_macro_error(pp,call,"'#' requires a macro parameter");
        ScToken tok=body[i];
        ScPpToken replacement={.token=tok,.spelling=tok.span,.paste_operator=tok.kind==SC_TOK_HASH2};
        replacement.token.span=call;
        size_t p=sc_pp_macro_param(pp,macro,tok);
        if(macro->variadic&&sc_pp_identifier(tok)&&tok.sym==pp->va_opt){
            if(++i==count||body[i].kind!=SC_TOK_LPAREN){
                return sc_pp_macro_error(pp,call,"expected '(' after __VA_OPT__");}
            size_t first=i+1,depth=1;
            while(++i<count){
                if(body[i].kind==SC_TOK_LPAREN)++depth;
                if(body[i].kind==SC_TOK_RPAREN&&--depth==0)break;
                if(sc_pp_identifier(body[i])&&body[i].sym==pp->va_opt){
                    return sc_pp_macro_error(pp,call,"__VA_OPT__ cannot contain another __VA_OPT__");}}
            if(i==count)return sc_pp_macro_error(pp,call,"unterminated __VA_OPT__");
            ScMacroArg *variadic=&args[macro->param_count];);
    p=locate(s,"} else if (stringify) {",1);
    EXPECT(}else if(stringify){return sc_pp_macro_error(pp,call,"'#' requires a macro parameter");}
        replacement.token.has_leading_space=body[start].has_leading_space;
        if(!sc_pp_add_replacement(pp,out,replacement))return false;}return true;});
    p=locate(s,"if (strcmp(dir_name, \"ifdef\")",1);
    EXPECT(if(strcmp(dir_name,"ifdef")==0||strcmp(dir_name,"ifndef")==0){
        if(if_depth>=SC_PP_MAX_IF_DEPTH){
           sc_diag_error(pp->diag,"SC0021",dir.span,"#if nesting too deep");ok=false;break;}
        bool cond=false;
        if(currently_active&&line_start+1<line_end){
            ScToken id_tok=raw.data[line_start+1];
            bool is_def=sc_pp_find_macro(pp,id_tok.sym)!=nullptr;
            cond=(dir_name[2]=='n')?!is_def:is_def;}
        active_stack[if_depth]=currently_active&&cond;
        taken_stack[if_depth]=cond;
        if_depth++;}else if(strcmp(dir_name,"if")==0){);
    return true;
}
