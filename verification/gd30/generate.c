/* Source instrumentation for observations only. No hooks are linked into
   an ordinary compiler, the proof verifier or the frozen test. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char buffer[2000000];
static const char *cursor;
static void start(const char *name){
    FILE *f=fopen(name,"rb");
    if(!f)exit(2);
    size_t n=fread(buffer,1,sizeof buffer,f);
    if(!n||n>=sizeof buffer||memchr(buffer,0,n)||ferror(f)||fclose(f))exit(2);
    buffer[n]=0;cursor=buffer;
}
static void before(const char *at,const char *hook){
    const char *p=strstr(cursor,at);
    if(!p||strstr(p+1,at)){fprintf(stderr,"missing or ambiguous cut %s\n",at);exit(2);}
    fwrite(cursor,1,p-cursor,stdout);
    puts(hook);
    cursor=p;
}
int main(int argc,char **argv){
    if(argc!=2)return 2;
    if(!strcmp(argv[1],"route")){
        start("verification/gd29/route.c");
        before("static void full(bool pass)","#include \"totals.h\"");
    }else if(!strcmp(argv[1],"ordered")){
        start("verification/gd29/route.c");
        const char *p=strstr(buffer,"static void write_case(");
        const char *q=strstr(buffer,"static void full(");
        if(!p||!q||q<=p)return 2;
        fwrite(p,1,q-p,stdout);
        return ferror(stdout);
    }else if(!strcmp(argv[1],"trace")){
        start("src/front/pp.c");
        before("static bool sc_pp_paste(","#include \"events.h\"");
        before("    bool ok = sc_lex_file(&source","    enter_scan(pp, &source, &diag, file, text, a, b, left, right);");
        before("    free(text);","    selected_scan(pp, &tokens, &diag, ok, pp_number, out);");
        before("    return ok || pp_number","    retired_scan(pp, &source, &tokens, ok || pp_number, out);");
        before("    if (arg->expanded) return true;","    seen_arg(arg);");
        before("    arg->expanded = true;","    built_arg(arg,ok);");
        before("        const ScPpHide *hide = macro->function_like",
               "        schedule30(pp,input,&body,name,macro,closing_hide);");
        before("        ScPpToken item = input.data[--input.len];","        resume30(pp,&input,true);");
        before("            ok = sc_pp_expand_macro(pp, m, item, &input);",
               "            freeze30(pp,&input,m,item,out);");
        before("        } else {\n            sc_pp_push(out, item);",
               "            returned30(pp,&input,ok,out);");
        before("    free(input.data);","    resume30(pp,&input,false);");
    }else return 2;
    fputs(cursor,stdout);
    return ferror(stdout);
}
