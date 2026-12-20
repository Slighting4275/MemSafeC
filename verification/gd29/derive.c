/* Emit a small proposal from the actual preprocessed operations. Also
   make a separate observation build with local checkpoints.
   The production object never includes these calls. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char buf[2000000];
static void load(const char *name){
    FILE *f=fopen(name,"rb");
    if(!f)exit(2);
    size_t n=fread(buf,1,sizeof buf,f);
    if(!n||n>=sizeof buf||ferror(f)||fclose(f)||memchr(buf,0,n))exit(2);
    buf[n]=0;
}
static char *point(const char *s){
    char *p=strstr(buf,s);
    if(!p||strstr(p+1,s)) {fprintf(stderr,"ambiguous checkpoint %s\n",s);exit(2);}
    return p;
}
static void proposal(void){
    load("build/gd20/front/pp.i");
    unsigned initial,scale,div;
    if(sscanf(point("size_t cap = tokens->cap"),"size_t cap = tokens->cap == 0 ? %u : tokens->cap * %u",&initial,&scale)!=2||
       sscanf(point("/ sizeof(ScPpToken) /"),"/ sizeof(ScPpToken) / %u",&div)!=1)exit(2);
    printf("vector %u %u %u\n",initial,scale,div);
    static const char *const inst[]={
        "tokens->len == tokens->cap","tokens->cap > (","size_t cap = tokens->cap",
        "realloc(tokens->data,","if (data == nullptr) abort();","tokens->data = data;",
        "tokens->cap = cap;","tokens->data[tokens->len++] = tok;",
        "ScPpTokens input = {};","sc_pp_push(&input, tokens[i - 1]);","while (input.len > 0 && ok)",
        "ScPpToken item = input.data[--input.len];","ok = sc_pp_expand_macro(pp, m, item, &input);",
        "sc_pp_push(out, item);","free(input.data);"
    };
    unsigned order[sizeof inst/sizeof *inst];
    for(unsigned i=0;i<sizeof order/sizeof *order;i++){
        unsigned j=i;
        while(j&&point(inst[order[j-1]])>point(inst[i])){order[j]=order[j-1];j--;}
        order[j]=i;
    }
    for(unsigned i=0;i<sizeof order/sizeof *order;i++)printf("%s\n",inst[order[i]]);
}
static void instrument(void){
    load("src/front/pp.c");
    static const struct { const char *before,*hook; } h[]={
        {"static void sc_pp_push(","#include \"events.h\""},
        {"    if (tokens->len == tokens->cap)","    checkpoint(tokens, tok, false);"},
        {"\n}\n\nstatic bool sc_pp_charge_expansion","    checkpoint(tokens, tok, true);"},
        {"    if (arg->expanded) return true;","    start29(raw,arg);"},
        {"    return ok;\n}\n\nstatic bool sc_pp_read_args","    end29(arg,ok);"},
        {"    for (size_t i = 0; i < count; ++i) free(args[i].expansion.data);","    retire29(args,count,ok);"}
    };
    const char *p=buf;
    for(unsigned i=0;i<sizeof h/sizeof *h;i++){
        const char *q=point(h[i].before);
        if(q<p)exit(2);
        printf("%.*s\n%s\n",(int)(q-p),p,h[i].hook);
        p=q;
    }
    fputs(p,stdout);
}
int main(int argc,char **argv){
    if(argc==1)proposal();
    else if(argc==2&&!strcmp(argv[1],"observe"))instrument();
    else return 2;
    return ferror(stdout)?2:0;
}
