/* Extend the frozen GD30 observation unit, without changing the
   preprocessed translation units consumed by the rule checker. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char buf[2000000];
static const char *p;
static void before31(const char *s,const char *add){
    const char *q=strstr(p,s);
    if(!q||strstr(q+1,s)){fprintf(stderr,"observer cut %s\n",s);exit(2);}
    fwrite(p,1,q-p,stdout);puts(add);p=q;
}
int main(void){
    FILE *f=fopen("build/gd30/trace.inc","rb");
    if(!f||fread(buf,1,sizeof buf,f)>=sizeof buf||!feof(f)||ferror(f)||fclose(f))return 2;
    p=buf;
    before31("static bool sc_pp_add_replacement(","static void record31(ScPpState *,char,const ScPpTokens *,size_t,size_t);");
    before31("    return true;\n}\n\nstatic bool sc_pp_hidden","    record31(pp,'A',out,0,0);");
    before31("    size_t used = 0;\n    for (size_t i = 0; i < tokens->len;",
             "    record31(pp,'F',tokens,0,0);");
    before31("        if (current.paste_operator)","        record31(pp,'I',tokens,used,i);");
    before31("            if (!sc_pp_paste(pp,","            record31(pp,'P',tokens,used,i);");
    before31("    tokens->len = used;","    record31(pp,'E',tokens,used,tokens->len);");
    before31("        resume30(pp,&input,true);","        if(pending30)record31(pp,'R',&input,0,input.len-1);");
    before31("        ScToken tok = item.token;","        if(item.generated_spelling)record31(pp,'U',&(ScPpTokens){&item,1,1},0,0);");
    fputs(p,stdout);
    return ferror(stdout);
}
