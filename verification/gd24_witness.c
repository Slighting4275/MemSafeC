/* Actual production static function, separate from the proof kernel. */
#include "../src/front/pp.c"
#include "tools/bindgen.h"
#include <limits.h>
#define ASSERT24(x) do { if (!(x)) {fprintf(stderr,"witness line %d\n",__LINE__);return 1;} } while(0)
int main(void) {
    ScArena a; ScInterner i; ScSourceManager m;
    sc_arena_init(&a,0);
    sc_intern_init(&i,&a,64);
    sc_srcmgr_init(&m);
    ScPpState pp={.arena=&a,.intern=&i,.srcmgr=&m};
    ScPpToken t={.token.int_val=ULLONG_MAX};
    size_t n=0;
    const char *p=sc_pp_text(&pp,&t,&n);
    ASSERT24(n==20 && !strcmp(p,"18446744073709551615"));
    ASSERT24(sc_pp_text(&pp,&t,&n)==p && n==20 && i.count==1);
    t.spelling=sc_span_make(sc_srcmgr_add_buffer(&m,"path","a\0bc",4),1,3);
    const char *slice=sc_pp_text(&pp,&t,&n);
    ASSERT24(n==3 && !memcmp(slice,"\0bc",3));
    for (unsigned j=0;j<9;j++) ASSERT24(sc_srcmgr_add_buffer(&m,"path","x",1)!=SC_FILE_NONE);
    ASSERT24(sc_pp_text(&pp,&t,&n)==slice && n==3);
    t.spelling.offset=4;t.spelling.len=0;
    ASSERT24(sc_pp_text(&pp,&t,&n)==slice+3 && n==0);
    t.generated_spelling=1;
    ASSERT24(sc_pp_text(&pp,&t,&n)==p && n==20);
    t.generated_spelling=2;
    ASSERT24(!*sc_pp_text(&pp,&t,&n) && !n);
    for (unsigned j=1;j<89;j++) {
        char key[32];
        int width=snprintf(key,sizeof key,"k%u",j);
        ASSERT24(width>0 && width<32 && sc_intern(&i,key)==j+1);
    }
    ASSERT24(i.bucket_cap==128 && i.entry_cap==128);
    t=(ScPpToken){.token.int_val=ULLONG_MAX};
    ASSERT24(sc_pp_text(&pp,&t,&n)==p && i.bucket_cap==256 && i.count==89);
    sc_srcmgr_destroy(&m); sc_intern_destroy(&i); sc_arena_destroy(&a);
    FILE *out=tmpfile();
    ASSERT24(out && sc_run_bindgen("verification/gd24_input.h",out) && ftell(out)>0 && !fclose(out));
    puts("witness\tbindgen raw relocated empty generated invalid decimal miss rehash-hit");
    return 0;
}
