#ifdef ORDER34
static const char *chosen;
#endif
#include "subject.inc"
#include "tools/bindgen.c"
#ifdef ORDER34
int main(int argc,char **argv){
    CHECK(argc==2&&strlen(argv[1])==3);
    chosen=argv[1];CHECK(strchr(chosen,65)&&strchr(chosen,66)&&strchr(chosen,67));
#else
int main(void){
#endif
    CHECK(sizeof(ScPpToken)==88);
    proof33=stdout;
    FILE *f=tmpfile();
    CHECK(f&&sc_run_bindgen("verification/gd32/selected.h",f));
    forget_hides33();
    char s[1000]={};
    CHECK(!fflush(f)&&!fseek(f,0,SEEK_SET)&&fread(s,1,sizeof s-1,f)&&feof(f)&&!ferror(f)&&!fclose(f));
    printf("draft\n%s",s);
    f=tmpfile();
    CHECK(f&&!sc_run_bindgen("verification/gd32/partial.h",f)&&!ftell(f)&&!fclose(f));
    forget_hides33();
    CHECK(!pending30&&!top30&&!caches33&&!current33&&!last33.v);
    printf("scans %u accepted %u invalid %u returns %u pops %u exits %u failure %u\n",
           scans30,accepted30,invalid30,returns30,pops30,exits30,failed30);
    CHECK(!scope34&&!services34&&!live34);
    CHECK(steps34[0]==6&&steps34[1]==4&&steps34[2]==4&&steps34[3]==4);
    CHECK(steps34[4]==2&&steps34[5]==6&&steps34[6]==2&&steps34[7]==2);
    return ferror(stdout);
}
