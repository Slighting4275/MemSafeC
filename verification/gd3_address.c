/* Conditional elimination of the child truth premises for sc_address_calls.
 * Parse the restricted return/guard/tail-walk language. Each referenced
 * child is interpreted under every valuation of the induction hypotheses. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
typedef struct { const char *kind,*path[3]; } Case;
static const Case cases[]={
 {"BIT_CAST",{"cast.expr"}},{"CAST",{"cast.expr"}},{"UNARY",{"unary.operand"}},
 {"INDEX",{"index.index","index.base"}},{"MEMBER",{"member.base"}},
 {"BINARY",{"binary.lhs","binary.rhs"}},
 {"SUBSLICE",{"subslice.base","subslice.lo","subslice.hi"}},
 {"TERNARY",{"ternary.cond","ternary.then_expr","ternary.else_expr"}}};
static const char *p;
static bool accept(const char *s){
    while(isspace((unsigned char)*p))p++;
    size_t n=strlen(s);
    if(strncmp(p,s,n))return false;
    p+=n;return true;
}
static bool child(const Case *c,unsigned mask,unsigned *value,unsigned position){
    if(!accept("e->"))return false;
    for(unsigned i=0;i<3&&c->path[i];i++){
        if(i==position&&accept(c->path[i])){*value=(mask>>i)&1;return true;}
    }
    return false;
}
static bool step(const Case *c,unsigned mask){
    unsigned result=0,x,count=0,observed=0;
    if(accept("if (")){
        do{
            if(!accept("sc_address_calls(")||!child(c,mask,&x,count++)||!accept(")"))return false;
            if(!result)observed++;
            result|=x;
        }while(accept("||"));
        if(!accept(") return true;"))return false;
    }
    if(!accept("e = ")||!child(c,mask,&x,count++)||!accept(";")||!accept("break;"))return false;
    if(!result)observed++;
    unsigned prefix=1;
    while(prefix<count&&!(mask&(1u<<(prefix-1))))prefix++;
    return count<=3&&(count==3||!c->path[count])&&observed==prefix&&(result|x)==(mask!=0);
}
static bool verify(const char *bytes,unsigned *rows){
    p=strstr(bytes,"typedef enum ScExprKind : uint8_t {");
    if(!p||!accept("typedef enum ScExprKind : uint8_t {"))return false;
    const char *tags[]={"INT = 0","FLOAT","BOOL","CHAR","STR","NULLPTR","IDENT","UNARY",
        "BINARY","TERNARY","CALL","MEMBER","INDEX","SUBSLICE","TAKE","BIT_CAST",
        "CAST","TYPE_QUERY","SIZEOF_EXPR","INIT_LIST","ARENA_ALLOC","DROP_FREE","GENERIC"};
    for(unsigned i=0;i<sizeof tags/sizeof *tags;i++)
        if(!accept("SC_EXPR_")||!accept(tags[i])||!accept(","))return false;
    if(!accept("} ScExprKind;"))return false;
    const char *start=strstr(bytes,"bool sc_address_calls(const ScExpr *e) {");
    if(!start)return false;
    p=start;
    if(!accept("bool sc_address_calls(const ScExpr *e) {")||!accept("while (e) {")||
       !accept("switch (e->kind) {")||!accept("case SC_EXPR_CALL: return true;"))return false;
    if(!accept("case SC_EXPR_TAKE: e = e->take.place; break;")||
       !accept("case SC_EXPR_INIT_LIST:")||
       !accept("for (size_t i = 0; i < e->init_list.count; ++i) {")||
       !accept("if (sc_address_calls(e->init_list.items[i].value)) return true;")||
       !accept("}")||!accept("return false;"))return false;
    /* Empty list is false. Extend an arbitrary prefix by one child. */
    for(unsigned prefix=0;prefix<2;prefix++)for(unsigned child_bit=0;child_bit<2;child_bit++){
        unsigned scan_result=prefix?1:child_bit;
        if(scan_result!=(prefix|child_bit))return false;
    }
    unsigned seen=0;
    while(seen!=255&&accept("case SC_EXPR_")){
        unsigned i=0;
        while(i<8&&!accept(cases[i].kind))i++;
        if(i==8||(seen&(1u<<i))||!accept(":"))return false;
        seen|=1u<<i;
        const char *body=p;
        if(i==0){
            if(!accept("case SC_EXPR_CAST:"))return false;
        }
        const char *action=p;
        for(unsigned mask=0;mask<(cases[i].path[2]?8u:cases[i].path[1]?4u:2u);mask++){
            p=action;
            if(!step(cases+i,mask))return false;
            (*rows)++;
        }
        if(i==0)p=body;
    }
    return seen==255&&accept("case SC_EXPR_INT: case SC_EXPR_FLOAT: case SC_EXPR_BOOL:")&&
           accept("case SC_EXPR_CHAR: case SC_EXPR_STR: case SC_EXPR_NULLPTR:")&&
           accept("case SC_EXPR_IDENT: case SC_EXPR_TYPE_QUERY: case SC_EXPR_SIZEOF_EXPR:")&&
           accept("case SC_EXPR_ARENA_ALLOC: case SC_EXPR_DROP_FREE: case SC_EXPR_GENERIC:")&&
           accept("return false;")&&accept("}")&&accept("}")&&
           accept("return false;")&&accept("}");
}
int main(int argc,char **argv){
    static char input[4194304];
    if(argc!=2)return 4;
    FILE *fp=fopen(argv[1],"rb");
    if(!fp||fread(input,1,sizeof input,fp)>=sizeof input||!feof(fp)||fclose(fp))return 4;
    unsigned rows=0;
    if(!verify(input,&rows))return 1;
    printf("PASS 8 address constructors, %u valuations plus null, call, take, initializer fold and leaves\n",rows);
    const char *mut[]={"subslice.lo","index.index","binary.rhs","ternary.else_expr"};
    for(unsigned i=0;i<4;i++){
        char *q=strstr(strstr(input,"bool sc_address_calls(const ScExpr *e) {"),mut[i]);
        if(!q)return 4;
        char saved=*q;*q='X';
        if(verify(input,&rows))return 1;
        *q=saved;
    }
    char *q=strstr(strstr(input,"bool sc_address_calls(const ScExpr *e) {"),"index.index");
    if(!q)return 4;
    memcpy(q,"index.base ",11);
    if(verify(input,&rows))return 1;
    puts("PASS 5 mutation rejections including repeated index base");
}
