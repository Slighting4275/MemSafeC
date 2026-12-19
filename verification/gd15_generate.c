#include <stdio.h>

/* Little endian ripple adders for a+n, a+p, b+q and borrow for b-(a+n), p-n.
   Disequality accumulates over the two address outputs. */
static unsigned step(unsigned s,unsigned w){
    int a=w&1,n=w>>1&1,b=w>>2&1,p=w>>3&1,q=w>>4;
    int end=a+n+(s&1),x=a+p+((s>>1)&1),y=b+q+((s>>2)&1);
    int gap=b-(end&1)-(int)((s>>3)&1),inside=p-n-(int)((s>>4)&1);
    return (end>>1)|((x>>1)<<1)|((y>>1)<<2)|((gap<0)<<3)|((inside<0)<<4)|
           (s&32)|(((x^y)&1)<<5);
}
int main(void){
    bool seen[64]={true};
    unsigned queue[64]={0},n=1;
    for(unsigned i=0;i<n;i++)for(unsigned w=0;w<32;w++){
        unsigned t=step(queue[i],w);
        if(!seen[t]){seen[t]=true;queue[n++]=t;}
    }
    if(fputs("GD15A",stdout)<0)return 4;
    for(unsigned i=0;i<n;i++)if(putchar(queue[i])==EOF)return 4;
    return fflush(stdout)!=0;
}
