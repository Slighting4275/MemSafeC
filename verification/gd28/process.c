/* Execute the parsed directive dispatch over its finite observation
   quotient. Every unknown callee outcome has an explicit input bit.
   This projects away the service heap, not a service correctness claim. */
#include "gd27_frames.c"
typedef struct {
    int d,active,parent,exists,has,ok,cond,taken,top,available,otherwise,defined;
    int special,ret,answer,action,diagnostic,stop;
    const char *word;
} Env;
enum { Nothing,Eval,Define,Undef,Embed,Include,Run };
static const char *const words[]={"ifdef","ifndef","if","elif","else","endif","define","undef","embed","include","?"};
static bool has(int i,const char *s){return i<total&&strstr(tree[i].row,s);}
[[noreturn]] static void fail(int i){
    fprintf(stderr,"unsupported node %d %.182s\n",i,i>=0&&i<total?tree[i].row:"");
    exit(2);
}
static int seek(int i,const char *k){
    for(int j=i;j<tree[i].end;j++)if(node(j,k))return j;
    fail(i);
}
static int scalar(int i,Env *e);
static int *place(int i,Env *e){
    if(node(i,"DeclRefExpr ")||node(i,"VarDecl ")){
        if(has(i,"'if_depth'"))return &e->d;
        if(has(i,"'ok'"))return &e->ok;
        if(has(i,"'cond'")||has(i," cond '"))return &e->cond;
        if(has(i,"'is_def'")||has(i," is_def '"))return &e->defined;
        if(has(i,"'available'")||has(i," available '"))return &e->available;
        if(has(i,"'is_else'")||has(i," is_else '"))return &e->otherwise;
    }else if(node(i,"ArraySubscriptExpr ")){
        int k=scalar(tree[i+1].end,e);
        if(k<0||k>=64)return nullptr;
        int ref=seek(i,"DeclRefExpr ");
        if(k!=e->d-(e->special?1:0))fail(i);
        if(has(ref,"'active_stack'"))return &e->top;
        if(has(ref,"'taken_stack'"))return &e->taken;
    }
    fail(i);
}
static int service(int i,Env *e){
    char s[64];int ref=seek(i,"DeclRefExpr ");
    if(!quoted(strstr(tree[ref].row," Function "),s))fail(i);
    if(!strcmp(s,"strcmp")){
        int j=seek(i,"StringLiteral ");
        const char *b=strchr(tree[j].row,34);
        if(!b||!has(seek(tree[i+1].end,"DeclRefExpr "),"'dir_name'"))fail(i);
        size_t n=strlen(e->word);
        return strncmp(b+1,e->word,n)||b[1+n]!=34;
    }
    if(!strcmp(s,"sc_diag_error")){
        int k=seek(i,"StringLiteral ");
        const char *p=strstr(tree[k].row,"SC00");
        if(!p||sscanf(p,"SC00%d",&e->diagnostic)!=1)fail(i);
        return 0;
    }
    if(!strcmp(s,"sc_pp_parent_active")){
        int stack=tree[i+1].end;
        if(!e->d||scalar(tree[stack].end,e)!=e->d-1)fail(i);
        return e->parent;
    }
    if(!strcmp(s,"sc_pp_find_macro"))return e->exists;
    if(e->action)fail(i);
    if(!strcmp(s,"sc_pp_eval_if_expr")){
        e->action=Eval;
        int k=tree[i].end-1;
        if(!has(k,"'cond'"))fail(i);
        e->cond=e->answer;
    }else if(!strcmp(s,"sc_pp_parse_define"))e->action=Define;
    else if(!strcmp(s,"sc_pp_undef"))e->action=Undef;
    else if(!strcmp(s,"sc_pp_embed"))e->action=Embed;
    else if(!strcmp(s,"sc_pp_include"))e->action=Include;
    else if(!strcmp(s,"sc_pp_expand_source"))e->action=Run;
    else fail(i);
    return e->ret;
}
static int scalar(int i,Env *e){
    if(node(i,"ImplicitCastExpr ")||node(i,"ParenExpr "))return scalar(i+1,e);
    if(node(i,"CallExpr "))return service(i,e);
    if(node(i,"IntegerLiteral "))return atoi(strrchr(tree[i].row,' ')+1);
    if(node(i,"CXXBoolLiteralExpr "))return has(i," true");
    if(node(i,"CXXNullPtrLiteralExpr "))return 0;
    if(node(i,"CharacterLiteral "))return atoi(strrchr(tree[i].row,' ')+1);
    if(node(i,"MemberExpr ")&&has(i," .kind "))return e->otherwise;
    if(node(i,"DeclRefExpr ")){
        if(has(i,"'currently_active'"))return e->active;
        if(has(i,"'SC_PP_MAX_IF_DEPTH'"))return 64;
        if(has(i,"'SC_TOK_KW_ELSE'"))return 1;
        if(has(i,"'line_start'"))return 0;
        if(has(i,"'line_end'"))return 1+e->has;
        return *place(i,e);
    }
    if(node(i,"ArraySubscriptExpr ")){
        int ref=seek(i,"DeclRefExpr ");
        if(has(ref,"'dir_name'")){
            int k=scalar(tree[i+1].end,e);
            if(k!=2||strlen(e->word)<3)fail(i);
            return e->word[k];
        }
        if(has(ref,"'raw'")){
            if(!e->has||scalar(tree[i+1].end,e)!=1)fail(i);
            return 1;
        }
        int *z=place(i,e);
        if(!z)fail(i);
        return *z;
    }
    if(node(i,"UnaryOperator ")){
        if(has(i," '!'"))return !scalar(i+1,e);
        if(has(i," '++'"))return ++*place(i+1,e);
        if(has(i," '--'"))return --*place(i+1,e);
    }
    int l=i+1,r=tree[l].end;
    if(node(i,"ConditionalOperator "))return scalar(scalar(l,e)?r:tree[r].end,e);
    if(node(i,"BinaryOperator ")||node(i,"CompoundAssignOperator ")){
        if(has(i," '='")||has(i," '|='")){
            int *dest=place(l,e);
            if(!dest)fail(i);
            int v=scalar(r,e);
            if(has(i," '|='"))v|=*dest;
            return *dest=v;
        }
        int a=scalar(l,e);
        if(has(i," '&&'"))return a&&scalar(r,e);
        if(has(i," '||'"))return a||scalar(r,e);
        int b=scalar(r,e);
        if(has(i," '=='"))return a==b;
        if(has(i," '!='"))return a!=b;
        if(has(i," '>='"))return a>=b;
        if(has(i," '<'"))return a<b;
        if(has(i," '+'"))return a+b;
        if(has(i," '-'"))return a-b;
    }
    fail(i);
}
static void statement(int i,Env *e){
    if(node(i,"CompoundStmt ")){
        for(int k=i+1;k<tree[i].end&&!e->stop;k=tree[k].end)statement(k,e);
    }else if(node(i,"IfStmt ")){
        int t=tree[i+1].end;
        if(scalar(i+1,e))statement(t,e);
        else if(tree[t].end<tree[i].end)statement(tree[t].end,e);
    }else if(node(i,"DeclStmt ")){
        int v=scalar(i+2,e);
        if(!has(i+1," id_tok '"))*place(i+1,e)=v;
    }else if(node(i,"BreakStmt "))e->stop=1;
    else if(node(i,"ContinueStmt "))e->stop=2;
    else (void)scalar(i,e);
}
static void spec(Env *e,int k){
    if(k<3){
        if(e->d==64){e->diagnostic=21;e->ok=0;e->stop=1;return;}
        int value=0;
        if(e->active){
            if(k==2){
                e->action=Eval;
                if(!e->ret){e->stop=1;e->ok=0;return;}
                value=e->answer;
            }else if(e->has)value=e->exists^(k==1);
        }
        e->taken=e->top=value;e->d++;
    }else if(k<=4){
        if(!e->d){e->diagnostic=22;e->ok=0;e->stop=1;return;}
        int allowed=e->parent&&!e->taken;
        if(allowed&&!e->otherwise){
            e->action=Eval;
            if(!e->ret){e->stop=1;e->ok=0;return;}
        }
        e->top=allowed&&(e->otherwise||e->answer);
        e->taken|=e->top||e->otherwise;
    }else if(k==5){
        if(!e->d){e->diagnostic=23;e->ok=0;e->stop=1;return;}
        e->d--;
    }else if(!e->active&&k!=11)e->stop=2;
    else if(e->active&&k!=10){
        if(k==7&&!e->has)return;
        e->action=k==11?Run:Define+k-6;
        if(k!=7&&!e->ret){e->ok=0;e->stop=1;}
    }
}
static int first,ordinary,empty;
static bool suite(int mutant){
    unsigned calls_seen=0;
    for(int k=0;k<12;k++)for(int d=0;d<=64;d++)for(int bits=0;bits<256;bits++){
        Env a={.d=d,.active=bits&1,.parent=!!(bits&2),.exists=!!(bits&4),.has=!!(bits&8),
            .ok=1,.cond=0,.taken=!!(bits&16),.top=-1,.otherwise=!!(bits&32),.special=k==3||k==4,
            .ret=!!(bits&64),.answer=!!(bits&128),.word=k==11?"":words[k]};
        Env b=a;
        statement(k==11?ordinary:first,&a);
        spec(&b,k);
        if(mutant==1&&k==7)b.action=Nothing;
        if(mutant==2&&k==3)b.taken=0;
        if(mutant==3&&k==1)b.d++;
        if(mutant==4)b.stop=0;
        if(a.action!=b.action||a.ok!=b.ok||a.stop!=b.stop||a.d!=b.d||
           a.diagnostic!=b.diagnostic||a.taken!=b.taken||a.top!=b.top){
            if(!mutant)fprintf(stderr,"d=%d word=%s bits=%d actual %d,%d,%d,%d,%d,%d,%d spec %d,%d,%d,%d,%d,%d,%d\n",
               d,a.word,bits,a.action,a.ok,a.stop,a.d,a.diagnostic,a.taken,a.top,
               b.action,b.ok,b.stop,b.d,b.diagnostic,b.taken,b.top);
            return false;
        }
        calls_seen|=1u<<a.action;
    }
    return calls_seen==127;
}
int main(void){
    if(!load())return 1;
    for(int i=0;i<total;i++){
        if(!node(i,"IfStmt "))continue;
        if(has(i,"<line:1077:"))first=i;
        if(has(i,"<line:1152:"))ordinary=i;
        if(has(i,"<line:1068:"))empty=i;
    }
    if(!first||!ordinary||!empty||!node(tree[first].end,"ContinueStmt "))return 2;
    if(!node(seek(empty,"ContinueStmt "),"ContinueStmt "))return 3;
    if(!suite(0))return 4;
    for(int k=1;k<=4;k++)if(suite(k))return 5;
    puts("projection\t199680 dispatch cells\t65 depths\t7 action tags\t4 refusals");
    puts("open\tcallback state and arbitrary spellings\tno B promotion");
    return ferror(stdout)?6:0;
}
