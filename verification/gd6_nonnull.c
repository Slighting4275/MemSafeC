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
#define main gd6_entry
#include "gd6_owned.c"
#undef main
int main(void){
    unsigned cases=0;
    for(unsigned mask=0;mask<4;mask++)for(unsigned x=0;x<8;x++)for(unsigned end=0;end<9;end++){
        releases=0;
        for(unsigned j=0;j<2;j++)if(mask&(1u<<j)){
            active[j]=malloc(sizeof(int));
            if(!active[j])return 3;
            *active[j]=10+j;
        }
        unsigned selected=x<=1&&end>1?0:1;
        int *wanted=active[selected];
        unsigned drop=active[1-selected]?2-selected:0;
        int *got=extract((struct Record){3,{active[0],active[1]}},x,end);
        if(got!=wanted||releases!=drop||active[1-selected])return 1;
        if(got){
            if(*got!=10+(int)selected)return 1;
            release(got,sizeof *got);
        }
        cases++;
    }
    printf("PASS %u nullable and non-null member transfers\n",cases);
}
