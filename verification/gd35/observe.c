#define main original35
#include "gd34/derive.c"
#undef main
static_assert(sizeof(ScPpTokens)==24 && offsetof(ScPpTokens,data)==0);
static_assert(offsetof(ScPpTokens,len)==8 && offsetof(ScPpTokens,cap)==16);
static_assert(sizeof(ScPpToken)==88 && offsetof(ScMacroArg,expansion)==16);
#ifdef ORDER34
int main(int argc,char **argv){
    int code=original35(argc,argv);
#else
int main(int argc,char **argv){
    CHECK(argc==1 || (argc==2 && !strcmp(argv[1],"min")));
    minimal35=argc==2;
    int code=0;
    if(minimal35){
        proof33=stdout;
        FILE *f=tmpfile();
        CHECK(f && sc_run_bindgen("verification/gd35/min.h",f));
        forget_hides33();
        char text[1024]={};
        CHECK(!fflush(f)&&!fseek(f,0,SEEK_SET)&&fread(text,1,sizeof text-1,f)&&feof(f)&&!ferror(f)&&!fclose(f));
        printf("draft\n%s",text);
    }else code=original35();
#endif
    CHECK(!code && !active35 && !scope34 && !services34 && !live34 && !current33);
    CHECK(cuts35==(minimal35?1:15) && pops35==(minimal35?1:2));
    CHECK(!words35 && paste35==(minimal35?0:3));
    if(!minimal35)CHECK(via536==2 && via546==1 && via508==1);
    const unsigned expected[]={0,1,2,3,0,1,2,3,0,1,2,0,1,2,3};
    if(!minimal35)for(size_t i=0;i<cuts35;i++)CHECK(sites35[i]==expected[i]);
    CHECK(!misses35 || misses35==cuts35);
    return misses35?74:ferror(stdout);
}
