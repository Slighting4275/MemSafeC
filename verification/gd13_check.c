#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* For every bit width: o+n <= cap and d+m <= n imply
 * (o+d)+m <= cap without either intermediate sum wrapping.
 * Add both sides with carries and compare low prefixes by borrow.
 * Closing under one more column proves the assertion by induction. */
static unsigned plus(unsigned a,unsigned b,unsigned *carry) {
    unsigned t=a+b+*carry;
    *carry=t>>1;
    return t&1;
}
static bool projection(void) {
    bool reach[128]={true};
    bool changed;
    do {
        changed=false;
        for(unsigned i=0;i<128;i++) if(reach[i]) {
            if(!(i&15) && (i&112)) return false;
            for(unsigned w=0;w<32;w++) {
                unsigned cap=w&1,o=w>>1&1,n=w>>2&1,d=w>>3&1,m=w>>4;
                unsigned a=i&1,b=i>>1&1,c=i>>2&1,e=i>>3&1;
                unsigned f=i>>4&1,g=i>>5&1,h=i>>6;
                unsigned end=plus(o,n,&a),child=plus(d,m,&c);
                b=cap<end+b;
                e=n<child+e;
                unsigned start=plus(o,d,&f),limit=plus(start,m,&g);
                h=cap<limit+h;
                unsigned j=a+2*b+4*c+8*e+16*f+32*g+64*h;
                if(!reach[j]) {reach[j]=true;changed=true;}
            }
        }
    }while(changed);
    return true;
}

/* Fix an arbitrary occurrence k, input leaf i, output leaf j and
 * observation. Relation edges include unchanged leaves and skips.
 * A pair 00,01,11 represents concrete and may bit respectively.
 * The induction accumulator is the existential union so far. */
static bool inclusion(void) {
    for(unsigned x=0;x<3;x++) for(unsigned edge=0;edge<3;edge++)
    for(unsigned demand=0;demand<3;demand++) for(unsigned acc=0;acc<3;acc++)
    for(unsigned read=0;read<3;read++) {
        bool concrete=x==2 && (read==2 || (edge==2 && demand==2));
        bool before=read || (edge && demand);
        bool after=x && edge;
        bool forward=(x && read) || (after && demand);
        bool backward=x && before;
        if(forward!=backward || ((acc==2 || concrete) && !(acc || backward))) return false;
    }
    /* A concrete assignment chooses one source. All rows are read
     * from the pre-state. A non-selected destination keeps identity. */
    for(unsigned i=0;i<64;i++) {
        bool same=i&1,hit=i&2,source=i&4,may=i&8,must=i&16,alias=i&32;
        if((hit&&!may)||(must&&!hit)||(source&&!alias)) continue;
        bool concrete=hit?source:same;
        bool represented=(may&&alias)||(!must&&same);
        if(concrete&&!represented) return false;
    }
    return true;
}

static bool row_extent(void) {
    static_assert(sizeof(uint64_t)==8 && SIZE_MAX>=536870912u);
    /* n=64q+r. Positive r permits last index q, zero r only q-1. */
    for(unsigned r=0;r<64;r++) {
        uint64_t q=UINT32_MAX/64u, delta=(r+63)/64;
        if(delta!=(r!=0) || (q+delta)>SIZE_MAX/sizeof(uint64_t)) return false;
        for(unsigned bit=0;bit<64;bit++)
            if(bit<r && !delta) return false;
    }
    return true;
}

static bool take(const char **p,const char *line) {
    size_t n=strlen(line);
    if(strncmp(*p,line,n)) return false;
    *p+=n;
    return true;
}
static bool replay(const char *p) {
    char line[128];
    if(!take(&p,"GD13/1\n")) return false;
    /* The source-bound run(3) creates one fresh int and a separate
     * enclosing stack object. Project Pair.x into Watch.ref by value. */
    for(unsigned epoch=1;epoch<=3;epoch++) {
        snprintf(line,sizeof line,"claim %u 4096 0 4 4\n",epoch);
        if(!take(&p,line)) return false;
        unsigned x=epoch,y=0,watch=x;
        unsigned pending[2]={x,watch};
        for(unsigned j=0;j<2;j++) {
            snprintf(line,sizeof line,"observe %u %u\n",pending[j],epoch);
            if(!take(&p,line)) return false;
            pending[j]=0;
        }
        x=y;
        if(pending[0] || pending[1] || x==epoch) return false;
        snprintf(line,sizeof line,"release %u 4096 0\nobserve %u 9\n",epoch,x);
        if(!take(&p,line)) return false;
    }
    if(!take(&p,"release 3 0 0\n")) return false;
    for(unsigned mode=0;mode<4;mode++) {
        bool acquired=mode!=0,configured=mode>=2;
        int fd=configured?3:-1;
        int rc=configured && mode!=3?0:-1;
        snprintf(line,sizeof line,"stream %u %d %u %d %u 0\n",mode,fd,
                 (unsigned)configured,rc,(unsigned)acquired);
        if(!take(&p,line)) return false;
    }
    return !*p;
}
int main(int argc,char **argv) {
    if(argc<2 || argc>3 || (argc==3 && strcmp(argv[2],"--mutations"))) return 2;
    FILE *in=fopen(argv[1],"rb");
    if(!in) return 4;
    char data[4098];
    size_t n=fread(data,1,sizeof data-1,in);
    if(ferror(in)||fclose(in)) return 4;
    if(n>4096) return 3;
    if(memchr(data,0,n)) return 5;
    data[n]=0;
    if(strncmp(data,"GD13/",5)==0 && n>=6 && data[5]!='1') return 2;
    if(!projection() || !inclusion() || !row_extent() || !replay(data)) return 1;
    printf("GD13 %zu bytes, projection closure and demand inclusion passed\n",n);
    if(argc==3) {
        clock_t a=clock();
        for(unsigned j=0;j<1000;j++) if(!replay(data)) return 1;
        clock_t b=clock();
        for(size_t i=0;i<n;i++) {
            char c=data[i];
            data[i]^=1;
            if(replay(data)) return 1;
            data[i]=0;
            if(replay(data)) return 1;
            data[i]=c;
        }
        data[n]='!';data[n+1]=0;
        if(replay(data)) return 1;
        printf("GD13 %zu refusals, %.3f us/replay, %.3f ms campaign\n",
               2*n+1,1000.0*(b-a)/CLOCKS_PER_SEC,1000.0*(clock()-b)/CLOCKS_PER_SEC);
    }
}
