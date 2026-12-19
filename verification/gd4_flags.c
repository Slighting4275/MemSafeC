/* Supplementary projection experiment. Parse the generated choose region
 * and interpret both continuations with distinct ownership identities. */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdlib.h>
#define NEED(c) do { if(!(c))return false; } while(0)
static char src[8192],output[16384];
static void load(const char *file,char *buf,size_t size){
    FILE *f=fopen(file,"rb");
    if(!f)exit(4);
    size_t n=fread(buf,1,size,f);
    if(n==size)exit(3);
    if(!feof(f)||ferror(f)||fclose(f)||memchr(buf,0,n))exit(4);
}
static bool consume(const char **s,const char *literal){
    size_t n=strlen(literal);
    if(strncmp(*s,literal,n))return false;
    *s+=n;
    return true;
}
static int var(const char **s){
    if(**s!='a'&&**s!='b')return -1;
    return *(*s)++-'a';
}
static bool prove(void){
    const char *s=src;
    NEED(consume(&s,"[[sc::drop(show)]] struct Box { int value; };\n"
        "void show(struct Box *p) { sc_print_i64(p->value); }\n"
        "struct Pair { struct Box left; struct Box right; };\n"
        "void consume(struct Pair v) { sc_print_i64(8); sc_print_i64(v.left.value); }\n"
        "void choose(int x, int y) {\n    struct Pair a = {{1},{2}};\n"
        "    struct Pair b = {{3},{4}};\n    if (x < y) { consume("));
    int wanted[2];
    wanted[0]=var(&s);
    NEED(consume(&s,"); } else { consume("));
    wanted[1]=var(&s);
    NEED(wanted[0]>=0&&wanted[1]>=0&&consume(&s,"); }\n    sc_print_i64(9);\n}\n"));
    const char *p=strstr(output,"void show(");
    NEED(p&&consume(&p,"void show([[maybe_unused]] struct Box *restrict p)\n{\n    (void)(sc_print_i64(p->value));\n}\n\n"
        "void consume([[maybe_unused]] struct Pair v)\n{\n    (void)(sc_print_i64(8));\n"
        "    (void)(sc_print_i64(v.left.value));\n    (void)(_sc_drop_struct_Pair((&v)));\n}\n\n"
        "void choose([[maybe_unused]] int32_t x, [[maybe_unused]] int32_t y)\n{\n"));
    unsigned initial=0;
    for(int i=0;i<2;i++){
        NEED(consume(&p,"    struct Pair ")&&var(&p)==i);
        NEED(consume(&p,i?" = { { 3 }, { 4 } };\n":" = { { 1 }, { 2 } };\n"));
        NEED(consume(&p,"    bool _sc_live_")&&var(&p)==i);
        if(consume(&p," = true;\n"))initial|=1u<<i;
        else NEED(consume(&p," = false;\n"));
    }
    NEED(initial==3&&consume(&p,"    if ((({ auto _sc_cmp_a = +(x); auto _sc_cmp_b = +(y); typeof(_sc_cmp_a + _sc_cmp_b) _sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; _sc_cmp_x "));
    bool inverted=consume(&p,">=");
    NEED(inverted||consume(&p,"<"));
    NEED(consume(&p," _sc_cmp_y; })) != 0)\n"));
    unsigned flags[2],dropped[2];
    for(int i=0;i<2;i++){
        if(i)NEED(consume(&p,"    else\n"));
        NEED(consume(&p,"    {\n        (void)(consume((_sc_live_"));
        int clear=var(&p);
        NEED(clear>=0&&consume(&p," = false, "));
        int arg=var(&p);
        NEED(arg>=0&&consume(&p,")));\n    }\n"));
        int branch=i^inverted;
        NEED(arg==wanted[branch]);
        dropped[branch]=1u<<arg;
        flags[branch]=initial&~(1u<<clear);
        NEED(flags[branch]==(3u^dropped[branch]));
    }
    NEED(consume(&p,"    (void)(sc_print_i64(9));\n"));
    for(int j=1;j>=0;j--){
        NEED(consume(&p,"    if (_sc_live_"));
        int g=var(&p);
        NEED(g>=0&&consume(&p,") {\n        (void)(_sc_drop_struct_Pair((&"));
        int v=var(&p);
        NEED(v==j&&consume(&p,")));\n    }\n"));
        for(unsigned b=0;b<2;b++)if(flags[b]&(1u<<g)){
            NEED(!(dropped[b]&(1u<<v)));
            dropped[b]|=1u<<v;
        }
    }
    NEED(dropped[0]==3&&dropped[1]==3&&consume(&p,"}\n\n"));
    p=strstr(p,"static void _sc_drop_struct_Pair(");
    return p&&consume(&p,"static void _sc_drop_struct_Pair([[maybe_unused]] struct Pair *restrict _sc_self)\n{\n"
        "    (void)(show((&_sc_self->right)));\n    (void)(show((&_sc_self->left)));\n}\n");
}
int main(int argc,char **argv){
    if(argc!=3)return 4;
    load(argv[1],src,sizeof src);
    load(argv[2],output,sizeof output);
    if(!prove())return 1;
    const char *cases[]={"_sc_live_a = false","_sc_live_b = false","if (_sc_live_b)","if (_sc_live_a)"};
    for(unsigned i=0;i<4;i++){
        char *q=strstr(output,cases[i]);
        if(!q)return 4;
        q+=i<2?9:13;
        char save=*q;
        if(save!='a'&&save!='b')return 4;
        *q=save=='a'?'b':'a';
        if(prove())return 1;
        *q=save;
    }
    puts("PASS two symbolic continuations, ordered field destruction, four wrong guard identities rejected");
}
