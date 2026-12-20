/* Production observations only. The proof does not assume that these
   concrete runs enumerate the argument or expansion languages. */
#include "../src/front/pp.c"
#include "front/parse.h"
#include "tools/bindgen.h"
static bool run(const char *text,bool expect,unsigned length,const char *symbol){
    ScArena a={};ScInterner t={};ScSourceManager m={};ScDiagEngine d={};ScTokenVec v={};
    sc_arena_init(&a,65536);sc_intern_init(&t,&a,256);sc_srcmgr_init(&m);
    sc_diag_init(&d,&m,nullptr);d.out=nullptr;
    ScFileId file=sc_srcmgr_add_buffer(&m,"q",text,strlen(text));
    bool ok=sc_preprocess_file(&a,&m,&t,&d,file,nullptr,&v);
    bool result=ok==expect&&v.len==length&&d.recursion_depth==0&&
           (expect?!d.error_count:d.error_count!=0);
    if(symbol)result=result&&v.len&&!strcmp(sc_intern_str(&t,v.data[0].sym),symbol);
    if(ok)result=result&&v.len&&v.data[v.len-1].kind==SC_TOK_EOF;
    printf("result\t%u\t%zu\t%u\t%u\n",ok,v.len,d.error_count,result);
    sc_tokvec_destroy(&v);sc_srcmgr_destroy(&m);sc_intern_destroy(&t);sc_arena_destroy(&a);
    return result;
}
int main(void){
    bool ok=run("#define F(x) x x\nF(F(q))\n",true,5,"q");
    ok&=run("#define F(x) x x\nF()\n",true,1,nullptr);
    ok&=run("#define F(...) __VA_OPT__(__VA_ARGS__) __VA_ARGS__\nF() F(t)\n",true,3,"t");
    ok&=run("#define F(x) x x\n#define B(a,b) a##b\nfirst F(ok B(q,+))\n",false,1,"first");
    ok&=run("#define F(...) __VA_OPT__(__VA_ARGS__)\n#define G(a,b) a b\nF(v G(a))\n",false,0,nullptr);
    ok&=run("#define F(x) #x\nF(a b)\n",true,2,"a b");
    ok&=run("#define F(x) x\n#define F(x) x##x\nF(a)\n#undef F\nF\n",true,3,"aa");
    ok&=run("#define F(x) x\n#if defined(F)\nF(int)\n#else\n#error\n#endif\n",true,2,"int");
    ok&=run("#define F(x) x\nF(x\n",false,0,nullptr);
    char nested[2048]="#define F(x) x\n";
    for(int k=0;k<130;k++)strcat(nested,"F(");
    strcat(nested,"t");
    for(int k=0;k<130;k++)strcat(nested,")");
    ok&=run(nested,false,0,nullptr);
    return ok&&!ferror(stdout)?0:1;
}
