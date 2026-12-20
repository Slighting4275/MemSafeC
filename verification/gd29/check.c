#define main previous_operands29
#include "gd28/pointers.c"
#undef main
#include "vector.h"
#include "front/token.h"
#include "front/ast.h"
typedef struct {
    ScToken token;
    ScSpan spelling;
    ScSymId generated_spelling;
    const void *hide;
    bool paste_operator;
} Payload;
bool source29(void);
#define NEED(c) do{if(!(c)){fprintf(stderr,"GD29 failed at %d\n",__LINE__);exit(2);}}while(0)
#define REJECT(e,why) do{enum Reason got=(e);NEED(got==(why));printf("reject\t%s\n",reason[got]);}while(0)
static Plan decode(void){
    static const char *const expected[]={
        "tokens->len == tokens->cap","tokens->cap > (","size_t cap = tokens->cap",
        "realloc(tokens->data,","if (data == nullptr) abort();","tokens->data = data;",
        "tokens->cap = cap;","tokens->data[tokens->len++] = tok;",
        "ScPpTokens input = {};","sc_pp_push(&input, tokens[i - 1]);","while (input.len > 0 && ok)",
        "ScPpToken item = input.data[--input.len];","ok = sc_pp_expand_macro(pp, m, item, &input);",
        "sc_pp_push(out, item);","free(input.data);"
    };
    FILE *f=fopen("build/gd29/ops.cert","rb");NEED(f);
    char row[128];Plan p={};
    NEED(fgets(row,sizeof row,f)&&!strcmp(row,"vector 16 2 2\n")&&
         sscanf(row,"vector %u %u %u",&p.initial,&p.scale,&p.divisor)==3);
    for(size_t i=0;i<sizeof expected/sizeof *expected;i++){
        NEED(fgets(row,sizeof row,f)&&strlen(row)==strlen(expected[i])+1&&
             row[strlen(row)-1]=='\n'&&!strncmp(row,expected[i],strlen(expected[i])));
    }
    NEED(fgetc(f)==EOF&&!ferror(f)&&!fclose(f));
    return p;
}
static bool has29(int i,const char *s){return i<total&&strstr(tree[i].row,s);}
static int body29(const char *s){
    for(int i=0;i<total;i=tree[i].end)if(has29(i,s))
        for(int j=i+1;j<tree[i].end;j=tree[j].end)if(node(j,"CompoundStmt "))return j;
    exit(3);
}
static bool ref29(int i,const char *s){
    while(node(i,"ImplicitCastExpr "))i++;
    return node(i,"DeclRefExpr ")&&has29(i,s);
}
static Step ast29(void){
    int b=body29(" sc_pp_push "),g=b+1,eq=g+1,block=tree[eq].end;
    NEED(node(g,"IfStmt ")&&has29(eq," '=='")&&node(block,"CompoundStmt "));
    int stop=block+1,cap=tree[stop].end,alloc=tree[cap].end,null=tree[alloc].end;
    NEED(node(stop,"IfStmt ")&&has29(stop+1," '>'")&&has29(cap+1," used cap 'size_t'")&&
         node(cap+2,"ConditionalOperator ")&&has29(alloc+1," used data 'ScPpToken *'")&&
         node(null,"IfStmt ")&&has29(null+1," '=='"));
    NEED(call(1,Push,lookup("abort"))&&call(2,Push,lookup("realloc"))&&
         call(3,Push,lookup("abort"))&&operand(2,"->data.tokens. "));
    int a=tree[null].end,c=tree[a].end,t=tree[g].end;
    NEED(tree[c].end==tree[block].end&&tree[t].end==tree[b].end);
    NEED(has29(a," '='")&&has29(a+1," ->data ")&&ref29(a+2,"'tokens'")&&
         ref29(tree[a+1].end,"'data'"));
    NEED(has29(c," '='")&&has29(c+1," ->cap ")&&ref29(c+2,"'tokens'")&&
         ref29(tree[c+1].end,"'cap'"));
    int lhs=t+1,index=tree[lhs+1].end,rhs=tree[lhs].end;
    NEED(has29(t," 'ScPpToken':'struct ScPpToken' '='")&&node(lhs,"ArraySubscriptExpr ")&&
         has29(lhs+2," ->data ")&&ref29(lhs+3,"'tokens'")&&has29(index,"postfix '++'")&&
         has29(index+1," ->len ")&&ref29(index+2,"'tokens'")&&ref29(rhs,"'tok'"));
    Step s={.transfer=true,.owns=true,.reacquire=true,.correct_index=true};
    for(int i=b+1;i<tree[b].end;i++){
        if(node(i,"UnaryOperator ")&&has29(i,"postfix '++'"))s.bumps++;
        if(node(i,"BinaryOperator ")&&has29(i," '='")&&node(i+1,"ArraySubscriptExpr "))s.stores++;
        if(node(i,"DeclRefExpr ")&&has29(i," 'tok' "))s.copies++;
    }
    return s;
}
#include "prefix.h"
#include "consumers.h"
int main(void){
    NEED(source29()&&load()&&records()&&collect()&&graph()&&solve(0)&&binding());
    Proof27 parent;
    FILE *f=fopen("build/tests/gd27_child.cert","rb");
    NEED(sizeof parent==177&&f&&fread(&parent,sizeof parent,1,f)==1&&
         fgetc(f)==EOF&&!ferror(f)&&!fclose(f)&&control(parent.path));
    Plan p=decode();Step step=ast29();
    NEED(sizeof(Payload)==88&&sizeof(ScToken)==48&&sizeof(size_t)==8);
    Layout t={sizeof(Payload),alignof(Payload)};
    NEED(!arithmetic(p,t)&&!single(step));
    printf("push\t%u\t%u\t%zu\t%zu\n",t.stride,t.align,SIZE_MAX/t.stride,SIZE_MAX/t.stride/2);
    REJECT(arithmetic((Plan){16,3,2},t),Scale);
    REJECT(arithmetic((Plan){16,2,1},t),Guard);
    REJECT(arithmetic(p,(Layout){87,8}),Width);
    Step bad=step;bad.transfer=false;REJECT(single(bad),OldValue);
    bad=step;bad.bumps=2;REJECT(single(bad),Length);
    bad=step;bad.stores=0;REJECT(single(bad),Incomplete);
    bad=step;bad.correct_index=false;REJECT(single(bad),Placement);
    bad=step;bad.reacquire=false;REJECT(single(bad),Epoch);
    bad=step;bad.terminal_write=true;REJECT(single(bad),Guard);
    prefix29(&parent);
    consumers29(p);
    for(int i=0;i<total;i++)free(tree[i].row);
    puts("GD29\tpush under typed entry\tselected prefix under service frame\tB=open\tC=open");
    return ferror(stdout)?2:0;
}
