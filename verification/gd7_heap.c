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
#define main gd7_entry
#include "gd7.c"
#undef main
int main(void){
    unsigned cases=0;
    for(unsigned mask=0;mask<4;mask++)for(unsigned x=0;x<8;x++)for(unsigned cut=0;cut<9;cut++)for(unsigned end=0;end<9;end++){
        releases=0;
        for(unsigned j=0;j<2;j++)if(mask&(1u<<j)){
            active[j]=malloc(sizeof(int));
            if(!active[j])return 3;
            *active[j]=10+j;
        }
        int tag=(int)x-(int)cut;
        int value=collect((struct Record){tag,{active[0],active[1]}},x,end,cut);
        const unsigned order[]={0,1,2,21};
        if(value!=tag||releases!=order[mask]||active[0]||active[1])return 1;
        cases++;
    }
    printf("PASS GD7 %u heap executions\n",cases);
}
