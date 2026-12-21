#define PROOF_NAME "GD38"
#include "kernel.h"

int main(int argc,char **argv) {
    if (argc!=2) return 2;
    imports();
    proof=fopen(argv[1],"rb");
    if (!proof) { fputs("GD38 proof I/O failure\n",stderr); return 2; }
    begin("GD38/1");
    literal("\n");
    Object31 file=introduction();
    Lexer26 lexer=lexical();
    Loan loan=borrow(file);
    Linear slot=reverse_seed();
    guarded(slot);
    directive(true);
    family(loan,&lexer,slot,(Entry){symbols(),constant(Call),constant(offsets[Call]),
        constant(sizeof head-1),constant(offsets[Right]),zero});
    begin("end");
    literal("\n");
    check(fgetc(proof)==EOF && !ferror(proof));
    if (fclose(proof)) return 2;
    puts("domain\tGD38/1\tLP64, successful guards, reviewed pinned C transfer rules, GD26 digest import");
    puts("universal-local\tspan.c\tread prefix, registered copy and sentinel, lookup, renewal of table only");
    puts("universal-local\tlex.c\t10 emitting non-EOF cases, initialized full-width interval at construction");
    puts("universal-local\t610 612 590\tunedited window, null hide and reversed suffix under live file loan");
    puts("conditional\tfirst macro\t600 prefix and read_args data/separator stack ranks under the control guards");
    puts("restricted-production\tK-stars\tr+4<=1000000 reaches fold on allocation success, l+3<=1048576 permits copy, root through 425 445 520 534 536 546 and first 462 on successful guards");
    puts("conditional\tservices\tpinned C effects, GD26/28/31/36/37 rules and host contracts");
    puts("open\t03a 03b 03c P03 12b\tarbitrary prior expansion, generated provenance and common frame");
    return fflush(stdout) || ferror(stdout) ? 2 : 0;
}
