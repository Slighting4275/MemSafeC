#include <stdio.h>
#define main gd9_entry
#include "gd9.c"
#undef main

int main(void) {
    const int probes[]={0,1,-1,2147483647,-2147483647-1};
    for(unsigned i=0;i<5;i++)for(unsigned j=0;j<5;j++){
        int want=j?(i?37:75):35;
        if(run(probes[i],probes[j])!=want)return 1;
    }
    puts("GD9 generated C23 conditional cleanup: 25 results");
}
