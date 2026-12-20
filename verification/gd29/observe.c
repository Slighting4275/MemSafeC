#include <stdint.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
static size_t deny_at=SIZE_MAX;
static bool inject,refused;
static void *reserve29(void *p,size_t n);
[[noreturn]] static void stopped29(void);
#define realloc reserve29
#define abort stopped29
#include "trace.inc"
#undef abort
#undef realloc
#include "tools/bindgen.h"
static void *reserve29(void *p,size_t n){
    if(!inject||!watch.pending||deny_at!=watch.committed)return realloc(p,n);
    ASSERT29(watch.slot&&watch.slot->expansion.data==p&&watch.cap==deny_at);
    ASSERT29(n==sizeof(ScPpToken)*(deny_at?deny_at*2:16));
    refused=true;
    return nullptr;
}
[[noreturn]] static void stopped29(void){
    if(!refused||!watch.pending||watch.returned||watch.released||watch.slot->expanded)_Exit(13);
    ScPpTokens *v=&watch.slot->expansion;
    if(v->len!=deny_at||v->cap!=deny_at)_Exit(14);
    for(size_t i=0;i<v->len;i++)inspect29(v->data[i],i);
    _Exit(77);
}
static void trial(size_t pairs,bool fail,bool condition,bool variadic){
    const char *name="build/gd29/argument.h";
    FILE *f=fopen(name,"wb");ASSERT29(f);
    fputs("#define ID(y) y\n#define TWO(a,b) a\n#define PICK(",f);
    fputs(variadic?"...) ":"x) ",f);
    if(!condition)fputs("int chosen(void) { return ",f);
    const char *use=variadic?"__VA_OPT__(__VA_ARGS__)":"x";
    fprintf(f,"((0 %s) == (0 %s))%s\n%sPICK(",use,use,condition?"":"; }",condition?"#if ":"");
    for(size_t i=1;i<=pairs;i++){
        if(i%3)fprintf(f," + %zu",i);
        else fprintf(f," ID(+ %zu)",i);
    }
    if(fail&&pairs==17){
        for(unsigned j=0;j<130;j++)fputs(" ID(",f);
        fputs("77",f);
        for(unsigned j=0;j<130;j++)fputc(')',f);
    }else if(fail)fputs(" ID(TWO(1))",f);
    fputs(")\n",f);
    if(condition)fputs("int chosen(void);\n#else\n#error wrong\n#endif\n",f);
    ASSERT29(!ferror(f)&&!fclose(f));
    memset(&watch,0,sizeof watch);
    watch.slot=nullptr;
    watch.pairs=pairs;watch.fail=fail;
    f=tmpfile();ASSERT29(f);
    bool result=sc_run_bindgen(name,f);
    ASSERT29(result!=fail&&watch.released&&!watch.slot&&(!fail?watch.hits>0:!watch.hits));
    ASSERT29(!fflush(f)&&!fseek(f,0,SEEK_SET));
    char text[1024]={};
    size_t n=fread(text,1,sizeof text-1,f);
    ASSERT29(!ferror(f)&&feof(f)&&!fclose(f));
    ASSERT29(fail?n==0:strstr(text," chosen(void);")!=nullptr);
    printf("trace\t%s\t%s\t%s\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\n",
        condition?"if":"line",variadic?"optional":"direct",fail?"partial":"complete",
        watch.raw,watch.committed,watch.cap,watch.epochs,watch.events,watch.hits);
}
int main(void){
    for(unsigned i=0;i<2;i++){
        pid_t pid=fork();ASSERT29(pid>=0);
        if(!pid){
            inject=true;deny_at=i?16:0;
            trial(9,false,i!=0,false);
            _Exit(15);
        }
        int status=0;
        ASSERT29(waitpid(pid,&status,0)==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==77);
        printf("terminal\t%u committed\tnull realloc before mark\n",16*i);
    }
    static const size_t size[]={0,1,7,8,9,16,17,32,33,64,65};
    for(unsigned k=0;k<8;k++)for(size_t j=0;j<sizeof size/sizeof *size;j++)
        trial(size[j],k&1,k&2,k&4);
    ASSERT29(!remove("build/gd29/argument.h"));
    ScPpTokens v={};
    for(unsigned j=0;j<16;j++)sc_pp_push(&v,(ScPpToken){.token={.kind=SC_TOK_INT_LIT,.int_val=j}});
    for(unsigned j=0;j<129;j++)sc_pp_push(&v,v.data[j]);
    for(unsigned j=0;j<145;j++)ASSERT29(v.data[j].token.int_val==j%16);
    free(v.data);
    puts("observations\t88 real caller traces\t129 captured self-appends");
    return ferror(stdout)?1:0;
}
