#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include "gd7_format.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static bool accept(const char **p,const char *word){
    *p+=strspn(*p," \t\n");
    size_t n=strlen(word);
    if(strncmp(*p,word,n))return false;
    *p+=n;return true;
}
/* Interpret the two row folds of sc_apply_loan_call at one arbitrary
 * site bit (also the invalid bit). A source list contributes its OR.
 * The temporary slice is private and disjoint from all row operands. */
static bool call(const char *unit){
    const char *p=strstr(unit,"static bool sc_apply_loan_call(");
    const char *loop="for (const ScLoanEffect *row = call->effects; row != nullptr; row = row->next) {";
#define readop(x) do { if(!accept(&p,x))return false; }while(0)
    if(!p)return false;
    readop("static bool sc_apply_loan_call(ScBorrowState *st, uint32_t base, const ScLoanCall *call,");
    readop("ScLoan *loans, uint32_t site) {");
    readop("bool growth = false;");
    readop("uint32_t tmp = base;");
    readop(loop);
    readop("sc_bitset_clear_all(&st->loans[tmp]);");
    readop("st->invalid[tmp] = false;");
    readop("for (const ScLoanRange *r = row->sources; r != nullptr; r = r->next)");
    readop("sc_loan_assign(st, tmp, r->first,");
    bool accumulate=accept(&p,"true");
    if(!accumulate)readop("false");
    readop(");");
    readop("++tmp;");
    readop("}");
    readop("tmp = base;");
    readop(loop);
    readop("if (row->returned_parent) growth");
    bool retain=accept(&p,"|=");
    if(!retain)readop("=");
    readop("sc_extend_ancestry(loans, site, &st->loans[tmp]);");
    readop("for (const ScLoanRange *r = row->destinations; r != nullptr; r = r->next)");
    readop("sc_loan_assign(st, r->first, tmp,");
    bool dynamic=accept(&p,"r->weak");
    if(!dynamic)readop("true");
    readop(");");
    readop("++tmp;");
    readop("}");
    readop("return growth;");
    readop("}");
#undef readop
    /* Prefix induction. 'prefix' summarizes arbitrary earlier sources,
       'old' the destination after arbitrary earlier ordered writes. */
    for(unsigned i=0;i<128;i++){
        bool prefix=i&1,src=i&2,old=i&4,weak=i&8,parent=i&16,changed=i&32,grew=i&64;
        bool tmp=src||(accumulate&&prefix);
        bool result=tmp||((!dynamic||weak)&&old);
        bool growth=parent?(grew||(retain&&changed)):changed;
        if(tmp!=(prefix||src)||result!=(prefix||src||(weak&&old))||
           growth!=(changed||(parent&&grew)))return false;
    }
    return true;
}
static void status(const char *file,int code){
    Result r=run_command((const char *[]){"build/tests/gd7_check",file,"verification/gd7.sc",nullptr});
    REQUIRE(r.status==code);
    free_result(r);
}
int main(void){
    char path[]="build/tests/gd7-invalid.XXXXXX";
    int fd=mkstemp(path);
    REQUIRE(fd>=0&&!close(fd));
    status(path,1);
    for(unsigned i=2;i<=3;i++){
        Certificate c={.version=i==2?8:7,.count=Capacity+1};
        FILE *f=fopen(path,"wb");
        REQUIRE(f&&fwrite(&c,sizeof c,1,f)&&!fclose(f));
        status(path,i);
    }
    REQUIRE(!unlink(path));
    status(path,4);
    for(unsigned i=0;i<2;i++){
        Blob unit=read_file(i?"build/tests/gd7_debug.i":"build/obj-release/check/borrowck.i");
        REQUIRE(call(unit.data));
        const char *from[]={"true);","|= sc_extend","r->weak);"};
        const char *to[]={"false);","=  sc_extend","true   );"};
        for(unsigned j=0;j<3;j++){
            char *s=strstr(strstr(unit.data,"static bool sc_apply_loan_call("),from[j]);
            REQUIRE(s);
            size_t n=strlen(from[j]);
            char *copy=malloc(unit.size+8);
            REQUIRE(copy);
            memcpy(copy,unit.data,s-unit.data);
            strcpy(copy+(s-unit.data),to[j]);
            strcat(copy,s+n);
            REQUIRE(!call(copy));
            free(copy);
        }
        free(unit.data);
        const char *bin=i?"build/tests/gd7-native":"build/tests/gd7-fil";
        Result r=run_command((const char *[]){"build/safec23","build","--no-review",
            i?"--backend=native":"--backend=filcc","-o",bin,"verification/gd7.sc",nullptr});
        REQUIRE(!r.status);
        free_result(r);
        r=run_command((const char *[]){bin,nullptr});
        REQUIRE(r.status==3&&!r.out.size&&!r.err.size);
        free_result(r);
    }
    Result r=run_command((const char *[]){"build/safec23","check","verification/gd7_conflict.sc",nullptr});
    REQUIRE(r.status==1&&strstr(r.err.data,"SC0401")&&strstr(r.err.data,"parent borrow written here"));
    free_result(r);
    puts("PASS GD7 frozen call rows, both backends, SC0401 and four negative statuses");
}
