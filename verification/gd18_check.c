#include <stdio.h>
#include <string.h>
#include "gd18_kernel.h"

int main(int argc,char **argv){
    if(argc!=2)return 4;
    Exports g={
        .links={[RANGE]=1u<<RANGE,[EFFECT]=(1u<<RANGE)|(1u<<EFFECT),
                [VECTOR]=1u<<RANGE,[CALL]=(1u<<VECTOR)|(1u<<EFFECT)|(1u<<FLAGS),
                [FLOW]=1u<<RANGE,[DROP]=1u<<DROP},
        .persistent=(1u<<TYPES)-1,
        .roots=(1u<<RANGE)|(1u<<CALL)|(1u<<FLOW)|(1u<<DROP)|(1u<<FLAGS)
    };
    unsigned char b[64];
    int result=replay18(argv[1],&g,b);
    if(result)return result;
    unsigned refusals=0;
    for(unsigned i=0;i<23;i++){
        if(!kernel18(b,i,&g))return 1;
        b[i]^=255;
        if(!kernel18(b,23,&g))return 1;
        b[i]^=255;
        refusals+=2;
    }
    for(unsigned i=0;i<TYPES;i++){
        Exports bad=g;
        bad.persistent&=~(1u<<i);
        if(!kernel18(b,23,&bad))return 1;
        refusals++;
    }
    printf("GD18 reachability and substitution 23 bytes %u refusals\n",refusals);
}
