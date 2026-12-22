#define _POSIX_C_SOURCE 200809L
#include "observed.inc"
#include <unistd.h>

/* Fresh production root loader, source, services and diagnostic sink per case.
 * These expectations exercise the observer independently of the TSV comparison. */
static void run(const char *label,const char *source,const char *expected,
                unsigned pastes,unsigned quotes) {
    example=label;
    char path[]="build/gd44/input.XXXXXX";
    int fd=mkstemp(path);
    EXPECT(fd>=0);
    FILE *input=fdopen(fd,"w"),*errors=tmpfile();
    EXPECT(input && errors && fputs(source,input)>=0 && !fclose(input));
    ScArena arena={};
    ScInterner table={};
    ScSourceManager manager={};
    ScDiagEngine diag={};
    ScTokenVec output={};
    sc_arena_init(&arena,64*1024);
    sc_intern_init(&table,&arena,256);
    sc_srcmgr_init(&manager);
    sc_diag_init(&diag,&manager,errors);
    sc_tokvec_init(&output);
    ScFileId file=sc_srcmgr_load_file(&manager,path);
    EXPECT(file==1 && !unlink(path));
    const ScSourceFile *root=sc_srcmgr_get(&manager,file);
    EXPECT(root && root->len==strlen(source) && !memcmp(root->content,source,root->len));
    printf("%s\tstart\t%zu\n",label,root->len);
    EXPECT(sc_preprocess_file(&arena,&manager,&table,&diag,file,nullptr,&output));
    EXPECT(!diag.error_count && !diag.recursion_depth && output.len &&
           output.data[output.len-1].kind==SC_TOK_EOF);
    unsigned tokens=(!strcmp(label,"A") || !strcmp(label,"B")) ? 4 :
        (!strcmp(label,"F") || !strcmp(label,"G") || !strcmp(label,"suspend")) ? 2 : 1;
    EXPECT(output.len==tokens+1);
    char result[128]={};
    size_t used=0;
    for (size_t j=0;j+1<output.len;j++) {
        ScToken t=output.data[j];
        EXPECT(t.kind==(quotes && !j ? SC_TOK_STR_LIT : SC_TOK_IDENT) && t.sym && t.sym<=table.count);
        int n=snprintf(result+used,sizeof result-used,"%s%s",j ? " " : "",sc_intern_str(&table,t.sym));
        EXPECT(n>=0 && (size_t)n<sizeof result-used &&
               (size_t)n==sc_intern_len(&table,t.sym)+(j!=0));
        used+=(size_t)n;
    }
    EXPECT(output.len>=2 && !strcmp(result,expected));
    if (quotes) EXPECT(output.data[0].kind==SC_TOK_STR_LIT &&
                       output.data[0].sym==trace.value[quotes-1].id);
    EXPECT(trace.created==pastes && trace.pastes==pastes && trace.count==quotes);
    if (!strcmp(label,"A") || !strcmp(label,"B")) {
        bool replacement=!strcmp(label,"B");
        const char *last=replacement ? strchr(source,'\n')-1 : strrchr(source,'u');
        EXPECT(*last=='u' && trace.last==(size_t)(last-source) && trace.origin==replacement);
    }
    if (quotes==2) EXPECT(trace.quote[0].id==trace.value[1].id &&
                          trace.quote[0].canonical==trace.value[1].canonical);
    printf("%s\tend\t%u\t%u\t%s\n",label,pastes,quotes,used ? result : "<empty>");
    memset(&trace,0,sizeof trace);
    sc_tokvec_destroy(&output);
    sc_srcmgr_destroy(&manager);
    sc_intern_destroy(&table);
    sc_arena_destroy(&arena);
    EXPECT(!fclose(errors));
}
#define K "#define K(x) x ## z\n"
#define S "#define S(x) #x\n"
#define V "#define V(...) #__VA_OPT__(#__VA_ARGS__)\n"
int main(void) {
    run("A","#define A K(u u u\n" K "A u)\n","u u u uz",1,0);
    run("B","#define A K(u u u u\n" K "A)\n","u u u uz",1,0);
    run("C",K "#define PASS(t) USE(t)\n#define USE(t) t ## q\nPASS(K(wid))\n","widzq",2,0);
    run("F",K "#define H(a,b) a b ## q\n#define F(t) H(K(wid),t)\nF(K(wid))\n","widz widzq",3,0);
    run("G",K "#define DUP(t) PAIR(t,t)\n#define PAIR(a,b) a b ## q\nDUP(K(wid))\n","widz widzq",2,0);
    run("empty",S "S()\n","",0,1);
    run("rescan",S "#define A(y) S(y)\nA(S(x))\n","\"x\"",0,2);
    run("child","#define I(x) x\n#define Q(x) I(#x)\nQ(x)\n","x",0,1);
    run("optional",V "V(x)\n","\"x\"",0,2);
    run("skip",V "V()\n","",0,1);
    run("marker","#define T(x,y) #x ## y\nT(x,)\n","x",0,1);
    run("suspend","#define P(a,b) a b\n" S "P(S(x),u)\n","x u",0,1);
    return fflush(stdout)||ferror(stdout);
}
