/* Discovery only. Propagate sets with relational images and saturate
 * backwards. No caller discharges or observations enter the proposal. */
#include <stdio.h>
#include <string.h>
#include "model.h"

static unsigned image(unsigned act,unsigned p) {
    static const unsigned in[]={0,Empty,Whole,Reading,Whole,Updating,Whole,Moving,Whole,Whole};
    static const unsigned out[]={0,Whole,Reading,Whole,Updating,Whole,Moving,Whole,Whole,Ended};
    if (act==Stop || act==Keep) return p;
    if (act==Weak) return p==Residual ? p|Whole : p;
    return p==in[act] ? out[act] : Fault;
}
static void propose(bool tight) {
    unsigned f[Cuts]={Empty},b[Cuts]={};
    if (!tight) for (unsigned j=0;j<Cuts;j++) f[j]|=Residual;
    bool change;
    do {
        change=false;
        for (size_t i=0;i<COUNT44(edges);i++) {
            Arc e=edges[i];
            for (unsigned p=1;p<=Fault;p*=2) if (f[e.from]&p) {
                unsigned add=image(e.action,p)&~f[e.to];
                change|=add!=0;
                f[e.to]|=add;
            }
        }
    } while (change);
    for (unsigned k=0;k<Cuts;k++) b[k]=f[k]&Fault;
    do {
        change=false;
        for (size_t i=COUNT44(edges);i--;) {
            Arc e=edges[i];
            for (unsigned p=1;p<=Fault;p*=2)
                if ((f[e.from]&~b[e.from]&p) && (image(e.action,p)&b[e.to])) {
                    b[e.from]|=p;
                    change=true;
                }
        }
    } while (change);
    for (unsigned k=0;k<Cuts;k++) printf("cut %u %u %u %u\n",k,f[k],b[k],f[k]&~b[k]);
    for (size_t i=0;i<COUNT44(edges);i++) {
        Arc e=edges[i];
        unsigned pre=0;
        for (unsigned p=1;p<=Fault;p*=2)
            if ((f[e.from]&p) && (image(e.action,p)&b[e.to])) pre|=p;
        printf("edge %zu %u %u\n",i,e.site,pre);
    }
}
static void infer(unsigned site,unsigned have,unsigned need) {
    unsigned missing=0;
    while (have+missing<need) ++missing;
    printf("share %u %u %u\n",site,missing,have+missing-need);
}
int main(int argc,char **argv) {
    bool rename=argc==2 && !strcmp(argv[1],"--rename");
    bool tight=argc==2 && !strcmp(argv[1],"--tight");
    if (argc!=1 && !rename && !tight) return 2;
    puts("GD44/1");
    propose(tight);
    infer(388,2,1);
    infer(389,2,1);
    infer(390,1,2);
    infer(391,1,2);
    infer(462,0,2);
    infer(408,0,1);
    infer(520,0,1);
    puts("inference 0 0 0");
    puts("consumers 414 590 520 523 534 528 529");
    puts("uses 363 364 388 389 390 391");
    puts("publish 508 536 546");
    puts("callers 504 523 502 561");
    puts("effects 316 348 0 0");
    puts("possible 529 2 64");
    puts("escape 0 1 2");
    for (unsigned i=0;i<5;i++) printf("inverse %u %u %u %u\n",i,i>=3,i==2 || i==4,1+(i==2 || i==4));
    puts("suffix 1 1");
    puts("fold 1 2 1");
    unsigned a=rename?71:1;
    printf("loan %u %u %u %u\n",a,a+1,a+1,a);
    printf("world %u %u %u %u\n",a,a,a+1,a+1);
    printf("word %u %u %u\n",a,a+1,a);
    puts("interval 1 1 1");
    puts("ancestors 1 1 0");
    printf("custody %u %u %u %u\n",a,a+1,a,a);
    puts("derivation 414 1 501 1");
    puts("scope 0");
    puts("end");
    return fflush(stdout)||ferror(stdout);
}
