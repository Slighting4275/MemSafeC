#define _POSIX_C_SOURCE 200809L
#include "observed.inc"
#include <unistd.h>
static void run(const char *text,const char *last,size_t max,size_t total,size_t failed,size_t zero) {
    char name[]="build/gd41/input.XXXXXX";
    int fd=mkstemp(name);
    EXPECT(fd>=0);
    FILE *input=fdopen(fd,"w"),*errors=tmpfile();
    EXPECT(input && errors && fputs(text,input)>=0 && !fclose(input));
    ScArena arena={};
    ScInterner intern={};
    ScSourceManager sources={};
    ScDiagEngine diag={};
    ScTokenVec v={};
    sc_arena_init(&arena,64*1024);
    sc_intern_init(&intern,&arena,256);
    sc_srcmgr_init(&sources);
    sc_diag_init(&diag,&sources,errors);
    sc_tokvec_init(&v);
    ScFileId file=sc_srcmgr_load_file(&sources,name);
    EXPECT(file!=SC_FILE_NONE);
    peak=calls=partial=retired=empty=0;
    bool ok=sc_preprocess_file(&arena,&sources,&intern,&diag,file,nullptr,&v);
    EXPECT(ok==!!last && ok!=sc_diag_has_errors(&diag));
    if (last) {
        size_t before=!strcmp(last,"widget")?1:!strcmp(last,"wid")?2:!strcmp(last,"wiiidz")?34:0;
        EXPECT(v.len==before+2 && v.data[before+1].kind==SC_TOK_EOF &&
            v.data[before].kind==SC_TOK_IDENT && !strcmp(sc_intern_str(&intern,v.data[before].sym),last));
        for (size_t i=0;i<before;i++) {
            ScToken tok=v.data[i];
            if (before==34 && i>=32) EXPECT(tok.kind==SC_TOK_STAR);
            else if (before==2 && i==1) EXPECT(tok.kind==SC_TOK_PLUS);
            else EXPECT(tok.kind==SC_TOK_IDENT &&
                !strcmp(sc_intern_str(&intern,tok.sym),before==1?"widget":before==2?"K":"u"));
        }
    } else {
        char msg[256];
        const char *expected=failed==1?"error[SC0029]: '##' must produce a single valid token\n":
            "error[SC0029]: wrong number of macro arguments\n";
        EXPECT(diag.error_count==1 && !fseek(errors,0,SEEK_SET) && fgets(msg,sizeof msg,errors) &&
               !strcmp(msg,expected));
    }
    EXPECT(!depth && peak==max && calls==total && retired==total && partial==failed && empty==zero);
    printf("observed %s %zu %zu %zu %zu\n",last?last:"error",max,total,failed,zero);
    sc_tokvec_destroy(&v);
    sc_srcmgr_destroy(&sources);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    EXPECT(!fclose(errors) && !unlink(name));
}
#define M "#define M(a) a\n"
#define J "#define J(b) b\n"
#define K "#define K(x) x ## z\n"
#define U "u u u u u u u u u u u u u u u u "
int main(void) {
    EXPECT(sizeof(ScMacroArg)==48 && offsetof(ScMacroArg,expansion)==16 &&
           offsetof(ScMacroArg,expanded)==40 && sizeof(ScPpToken)==88);
    run(M "#define J(b) K\n" K "M(J(u))(wid)\n","widz",1,1,0,0);
    run(M J K "M(J(K))(wid)\n","widz",2,2,0,0);
    run("#define F0(a) a\n#define F1(a) a\n#define F2(a) a\n" K
        "F0(F1(F2(K)))(wid)\n","widz",3,3,0,0);
    run(M J K "M(" U U "J(K))(**  wiiid)\n","wiiidz",2,2,0,0);
    run(M J K "M(" U "u J(u,v))(wid)\n",nullptr,1,1,17,0);
    run(M J K "M(J(u,v))(wid)\n",nullptr,1,1,0,0);
    run(M J "M(J()) tail\n","tail",2,2,0,2);
    run("#define M(a) a a\n" J "M(J(widget))\n","widget",2,2,0,0);
    run(M "#define J(b,c,d) K\n" K "M(J(,(u,v),))(wid)\n","widz",1,1,0,0);
    run(M "#define O K\n" K "M(O) + wid\n","wid",1,1,0,0);
    run(M "#define J(x) x ## y\nM(start J(+))\n",nullptr,1,1,1,0);
    return fflush(stdout) || ferror(stdout);
}
