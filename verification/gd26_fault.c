/* Exercise the production branches with synthetic metadata only at
   cuts where no token or file can be read. Fail if an overflowing
   request reaches the allocator. Never request a large allocation. */
#include <stdlib.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "front/lex.h"
static unsigned trial,calls;
static size_t request;
static void *observed_realloc(void *p,size_t n){
    if(!trial)return realloc(p,n);
    if(n!=request||!n||calls++)_Exit(11);
    return nullptr;
}
[[noreturn]] static void stopped(void){
    _Exit(calls==(request!=0)?77:12);
}
#define abort stopped
#define realloc observed_realloc
#include "../src/front/lex.c"
#include "../src/front/pp.c"
#include "../src/common/span.c"
#undef abort
#undef realloc
static int failure(unsigned k){
    pid_t pid=fork();
    if(pid<0)return 4;
    if(!pid){
        trial=k;
        size_t cap=(size_t)1<<58;
        if(k<=3){
            if(k==2)cap/=2;
            if(k==3)cap=0;
            ScTokenVec v={.len=cap,.cap=cap};
            if(k>1)request=(cap?cap*2:128)*sizeof(ScToken);
            sc_tokvec_push(&v,(ScToken){});
        }else if(k<=5){
            cap>>=k==4?1:2;
            ScPpTokens v={.len=cap,.cap=cap};
            if(k==5)request=2*cap*sizeof(ScPpToken);
            sc_pp_push(&v,(ScPpToken){});
        }else{
            uint32_t n=UINT32_C(1)<<(k==6?31:30);
            ScSourceManager m={.count=n-1,.cap=n};
            if(k==7)request=(size_t)n*2*sizeof(ScSourceFile);
            ScFileId f=sc_srcmgr_add_buffer(&m,"x","",0);
            _Exit(f?19:20);
        }
        _Exit(13);
    }
    int status;
    return waitpid(pid,&status,0)!=pid||!WIFEXITED(status)||WEXITSTATUS(status)!=77;
}
int main(void){
    for(unsigned k=1;k<=7;k++)if(failure(k))return 1;
    ScTokenVec v={};
    for(unsigned k=0;k<128;k++)sc_tokvec_push(&v,(ScToken){.sym=k+1});
    sc_tokvec_push(&v,v.data[74]);
    if(v.len!=129||v.cap!=256||v.data[128].sym!=75)return 1;
    for(unsigned k=0;k<128;k++)if(v.data[k].sym!=k+1)return 1;
    sc_tokvec_destroy(&v);
    if(v.data||v.cap||v.len)return 1;
    ScArena a;ScInterner t;ScSourceManager m;ScDiagEngine d;
    sc_arena_init(&a,65536);sc_intern_init(&t,&a,256);sc_srcmgr_init(&m);
    sc_diag_init(&d,&m,nullptr);d.out=nullptr;
    const char *input[]={"x /*","x '","x \"","x @","x 09","x 'name \"\\0a\" ... 1.5e-3"};
    for(unsigned k=0;k<6;k++){
        ScFileId id=sc_srcmgr_add_buffer(&m,"q",input[k],strlen(input[k]));
        unsigned before=d.error_count;
        bool ok=sc_lex_file(&m,&t,&d,id,&v);
        if(ok!=(k>=4)||d.error_count!=before+(k!=5)||!v.len||v.data[0].sym!=1||
           (v.data[v.len-1].kind==SC_TOK_EOF)!=ok)return 1;
        sc_tokvec_destroy(&v);
    }
    sc_srcmgr_destroy(&m);sc_intern_destroy(&t);sc_arena_destroy(&a);
    puts("finite\t7 growth stops\talias across 128->256\tSC0101..SC0105\tdecoded NUL");
    return 0;
}
