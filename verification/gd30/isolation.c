/* Feed GNU find's %D %i %n %m %y %p, in a disposable extraction.
   No POSIX interfaces required in the verifier. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "backend/sha256.h"
#define REQUIRE(x) do { if (!(x)) {fprintf(stderr,"fixture check failed at %d\n",__LINE__); exit(1);} } while (0)
typedef struct {
    unsigned long long dev, ino;
    char path[1024];
    unsigned char digest[32];
} File;
static File fixtures[2048], dirs[512];
static unsigned nf, nd;
static bool ends(const char *s,const char *suffix){
    size_t n=strlen(s),m=strlen(suffix);
    return n>=m&&!strcmp(s+n-m,suffix);
}
static void unique(File *v,unsigned n,const File *f){
    for(unsigned j=0;j<n;j++){
        REQUIRE(v[j].ino!=f->ino||v[j].dev!=f->dev);
        REQUIRE(strcmp(v[j].path,f->path));
    }
}
static void hash(const File *p,unsigned char out[32]){
    FILE *in=fopen(p->path,"rb");
    REQUIRE(in&&!fseek(in,0,SEEK_END));
    long size=ftell(in);
    REQUIRE(size>=0&&size<128*1024*1024&&!fseek(in,0,SEEK_SET));
    unsigned char *s=malloc((size_t)size+1);
    REQUIRE(s&&fread(s,1,size,in)==(size_t)size&&fgetc(in)==EOF&&!ferror(in)&&!fclose(in));
    sc_sha256(s,size,out);
    free(s);
}
static void mutate(File *victim){
    FILE *f=fopen(victim->path,"r+b");
    REQUIRE(f);
    int c=fgetc(f);
    REQUIRE(c!=EOF&&!fseek(f,0,SEEK_SET)&&fputc(c^1,f)!=EOF&&!fflush(f));
    bool ok=true;
    for(unsigned i=0;i<nf;i++){
        unsigned char d[32];
        hash(&fixtures[i],d);
        if((memcmp(d,fixtures[i].digest,32)!=0)!=(&fixtures[i]==victim))ok=false;
    }
    REQUIRE(!fseek(f,0,SEEK_SET)&&fputc(c,f)!=EOF&&!fclose(f));
    unsigned char d[32]; hash(victim,d);
    REQUIRE(ok&&!memcmp(d,victim->digest,32));
}
int main(int argc,char **argv){
    REQUIRE(argc==3&&(!strcmp(argv[1],"trial")||!strcmp(argv[1],"audit")));
    unsigned generation=0;
    REQUIRE(sscanf(argv[2],"%u",&generation)==1&&(generation==29||generation==30));
    unsigned route=0,deep=0,primitive=0;
    char line[2048];
    while(fgets(line,sizeof line,stdin)){
        File f={};unsigned links,mode;char kind,extra;
        REQUIRE(strchr(line,'\n')&&sscanf(line,"%llu %llu %u %o %c %1023s %c",
            &f.dev,&f.ino,&links,&mode,&kind,f.path,&extra)==6);
        const char *p=f.path;
        REQUIRE(kind=='f'||kind=='d');
        if(kind=='d'){
            if(ends(p,"/build/gd25")||ends(p,"/build/gd28")||ends(p,"/build/gd29")||
               ends(p,"/build/gd30")||ends(p,"/build/tests")){
                REQUIRE(nd<512);
                unique(dirs,nd,&f);
                dirs[nd++]=f;
            }
            continue;
        }
        if(ends(p,"/gd25/route.h"))route++;
        else if(ends(p,"/gd28/deep.h"))deep++;
        else if(strstr(p,"/build/tests/primitive"))primitive++;
        else {
            REQUIRE(!ends(p,"/gd29/query.h")&&!ends(p,"/gd29/argument.h")&&
                    !ends(p,"/gd29/import.h")&&!ends(p,"/gd25/absent.h")&&!ends(p,"/gd30/frames.h"));
            continue;
        }
        REQUIRE(links==1&&nf<2048&&(mode&0400));
        unique(fixtures,nf,&f);
        hash(&f,f.digest);
        fixtures[nf++]=f;
    }
    REQUIRE(!ferror(stdin)&&route==12+3*(generation-29)&&deep==6+3*(generation-29));
    REQUIRE(primitive==14*(12+3*(generation-29)));
    if(!strcmp(argv[1],"trial")){
        unsigned trials=0;
        for(unsigned i=0;i<nf;i++)if(ends(fixtures[i].path,"/A/build/gd25/route.h")){
            mutate(&fixtures[i]);trials++;
        }
        REQUIRE(trials==generation-27);
    }
    printf("%s\troute=%u\tdeep=%u\tprimitive=%u\tdirectories=%u\tindependent=%u\n",
           argv[1],route,deep,primitive,nd,nf);
    return ferror(stdout);
}
