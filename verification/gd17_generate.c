#include <stdio.h>

/* Prefix digits for base+width, base+index, index-width,
 * limit-(base+width), (base+index)-limit. */
static unsigned extend(unsigned s,unsigned w){
    int x=w&1,y=w>>1&1,z=w>>2&1,t=w>>3;
    int a=x+y+(s&1),b=x+z+(s>>1&1);
    int i=z-y-(int)(s>>2&1),g=t-(a&1)-(int)(s>>3&1),h=(b&1)-t-(int)(s>>4);
    return (a>>1)|((b>>1)<<1)|((i<0)<<2)|((g<0)<<3)|((h<0)<<4);
}
int main(void){
    unsigned char queue[32]={0};
    bool seen[32]={true};
    unsigned n=1;
    for(unsigned j=0;j<n;j++)for(unsigned w=0;w<16;w++){
        unsigned k=extend(queue[j],w);
        if(!seen[k]){queue[n++]=k;seen[k]=true;}
    }
    if(fputs("GD17A",stdout)<0)return 4;
    /* Propagate symbolic source and destination tags in program order.
       The two columns are pre-state provenance, not origin indices. */
    for(unsigned bad=0;bad<4;bad++){
        unsigned src=1,dst=2,diag=(bad&2)?dst:0;
        dst|=src;
        if((bad&1)&&!diag)diag=src;
        if(putchar(src|(dst<<2)|(diag<<4))==EOF)return 4;
    }
    return fwrite(queue,1,n,stdout)!=n||fflush(stdout)!=0;
}
