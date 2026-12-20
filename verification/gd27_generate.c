#include "gd27_wire.h"
#include "backend/sha256.h"
#include <string.h>
#include <stdio.h>
int main(void){
    Route26 r;
    FILE *f=fopen("build/tests/gd26_route.cert","rb");
    if(!f||fread(&r,1,sizeof r,f)!=sizeof r||fgetc(f)!=EOF||ferror(f)||fclose(f))return 4;
    Proof27 p={
        .roots={1,2,3,4,5,6,7,8},.current={1,9,3,4,5,6,7,8},
        .disposal={1,2,3,4,5,6},
        .path={{1,0,0,1,1,1,0},{0,0,0,0,0,0,0},{0,1,1,1,1,1,1},
               {0,1,1,0,1,0,1},{0,1,0,0,0,0,0}},
        .charge=1,.pop=1,.interior=2,.width=48,
        .retained={{1,1,2},{1,1,2}},.buckets={1,2},.symbols={0,0,1,1},
        .directives={0,1,2,3,4,5,6,7,8,9,10,11,12,13},
        .delta={1,2,2,2,1,1,0,1,1,1,1,1,1,1},
        .limits={64,64}
    };
    sc_sha256((U25*)&r,sizeof r,p.predecessor);
    memcpy(p.fields,r.fields,sizeof p.fields);
    memcpy(p.release,r.release,sizeof p.release);
    return fwrite(&p,1,sizeof p,stdout)!=sizeof p||fflush(stdout);
}
