/* The base includes the GD30 scheduling and GD32 publication observers. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char buf[2000000];
static const char *p=buf;
static void splice(const char *cut,const char *before,const char *after){
    const char *q=strstr(p,cut);
    if(!q||strstr(q+1,cut)){fprintf(stderr,"ambiguous or missing %s\n",cut);exit(2);}
    fwrite(p,1,q-p,stdout);
    printf("%s%s%s",before,cut,after);
    p=q+strlen(cut);
}
int main(void){
    FILE *f=fopen("build/gd32/subject.inc","rb");
    if(!f||fread(buf,1,sizeof buf,f)>=sizeof buf||!feof(f)||ferror(f)||fclose(f))return 2;
    splice("    seen_arg(arg);","","\n    guard33(pp,arg,raw);");
    splice("    arg->expanded = true;","","\n    mark33(pp,arg,ok);");
    splice("    --input->len; /* '(' */","    take33(pp,input);\n","");
    splice("        ScPpToken current = input->data[--input->len];","        take33(pp,input);\n","");
    splice("                        after32(pp,out,w32);","","\n                        publish33(pp,arg,adjacent_paste,j,out);");
    splice("        for (size_t i = used; i > 0; --i) sc_pp_push(input, body.data[i - 1]);",
        "        plan33(pp,input,body.data,used);\n","\n        arrive33(pp,input);");
    splice("    for (size_t i = 0; i < count; ++i) free(args[i].expansion.data);",
        "    for(size_t k=0;k<count;k++) drop33(pp,args+k);\n","");
    splice("    for (size_t i = count; i > 0; --i) sc_pp_push(&input, tokens[i - 1]);",
        "    Frame33 frame; begin33(pp,&frame,&input,out,tokens,count);\n",
        "\n    arrive33(pp,&input);");
    splice("        ScPpToken item = input.data[--input.len];",
        "        take33(pp,&input);\n","\n        popped33(item);");
    splice("            freeze30(pp,&input,m,item,out);","            branch33(pp,item);\n","");
    splice("            returned30(pp,&input,ok,out);","","\n            return33(pp,ok);");
    splice("            sc_pp_push(out, item);","","\n            emit33(pp,out,item);");
    splice("    free(input.data);","    finish33(pp,ok);\n","");
    fputs(p,stdout);
    return ferror(stdout);
}
