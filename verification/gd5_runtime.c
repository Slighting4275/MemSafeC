#include "test_process.h"
#include <stdlib.h>
#include <string.h>
#include "gd5_join.h"
#include "gd5_format.h"
#include <stddef.h>
static void outcome(const char *path,int code){
    Result r=run_command((const char *[]){"build/tests/gd5_check",path,nullptr});
    REQUIRE(r.status==code);free_result(r);
}
static void cases(void){
    const char *path="build/tests/gd5-invalid.bin";
    outcome("build/tests/gd5-missing",4);
    for(unsigned k=1;k<=3;k++){
        Graph head={.version=k==2?0:5};
        head.cfg[0][0].count=Rows+1;
        FILE *f=fopen(path,"wb");
        REQUIRE(f&&fwrite(&head,k==3?offsetof(Graph,cfg)+offsetof(Block5,row):offsetof(Graph,cfg),1,f)==1&&!fclose(f));
        outcome(path,k);
    }
    REQUIRE(!remove(path));
}
static void scan(const char **text,const char *part){
    const char *p=strstr(*text,part);
    REQUIRE(p);*text=p+strlen(part);
}
static void c_projection(void){
    Blob data=read_file("build/tests/gd5.c");
    const char *s=data.data;
    scan(&s,"(sc_print_i64(p->value))");
    scan(&s,"(sc_print_i64(8))");scan(&s,"_sc_drop_struct_Pair((&v))");
    scan(&s,"struct Box outer = { 9 };");scan(&s,"int32_t *p = (&n);");
    const char *right[]={"end","cut","0","stop","5","cut"};
    for(unsigned i=0;i<6;i++){
        char condition[256];
        snprintf(condition,sizeof condition,
            "%s ((({ auto _sc_cmp_a = +(x); auto _sc_cmp_b = +(%s); typeof(_sc_cmp_a + _sc_cmp_b) "
            "_sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; _sc_cmp_x %s _sc_cmp_y; })) != 0)",
            i?"if":"while",right[i],i<2||i==5?"<":"==");
        scan(&s,condition);
        if(!i){
            scan(&s,"struct Pair item = { { 1 }, { 2 } };");
            scan(&s,"bool _sc_live_item = true;");scan(&s,"slots = { nullptr, nullptr };");
        }else if(i==1){
            scan(&s,"*c = (&(*p));");scan(&s,"(*c) = 3");scan(&s,"_Take(slots.a)");
            scan(&s,"consume((_sc_live_item = false, item))");
        }else if(i==2){
            scan(&s,"item = (struct Pair){ { 5 }, { 6 } }), _sc_live_item = true");
            scan(&s,"if (t != nullptr)");scan(&s,"(*p) = 4");scan(&s,"x = (x + 1)");
        }else{
            if(i==4)scan(&s,"auto _sc_ret = (*p);");
            scan(&s,"_sc_drop_struct_Slots((&slots))");scan(&s,"if (_sc_live_item) {");
            scan(&s,"_sc_drop_struct_Pair((&item))");
            if(i==4)scan(&s,"show(&outer);");
            scan(&s,i==3?"break;":i==4?"return _sc_ret;":"continue;");
        }
    }
    scan(&s,"sc_print_i64(7)");scan(&s,"_sc_drop_struct_Slots((&slots))");
    scan(&s,"if (_sc_live_item) {");scan(&s,"_sc_drop_struct_Pair((&item))");
    scan(&s,"auto _sc_ret = (*p);");scan(&s,"show(&outer);");scan(&s,"return _sc_ret;");
    scan(&s,"show((&_sc_self->right))");scan(&s,"show((&_sc_self->left))");
    free(data.data);
}
int main(void){
    cases();c_projection();
    const char *units[]={"build/obj-release/check/moveck.i","build/tests/gd5_debug.i"};
    for(unsigned i=0;i<2;i++){
        Blob unit=read_file(units[i]);
        REQUIRE(joins(unit.data));
        char *q=strstr(unit.data,"a == SC_MV_INIT || b == SC_MV_INIT");
        REQUIRE(q);memcpy(strstr(q,"||"),"&&",2);REQUIRE(!joins(unit.data));
        free(unit.data);
    }
    for(unsigned i=0;i<2;i++){
        const char *bin=i?"build/tests/gd5-native":"build/tests/gd5-fil";
        Result r=run_command((const char *[]){"build/safec23","build","--no-review",
            i?"--backend=native":"--backend=filcc","-o",bin,"verification/gd5.sc",nullptr});
        REQUIRE(!r.status);free_result(r);
        r=run_command((const char *[]){bin,nullptr});
        REQUIRE(r.status==4&&!strcmp(r.out.data,"821998216582177217219821659721219"));free_result(r);
    }
    puts("PASS GD5 joins 36 pairs per configuration, both backends, four negative statuses");
}
