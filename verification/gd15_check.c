#include <stdio.h>
#include <string.h>

/* Replay a topologically witnessed inductive invariant. Require closure
 * even for successors already witnessed via a different predecessor. */
static unsigned next(unsigned state,unsigned bits){
    bool a=bits&1,n=bits&2,b=bits&4,p=bits&8,q=bits&16;
    bool e=state&1,l=state&2,r=state&4,g=state&8,i=state&16;
    bool end=a^n^e;
    unsigned out=(a&&n)||(e&&(a||n));
    if((a&&p)||(l&&(a||p)))out|=2;
    if((b&&q)||(r&&(b||q)))out|=4;
    if(b<end||(b==end&&g))out|=8;
    if(p<n||(p==n&&i))out|=16;
    if((state&32)||(a^p^l^b^q^r))out|=32;
    return out;
}
static int replay(const unsigned char *buf,size_t len){
    if(len<6||memcmp(buf,"GD15",4))return 5;
    if(buf[4]!='A')return 2;
    bool known[64]={0},needed[64]={true};
    for(size_t j=5;j<len;j++){
        unsigned s=buf[j];
        if(s>=64||known[s])return 5;
        if(!needed[s]||s==16)return 1;
        known[s]=true;
        for(unsigned w=0;w<32;w++)needed[next(s,w)]=true;
    }
    for(unsigned s=0;s<64;s++)if(needed[s]!=known[s])return 1;
    /* A common byte and a separated pair must both be realizable. */
    return !known[24]||!known[48];
}
int main(int argc,char **argv){
    if(argc!=2)return 4;
    FILE *f=fopen(argv[1],"rb");
    if(!f)return 4;
    unsigned char b[70];
    size_t n=fread(b,1,sizeof b,f);
    if(ferror(f)||fclose(f))return 4;
    if(n==sizeof b)return 3;
    int result=replay(b,n);
    if(result)return result;
    for(size_t k=0;k<n;k++){
        if(!replay(b,k))return 1;
        unsigned char save=b[k];
        b[k]=255;
        if(!replay(b,n))return 1;
        b[k]=save;
    }
    printf("GD15 projected sibling exclusion %zu bytes %zu refusals\n",n,n*2);
}
