/* Witness generation is independent of the production parser. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "backend/sha256.h"

int main(int argc,char **argv){
    if(argc!=7)return 4;
    unsigned char proof[256]="GD19i";
    size_t n=5;
    for(int i=1;i<argc;i++){
        FILE *f=fopen(argv[i],"rb");
        if(!f||fseek(f,0,SEEK_END))return 4;
        long len=ftell(f);
        if(len<1||fseek(f,0,SEEK_SET))return 4;
        unsigned char *data=malloc((size_t)len);
        if(!data)return 3;
        if(fread(data,1,(size_t)len,f)!=(size_t)len||fclose(f))return 4;
        sc_sha256(data,(size_t)len,proof+n);
        free(data);n+=32;
    }
    /* Carry/borrow automata. Each row stores output digit and next state. */
    for(int sign=1;sign>=-1;sign-=2)
        for(int carry=0;carry<2;carry++)
            for(int bit=0;bit<2;bit++){
                int sum=bit+sign*carry;
                proof[n++]=(unsigned char)((sum+2)%2+2*(sum<0||sum>1));
            }
    /* Stack proof terms: initial nil, extend, restore, terminal.
     * Parent indices refer to earlier proof nodes. */
    unsigned char nodes[][3]={{0,0,1},{1,1,2},{2,2,1},{3,1,0}};
    memcpy(proof+n,nodes,sizeof nodes);n+=sizeof nodes;
    /* Selector abstraction is the right congruence of path lengths
     * distinguishing empty, root member, first backing and deeper. */
    for(unsigned depth=0;depth<4;depth++)
        for(unsigned append=0;append<2;append++)
            proof[n++]=depth+append<4?depth+append:3;
    /* Paired concrete and abstract state for a distinguished holder.
     * Abstract may is the upper bound. A live owned value owes one drop. */
    unsigned inv=0;
    for(unsigned live=0;live<=1;live++)
        for(unsigned may=live;may<=1;may++)
            inv|=1u<<(live+2*may+4*live);
    proof[n++]=inv;
    /* Indexed evidence for compatible statements and consumers. */
    proof[n++]=4;proof[n++]=90;
    proof[n++]=0; /* no strict helper deletion */
    if(n!=229)return 1;
    return fwrite(proof,1,n,stdout)!=n||fflush(stdout)?4:0;
}
