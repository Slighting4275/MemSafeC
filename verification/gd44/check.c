#include "test_process.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "gd31/resource.h"
#include "gd36/linear.h"
#include "model.h"

static FILE *input;
static void reject(int code,const char *why) {
    fprintf(stderr,"GD44 reject\t%s\n",why);
    exit(code);
}
static void require(bool ok,const char *why) {
    if (!ok) reject(1,why);
}
static int next(void) {
    int c=fgetc(input);
    if (ferror(input)) reject(2,"I/O");
    return c;
}
static void literal(const char *s) {
    while (*s) if (next()!=*s++) reject(3,"syntax");
}
static unsigned number(int sep) {
    int c=next();
    if (c<'0' || c>'9') reject(3,"syntax");
    unsigned n=c-'0';
    while ((c=next())!=sep) {
        if (!n || c<'0' || c>'9' || n>999) reject(3,"syntax");
        n=10*n+(c-'0');
    }
    return n;
}
static void field(const char *name,unsigned id,const char *why) {
    literal(name);
    literal(" ");
    require(number(' ')==id,why);
}
#include "coverage.h"
#include "induction.h"
#include "transport.h"

static void bind(void) {
    const char *manifest="verification/gd37/source.sha256";
    const char expected[]="c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f  verification/gd37/source.sha256\n";
    Result r=run_command((const char *[]){"sha256sum",manifest,nullptr});
    if (r.status || r.err.size || r.out.size!=sizeof expected-1 ||
        memcmp(r.out.data,expected,sizeof expected-1)) reject(5,"binding");
    free_result(r);
    r=run_command((const char *[]){"sha256sum","--quiet","-c",manifest,nullptr});
    if (r.status || r.err.size || r.out.size) reject(5,"binding");
    free_result(r);
    coverage();
}
int main(int argc,char **argv) {
    if (argc<2 || argc>3) reject(2,"arguments");
    tightProof=argc==3 && !strcmp(argv[2],"--tight");
    renamedProof=argc==3 && !strcmp(argv[2],"--rename");
    input=fopen(argv[1],"rb");
    if (!input) reject(2,"I/O");
    literal("GD44/1\n");
    induction();
    callers();
    quote();
    positions();
    transport();
    literal("scope ");
    require(!number('\n'),"scope promotion");
    int c=next();
    if (c==EOF) reject(4,"missing end");
    if (c!='e') reject(3,"syntax");
    literal("nd\n");
    if (next()!=EOF) reject(3,"syntax");
    if (fclose(input)) reject(2,"I/O");
    bind();
    const char *mode=argc==2 ? "--all" : argv[2];
    bool all=tightProof || renamedProof || !strcmp(mode,"--all");
    bool buffer=!strcmp(mode,"--retirement"),fold=!strcmp(mode,"--fold");
    if (!all && !buffer && !fold && strcmp(mode,"--induction")) reject(87,"unsupported");
    if (all || buffer) puts("GD44 MSC-024 projected private\t363 364 388 389 390 391\tquery loans and release");
    if (all || fold) puts("GD44 MSC-024 projected fold\t502 561 462\tprivate destination and indexed handoff");
    if (!all && !buffer && !fold) puts("GD44 induction\tforward backward difference and forward recheck");
    if (all) puts("GD44 conditional\tpaired indices and quoted length\t03a open");
    return fflush(stdout)||ferror(stdout)?2:0;
}
