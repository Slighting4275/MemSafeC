/* Replay the old lexical/stack proofs to obtain the checked contract
 * itself. The observer and proposal writer are not linked. */
#define PROOF_NAME "GD42"
#define GD42_IMPORT
#include "gd41/check.c"
#include "common/intern.h"
#include "common/diag.h"
#include "front/token.h"
#include "history.h"
#include "scanner.h"
#include "transfer.h"
#include "route.h"

#include "services.h"

static unsigned derivation(Checked41 old) {
    begin("GD42/1"); literal("\n");
    begin("subject"); literal(" c9cb26dd9fb7ade8630146a1c29458eff006a3b73eeb3e1e6f3dc77742ca0c5f\n");
    unsigned base=scalar("base");
    check(base>old.frame.base+64 && base<9000);
    inverse42();
    relocation42();
    transfer42();
    Text42 text=route42(old);
    unsigned domain=B(LexicalCase);
    Disposal plan=plan42(base);
    Durable spelling=publish42(plan,text);
    instances42(spelling);
    domain|=B(NamePasteCase);
    lift42(old.frame,spelling,text);
    domain|=B(UnaryCase);
    preserve42(spelling);
    sibling42(spelling,old.frame);
    sequence42(spelling);
    domain|=B(FramedCase);
    field("domain",domain);
    begin("end"); literal("\n");
    check(fgetc(proof)==EOF && !ferror(proof));
    return domain;
}
int main(int argc,char **argv) {
    if (argc<2 || argc>3) return 2;
    Checked41 old=read41("build/gd41/stack.cert");
    proof=fopen(argv[1],"rb");
    if (!proof) { fputs("GD42 proof I/O failure\n",stderr); return 2; }
    format41();
    row=0;
    unsigned domain=derivation(old);
    if (fclose(proof)) return 2;
    imports();
    prerequisite((const char *[]){"build/tests/gd40_check","build/gd40/continuation.cert","--restricted",nullptr},nullptr);
    const char *mode=argc==3?argv[2]:"--restricted";
    if (!strcmp(mode,"--original")) {
        unsigned missing=requirements42()&~domain;
        const char *gap[]={"lexical","paste","stack","generated","425 arbitrary scheduled TokenRep",
                           "536 and 546 arbitrary replacements","445 indirect writers","05c all retained roots","03a last uses"};
        for (unsigned i=0;i<Cases42;i++) if (missing&B(i)) {
            fprintf(stderr,"GD42 unresolved\t03a\t%s\n",gap[i]);
            return 86;
        }
        puts("03a\tall raw occurrences through last use");
    } else if (!strcmp(mode,"--logical")) puts("local\tlive epoch and initialized query\tprior meaning extension");
    else if (!strcmp(mode,"--physical")) puts("local\tcurrent arena point and read share\tfull interval");
    else if (!strcmp(mode,"--retire")) puts("local\t345-347\tsix frees with confined introductions");
    else if (!strcmp(mode,"--inductive")) puts("conditional\tcompatible frames and classified services\tfinite prefixes");
    else if (!strcmp(mode,"--restricted")) {
        puts("GD42 restricted generated spelling\tidentifier concatenation inside unary loans\t345-347 600 414 529 534 581");
        puts("conditional\tsame epoch and classified service actions\tprior ID and current spelling through 520");
        puts("open\t03a 03b 03c 05c 06a 06b 12b\tarbitrary scheduled payloads, stores and roots");
    } else { fputs("GD42 unsupported demand\n",stderr); return 87; }
    return fflush(stdout) || ferror(stdout)?2:0;
}
