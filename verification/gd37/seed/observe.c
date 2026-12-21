#include "seed.inc"
#define sc_srcmgr_load_file load_seed
#include "tools/bindgen.c"
#undef sc_srcmgr_load_file

int main(void) {
    const char *cases[]={"direct","failure","nested","failed_child"};
    for (size_t i=0;i<4;++i) {
        char name[128];
        int n=snprintf(name,sizeof name,"verification/gd37/seed/%s.h",cases[i]);
        CHECK(n>0 && (size_t)n<sizeof name);
        FILE *draft=tmpfile();
        CHECK(draft);
        read_done=false;
        bool ok=sc_run_bindgen(name,draft);
        CHECK(!retained && !loan && read_done && !fclose(draft));
        manager=nullptr;
        owner=nullptr;
        bytes=nullptr;
        printf("exit %d\n",ok);
    }
    return fflush(stdout)!=0 || ferror(stdout);
}
