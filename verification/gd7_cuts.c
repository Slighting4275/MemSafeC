#define _POSIX_C_SOURCE 200809L
#include "driver/frontend.h"
#include "check/borrowck.c"
#include <time.h>
static unsigned width,depth,split,seen,accepted,rejected,rows;
#define ok(e) do{if(!(e)){fprintf(stderr,"rule %d width %u depth %u split %u\n",__LINE__,width,depth,split);exit(1);}}while(0)
static void sc_verify_dynamic(const ScMirFunc *f,ScLoan *loans,unsigned n,unsigned **maps,
                              ScBorrowState *in,ScBorrowState *out,ScBorrowState *tmp){
    (void)maps;(void)tmp;
    if(!n)return;
    unsigned base=f->local_count;
    ok(n==width+2&&f->loan_slots>=2*width&&f->block_count==4);
    for(unsigned i=1;i<n;i++)ok(sc_bitset_test(&loans[i].parents,0)&&sc_bitset_test(&loans[i].ancestors,0));
    for(unsigned j=0;j<width;j++){
        unsigned pos=base+j;
        ok(!in[1].invalid[pos]&&!in[3].invalid[pos]&&out[3].invalid[pos]);
        for(unsigned site=0;site<n;site++){
            ok(sc_bitset_test(&in[3].loans[pos],site)==(site>j));
            ok(sc_bitset_test(&out[2].loans[pos],site)==(site>j+1||site==n-1));
            rows+=2;
        }
    }
    ++seen;
}
static void leaf(FILE *f,unsigned i){
    fputs("h",f);
    for(unsigned j=0;j<depth;j++)fputs(".inner",f);
    fprintf(f,".v%u",i);
}
static void one(void){
    char *src=nullptr,*err=nullptr;
    size_t len=0,bytes=0;
    FILE *f=open_memstream(&src,&len),*d=open_memstream(&err,&bytes);
    ok(f&&d);
    fprintf(f,"struct S0 { ");
    for(unsigned j=0;j<width;j++)fprintf(f,"const int *v%u; ",j);
    fprintf(f,"};\n");
    for(unsigned j=1;j<=depth;j++)fprintf(f,"struct S%u { struct S%u inner; };\n",j,j-1);
    fprintf(f,"int shift(uint64_t x) { int r=7; int *p=&r; struct S%u h=",depth);
    for(unsigned j=0;j<=depth;j++)fputc('{',f);
    for(unsigned j=0;j<width;j++)fprintf(f,"%s&*p",j?",":"");
    for(unsigned j=0;j<=depth;j++)fputc('}',f);
    fprintf(f,"; while(x>0){\n");
    for(unsigned j=1;j<width;j++){leaf(f,j-1);fputc('=',f);leaf(f,j);fputs(";\n",f);}
    leaf(f,width-1);
    fprintf(f,"=&*p; x=x-1; }\nint y=0;\n");
    for(unsigned j=0;j<=width;j++){
        if(j==split)fputs("*p=2;\n",f);
        if(j!=width){fputs("y=*",f);leaf(f,j);fputs(";\n",f);}
    }
    fprintf(f,"return y;}\nint main(void){return shift(%u);}\n",2*width);
    ok(!fclose(f));
    ScTargetInfo t;
    ok(sc_target_parse("x86_64-linux-gnu",&t));
    ScFrontendSource input={.path="cut.sc",.text=src,.length=len};
    ScFrontend fe;
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=d});
    seen=0;
    bool good=sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED;
    sc_frontend_destroy(&fe);
    ok(!fclose(d));
    if(!seen||good!=(split==width))fprintf(stderr,"%s\n%s\n",src,err);
    ok(seen==1&&good==(split==width));
    if(good)accepted++;
    else {ok(strstr(err,"SC0401")&&strstr(err,"parent borrow written here"));rejected++;}
    free(src);free(err);
}
int main(void){
    for(width=1;width<=8;width++)for(depth=0;depth<=4;depth++)
        for(split=0;split<=width;split++)one();
    printf("PASS accepted %u required conflicts %u site comparisons %u\n",accepted,rejected,rows);
}
