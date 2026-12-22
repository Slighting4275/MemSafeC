/* Read the candidate in order. There is no search, observer log or default
 * value for a missing premise. Accepted rows denote equations, not traces. */
#include "test_process.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "gd31/resource.h"
#include "gd36/linear.h"
#include "front/token.h"

static FILE *candidate;
static unsigned line43;
static void need43(bool ok,const char *reason) {
    if (!ok) {
        fprintf(stderr,"GD43 reject\t%u\t%s\n",line43,reason);
        exit(1);
    }
}
static void malformed43(void) {
    if (ferror(candidate)) { fputs("GD43 proof I/O failure\n",stderr); exit(2); }
    fprintf(stderr,"GD43 malformed\t%u\n",line43);
    exit(3);
}
static void exact43(const char *word) {
    while (*word) if (fgetc(candidate)!=*word++) malformed43();
}
static unsigned number43(void) {
    int c=fgetc(candidate);
    if (c<'0'||c>'9') malformed43();
    unsigned n=(unsigned)(c-'0');
    while ((c=fgetc(candidate))!='\n') {
        if (c<'0'||c>'9'||!n||n>999) malformed43();
        n=n*10+(unsigned)(c-'0');
    }
    return n;
}
static unsigned take43(const char *key) {
    ++line43;
    exact43(key);
    exact43(" ");
    return number43();
}
static void value43(const char *key,unsigned v) {
    need43(take43(key)==v,key);
}
/* Six base-ten digits so that only small coefficients
 * ever enter linear.h. */
static Linear term43(const char *key) {
    ++line43;
    exact43(key);
    exact43(" ");
    Linear l={};
    for (unsigned i=0;i<6;i++) {
        int c=fgetc(candidate);
        if (c<'0'||c>'9') malformed43();
        l.a[i]=c-'0';
    }
    exact43("\n");
    return l;
}
static void prove43(const char *key,Linear rhs) {
    need43(equal(term43(key),rhs),key);
}
static bool run43(const char *const argv[]) {
    Result r=run_command(argv);
    bool ok=r.status==0 && r.err.size==0;
    free_result(r);
    return ok;
}
static void bound43(bool ok) {
    if (!ok) { fputs("GD43 invalid source binding\n",stderr); exit(5); }
}
#include "ports.h"
#include "pending.h"
#include "world.h"
#include "closure.h"
#include "family.h"

int main(int argc,char **argv) {
    if (argc<2 || argc>3) return 2;
    candidate=fopen(argv[1],"rb");
    if (!candidate) { fputs("GD43 proof I/O failure\n",stderr); return 2; }
    line43=1;
    exact43("GD43/1\n");
    ++line43;
    exact43("source ");
    const char *digest="c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f";
    bool match=true;
    for (size_t j=0;j<64;j++) {
        int c=fgetc(candidate);
        if (c<=0 || !strchr("0123456789abcdef",c)) malformed43();
        match&=c==digest[j];
    }
    exact43("\n");
    bound43(match);
    unsigned pending=origins43();
    unsigned direct=direct43();
    scheduling43();
    read_args43();
    World43 world=world43();
    unsigned covered=closure43(world);
    discriminator43();
    family43();
    ++line43;
    int first=fgetc(candidate);
    if (first==EOF && !ferror(candidate)) { fputs("GD43 missing end\n",stderr); return 4; }
    if (first!='e') malformed43();
    exact43("nd\n");
    if (fgetc(candidate)!=EOF||ferror(candidate)) malformed43();
    if (fclose(candidate)) return 2;
    Result manifest=run_command((const char *[]){"sha256sum","verification/gd37/source.sha256",nullptr});
    bound43(!manifest.status && !manifest.err.size && !strncmp(manifest.out.data,digest,64));
    free_result(manifest);
    bound43(run43((const char *[]){"sha256sum","--quiet","-c","verification/gd37/source.sha256",nullptr}));
    bound43(run43((const char *[]){"build/tests/gd42_check","build/gd42/service.cert","--restricted",nullptr}));
    const char *mode=argc==3?argv[2]:"--restricted";
    Leaves43 leaves=evidence43(pending,direct,covered);
    if (!strcmp(mode,"--original")) return demand43(&leaves,pending,required43(Reading)|Lent,false);
    if (!strcmp(mode,"--direct")) return demand43(&leaves,pending,History|HeadClass,false);
    if (!strcmp(mode,"--restricted")) {
        need43(!missing43(&leaves,required43(Reading)|Lent,true),"conditional-coverage");
        need43(!missing43(&leaves,History|HeadClass,false),"direct-coverage");
        puts("GD43 conditional\t590 579 425 445 408 520\tcurrent carrier and compatible service steps");
        puts("GD43 restricted\tmixed body and suffix\tarbitrary occurrence through raw selection");
    } else if (!strcmp(mode,"--origins")) printf("GD43 origins\tconstructor mask upper bound\t%u\n",pending);
    else if (!strcmp(mode,"--inductive")) return demand43(&leaves,pending,required43(Reading)|Lent,true);
    else { fputs("GD43 unsupported demand\n",stderr); return 87; }
    return fflush(stdout)||ferror(stdout)?2:0;
}
