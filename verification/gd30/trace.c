#include "trace.inc"
#include "tools/bindgen.c"
#define NAME "build/gd30/frames.h"
#include "ordered.inc"
static void route30(const char *s,bool pass,const char *want){
    FILE *f=fopen(NAME,"wb");CHECK(f&&fputs(s,f)>=0&&!fclose(f));
    FILE *o=tmpfile();CHECK(o&&sc_run_bindgen(NAME,o)==pass);
    CHECK(!fflush(o)&&!fseek(o,0,SEEK_SET));
    char buf[4096];size_t len=fread(buf,1,sizeof buf,o);
    CHECK(!ferror(o)&&len<sizeof buf&&!fclose(o));buf[len]=0;
    CHECK(pass?strstr(buf,want)!=nullptr:len==0);
    CHECK(!pending30&&!top30);
}
int main(void){
    write_case(0);unsigned start=run(0,0);CHECK(start==17);
    for(unsigned target=356;target<=358;target++){
        write_case(target-start);threshold30=target;
        for(int order=0;order<6;order++){
            unsigned scans=scans30;
            CHECK(run(order,target)==target&&scans30==scans+1&&!top30&&!pending30);
        }
    }
    threshold30=0;
    route30("int first(void) { return __SAFEC23__ + __STDC_VERSION__; }\n",true,"first(void)");
    route30("int first(void) { return __SAFEC23__ + 0x; }\n",false,"");
    route30("#define C(x,y) x ## y\n#define D(x) x\n#define W(x) int x(int x);\n"
            "W(D(C(wid,get)))\n",true,"widget(int32_t widget)");
    route30("#define E\n#define R R\n#define V(...) __VA_OPT__(__VA_ARGS__)\n"
            "E int V(R)(void); V() E\n",true,"R(void)");
    route30("#define C(x,y) x ## y\n#define S_(x) #x\n#define S(x) S_(x)\n"
            "const char *s = S(C(.,1)); int number(void);\n",true,"number(void)");
    route30("#define C(x,y) x ## y\nC(+,*)\n",false,"");
    route30("#define C(x,y) x ## y\nC(/,*)\n",false,"");
    route30("#define C(x,y) x ## y\nC(name,+)\n",false,"");
    route30("#define M(x,y) x y\n#define I(x) x\nI(first M(second))\n",false,"");
    route30("#define A(x) x\n#define K(x,y) x ## y\n#if A(K(1,0))\nint yes(void);\n#endif\n",true,"yes(void)");
    route30("#define LONG int a; int b; int c; int d; int e; int f; int g; int wide(void);\nLONG\n",
            true,"wide(void)");
    CHECK(!remove(NAME));
    CHECK(returns30==pops30+exits30&&failed30&&empty30&&relocated30&&hidden30);
    CHECK(scans30==accepted30+invalid30+fallback30&&accepted30&&invalid30&&fallback30&&true30&&false30&&hit30);
    printf("scan totals\t%u\taccepted=%u\tfallback=%u\tinvalid=%u\n",scans30,accepted30,fallback30,invalid30);
    printf("argument\thit=%u\ttrue=%u\tfalse=%u\n",hit30,true30,false30);
    printf("return\t%u\tpop=%u\texit=%u\tfailed=%u\tempty=%u\tgrowth=%u\tsuppressed=%u\n",
           returns30,pops30,exits30,failed30,empty30,relocated30,hidden30);
    return ferror(stdout);
}
