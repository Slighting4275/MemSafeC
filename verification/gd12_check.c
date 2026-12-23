#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Exact grammar for the closed campaign. No frontend headers or generator. */
static bool take(const char **input,const char *literal) {
    size_t length=strlen(literal);
    if (strncmp(*input,literal,length)) return false;
    *input+=length;
    return true;
}

static int field(const char **input) {
    if (take(input,"x")) return 1;
    if (take(input,"y")) return 2;
    return 0;
}

static bool program(const char *p,unsigned index,bool accepted) {
    if (!take(&p,"struct Pair { const int *x; const int *y; }; int test(int c){arena a {"
                 "int *p=arena_alloc(a,int); *p=7; int z=1; struct Pair h={")) return false;
    unsigned dependent=0;
    for (unsigned bit=1;bit<=2;bit*=2) {
        if (take(&p,"p")) dependent|=bit;
        else if (!take(&p,"&z")) return false;
        if (!take(&p,bit==1 ? "," : "}; ")) return false;
    }
    bool conditional=take(&p,"if(c)");
    if (!take(&p," h.")) return false;
    unsigned dst=field(&p);
    if (!dst || !take(&p,"=h.")) return false;
    unsigned src=field(&p);
    if (!src || !take(&p,"; ")) return false;
    bool deferred=take(&p,"defer { sc_print_i64(*h.x); }");
    if (!take(&p," arena ")) return false;
    bool release=take(&p,"free");
    if (!release && !take(&p,"reset")) return false;
    if (!take(&p," a; ")) return false;
    bool replaced=take(&p,"h.x=&z;");
    if (!take(&p," return *h.")) return false;
    unsigned use=field(&p);
    if (!use || !take(&p,"+c; }} int main(void){return test(0);}\n") || *p) return false;
    unsigned key=dependent+4*(dst-1)+8*(src-1)+16*(use-1)+32*conditional+
                 64*release+128*deferred+256*replaced;
    if (key!=index) return false;

    /* Pull observations back across the post-service replacement and the
     * pre-service assignment. A skipped branch keeps the old destination. */
    unsigned demand=use | (deferred ? 1u : 0u);
    if (replaced) demand&=~1u;
    unsigned before=demand & ~dst;
    if (demand & dst) before|=src;
    if (conditional) before|=demand;
    return accepted==((before & dependent)==0);
}

/* Arbitrary origin and observation coordinates. For a scalar update edge
 * the pullback must agree with forward visibility, including may-skip. */
static bool transfer(void) {
    for (unsigned v=0;v<64;++v) {
        bool old=v&1, source=v&2, read=v&4, skip=v&8, sibling=v&16, other=v&32;
        bool forward=(read && (source || (skip && old))) || (sibling && other);
        bool backward=(old && read && skip) || (source && read) || (other && sibling);
        if (forward!=backward) return false;
    }
    return true;
}

static bool line(const char **input,char *out,size_t size) {
    const char *end=strchr(*input,'\n');
    if (!end || (size_t)(end-*input)>=size-1) return false;
    size_t length=(size_t)(end-*input)+1;
    memcpy(out,*input,length);
    out[length]=0;
    *input=end+1;
    return true;
}

static bool replay(const char *input) {
    if (!take(&input,"GD12/1\n")) return false;
    for (unsigned i=0;i<512;++i) {
        char source[768];
        if (!line(&input,source,sizeof source)) return false;
        bool accepted=take(&input,"1\n");
        if (!accepted && !take(&input,"0\n")) return false;
        if (!program(source,i,accepted)) return false;
    }
    for (int n=0;n<=7;++n) {
        char contents[]="________";
        memcpy(contents,"abcdefg",(size_t)n);
        for (int result=0;result<4;++result) {
            char row[96];
            bool short_write=n>0 && n<7;
            int expected_write=(result&1) && !short_write ? -1 : n;
            int count=snprintf(row,sizeof row,"%d %d %d %d %d %s %d -1 -1\n",
                n,result,expected_write,n,n,contents,result&2 ? -1 : 0);
            if (count<0 || (size_t)count>=sizeof row || !take(&input,row)) return false;
        }
    }
    if (!take(&input,"limit 0 -1 0 0\nlimit 3 -1 3 0\nlimit 7 7 7 0\n")) return false;
    /* Each loop owns a fresh zeroed int. Deferred and drop observations
     * precede reset. Only the independent stack reference survives. */
    for (unsigned i=1;i<=3;++i) {
        char events[128];
        snprintf(events,sizeof events,"A %u 4 4\nR %u %u\nR %u %u\nD %u 1\nR %u 9\n",
                 i,i,i,i,i,i,i);
        if (!take(&input,events)) return false;
    }
    if (!take(&input,"D 3 0\n")) return false;
    return *input==0;
}

int main(int argc,char **argv) {
    if (argc<2) return 4;
    if (argc>3 || (argc==3 && strcmp(argv[2],"--mutations"))) return 2;
    FILE *file=fopen(argv[1],"rb");
    if (!file) return 4;
    static char data[512*1024];
    size_t length=fread(data,1,sizeof data,file);
    if (ferror(file) || fclose(file)) return 4;
    if (length==sizeof data) return 3;
    if (memchr(data,0,length)) return 5;
    if (!transfer() || !replay(data)) return 1;
    if (argc==3) {
        clock_t start=clock();
        for (unsigned i=0;i<100;++i) if (!replay(data)) return 1;
        printf("replay %.3f us\n",1e4*(clock()-start)/CLOCKS_PER_SEC);
        start=clock();
        unsigned rejected=0;
        for (size_t i=0;i<length;++i) {
            if (data[i]!='\n') continue;
            size_t pos=i ? i-1 : i;
            char saved=data[pos];
            data[pos]=saved=='0' ? '1' : '0';
            if (replay(data)) return 1;
            data[pos]=saved;
            data[i]=0;
            if (replay(data)) return 1;
            data[i]='\n';
            rejected+=2;
        }
        data[length]='!';
        if (length+1>=sizeof data || replay(data)) return 1;
        printf("%u refusals %.3f ms\n",rejected+1,1e3*(clock()-start)/CLOCKS_PER_SEC);
    }
    printf("GD12 %zu bytes, 512 source decisions, 32 partial service traces\n",length);
    return 0;
}
