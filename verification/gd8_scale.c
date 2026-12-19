#define _POSIX_C_SOURCE 200809L
#include "driver/frontend.h"
#include "check/borrowck.c"
#include <time.h>
#include <sys/resource.h>
#define ok(e) do{if(!(e)){fprintf(stderr,"failed %d n=%u\n",__LINE__,width);exit(1);}}while(0)
static unsigned width,observed;
static void sc_verify_dynamic(const ScMirFunc *f,ScLoan *loans,unsigned n,unsigned **maps,
                              ScBorrowState *in,ScBorrowState *out,ScBorrowState *tmp){
    (void)maps;(void)tmp;
    if(!n)return;
    ok(n==width+2&&f->loan_slots==2*width&&f->block_count==4);
    for(unsigned i=1;i<n;i++)ok(sc_bitset_test(&loans[i].parents,0)&&sc_bitset_test(&loans[i].ancestors,0));
    for(unsigned j=0;j<width;j++){
        unsigned pos=f->local_count+j;
        ok(!in[1].invalid[pos]);
        for(unsigned site=0;site<n;site++){
            ok(sc_bitset_test(&in[1].loans[pos],site)==(site>j));
            ok(sc_bitset_test(&out[2].loans[pos],site)==(site>j+1||site==n-1));
        }
    }
    ++observed;
}
static void measure(void){
    char *src=nullptr;
    size_t bytes=0;
    FILE *f=open_memstream(&src,&bytes);
    ok(f);
    fprintf(f,"struct List { ");
    for(unsigned j=0;j<width;j++)fprintf(f,"const int *v%u; ",j);
    fprintf(f,"};\nint shift(uint64_t x) { int r=7; int *p=&r; struct List h={");
    for(unsigned j=0;j<width;j++)fprintf(f,"%s&*p",j?",":"");
    fprintf(f,"}; while(x>0){\n");
    for(unsigned j=1;j<width;j++)fprintf(f,"h.v%u=h.v%u;\n",j-1,j);
    fprintf(f,"h.v%u=&*p; x=x-1; }\nint y=0;\n",width-1);
    for(unsigned j=0;j<width;j++)fprintf(f,"y=*h.v%u;\n",j);
    fprintf(f,"*p=y;return *p;}\nint main(void){return shift(%u);}\n",2*width);
    ok(!fclose(f));
    ScTargetInfo target;
    ok(sc_target_parse("x86_64-linux-gnu",&target));
    ScFrontendSource input={.path="many.sc",.text=src,.length=bytes};
    clock_t start=clock();
    ScFrontend fe;
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&target,.diagnostics=stderr});
    observed=0;
#ifdef SC_VERIFY_GD9_COST
    rounds=scheduled=skipped=queries=folds=0;
#endif
    ok(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED&&observed==1);
    sc_frontend_destroy(&fe);
#ifdef SC_VERIFY_GD9_COST
    fprintf(stderr,"width %u rounds %llu transfers %llu skipped %llu queries %llu folds %llu\n",width,
        (unsigned long long)rounds,(unsigned long long)scheduled,(unsigned long long)skipped,
        (unsigned long long)queries,(unsigned long long)folds);
#endif
    printf("holders-%u %.6f %u\n",width,1000.*(clock()-start)/CLOCKS_PER_SEC,width*(width+2)*2);
    fflush(stdout);free(src);
}
int main(int argc,char **argv){
    unsigned limit=argc==1?128:argc==2?(unsigned)strtoul(argv[1],nullptr,10):0;
    if(!limit||limit>2048)return 2;
    for(width=1;width<=limit;width*=2)measure();
}
