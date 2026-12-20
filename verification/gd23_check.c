#include "backend/sha256.h"
#include "common/intern.h"
#include "affine_consequence.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gd23_syntax.h"
#include "gd23_kernel.h"
#include "gd23_contract.h"
#include "gd23_eval.h"

enum { Bytes=32+2+8+4+64+12+21 };
static bool replay(Loop loop,const unsigned char *w,size_t n,const unsigned char *hash,bool report) {
    return n==Bytes && !memcmp(w,hash,32) && storage(w+32) && rank23(w+34) &&
        paths(loop,w+46,report) && tokens(w+110) && contracts(w+122,report);
}
static char buf[2000000];
static size_t read_input(const char *path) {
    FILE *f=fopen(path,"rb");
    if (!f) { perror(path); exit(4); }
    size_t n=fread(buf,1,sizeof buf,f);
    if (ferror(f) || fclose(f) || n==sizeof buf || !n || memchr(buf,0,n)) exit(4);
    buf[n]=0;
    return n;
}
static void require(const char *value) {
    if (!strstr(buf,value)) { fprintf(stderr,"missing subject %s\n",value); exit(2); }
}
int main(int argc,char **argv) {
    if (argc!=2) return 4;
    read_input("build/gd20/result.tsv");
    require("local\t25\t151\t988\t0\n"); require("strict\t27\t153\t1018\t2\n");
    require("h\tdirect=36\tpairs=114\topen=5\tuniversal=0\n");
    read_input("build/gd21/result.tsv");
    require("support\tdirect=23\tpairs=110\topen-mask=31\tuniversal=0");
    read_input("build/gd22/history.tsv");
    require("interner\tdirect=42\tpairs=137\topen=7\tuniversal=0");
    require("node\tframed-history\tlocal\t0\n");
    require("node\tparser-premise\topen\t7\n");
    read_input("build/gd23/witness.tsv");
    require("witness\tempty insert hit embedded-zero collision wrap replace rehash length-accessor\n");
    read_input("build/gd23/origin.tsv");
    require("T6 conditional: raw file, generated, decimal. Five origin corruptions refused.");
    size_t bytes=read_input("build/gd20/common/intern.i");
    unsigned char hash[32],w[Bytes+1];
    sc_sha256((unsigned char*)buf,bytes,hash);
    char hex[65];
    for (unsigned i=0;i<32;i++) snprintf(hex+2*i,3,"%02x",hash[i]);
    if (strcmp(hex,"c8f97de9a03801ed91eb87945915d410f4cfb39d2a8648677c10ef0d36d5890c")) return 2;
    require("typedef uint32_t ScSymId;");
    require("static constexpr ScSymId SC_SYM_NONE = 0;");
    require("extern int memcmp (const void *__s1, const void *__s2, size_t __n)");
    require("uint64_t h = sc_fnv1a(s, len);");
    require(".len = len,");
    Loop loop=parse(buf);
    FILE *f=fopen(argv[1],"rb");
    if (!f) return 4;
    size_t n=fread(w,1,sizeof w,f);
    if (ferror(f) || fclose(f)) return 4;
    if (!replay(loop,w,n,hash,false)) return 1;
    for (unsigned i=0;i<n;++i) {
        if (replay(loop,w,i,hash,false)) return 1;
        w[i]^=255;
        if (replay(loop,w,n,hash,false)) return 1;
        w[i]^=255;
    }
    for (unsigned i=1;i<=used;++i) {
        Node saved=nodes[i];
        nodes[i].op=Unknown;
        if (paths(loop,w+46,false)) return 1;
        nodes[i]=saved;
    }
    for (unsigned i=0;i<Total;i++) {
        unsigned offset=122+2*i+i/8;
        w[offset]^=1u<<(i%8);
        if (contracts(w+122,false)) return 1;
        w[offset]^=1u<<(i%8);
    }
    w[n-1]=0;
    if (contracts(w+122,false)) return 1;
    w[n-1]=7;
    bool proved=replay(loop,w,n,hash,true);
    if (!proved) return 1;
    printf("GD23\tT2 class=%u\tinternal=%u\tcaller-mask=%u\tcomposition=%u\t"
           "nodes=%u\tbytes=%zu\trefusals=%zu\n",proved?5:3,!proved,w[n-1],
           proved && !w[n-1],used,n,2*n+used+Total+1);
    return ferror(stdout)?4:0;
}
