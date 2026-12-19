#include <stdio.h>
#include <string.h>

static bool carry(bool a,bool b,bool in){return (a&&b)||(in&&(a||b));}
static bool deficit(bool a,bool b,bool in){return (!a&&b)||(a==b&&in);}
static unsigned successor(unsigned s,unsigned w){
    bool x=w&1,y=w&2,z=w&4,t=w&8;
    bool a=x^y^!!(s&1),b=x^z^!!(s&2);
    return carry(x,y,s&1)+2*carry(x,z,s&2)+4*deficit(z,y,s&4)+
           8*deficit(t,a,s&8)+16*deficit(b,t,s&16);
}

/* Arbitrary coordinate and arbitrary edge in a sweep. First derive
 * the inverse image independently by reversing each dependency. */
static bool edge(unsigned invalid,unsigned m){
    if(m>=64)return false;
    unsigned left=m&3,right=(m>>2)&3,tag=m>>4;
    for(unsigned x=0;x<4;x++){
        unsigned out=!!(x&left)+2*!!(x&right);
        if(out!=((x&1)|(x?2:0)))return false;
        for(unsigned d=0;d<4;d++){
            unsigned pre=d|((d&2)>>1);
            if(!!(out&d)!=!!(x&pre))return false;
        }
        /* A closed upper bound remains an upper bound after a step.
         * Any fixed point containing a path's source contains its next
         * vertex. Changed on this coordinate strictly reduces deficits. */
        for(unsigned upper=0;upper<4;upper++){
            if((upper&1)&&!(upper&2))continue;
            if(!(x&~upper)&&(out&~upper))return false;
        }
        if((out!=x)!=(x==1)||(out&x)!=x)return false;
        if(out==x&&(x&1)&&!(x&2))return false;
    }
    return tag==((invalid&2)?2:invalid&1);
}
static int check17(const unsigned char *data,size_t n){
    if(n<10||memcmp(data,"GD17",4))return 5;
    if(data[4]!='A')return 2;
    for(unsigned i=0;i<4;i++)if(!edge(i,data[5+i]))return 1;
    bool have[32]={},required[32]={true};
    for(size_t j=9;j<n;j++){
        unsigned s=data[j];
        if(s>=32||have[s])return 5;
        if(!required[s])return 1;
        /* No carry out of base+width, no underflow in remaining
         * capacity, and index < width imply a representable endpoint
         * strictly below limit. Every prefix may be the final prefix. */
        if(!(s&9)&&(s&4)&&((s&2)||!(s&16)))return 1;
        have[s]=true;
        for(unsigned w=0;w<16;w++)required[successor(s,w)]=true;
    }
    for(unsigned s=0;s<32;s++)if(have[s]!=required[s])return 1;
    return 0;
}
int main(int argc,char **argv){
    if(argc!=2)return 4;
    FILE *f=fopen(argv[1],"rb");
    if(!f)return 4;
    unsigned char buf[42];
    size_t n=fread(buf,1,sizeof buf,f);
    if(ferror(f)||fclose(f))return 4;
    if(n==sizeof buf)return 3;
    int result=check17(buf,n);
    if(result)return result;
    for(size_t i=0;i<n;i++){
        if(!check17(buf,i))return 1;
        unsigned char saved=buf[i];
        buf[i]=255;
        if(!check17(buf,n))return 1;
        buf[i]=saved;
    }
    printf("GD17 endpoint induction and weak closure %zu bytes %zu refusals\n",n,n*2);
    return 0;
}
