/* Synthesize the export type closure and local interpolation tables.
 * Independent replay obtains the type graph from the compiled source. */
#include <stdio.h>

int main(void) {
    if (fputs("GD18A",stdout)<0) return 4;
    unsigned char reach[]={1,3,5,14,17,32,64};
    for(unsigned via=0;via<7;via++)
        for(unsigned i=0;i<7;i++)
            if(reach[i]&(1u<<via))reach[i]|=reach[via];
    if(fwrite(reach,1,sizeof reach,stdout)!=sizeof reach)return 4;

    /* Compose paths by concatenating sequences of formal selectors.
     * 3 means that the result is outside the represented path grammar. */
    for(unsigned depth=0;depth<=2;depth++)
        for(unsigned extra=0;extra<=1;extra++)
            if(putchar(depth+extra)==EOF)return 4;

    /* Columns are (old destination, incoming, actual alias chosen).
     * Coefficients use input coordinates, never a production holder ID. */
    for(unsigned kind=0;kind<4;kind++){
        unsigned dst=kind==0?1:kind==1?2:3;
        unsigned src=kind==3?3:2;
        if(putchar(dst|(src<<2))==EOF)return 4;
    }
    /* Invariant synthesized under push, pop, union and replacement.
     * Bit j denotes a possible concrete/represented membership pair. */
    unsigned set=1,old;
    do{
        old=set;
        for(unsigned i=0;i<4;i++)if(set&(1u<<i)){
            set|=1u<<(i|2);
            set|=1u<<(i|3);
            for(unsigned j=0;j<4;j++)if(set&(1u<<j))set|=1u<<(i|j);
        }
    }while(set!=old);
    return putchar(set)==EOF||fflush(stdout)!=0?4:0;
}
