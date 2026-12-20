/* Observations only. Exercise later realloc and rehash with long-lived
   macro symbols. Never substitute these for the quantified proof. */
#include "test_process.h"
#include <string.h>
static void check(const char *path,int code,const char *text){
    Result r=run_command((const char *[]){"build/safec23","bindgen",path,nullptr});
    if(r.status!=code || !strstr(code?r.err.data:r.out.data,text)){
        fprintf(stderr,"status %d\n%s\n%s\n",r.status,r.err.data,r.out.data);
        fail_at(__FILE__,__LINE__,text);
    }
    printf("observed\t%d\t%s\n",code,text);
    free_result(r);
}
int main(void){
    const char *path="build/gd25/route.h";
    check("build/gd25/absent.h",1,"SC0005");
    write_file(path," \t\r\n\f\v");
    check(path,0,"Draft Safe C23");
    write_file(path,"#define defined 1\n");
    check(path,1,"SC0029");
    write_file(path,"extern int incomplete(\n");
    check(path,1,"error[");
    FILE *f=fopen(path,"w");
    REQUIRE(f);
    fputs("#define ARGS(...) __VA_OPT__(__VA_ARGS__)\n",f);
    for(unsigned i=0;i<800;i++)fprintf(f,"extern int longer_name_%u(int value_%u);\n",i,i);
    fputs("#if defined(__SAFEC23__)\nextern int survived(ARGS(int param));\n#endif\n",f);
    REQUIRE(!ferror(f)&&!fclose(f));
    check(path,0,"survived(int32_t param)");
    return 0;
}
