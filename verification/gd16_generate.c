#include <stdio.h>

/* Synthesize an inductive envelope for two distinct object names, one
 * distinguished leaf, one origin. Candidate relation bits are grouped by
 * output lane. Input columns are recent, older and captured source. */
int main(void) {
    if(fputs("GD16A",stdout)<0)return 4;
    for(unsigned mask=0;mask<4;mask++)for(unsigned collapse=0;collapse<2;collapse++){
        unsigned recent=1,older=2;
        if(mask&1) recent=(collapse||mask==3)?5:4;
        if(mask&2) older|=4;
        if(putchar(recent+8*older)==EOF)return 4;
    }
    if(putchar(8*(1|2))==EOF)return 4;
    for(unsigned x=0;x<3;x++)for(unsigned y=0;y<3;y++){
        if(x==1&&y==1)continue;
        for(unsigned rows=0;rows<4;rows++)for(unsigned bit=0;bit<2;bit++){
            if(bit&&!(rows&x))continue;
            if(putchar(x+4*y+16*rows+64*bit)==EOF)return 4;
        }
    }
    return fflush(stdout)!=0;
}
