#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "driver/frontend.h"

[[noreturn]] static void terminal(void){_Exit(77);}
static void *unexpected(size_t n,size_t w){(void)n;(void)w;_Exit(78);}
#define abort terminal
#define calloc unexpected
#include "common/intern.c"
#undef calloc
#include "front/parse.c"
#undef abort

static bool boundary(bool tag) {
    pid_t pid=fork();
    if(pid<0)return false;
    if(!pid){
        if(tag){
            ScToken tokens[]={{.kind=SC_TOK_KW_STRUCT},{.kind=SC_TOK_IDENT},
                              {.kind=SC_TOK_SEMI},{.kind=SC_TOK_EOF}};
            ScParser p={.toks=tokens,.len=4,.local_tag_count=SIZE_MAX};
            (void)sc_parse_block_item(&p);
        }else{
            ScInterner table={.count=1503238553,.bucket_cap=1u<<31,.entry_cap=1u<<31};
            ScSymId id=sc_intern(&table,"x");
            _Exit(id?1:2);
        }
        _Exit(3);
    }
    int status;
    return waitpid(pid,&status,0)==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==77;
}
int main(void){
    /* Only the test translation unit replaces calloc. Normal integration
     * uses the linked production implementation in gd21_parse_test. */
    return !boundary(true)||!boundary(false);
}
