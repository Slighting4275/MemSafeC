/* Untrusted producer. No evaluator or verifier linkage. */
#include "gd25_wire.h"
#include "backend/sha256.h"
#include "front/token.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void digest(const char *name,U25 *out) {
    U25 data[4096];
    FILE *fp=fopen(name,"rb");
    if (!fp) exit(4);
    size_t n=fread(data,1,sizeof data,fp);
    if (!n || n==sizeof data || ferror(fp) || fclose(fp)) exit(4);
    sc_sha256(data,n,out);
}
static void put16(U25 p[2],size_t n) {
    if(n>65535) exit(3);
    p[0]=n;
    p[1]=n>>8;
}
static void output(const void *data,size_t n) {
    if(fwrite(data,1,n,stdout)!=n || fflush(stdout))exit(4);
}
int main(int argc,char **argv) {
    if(argc!=2)return 4;
    const char *key[]={"defined","__VA_ARGS__","__VA_OPT__","__SAFEC23__","__STDC_VERSION__"};
    Prefix25 a={.init={1,1,1,0},.file={1,2,1,3,1,2,1,0},
        .copies={1,1,1,0},.line={1,0,1},.single={1,0,1,0},.rank={1,1,1,1}};
    Lifetime25 b={.read={0,1,2,1,2,1,2,2,0,0},.retire={1,2,3,4,5},
                  .exits={0,0,0,1},.retain={0,0,1,1},.gaps=7};
    digest("build/tests/gd24_join.cert",a.input);
    memcpy(b.input,a.input,32);
    unsigned r=0;
    for(unsigned x=0;x<3;x++)for(unsigned y=0;y<3;y++)if(x!=y) {
        unsigned seq[]={x,y,3-x-y,3,4};
        unsigned char taken[512]={};
        Boundary25 w={.owner=1,.entries=2,.buckets=3,.chunk=4};
        size_t cursor=0;
        for(unsigned i=0;i<5;i++) {
            unsigned k=seq[i];
            size_t n=strlen(key[k]);
            uint64_t h=UINT64_C(14695981039346656037);
            for(const char *p=key[k];*p;++p)h=(h^*p)*UINT64_C(1099511628211);
            unsigned pos=h%512;
            while(taken[pos])pos=(pos+1)%512;
            taken[pos]=i+1;
            Call25 c={.key=k,.destination=k,.owner=1,.entries=2,.buckets=3,
                      .query=10+k,.extent=n+1,.count=i,.edge=78,.id=i+1,
                      .stores={1,2,3,4,5},.failure=i==0?3:i==3?4:0};
            for(unsigned j=0;j<8;j++)c.digest[j]=h>>(8*j);
            put16(c.slot,pos);
            put16(c.offset,cursor);
            cursor+=n+1;
            put16(c.end,cursor);
            if(i<3) {
                a.order[r].call[i]=c;
                w.binding[k]=++w.count;
                put16(w.used,cursor);
                a.order[r].exit=b.order[r].entry=w;
            } else {
                b.order[r].builtin[i-3]=c;
                size_t alignment=alignof(ScToken);
                cursor=(cursor+alignment-1)/alignment*alignment+sizeof(ScToken);
            }
        }
        r++;
    }
    for(unsigned g=0;g<2;g++)for(unsigned p=0;p<3;p++){
        U25 *step=b.step[g][p];
        step[0]=g;
        step[1]=p==2;
        step[2]=p!=0;
        step[3]=p==0?0:p==1?6:7;
    }
    if(!strcmp(argv[1],"prefix"))output(&a,sizeof a);
    else if(!strcmp(argv[1],"lifetime")){
        digest("build/tests/gd25_prefix.cert",b.left);
        output(&b,sizeof b);
    } else return 4;
    return 0;
}
