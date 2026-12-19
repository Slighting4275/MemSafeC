#include <stdio.h>
#include <string.h>

/* Matrices act on a single arbitrary origin (or invalidity bit).
 * There is no bound on object names, origins, aliases or trace length. */
enum { RECENT=1, OLD=2, INPUT=4, AGE=8, HEADER=14 };
static unsigned forward(unsigned m,unsigned v){
    return ((m&7&v)?RECENT:0)|(((m>>3)&v)?OLD:0);
}
static unsigned transpose(unsigned m,unsigned d){
    return ((d&RECENT)?m&7:0)|((d&OLD)?m>>3:0);
}
static bool relation(unsigned op,unsigned m){
    if(m>=64)return false;
    for(unsigned v=0;v<8;v++){
        unsigned expected=0;
        if(op==AGE)expected=(v&3)?OLD:0;
        else for(unsigned lane=1;lane<=2;lane*=2){
            unsigned targets=op>>1;
            bool writes=targets&lane;
            bool weak=lane==OLD||(op&1)||targets==3;
            if((writes&&(v&INPUT))||((!writes||weak)&&(v&lane)))expected|=lane;
        }
        if(forward(m,v)!=expected)return false;
        for(unsigned d=0;d<4;d++)
            if(!!(expected&d)!=!!(v&transpose(m,d)))return false;
        for(unsigned w=0;w<8;w++)
            if(forward(m,v|w)!=(expected|forward(m,w)))return false;
    }
    return true;
}
static bool closed(const bool *inv,unsigned x,unsigned y,unsigned rows,bool fact){
    return inv[x|(y<<2)|(rows<<4)|((unsigned)fact<<6)];
}
static bool step(const bool *inv,const unsigned char *matrix,unsigned s){
    unsigned x=s&3,y=(s>>2)&3,rows=(s>>4)&3;
    bool fact=s&64;
    if((x==RECENT&&y==RECENT)||(fact&&!(rows&x)))return false;
    /* A join can supply arbitrary additional facts. Expiration can
       forget either object without forgetting any other occurrence. */
    for(unsigned extra=0;extra<4;extra++)
        if(!closed(inv,x,y,rows|extra,fact))return false;
    if(!closed(inv,0,y,rows,false)||!closed(inv,x,0,rows,fact))return false;
    unsigned aged=forward(matrix[AGE],rows);
    for(unsigned fresh=0;fresh<=2;fresh++){
        if((fresh==1&&x)||(fresh==2&&y))continue;
        unsigned a=x?OLD:(fresh==1),b=y?OLD:(fresh==2);
        if(!closed(inv,a,b,aged,fact))return false;
        if(x&&!(transpose(matrix[AGE],a)&x))return false;
    }
    /* Choose one actual target. A different recent object can only be
       chosen when neither tracked object is recent (pair invariant).
       A collapsed leaf can be a distinct sublocation in the same object. */
    for(unsigned lane=1;lane<=2;lane*=2)
    for(unsigned hit=0;hit<2;hit++)
    for(unsigned coarse=0;coarse<2;coarse++){
        if(hit&&x!=lane)continue;
        if(!hit&&x==lane&&lane==RECENT&&!coarse)continue;
        for(unsigned targets=lane;targets<=3;targets++){
            if(!(targets&lane))continue;
            unsigned m=matrix[2*targets+coarse];
            if(x&&!(transpose(m,x)&(hit?INPUT:x)))return false;
            /* New value may be empty, issued, or read from either
               represented lane in the pre-state, including itself. */
            for(unsigned source=0;source<=3;source++){
                bool captured=source==3||(rows&source);
                for(unsigned value=0;value<=captured;value++){
                    unsigned next=forward(m,rows|(captured?INPUT:0));
                    if(!closed(inv,x,y,next,hit?value:fact))return false;
                }
            }
        }
    }
    return true;
}
static int replay(const unsigned char *buf,size_t len){
    if(len<HEADER||memcmp(buf,"GD16",4))return 5;
    if(buf[4]!='A')return 2;
    for(unsigned op=0;op<=AGE;op++)if(!relation(op,buf[5+op]))return 1;
    bool inv[128]={0};
    for(size_t i=HEADER;i<len;i++){
        unsigned s=buf[i];
        if(s>=128||(s&3)==3||(s&12)==12||inv[s])return 5;
        inv[s]=true;
    }
    if(!inv[0])return 1;
    for(unsigned s=0;s<128;s++)if(inv[s]&&!step(inv,buf+5,s))return 1;
    return 0;
}
int main(int argc,char **argv){
    if(argc!=2)return 4;
    FILE *f=fopen(argv[1],"rb");
    if(!f)return 4;
    unsigned char b[143];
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
    printf("GD16 occurrence induction and demand transpose %zu bytes %zu refusals\n",n,n*2);
    return 0;
}
