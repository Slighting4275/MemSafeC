/* Exercise actual emitted code at an external entry with active owned
 * members. Observe the cleanup stream before forwarding to Fil-C. */
#include "safec23.h"
#include <stdio.h>
#include <stdlib.h>
static int *active[2];
static unsigned releases;
static void release(int *ptr,size_t size){
    if(!ptr||size!=sizeof(int))abort();
    for(unsigned i=0;i<2;i++)if(ptr==active[i]){
        releases=10*releases+i+1;
        active[i]=nullptr;
        SC_FREE_SIZED(ptr,size);
        return;
    }
    abort();
}
#undef SC_FREE_SIZED
#define SC_FREE_SIZED(p,n) release(p,n)
static unsigned log8[192],used;
static void observe8(int value){
    if(used>=192)abort();
    log8[used++]=value;
}
#undef sc_print_i64
#define sc_print_i64 observe8
#define main gd8_entry
#include "gd8.c"
#undef main
int main(void){
    unsigned cases=0;
    for(unsigned mask=0;mask<4;mask++)for(unsigned n=0;n<64;n++)for(unsigned cut=0;cut<=64;cut++){
        releases=used=0;
        for(unsigned j=0;j<2;j++)if(mask&(1u<<j)){
            active[j]=malloc(sizeof(int));
            if(!active[j])return 3;
            *active[j]=10+j;
        }
        int value=visit((struct Heap){active[0],active[1]},n,cut);
        const unsigned order[]={0,1,2,21};
        if(releases!=order[mask]||active[0]||active[1])return 1;
        unsigned pos=0;
        for(unsigned k=n;k;k--){
            unsigned one=k<cut&&k!=2?7:3;
            if(pos+3>used||log8[pos]!=one||log8[pos+1]!=one||log8[pos+2]!=3)return 1;
            pos+=3;
            if(k==2)break;
        }
        if(used!=pos||value!=(n>=2&&cut>2?7:3))return 1;
        cases++;
    }
    printf("PASS GD8 %u generated heap executions\n",cases);
}
