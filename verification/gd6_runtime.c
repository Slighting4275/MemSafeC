#define _POSIX_C_SOURCE 200809L
#include "test_process.h"
#include "gd6_format.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
/* Evaluate the small two-guard language, preserving short circuit order.
 * Atom values range over all truth classes including invalid local and
 * absent type. Evaluation of an unguarded dereference is a rejection. */
static bool accept(const char **p,const char *word){
    *p+=strspn(*p," \t\n");
    size_t n=strlen(word);
    if(strncmp(*p,word,n))return false;
    *p+=n;return true;
}
static bool partial(const char *unit){
    const char *start=strstr(unit,"static void sc_check_partial_move(");
    if(!start)return false;
    const char *terms[]={"s->src.local >= fn->local_count","s->src.field_depth == 0",
        "s->src.has_deref","root == nullptr","root->kind != SC_TY_STRUCT","!sc_type_is_owned(root)"};
    for(unsigned mask=0;mask<64;mask++){
        const char *p=start;
        if(!accept(&p,"static void sc_check_partial_move(ScDiagEngine *diag, const ScMirFunc *fn, const ScMirStmt *s) {"))return false;
        bool returned=false;
        for(unsigned g=0;g<2;g++){
            if(g){
                if(!accept(&p,"const ScType *root = fn->locals[s->src.local].type;"))return false;
                if(!returned&&(mask&1))return false;
            }
            if(!accept(&p,"if ("))return false;
            do{
                unsigned i=0;
                while(i<6&&!accept(&p,terms[i]))i++;
                if(i==6||(!g&&i>=3))return false;
                if(!returned){
                    if(i>=4&&(mask&8))return false;
                    returned=(mask>>i)&1;
                }
            }while(accept(&p,"||"));
            if(!accept(&p,") return;"))return false;
        }
        if(!accept(&p,"sc_diag_error(diag, \"SC0306\", s->span,")||
            !accept(&p,"\"cannot move an owned field out of a struct that drops its fields; empty the field with _Take\");")||
            !accept(&p,"}")||returned!=(mask!=0))return false;
    }
    return true;
}
static void status(const char *path,int expected){
    Result r=run_command((const char *[]){"build/tests/gd6_check",path,"build/tests/gd6.c",nullptr});
    REQUIRE(r.status==expected);free_result(r);
}
int main(void){
    char file[]="build/tests/gd6-invalid.XXXXXX";
    int fd=mkstemp(file);
    REQUIRE(fd>=0&&!close(fd));
    status(file,1);
    for(unsigned k=2;k<=3;k++){
        Header h={.version=k==2?7:6,.blocks={13,32,62}};
        Block b={.count=MAXI+1};
        FILE *out=fopen(file,"wb");
        REQUIRE(out&&fwrite(&h,sizeof h,1,out)&&fwrite(&b,offsetof(Block,row),1,out)&&!fclose(out));
        status(file,k);
    }
    REQUIRE(!unlink(file));status(file,4);
    for(unsigned k=0;k<2;k++){
        Blob unit=read_file(k?"build/tests/gd5_debug.i":"build/obj-release/check/moveck.i");
        REQUIRE(partial(unit.data));
        char *s=strstr(unit.data,"static void sc_check_partial_move(");
        char *op=strstr(s,"||");
        REQUIRE(op);*op='&';REQUIRE(!partial(unit.data));
        free(unit.data);
    }
    for(unsigned j=0;j<2;j++)for(unsigned k=0;k<2;k++){
        const char *paths[][2]={{"build/tests/gd6-fil","build/tests/gd6-native"},
            {"build/tests/gd6-owned-fil","build/tests/gd6-owned-native"}};
        const char *bin=paths[j][k];
        Result r=run_command((const char *[]){"build/safec23","build","--no-review",
            k?"--backend=native":"--backend=filcc","-o",bin,j?"verification/gd6_owned.sc":"verification/gd6.sc",nullptr});
        REQUIRE(!r.status);free_result(r);
        r=run_command((const char *[]){bin,nullptr});
        REQUIRE(r.status==(j?0:3)&&!strcmp(r.out.data,j?"7":"912891285512895"));
        free_result(r);
    }
    puts("PASS GD6 partial move guard, two backends, four negative statuses");
}
