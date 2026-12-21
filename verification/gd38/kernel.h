/* GD38 independent reader. Stable, pinned C inputs during replay, as for GD37.
 * Accepted affine rows are functions, never examples of token positions. */
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "test_process.h"
#include "common/span.h"
#include "gd26_wire.h"
#include "gd31/resource.h"
#include "gd31/frames.h"
#include "gd36/linear.h"

static FILE *proof;
static const char *rule;
static unsigned row;
static void check(bool ok) {
    if (!ok) {
        if (!proof || ferror(proof)) { fputs(PROOF_NAME " proof I/O failure\n",stderr); exit(2); }
        fprintf(stderr,PROOF_NAME " reject\t%u\t%s\n",row,rule);
        exit(1);
    }
}
static void literal(const char *p) {
    while (*p) check(fgetc(proof)==*p++);
}
static void begin(const char *label) {
    rule=label;
    row++;
    literal(label);
}
static unsigned number(void) {
    literal(" ");
    int c=fgetc(proof);
    check(c>='0' && c<='9');
    unsigned n=(unsigned)(c-'0');
    for (;;) {
        c=fgetc(proof);
        if (c<'0' || c>'9') {
            check(ungetc(c,proof)!=EOF);
            return n;
        }
        check(n && n<1000);
        n=n*10+(unsigned)(c-'0');
    }
}
static Linear read_term(const char *label) {
    begin(label);
    Linear v={};
    for (unsigned i=0;i<6;i++) v.a[i]=(int)number();
    literal("\n");
    return v;
}
static Linear constant(int n) { return scale(n,unit); }
static Linear term(const char *label,Linear expression) {
    Linear v=read_term(label);
    check(equal(v,expression));
    return v;
}
static void prerequisite(const char *const argv[],const char *digest) {
    Result r=run_command(argv);
    bool ok=!r.status && (!digest || !strncmp(r.out.data,digest,64));
    if (!ok) fprintf(stderr,PROOF_NAME " prerequisite %s failed %s\n",argv[0],r.err.data);
    free_result(r);
    if (!ok) exit(2);
}
static void imports(void) {
    prerequisite((const char *[]){"sha256sum","verification/gd37/source.sha256",nullptr},
        "c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f");
    prerequisite((const char *[]){"sha256sum","build/tests/gd26_lexer.cert",nullptr},
        "e883528a715b5475efbdaa8e8d367d07796d6c50db0be65bbb8b2b5a5e6ef171");
    /* Includes the full subject hash check and GD36 replay. The frozen
       GD26 proof is rechecked by verify-bindgen-lexer in the build. */
    prerequisite((const char *[]){"build/tests/gd37_check","--check","build/gd37/argument.cert",nullptr},nullptr);
}

#include "source.h"
#include "route.h"
