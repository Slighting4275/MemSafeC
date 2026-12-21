#include "subject.inc"
#include "tools/bindgen.c"
int main(void){
    CHECK(sizeof(ScPpToken)==88);
    proof33=stdout;
    FILE *f=tmpfile();
    CHECK(f&&sc_run_bindgen("verification/gd32/selected.h",f));
    char s[1000]={};
    CHECK(!fflush(f)&&!fseek(f,0,SEEK_SET)&&fread(s,1,sizeof s-1,f)&&feof(f)&&!ferror(f)&&!fclose(f));
    printf("draft\n%s",s);
    f=tmpfile();
    CHECK(f&&!sc_run_bindgen("verification/gd32/partial.h",f)&&!ftell(f)&&!fclose(f));
    CHECK(!pending30&&!top30&&!caches33&&!current33&&!last33.v);
    printf("scans %u accepted %u invalid %u returns %u pops %u exits %u failure %u\n",
           scans30,accepted30,invalid30,returns30,pops30,exits30,failed30);
    return ferror(stdout);
}
