/* Standalone closed-source replay. No frontend or solver definitions. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
static const char source[] = {
#embed "gd10_case.sc"
,0};
static char expected[2048];
static size_t used;
static void emit(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(expected + used, sizeof expected - used, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= sizeof expected - used) exit(3);
    used += (size_t)n;
}
static void check(bool ok) { if (!ok) exit(1); }
static size_t read_input(const char *file, char *data, size_t cap) {
    FILE *f = fopen(file,"rb");
    if (!f) exit(4);
    size_t n = fread(data,1,cap,f);
    if (ferror(f) || fclose(f)) exit(4);
    if (n == cap) exit(3);
    return n;
}
static void coordinates(void) {
    unsigned cases=0,weak=0,strong=0;
    for(unsigned bits=0;bits<1024;bits++){
        bool old=bits&1,src=bits&2,hit=bits&4,sibling=bits&8;
        bool aold=bits&16,asrc=bits&32,may=bits&64,must=bits&128;
        bool post=bits&256,observe=bits&512;
        if((old&&!aold)||(src&&!asrc)||(hit&&!may)||(must&&(!hit||sibling)))continue;
        bool concrete=hit?src:old;
        bool abstract=(!must&&aold)||(may&&asrc);
        check(!concrete||abstract);
        check(!sibling||!old||abstract);
        bool need_old=post&&!must;
        bool need_src=may&&(post||observe);
        check(!(post&&!hit)||need_old);
        check(!(post&&hit)||need_src);
        check(!(observe&&hit)||need_src);
        check(!(post&&sibling)||need_old);
        cases++;
        if(must)strong++;else weak++;
    }
    check(cases==252 && weak==216 && strong==36);
}
/* Structural fold over an arbitrary finite list of contributions.
 * The accumulator contains the union of every witness in the prefix.
 * Check the empty case and preservation for one arbitrary origin,
 * including an independent sibling and a demanded successor. */
static void induction(void) {
    for (unsigned b=0; b<256; b++) {
        bool prefix=b&1, summary=b&2, selected=b&4, possible=b&8;
        bool concrete=b&16, abstract=b&32, future=b&64, read=b&128;
        if ((prefix&&!summary)||(selected&&!possible)||(concrete&&!abstract)) continue;
        bool witness=prefix||(selected&&concrete);
        bool next=summary||(possible&&abstract);
        check(!witness||next);
        check(!((future||read)&&selected)||((future||read)&&possible));
        check(!prefix||next);
    }
    check(0u==(0u|0u));
}
static void derive(void) {
    check(strstr(source,"struct Cell { const int *ref; const int *other; };") &&
          strstr(source,"[[sc::drop(commit)]] struct Job { int enabled; struct Cell *target; };") &&
          strstr(source,"if (j->enabled) { j->target->ref = j->target->other; }") &&
          strstr(source,"if (choose) { dest = &b; }") &&
          strstr(source,"return *a.ref * 10 + *b.ref;"));
    unsigned values[3];
    check(sscanf(strstr(source,"int x ="),"int x = %u; int y = %u; int z = %u;",
                 values,values+1,values+2)==3);
    char roots[4];
    check(sscanf(strstr(source,"struct Cell a ="),"struct Cell a = {&%c,&%c}; struct Cell b = {&%c,&%c};",
                 roots,roots+1,roots+2,roots+3)==4);
    /* Two formals, then one declaration and one literal per integer.
     * Each Cell reserves its local, initializer and two address temporaries.
     * The two final reads each produce a projection and a dereference. */
    unsigned first=2+2*3, second=first+4, dest=second+4;
    unsigned task=dest+3, left=task+2, right=left+4, count=right+3;
    unsigned holder[]={count,count+1,count+4,count+5};
    unsigned origins[4]={}, demand=0, output=0;
    emit("GD10 1\n");
    for (unsigned i=0;i<4;i++) {
        check(roots[i]>='x' && roots[i]<='z');
        emit("site %u %u 0\n",i,2+2*(unsigned)(roots[i]-'x'));
    }
    emit("site 4 %u 1\nsite 5 %u 1\n",first,second);
    for (unsigned path=0;path<4;path++) {
        unsigned cell[]={0,1,2,3};
        unsigned to=(path>>1)*2;
        unsigned live=(1u<<0)|(1u<<2);
        if (path&1) {
            cell[to]=cell[to+1];
            live=(live&~(1u<<to))|(1u<<(to+1));
        }
        demand |= live;
        for (unsigned i=0;i<4;i++) origins[i]|=1u<<cell[i];
        output=100*output+10*values[roots[cell[0]]-'x']+values[roots[cell[2]]-'x'];
    }
    check(output==35753537 && demand==(origins[0]|origins[2]));
    for (unsigned i=4;i;i-=2) emit("copy %u %u\n",holder[i-1],holder[i-2]);
    emit("drop %u:%u",count+8,(1u<<4)|(1u<<5));
    for (unsigned i=0;i<4;i++) emit(" %u:%u:0",holder[i],1u<<i);
    emit("\nafter");
    for (unsigned i=0;i<4;i++) emit(" %u:%u:0",holder[i],origins[i]);
    emit("\nread %u:%u\nread %u:%u\n",left,origins[0],right,origins[2]);
    /* Failure before publication leaves the preceding generation alone.
     * Header failure attempts one allocation. Backing failure attempts
     * two and releases only the unlinked header. Both guards precede
     * allocation. The final success run owns three header/data pairs. */
    for (unsigned previous=0;previous<2;previous++)
        for (unsigned stop=1;stop<=4;stop++)
            emit("trap %u %u %u %u %u\n",stop,previous,stop<=2?stop:0,
                 (unsigned)(stop==2),previous*91);
    emit("released %u %u 0\n",2*3,2*3+1);
}
static int replay(const char *data,size_t n) {
    if (n>=6 && !memcmp(data,"GD10 ",5) && data[5]!='1') return 2;
    return n!=used || memcmp(data,expected,n);
}
int main(int argc,char **argv) {
    if (argc!=3 && argc!=4) return 4;
    char data[sizeof expected];
    size_t n=read_input(argv[1],data,sizeof data);
    if (n!=sizeof source-1 || memcmp(data,source,n)) return 2;
    coordinates();
    induction();
    derive();
    n=read_input(argv[2],data,sizeof data);
    int status=replay(data,n);
    if (status) return status;
    if (argc==4) {
        if (strcmp(argv[3],"--mutations")) return 2;
        for (size_t i=0;i<n;i++) {
            data[i]^=1;
            check(replay(data,n)!=0);
            data[i]^=1;
            check(replay(data,i)!=0);
        }
        check(replay(data,n+1)!=0);
        printf("GD10 %zu mutations, truncations and trailing data refused\n",2*n+1);
    }
    printf("GD10 %zu bytes, 252 coordinates, masks 3 and 12, output 35753537\n",n);
}
