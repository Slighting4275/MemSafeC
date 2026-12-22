#define _POSIX_C_SOURCE 200809L
#include "observed.inc"
#include <unistd.h>

/* Exercise the production file loader and preprocessor. The optional
 * trailing directive is lexed before expansion, increasing the interner
 * count without shifting the invocation or adding a pending token. */
static void run(const char *label, const char *text, unsigned pad, unsigned attempts,
                const char *result, const char *error) {
    example = label;
    issued = scans = nodes = 0;
    char path[] = "build/gd42/input.XXXXXX";
    int fd = mkstemp(path);
    EXPECT(fd >= 0);
    FILE *input = fdopen(fd,"w"), *errors = tmpfile();
    EXPECT(input && errors && fputs(text,input) >= 0);
    if (pad) {
        EXPECT(fputs("#define PAD",input) >= 0);
        for (unsigned i = 0; i < pad; i++) EXPECT(fprintf(input," p%u",i) > 0);
        EXPECT(fputc('\n',input) != EOF);
    }
    EXPECT(!fclose(input));

    ScArena arena = {};
    ScInterner table = {};
    ScSourceManager manager = {};
    ScDiagEngine diag = {};
    ScTokenVec output = {};
    sc_arena_init(&arena,64*1024);
    sc_intern_init(&table,&arena,256);
    sc_srcmgr_init(&manager);
    sc_diag_init(&diag,&manager,errors);
    sc_tokvec_init(&output);
    ScFileId file = sc_srcmgr_load_file(&manager,path);
    EXPECT(file == 1);
    bool ok = sc_preprocess_file(&arena,&manager,&table,&diag,file,nullptr,&output);
    EXPECT(!depth && !diag.recursion_depth && scans == attempts);
    EXPECT(ok == !error && diag.error_count == (error ? 1u : 0u));
    inverse42(&table);
    if (error) {
        char message[256];
        EXPECT(!fseek(errors,0,SEEK_SET) && fgets(message,sizeof message,errors) && !strcmp(message,error));
    } else {
        EXPECT(output.len && output.data[output.len-1].kind == SC_TOK_EOF);
    }
    /* On failure this is the prefix already delivered to the final
     * ScTokenVec, separate from the cache prefix logged at 416. */
    char delivered[256] = {};
    size_t used = 0;
    for (size_t i = 0; i < output.len-(size_t)ok; i++) {
        ScToken t = output.data[i];
        EXPECT((t.kind == SC_TOK_IDENT || t.kind == SC_TOK_STR_LIT) && t.sym && t.sym <= issued);
        const char *quote = t.kind == SC_TOK_STR_LIT ? "\"" : "";
        int added = snprintf(delivered+used,sizeof delivered-used,"%s%s%s%s",
                             i ? " " : "",quote,history[t.sym].bytes,quote);
        EXPECT(added > 0 && (size_t)added < sizeof delivered-used);
        used += (size_t)added;
    }
    EXPECT(!strcmp(delivered,result));
    printf("%s\t%s\t%u\t%u\t%s\n",example,ok ? "success" : "failure",scans,issued,delivered[0]?delivered:"-");
    memset(&history,0,sizeof history);
    memset(&scan,0,sizeof scan);
    memset(&hides,0,sizeof hides);
    sc_tokvec_destroy(&output);
    sc_srcmgr_destroy(&manager);
    sc_intern_destroy(&table);
    sc_arena_destroy(&arena);
    EXPECT(!fclose(errors) && !unlink(path));
}

#define M "#define M(a) a\n"
#define K "#define K(x) x ## z\n"
#define NESTED M K "M(K(wid))\n"
#define B "#define M(a) B(a,K(foo))\n#define B(a,b) b a ## t\n" K "M(K(wid))\n"
#define P "#define P(a,b) a b\n"
#define PREFIX "u u u u u u u u u u u u u u u u "
#define INVALID "error[SC0029]: invalid numeric literal after preprocessing\n"
#define BAD_PASTE "error[SC0029]: '##' must produce a single valid token\n"

int main(void) {
    run("nested",NESTED,0,1,"widz",nullptr);
    run("lexical",M K "M(widz)\n",0,0,"widz",nullptr);
    run("later",M K "M(K)(wid)\n",0,1,"widz",nullptr);
    run("existing",NESTED "#define PAD widz\n",0,1,"widz",nullptr);
    run("entries",NESTED,242,1,"widz",nullptr);
    run("rehash-hit",NESTED,344,1,"widz",nullptr);
    run("rehash-miss",NESTED,345,1,"widz",nullptr);
    run("rescan",M K "#define widz result\nM(K(wid))\n",0,1,"result",nullptr);
    run("two-loans","#define F0(a) a\n#define F1(b) b\n" K "F0(F1(K(wid)))\n",0,1,"widz",nullptr);
    run("repeat","#define M(a) a a\n" K "M(K(wid))\n",0,1,"widz widz",nullptr);
    run("cache-grow",M K "M(" PREFIX "K(wid))\n",0,1,PREFIX "widz",nullptr);
    run("raw-read",B,0,3,"fooz widzt",nullptr);
    run("raw-entries",B,237,3,"fooz widzt",nullptr);
    run("raw-rehash",B,339,3,"fooz widzt",nullptr);
    run("partial",M K "M(start K(+))\n",345,1,"",BAD_PASTE);
    run("generated-prefix",M K "M(K(wid) K(+))\n",0,2,"",BAD_PASTE);
    EXPECT(failed_prefix_checks == 1);
    run("empty-failure",M K "M(K(+))\n",0,1,"",BAD_PASTE);
    run("fallback",M "#define K(x) x ## 8\nM(K(0))\n",0,1,"",INVALID);
    run("pp-number",P K "P(K(1),u)\n",0,1,"",INVALID);
    run("stringize",P "#define S(a) #a\nP(S(x),u)\n",0,0,"\"x\" u",nullptr);
    return fflush(stdout) || ferror(stdout);
}
