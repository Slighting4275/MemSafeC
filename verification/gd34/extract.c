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
    splice("static void sc_pp_push(","static void grown34(const ScPpTokens *);\n","");
    splice("        tokens->cap = cap;","","\n        grown34(tokens);");
    splice("static const ScPpHide *sc_pp_hide(",
        "static void remember_hide33(const ScArena *, const ScPpHide *);\n","");
    splice("    ScPpHide *entry = sc_arena_alloc(pp->arena, ScPpHide);\n"
           "    *entry = (ScPpHide){ .name = name, .next = hide };",
        "","\n    remember_hide33(pp->arena,entry);");
    splice("    seen_arg(arg);","","\n    guard33(pp,arg,raw);");
    splice("    arg->expanded = true;","","\n    mark33(pp,arg,ok);");
    splice("    --input->len; /* '(' */","    take33(pp,input);\n","");
    splice("        ScPpToken current = input->data[--input->len];","        take33(pp,input);\n","");
    splice("                free(optional.data);","                retire34(pp,&optional,4);\n","");
    splice("            free(optional.data);","            retire34(pp,&optional,4);\n","");
    splice("                        after32(pp,out,w32);","","\n                        publish33(pp,arg,adjacent_paste,j,out);");
    splice("    const ScPpHide *closing_hide = nullptr;","",
        "\n    Scope34 scope; open34(&scope,args,count,&raw,&body,name);");
    splice("            ScPpToken sub = body.data[i];","",
        "\n            Node33 *prior34=nodes33; const ScPpHide *before34=sub.hide;");
    splice("            gap = false;\n        }",
        "            union34(pp,prior34,hide,before34,sub.hide);\n","");
    splice("        for (size_t i = used; i > 0; --i) sc_pp_push(input, body.data[i - 1]);",
        "        plan33(pp,input,body.data,used);\n","\n        arrive33(pp,input);");
    splice("    printf(\"dispose %d %zu\\n\",ok,count);","",
        "\n    check_survivors33(pp);\n    checkall33(pp);\n"
        "    for(size_t k=0;k<count;k++) drop33(pp,args+k);");
    splice("free(args[i].expansion.data);",
        "{\n        scope.first=i+1; retire34(pp,&args[i].expansion,0);\n        ","\n    }");
    splice("    free(args);","    retire34(pp,nullptr,1);\n    scope.args=nullptr;\n","");
    splice("    free(raw.data);","    retire34(pp,&raw,2);\n","");
    splice("    free(body.data);","    retire34(pp,&body,3);\n","\n    scope34=scope.up;");
    splice("    for (size_t i = count; i > 0; --i) sc_pp_push(&input, tokens[i - 1]);",
        "    Frame33 frame; begin33(pp,&frame,&input,out,tokens,count);\n",
        "\n    arrive33(pp,&input);");
    splice("        ScPpToken item = input.data[--input.len];",
        "        take33(pp,&input);\n","\n        popped33(item);");
    splice("            freeze30(pp,&input,m,item,out);","            branch33(pp,item);\n","");
    splice("            returned30(pp,&input,ok,out);","","\n            return33(pp,ok);");
    splice("            sc_pp_push(out, item);","","\n            emit33(pp,out,item);");
    splice("    free(input.data);","    finish33(pp,ok);\n    retire34(pp,&input,5);\n","");
    splice("    free(source.data);","    retire34(pp,&source,6);\n","");
    splice("static bool sc_pp_expand_source(","","");
    splice("    free(expanded.data);\n    return ok;\n}\n\ntypedef struct ScPpValue",
           "    retire34(pp,&expanded,7);\n","");
    splice("        .defined = sc_intern(intern, \"defined\"),","#ifndef ORDER34\n","");
    splice("        .va_opt = sc_intern(intern, \"__VA_OPT__\"),","","\n#endif");
    splice("    sc_pp_define_int(&pp, \"__SAFEC23__\", 1);",
        "#ifdef ORDER34\n    ScSymId *fields[]={&pp.defined,&pp.va_args,&pp.va_opt};\n"
        "    const char *names[]={\"defined\",\"__VA_ARGS__\",\"__VA_OPT__\"};\n"
        "    for(unsigned i=0;i<3;i++){\n        unsigned k=(unsigned)(chosen[i]-'A');\n"
        "        CHECK(k<3);*fields[k]=sc_intern(intern,names[k]);CHECK(*fields[k]==i+1);\n    }\n#endif\n","");
    fputs(p,stdout);
    return ferror(stdout);
}
