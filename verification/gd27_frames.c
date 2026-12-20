#include "gd27_wire.h"
/* Formal regions are numbered in declaration order. Service effects
   live above the argument bits. Check each occurrence before projecting
   to the historical pair graph. The analysis concerns writes through
   caller pointers. Local nonescape is a separate proof obligation. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
enum {Line,Expand,Macro,Read,Sub,Arg,Finish,Add,Push,Stringify,Paste,Text,
      Hide,Intersect,Union,Charge,Error,Find,Ident,Hidden,Param,Slice,Internal};
enum {Work=256,Diag=512,Arena=1024,Table=2048,Stop=4096,All=8191,Local=8192};
typedef struct { const char *name; unsigned writes; } Fn;
static const Fn signatures[]={
    {"sc_pp_expand_line",8},{"sc_pp_expand",8},{"sc_pp_expand_macro",8},
    {"sc_pp_read_args",4|16|32|64},{"sc_pp_substitute",64|128},{"sc_pp_expand_arg",8},
    {"sc_pp_finish_pastes",4},{"sc_pp_add_replacement",2},{"sc_pp_push",1},
    {"sc_pp_stringize",16},{"sc_pp_paste",16},{"sc_pp_text",4},{"sc_pp_hide",0},
    {"sc_pp_intersect",0},{"sc_pp_union",0},{"sc_pp_charge_expansion",0},
    {"sc_pp_macro_error",0},{"sc_pp_find_macro",0},{"sc_pp_identifier",0},
    {"sc_pp_hidden",0},{"sc_pp_macro_param",0},{"sc_pp_arg_tokens",0},
    {"abort",Stop},{"free",1},{"malloc",0},{"calloc",0},{"realloc",1},
    {"memcpy",1},{"snprintf",1},{"sc_diag_error",Diag},{"sc_diag_has_errors",0},
    {"sc_srcmgr_init",1|Stop},{"sc_srcmgr_add_buffer",1|Stop},{"sc_srcmgr_destroy",1},
    {"sc_srcmgr_get",0},{"sc_tokvec_destroy",1},{"sc_lex_is_pp_number",0},
    {"sc_lex_file",8|Table|Diag|Arena|Stop},{"sc_arena_calloc_aligned",Arena|Stop},
    {"sc_intern_str",0},{"sc_intern_len",0},{"sc_intern_n",Table|Arena|Stop},
    {"sc_recursion_enter",Diag},{"sc_recursion_leave",Diag}
};
enum { N=sizeof signatures/sizeof *signatures, Max=20000 };
typedef struct {char *row;int end,depth;} Tree;
typedef struct {int a,b;unsigned map[8];} Invocation;
static Tree tree[Max];
static Invocation calls[200];
static int total,ncall;
static int childbody;
static unsigned direct[Internal],arity[Internal],pairs[Internal][N],seen[Internal][N];
static char names[Internal][8][64];
static int lookup(const char *s){
    for(int i=0;i<N;i++)if(!strcmp(s,signatures[i].name))return i;
    return -1;
}
static bool node(int i,const char *s){
    return i<total&&!strncmp(tree[i].row,s,strlen(s));
}
static bool quoted(const char *p,char *buf){
    return p&&(p=strchr(p,39))&&sscanf(p,"'%63[^']'",buf)==1;
}
static bool load(void){
    FILE *f=fopen("build/gd20/front/pp.ast","r");
    if(!f)return false;
    char row[4096];int stack[100],sp=0;
    bool keep=false;
    while(fgets(row,sizeof row,f)){
        int d=(int)strspn(row," |-`");
        char *p=row+d;
        if(!strchr(p,'\n'))return false;
        if(d<=2)keep=d==2&&!strncmp(p,"FunctionDecl ",13)&&strstr(p," sc_pp_");
        if(!keep)continue;
        if(total>=Max||sp>=100)return false;
        while(sp&&tree[stack[sp-1]].depth>=d)tree[stack[--sp]].end=total;
        stack[sp++]=total;
        char *s=malloc(strlen(p)+1);
        if(!s)return false;
        tree[total++]=(Tree){strcpy(s,p),0,d};
    }
    while(sp)tree[stack[--sp]].end=total;
    return feof(f)&&!ferror(f)&&!fclose(f);
}
/* The left spine of a store traverses the base, never the index.
   Pointer locals used as mutation roots must have an identified producer. */
static unsigned region(int a,int i,bool store){
    bool deref=false;
    int end=tree[i].end;
    for(;i<end;i++){
        char *p=tree[i].row;
        if(node(i,"DeclRefExpr ")){
            char s[64];
            const char *v=strstr(p," ParmVar ");
            if(!quoted(v?v:strstr(p," Var "),s))return 0;
            if(v){
                for(unsigned k=0;k<arity[a];k++)if(!strcmp(s,names[a][k])){
                    if(store&&!deref)return Local;
                    if(a==Charge&&store&&!k)return Work;
                    return 1u<<k;
                }
                return 0;
            }
            if(a==Sub&&(!strcmp(s,"arg")||!strcmp(s,"variadic")))return 64;
            if(strstr(p,"*'")&&(deref||!store)){
                if((a==Macro&&!strcmp(s,"args"))||(a==Hide&&!strcmp(s,"entry"))||
                   (a==Paste&&!strcmp(s,"text"))||(a==Stringify&&
                    (!strcmp(s,"value")||!strcmp(s,"spelling"))))return Local;
                if(deref)return 0;
            }
            return Local;
        }
        if(node(i,"MemberExpr ")){if(strstr(p," ->"))deref=true;}
        else if(node(i,"UnaryOperator ")){if(strstr(p," '*'"))deref=true;}
        else if(node(i,"ArraySubscriptExpr "))deref=true;
        else if(!node(i,"ImplicitCastExpr ")&&!node(i,"ParenExpr ")&&
                !node(i,"BinaryOperator "))return 0;
    }
    return 0;
}
static bool collect(void){
    unsigned defined=0,aliases=0;
    for(int i=0;i<total;i=tree[i].end){
        char buf[64];
        if(sscanf(strstr(tree[i].row," sc_pp_")," %63s",buf)!=1)return false;
        int a=lookup(buf);
        if(a<0||a>=Internal)continue;
        int b=i+1;
        for(;b<tree[i].end&&node(b,"ParmVarDecl ");b=tree[b].end);
        if(b==tree[i].end)continue;
        if(!node(b,"CompoundStmt ")||(defined&(1u<<a)))return false;
        defined|=1u<<a;
        if(a==Arg)childbody=b;
        for(int k=i+1;k<b;k=tree[k].end){
            const char *p=strstr(tree[k].row," used ");
            if(!p||arity[a]>=8||sscanf(p," used %63s",names[a][arity[a]++])!=1)return false;
        }
        for(int j=b+1;j<tree[i].end;j++){
            char *s=tree[j].row;
            if(a==Sub&&node(j,"VarDecl ")&&strstr(s,"'ScMacroArg *' cinit")){
                if(region(a,j+1,false)!=64)return false;
                aliases++;
            }
            if(node(j,"CompoundAssignOperator ")||(node(j,"BinaryOperator ")&&strstr(s," '='"))||
               (node(j,"UnaryOperator ")&&(strstr(s," '++'")||strstr(s," '--'")))){
                unsigned v=region(a,j+1,true);
                if(!v){fprintf(stderr,"unmapped store %s %s",buf,s);return false;}
                direct[a]|=v&All;
            }
            if(!node(j,"CallExpr "))continue;
            char callee[64];
            if(ncall==200||!node(j+2,"DeclRefExpr ")||
               !quoted(strstr(tree[j+2].row," Function "),callee))return false;
            int dest=lookup(callee);
            if(dest<0){fprintf(stderr,"opaque %s\n",callee);return false;}
            pairs[a][dest]++;
            Invocation *c=calls+ncall++;
            c->a=a;c->b=dest;
            unsigned pos=0;
            for(int k=tree[j+1].end;k<tree[j].end;k=tree[k].end){
                if(pos>=8)return false;
                c->map[pos++]=region(a,k,false);
            }
        }
    }
    return aliases==2&&defined==(1u<<Internal)-1;
}
static bool graph(void){
    FILE *f=fopen("build/gd20/graph.tsv","r");
    if(!f)return false;
    char file[256],x[256],y[256];
    unsigned count=0;
    while(fscanf(f,"%255s%255s%255s",file,x,y)==3){
        int a=lookup(x),b=lookup(y);
        if(a<0||a>=Internal)continue;
        if(b<0||strcmp(file,"src/front/pp.c")||!pairs[a][b]||seen[a][b]++)return false;
        count++;
    }
    for(int a=0;a<Internal;a++)for(int b=0;b<N;b++)
        if(!!seen[a][b]!=!!pairs[a][b])return false;
    return count==76&&feof(f)&&!ferror(f)&&!fclose(f);
}
static bool solve(unsigned mutation){
    unsigned e[N]={},roots[Internal][N]={},rounds=0;
    bool reach[Internal][Internal]={};
    memcpy(e,direct,sizeof direct);
    for(int a=Internal;a<N;a++)e[a]=signatures[a].writes;
    if(mutation==1)e[Expand]|=2;
    bool changed;
    do{
        changed=false;rounds++;
        for(int i=0;i<ncall;i++){
            Invocation c=calls[i];
            int a=c.a,b=c.b;
            if(a==Arg&&b==Expand){
                if(mutation==2)continue;
                if(mutation==3)c.map[3]=4;
                if(c.map[3]!=8)return false;
            }
            if(a==Sub&&b==Arg&&mutation==4)c.map[3]=Local;
            if(b<Internal)reach[a][b]=true;
            unsigned effect=e[b]&~255u;
            for(unsigned j=0;j<8;j++)if(e[b]&(1u<<j)){
                if(!c.map[j]){if(!mutation)fprintf(stderr,"%s to %s unmapped %u\n",signatures[a].name,signatures[b].name,j);return false;}
                effect|=c.map[j];
            }
            roots[a][b]|=effect;
            if((effect&All)&~e[a]){changed=true;e[a]|=effect&All;}
        }
    }while(changed);
    for(int k=0;k<Internal;k++)for(int i=0;i<Internal;i++)for(int j=0;j<Internal;j++)
        reach[i][j]|=reach[i][k]&&reach[k][j];
    for(int i=0;i<Internal;i++){
        if(reach[i][i]!=(i==Expand||i==Macro||i==Sub||i==Arg))return false;
        if((e[i]&255)!=signatures[i].writes){if(!mutation)fprintf(stderr,"%s writes %u\n",signatures[i].name,e[i]);return false;}
    }
    if(e[Expand]!=(Work|Diag|Table|Arena|Stop|8)||e[Arg]!=e[Expand]||
       !(roots[Sub][Arg]&64)||!(roots[Macro][Sub]&Local))return false;
    if(!mutation){
        for(int a=0;a<Internal;a++)for(int b=0;b<N;b++)if(pairs[a][b])
            printf("pair\t%s\t%s\t%u\t%u\t%s\n",signatures[a].name,signatures[b].name,
                   pairs[a][b],roots[a][b],b==Ident?"by-value":"conditional");
        printf("closure\t%d occurrences\t76 pairs\t22 bodies\t%u sweeps\n",ncall,rounds);
    }
    return true;
}

/* Execute only the finite control quotient of expand_arg. The child is
   a relation, with an arbitrary prefix and no successor on a stop.
   The concrete call operands are checked independently by cuts27. */
typedef struct {
    bool cached,admit;
    int child,answer,local;
    unsigned enter,leave,mark,call;
} Control;
static int evaluate(int i,Control *s){
    if(i<0||i>=total)return -2;
    char *p=tree[i].row;
    if(node(i,"ImplicitCastExpr "))return evaluate(i+1,s);
    if(node(i,"CXXBoolLiteralExpr ")){
        if(strstr(p," true"))return 1;
        if(strstr(p," false"))return 0;
    }
    if(node(i,"MemberExpr ")&&strstr(p," ->expanded ")&&region(Arg,i,false)==8)
        return s->cached||s->mark;
    if(node(i,"DeclRefExpr ")&&strstr(p," Var ")&&strstr(p," 'ok' "))return s->local;
    if(node(i,"UnaryOperator ")&&strstr(p," '!'")){
        int v=evaluate(i+1,s);
        return v<0?v:!v;
    }
    if(node(i,"CallExpr ")&&i+2<tree[i].end){
        char name[64];
        if(!quoted(strstr(tree[i+2].row," Function "),name))return -2;
        if(!strcmp(name,"sc_recursion_enter")&&!s->enter++)return s->admit;
        if(!strcmp(name,"sc_recursion_leave")&&s->call==1&&!s->leave++)return 0;
        if(!strcmp(name,"sc_pp_expand")&&s->enter&&s->admit&&!s->call++)return s->child;
    }
    return -2;
}
static bool execute(int i,Control *s){
    if(i<0||i>=total)return false;
    if(node(i,"CompoundStmt ")){
        for(int j=i+1;j<tree[i].end&&s->answer==-2;j=tree[j].end)if(!execute(j,s))return false;
        return true;
    }
    if(node(i,"IfStmt ")){
        int next=tree[i+1].end,v=evaluate(i+1,s);
        return v>=0&&next<tree[i].end&&tree[next].end==tree[i].end&&(!v||execute(next,s));
    }
    if(node(i,"DeclStmt ")&&node(i+1,"VarDecl ")&&strstr(tree[i+1].row," ok 'bool'")){
        s->local=evaluate(i+2,s);
        if(s->local==-1)s->answer=-1;
        return s->local>=-1;
    }
    if(node(i,"CallExpr "))return evaluate(i,s)==0;
    if(node(i,"BinaryOperator ")&&strstr(tree[i].row," '='")&&node(i+1,"MemberExpr ")&&
       strstr(tree[i+1].row," ->expanded ")&&region(Arg,i+1,true)==8&&s->leave==1&&
       evaluate(tree[i+1].end,s)==1){s->mark++;return true;}
    if(node(i,"ReturnStmt ")){
        s->answer=evaluate(i+1,s);
        return s->answer>=0;
    }
    return false;
}
static bool control(const Return27 *path){
    unsigned seen=0;
    for(int cached=0;cached<=1;cached++)for(int admit=0;admit<=1;admit++)
    for(int child=-1;child<=1;child++){
        Control s={.cached=cached,.admit=admit,.child=child,.answer=-2,.local=-2};
        if(!execute(childbody,&s)||s.answer==-2||s.enter!=(unsigned)!cached)return false;
        Return27 q={cached,s.call,s.call&&s.answer>=0,s.answer==1,cached||s.mark,s.answer==1,s.leave};
        unsigned i=0;
        while(i<5&&memcmp(path+i,&q,sizeof q))i++;
        if(i==5)return false;
        seen|=1u<<i;
    }
    return seen==31;
}
bool frames27(const Proof27 *p){
    if(!load()||!collect()||!graph()||!solve(0)||!control(p->path))return false;
    for(unsigned i=1;i<=4;i++)if(solve(i))return false;
    for(int i=0;i<5;i++){
        Proof27 bad=*p;
        bad.path[i].resume^=1;
        if(control(bad.path))return false;
    }
    for(int i=0;i<total;i++)free(tree[i].row);
    puts("reject\tborrow write, missing call, wrong output root, lost args alias, 5 wrong returns");
    return true;
}
