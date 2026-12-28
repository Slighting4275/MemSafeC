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
 * site bit (also the invalid bit). A source list contributes its OR, by
 * what the row may keep of each source. The row's own loan joins it last.
 * The temporary slice is private and disjoint from all row operands. */
static bool call(const char *unit){
    const char *p=strstr(unit,"static bool sc_apply_loan_call(");
    const char *loop="for (const ScLoanEffect *row = call->effects; row != nullptr; row = row->next) {";
#define readop(x) do { if(!accept(&p,x))return false; }while(0)
    if(!p)return false;
    readop("static bool sc_apply_loan_call(ScBorrowState *st, uint32_t base, const ScLoanCall *call,");
    readop("ScLoan *loans, uint32_t site, uint32_t issued, uint32_t stride) {");
    readop("bool growth = false;");
    readop("uint32_t tmp = base;");
    readop(loop);
    readop("sc_bitset_clear_all(&st->loans[tmp]);");
    readop("st->invalid[tmp] = false;");
    readop("bool own = row->issues || row->returned_parent || row->taken;");
    readop("uint32_t loan = row->issues ? issued : site;");
    readop("if (row->issues) issued += stride;");
    readop("for (const ScLoanRange *r = row->sources; r != nullptr; r = r->next) {");
    readop("if (own && (r->derived || row->taken)) growth");
    bool retain=accept(&p,"|=");
    if(!retain)readop("=");
    readop("sc_extend_ancestry(loans, loan, &st->loans[r->first]);");
    readop("if (r->copied && !row->taken) sc_loan_assign(st, tmp, r->first,");
    bool accumulate=accept(&p,"true");
    if(!accumulate)readop("false");
    readop(");");
    readop("sc_inherit_invalid(st, tmp, r->first);");
    readop("}");
    readop("if (own) sc_bitset_set(&st->loans[tmp], loan);");
    readop("++tmp;");
    readop("}");
    readop("tmp = base;");
    readop(loop);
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
    for(unsigned i=0;i<4096;i++){
        bool prefix=i&1,src=i&2,old=i&4,weak=i&8,own=i&16,changed=i&32,grew=i&64;
        bool copied=i&128,derived=i&256,taken=i&512,site=i&1024,bad=i&2048;
        if(taken&&!own)continue;
        bool keeps=copied&&!taken;
        bool tmp=keeps?src||(accumulate&&prefix):prefix;
        tmp=tmp||(own&&site);
        bool result=tmp||((!dynamic||weak)&&old);
        bool parent=own&&(derived||taken);
        bool growth=parent?(grew||(retain&&changed)):changed;
        if(tmp!=(prefix||(keeps&&src)||(own&&site))||result!=(tmp||(weak&&old))||
           growth!=(changed||(parent&&grew)))return false;
        /* The invalid bit comes from every source, also from one that the
           row neither copies nor refers into. A weak copy keeps an earlier one. */
        bool invalid=keeps?bad||(accumulate&&prefix):prefix;
        invalid=invalid||bad;
        if(invalid!=(prefix||bad))return false;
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
