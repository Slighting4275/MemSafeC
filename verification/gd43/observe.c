#define _POSIX_C_SOURCE 200809L
#include "observed.inc"
#include <unistd.h>

/* Fresh production root loader, source, services and diagnostic sink per case.
 * These expectations exercise the observer independently of the TSV comparison. */
static void run(const char *label,const char *source,const char *expected,
                unsigned pastes,unsigned loans,unsigned generated,unsigned pairs,unsigned moves) {
    example=label;
    char path[]="build/gd43/input.XXXXXX";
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
    EXPECT(!diag.error_count && !diag.recursion_depth && !trace.depth && output.len &&
           output.data[output.len-1].kind==SC_TOK_EOF);
    char result[128]={};
    size_t used=0;
    for (size_t j=0;j+1<output.len;j++) {
        ScToken t=output.data[j];
        EXPECT(t.kind==SC_TOK_IDENT && t.sym && t.sym<=table.count);
        int n=snprintf(result+used,sizeof result-used,"%s%s",j ? " " : "",sc_intern_str(&table,t.sym));
        EXPECT(n>0 && (size_t)n<sizeof result-used);
        used+=(size_t)n;
    }
    EXPECT(!strcmp(result,expected));
    EXPECT(trace.pastes==pastes && trace.loans==loans && trace.expansions==loans+1 &&
           trace.generated==generated && trace.pairs==pairs);
    EXPECT(trace.stack_moves==moves && trace.raw_moves==(moves!=0));
    printf("%s\tend\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%s\n",
           label,table.count,trace.macros,trace.loans,trace.pastes,trace.generated,
           trace.pairs,trace.stack_moves,trace.raw_moves,result);
    memset(&trace,0,sizeof trace);
    sc_tokvec_destroy(&output);
    sc_srcmgr_destroy(&manager);
    sc_intern_destroy(&table);
    sc_arena_destroy(&arena);
    EXPECT(!fclose(errors));
}

#define K "#define K(x) x ## z\n"
#define PASS "#define PASS(t) USE(t)\n"
#define USE "#define USE(t) t ## q\n"
#define CALL "PASS(K(wid))\n"
#define PAIR "#define PAIR(a,b) a b ## q\n"
#define EIGHT "widz widz widz widz widz widz widz widz "
#define TEN "u u u u u u u u u u"

int main(void) {
    run("A",USE "USE(widz)\n","widzq",1,0,0,0,0);
    run("B","#define M(a) a\n" K "M(K(wid))\n","widz",1,1,0,0,0);
    run("C",K PASS USE CALL,"widzq",2,1,1,0,0);
    run("D",K PASS "#define USE(t) widzq\n" CALL,"widzq",1,1,1,0,0);
    run("E",K PASS "#define USE(t) t\n" CALL,"widz",1,2,1,0,0);
    run("F",K "#define H(a,b) a b ## q\n#define F(t) H(K(wid),t)\nF(K(wid))\n",
        "widz widzq",3,2,1,0,0);
    run("G",K "#define DUP(t) PAIR(t,t)\n" PAIR "DUP(K(wid))\n",
        "widz widzq",2,2,2,1,0);
    run("H",K PAIR "PAIR(K(wid),widz)\n","widz widzq",2,1,0,0,0);
    run("I",K PASS USE "#define widzq result\n" CALL,"result",2,1,1,0,0);
    run("J","#define M(a) B(a a a a a a a a a a a a a a a a a)\n#define B(x) x ## t\n"
        K "M(K(wid))\n",EIGHT EIGHT "widzt",2,1,17,136,1);
    run("L","#define A K(" TEN " " TEN " " TEN "\n" K "A u)",
        TEN " " TEN " " TEN " uz",1,0,0,0,2);
    return fflush(stdout) || ferror(stdout);
}
