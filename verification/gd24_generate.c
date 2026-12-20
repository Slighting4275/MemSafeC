#include "gd24_wire.h"
#include "backend/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void hash(const char *path,Octet *out) {
    static Octet data[16384];
    FILE *file=fopen(path,"rb");
    if (!file) exit(4);
    size_t n=fread(data,1,sizeof data,file);
    if (!n || n==sizeof data || ferror(file) || fclose(file)) exit(4);
    sc_sha256(data,n,out);
}
static void emit(const void *p,size_t n) {
    if (fwrite(p,1,n,stdout)!=n || fflush(stdout)) exit(4);
}

static void edge(unsigned grow) {
    Edge24 e={.guard=grow,.induction={1,1,1,1,1,1},.frame={1,1,1,1,1,1}};
    hash("build/gd20/units.sha256",e.inputs[0]);
    hash("build/tests/gd22_history.cert",e.inputs[1]);
    hash("build/tests/gd23.cert",e.inputs[2]);
    for (unsigned q=0;q<Domains;q++) {
        uint64_t stop=((UINT64_C(7)<<(q+7))-1)/10;
        for (unsigned j=0;j<4;j++) e.split[q][j]=stop>>(8*j);
    }
    /* Predecessor and loop substitutions share the caller's query,
       capacity, and generation binders unless a table is rebuilt. */
    for (unsigned i=0;i<Variables;++i)
        e.actual[i]=e.formal[i]=i+1+(grow && i>=4 && i<=6 ? 10 : 0);
    for (unsigned i=0;i<4;i++)
        e.exits[i]=!grow?1 : i&1 ? 2 : i&2 ? 3 : 1;
    emit(&e,sizeof e);
}

static void join(void) {
    Join24 w={.edges=3,.extent={1,1,1,1},.decimal={10,20,32},
        .ranges={1,1,1,1,1,1},.effects={0,5,6,44,2,1}};
    hash("build/tests/gd24_keep.cert",w.input[0]);
    hash("build/tests/gd24_grow.cert",w.input[1]);
    for (unsigned x=0;x<32;++x) {
        bool present=x&1, digest=x&2, length=x&4, empty=x&8, equal=x&16;
        bool compare=present && digest && length && !empty;
        w.outcomes[x][0]=present? 15+16*digest+96*compare:1;
        w.outcomes[x][1]=!present?0:digest && length && (empty||equal)?1:2;
    }
    for (unsigned b=0;b<2;++b) for (unsigned k=0;k<3;++k) {
        /* hit, miss in spare storage, miss requiring replacement */
        Octet *row=w.continuation[b][k];
        row[0]=1+b; row[1]=1+(k==2); row[2]=k!=0;
        row[3]=k?2:1; row[4]=k? (k==2?7:6):0;
    }
    for (unsigned i=0;i<4;i++) w.fresh[i]=i==3;
    for (unsigned i=0;i<8;i++) w.files[i]=i==7;
    unsigned n=0;
    for (unsigned a=0;a<3;++a) for (unsigned b=0;b<3;++b) if (a!=b) {
        w.permutations[n][0]=a;
        w.permutations[n][1]=b;
        w.permutations[n++][2]=3-a-b;
    }
    /* No discharge of unobserved writers, callers or terminal uses. */
    memset(w.callers,7,sizeof w.callers);
    const unsigned literal[]={2,3,18,19,20,25,28,29,30,31,32,33,35,36,37,39};
    for (unsigned i=0;i<sizeof literal/sizeof *literal;i++) w.callers[literal[i]-1]=5;
    for (unsigned id=0;id<3;++id) for (unsigned file=0;file<3;++file) {
        Octet *s=w.spell[id][file];
        s[0]=id?1:file==1?2:3;
        s[1]=id==2?0:s[0];
        s[2]=id?0:file==1?1:2;
        s[3]=id?0:file==1?0:1;
    }
    for (unsigned bits=0;bits<8;++bits)
        w.origin[bits]=bits&4 ? bits&1 : (bits>>1)&1;
    emit(&w,sizeof w);
}
int main(int argc,char **argv) {
    if (argc!=2) return 4;
    if (!strcmp(argv[1],"keep")) edge(0);
    else if (!strcmp(argv[1],"grow")) edge(1);
    else if (!strcmp(argv[1],"join")) join();
    else return 4;
    return 0;
}
