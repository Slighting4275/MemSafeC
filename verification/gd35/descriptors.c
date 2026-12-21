/* Local GD32 review. Static allocation-site disjointness for the
   descriptor parameters, conditional on defined C and no hidden effects.
   Repeated instances of a site deliberately have the SAME bit. */
#include "bound.h"
static int castless(int i){while(kind(i,"ImplicitCastExpr "))i++;return i;}
enum {Root=1,Source=2,Stack=4,Raw=8,Cache=16,Body=32,Optional=64};
static const char *const fns[]={"sc_pp_push","sc_pp_add_replacement","sc_pp_expand_line",
    "sc_pp_expand","sc_pp_expand_macro","sc_pp_read_args","sc_pp_substitute",
    "sc_pp_finish_pastes","sc_pp_expand_arg","sc_pp_arg_tokens"};
static const char *const roles[]={"expanded","source","input","raw","expansion","body","optional"};
enum {NF=sizeof fns/sizeof *fns};
static int origins[NF][10],decl[20000],local[20000];
static unsigned long identifier[20000];
static int formal[20000],proc[20000];
static int function(int i,bool definition){
    for(int k=0;k<NF;k++){
        char match[80];snprintf(match,sizeof match,definition?" %s '":"'%s'",fns[k]);
        if(has(i,match))return k;
    }
    fprintf(stderr,"unresolved function %s",a[i].s);exit(1);
}
static int argno(int x,int parent){
    int j=parent+1;
    if(kind(parent,"CallExpr "))j=end(j);
    int pos=1;
    while(j<x){j=end(j);pos++;}
    V(j==x&&pos<10);return pos;
}
static bool ptr(int i){return has(i,"'ScPpTokens *'")||has(i,"'const ScPpTokens *'");}
static bool obj(int i){return has(i,"'ScPpTokens':'struct ScPpTokens'");}
static int role(int i){
    for(int j=0;j<7;j++){
        char s[96];snprintf(s,sizeof s," %s 'ScPpTokens':",roles[j]);
        if(has(i,s))return 1<<j;
    }
    V(false);return 0;
}
static int lookup(int i){
    char *p=strstr(a[i].s," ParmVar ");
    if(!p)p=strstr(a[i].s," Var ");
    unsigned long id;V(p&&sscanf(p,"%*s %lx",&id)==1&&id);
    for(int j=i-1;j>0;j--)if(identifier[j]==id)return j;
    V(false);return 0;
}
static int allocation(int i){
    if(kind(i,"MemberExpr ")){V(has(i,"->expansion ")||has(i,".expansion "));return Cache;}
    V(kind(i,"DeclRefExpr ")&&local[decl[i]]);return local[decl[i]];
}
static int value(int i){
    while(kind(i,"ImplicitCastExpr "))i++;
    if(kind(i,"UnaryOperator ")&&has(i,"prefix '&'"))return allocation(i+1);
    int d=decl[i];V(kind(i,"DeclRefExpr ")&&d&&formal[d]);
    return origins[proc[d]][formal[d]];
}
static int roots,read_count,writes,flows;
static void declarations(void){
    for(int i=1;i<=n;i++){
        if(ptr(i)||obj(i)){
            if(kind(i,"VarDecl ")||kind(i,"ParmVarDecl ")){
                V(sscanf(a[i].s,"%*s %lx",identifier+i)==1&&identifier[i]);
                if(kind(i,"ParmVarDecl ")){
                    V(ptr(i));formal[i]=argno(i,up(i));proc[i]=function(up(i),true);
                }else{
                    V(obj(i)&&kind(i+1,"InitListExpr ")&&end(i+1)==end(i));
                    int k=i+2;
                    for(int m=0;m<3;m++){V(kind(k,"ImplicitValueInitExpr "));k=end(k);}
                    V(k==end(i));local[i]=role(i);roots++;
                }
            }else if(kind(i,"DeclRefExpr ")){
                decl[i]=lookup(i);
                if(ptr(i))V(kind(up(i),"ImplicitCastExpr ")&&has(up(i),"<LValueToRValue>"));
                else V(kind(up(i),"MemberExpr ")||(kind(up(i),"UnaryOperator ")&&has(up(i),"prefix '&'")));
            }else if(kind(i,"MemberExpr ")){
                V(obj(i)&&allocation(i)==Cache);
                V(kind(up(i),"MemberExpr ")||(kind(up(i),"UnaryOperator ")&&has(up(i),"prefix '&'")));
            }else if(kind(i,"UnaryOperator ")||kind(i,"ImplicitCastExpr ")){
                V(ptr(i));int u=up(i);
                V(kind(u,"CallExpr ")||kind(u,"MemberExpr ")||(kind(u,"ImplicitCastExpr ")&&ptr(u)));
            }else if(!kind(i,"FieldDecl ")&&!kind(i,"InitListExpr ")){
                fprintf(stderr,"unclassified %s",a[i].s);exit(1);
            }
        }
        if(!kind(i,"MemberExpr ")||(!has(i,".data ")&&!has(i,"->data "))||
           !(obj(i+1)||ptr(i+1)))continue;
        int u=up(i);
        if(kind(u,"ImplicitCastExpr ")&&has(u,"<LValueToRValue>")){read_count++;continue;}
        V(kind(u,"BinaryOperator ")&&has(u," '='")&&i==u+1);
        int x=castless(end(i));V(kind(x,"DeclRefExpr ")&&has(x,"'data'"));
        int owner=i;while(!kind(owner,"FunctionDecl "))owner=up(owner);
        V(function(owner,true)==0);
        int d=castless(i+1);V(formal[lookup(d)]==1);
        unsigned long id;
        V(sscanf(strstr(a[x].s," Var ")," Var %lx",&id)==1);
        int j=i-1;
        while(j>owner){
            unsigned long var;
            if(kind(j,"VarDecl ")&&sscanf(a[j].s,"%*s %lx",&var)==1&&var==id)break;
            j--;
        }
        V(j>owner&&has(j," cinit"));
        int call=castless(j+1);
        V(kind(call,"CallExpr ")&&has(call+2," Function ")&&has(call+2,"\x27realloc\x27"));
        int m=castless(end(call+1));
        V(kind(m,"MemberExpr ")&&has(m,"->data ")&&lookup(castless(m+1))==lookup(d));
        for(int t=end(j);t<x;t++)if(kind(t,"DeclRefExpr ")&&has(t," Var ")){
            unsigned long var;
            V(sscanf(strstr(a[t].s," Var ")," Var %lx",&var)==1);
            if(id==var)V(kind(up(t),"ImplicitCastExpr ")&&has(up(t),"<LValueToRValue>"));
        }
        writes++;
    }
}
static void closure(void){
    bool changed;
    do{
        changed=false;flows=0;
        for(int i=1;i<=n;i++)if(ptr(i)&&kind(up(i),"CallExpr ")){
            int u=up(i);V(kind(u+2,"DeclRefExpr ")&&has(u+2," Function "));
            int f=function(u+2,false),j=argno(i,u);
            int s=value(i),before=origins[f][j];origins[f][j]|=s;
            if(origins[f][j]!=before)changed=true;
            flows++;
        }
    }while(changed);
    for(int i=1;i<=n;i++)if(ptr(i)&&kind(up(i),"CallExpr "))V(value(i));
}
static bool separation(int raw,int cache,int out,int dst,int input){
    return raw&&cache&&out&&dst&&input&&!(raw&cache)&&!((raw|cache)&out)&&
        !(dst&(input|raw|Source))&&!(input&(raw|cache|out));
}
/* Count every use of the actual formal, not just the five interesting
   assignments. In particular &tokens->data[used-1] must not be passed
   to another service or copied into a surviving object by the callee. */
static void destination_uses(void){
    int forwarded=0,reads=0,copies=0,loans=0,writes_to_out=0;
    for(int f=1;f<=n;f++)if(kind(f,"FunctionDecl ")){
        bool paste=has(f," sc_pp_paste '");
        bool fold=has(f," sc_pp_finish_pastes '");
        bool sub=has(f," sc_pp_substitute '");
        if(!paste&&!fold&&!sub)continue;
        int parm=f+(paste?5:fold?3:8);
        V(parm<end(f)&&kind(parm,"ParmVarDecl "));
        unsigned long id;
        V(sscanf(a[parm].s,"%*s %lx",&id)==1 && id);
        for(int i=parm+1;i<end(f);i++)if(kind(i,"DeclRefExpr ")){
            char *name=strstr(a[i].s," ParmVar ");
            unsigned long ref;
            if(!name)continue;
            V(sscanf(name," ParmVar %lx",&ref)==1);
            if(ref!=id)continue;
            int cast=up(i),use=up(cast);
            V(kind(cast,"ImplicitCastExpr ")&&has(cast,"<LValueToRValue>"));
            if(sub){
                V(kind(use,"CallExpr ")&&has(use+2,"'sc_pp_add_replacement'")&&argno(cast,use)==2);
                forwarded++;
            }else if(paste){
                V((kind(use,"UnaryOperator ")&&has(use,"prefix '*'"))||
                  (kind(use,"MemberExpr ")&&has(use,"->token ")));
                while(kind(up(use),"MemberExpr "))use=up(use);
                V(kind(up(use),"BinaryOperator ")&&has(up(use)," '='")&&use==up(use)+1);
                writes_to_out++;
            }else{
                V(kind(use,"MemberExpr "));
                if(has(use,"->len "))continue;
                V(has(use,"->data ")&&kind(up(use),"ImplicitCastExpr "));
                int slot=up(up(use)),action=up(slot);
                V(kind(slot,"ArraySubscriptExpr ")&&up(use)==slot+1);
                if(kind(action,"UnaryOperator ")&&has(action,"prefix '&'")){
                    int call=up(action);
                    V(kind(call,"CallExpr ")&&has(call+2,"'sc_pp_paste'")&&argno(action,call)==5);
                    loans++;
                }else if(kind(action,"BinaryOperator ")&&has(action," '='")&&slot==action+1){
                    copies++;
                }else{
                    if(kind(action,"MemberExpr ")&&has(action,".paste_operator "))action=up(action);
                    V(kind(action,"ImplicitCastExpr ")&&has(action,"<LValueToRValue>"));
                    reads++;
                }
            }
        }
    }
    V(forwarded==3 && reads==4 && copies==1 && loans==1 && writes_to_out==5);
}
int main(void){
    V(syntax_paste());scan("build/gd20/front/pp.ast");declarations();closure();
    destination_uses();
    printf("descriptor\t%d automatic roots\t%d direct data reads\t%d direct data store\t%d pointer arguments\n",roots,read_count,writes,flows);
    for(int f=0;f<NF;f++)for(int j=1;j<10;j++)if(origins[f][j]){
        printf("%s\t%d",fns[f],j);
        for(int k=0;k<7;k++)if(origins[f][j]&(1<<k))printf("\t%s",roles[k]);
        puts("");
    }
    int r=origins[6][6],c=Cache,o=origins[6][8],d=origins[3][4],s=origins[4][4];
    V(roots==8&&writes==1&&read_count==40&&flows==28&&r==Raw&&o==(Body|Optional)&&s==Stack&&d==(Root|Cache));
    V(origins[1][2]==o&&origins[8][3]==r&&origins[9][1]==r&&origins[5][5]==r);
    V(origins[7][3]==o&&origins[2][4]==Root&&origins[5][3]==s);
    V(separation(r,c,o,d,s));
    V(!separation(r,c,o|r,d,s)&&!separation(r,c,o|c,d,s)&&!separation(r,c,o,d|r,s));
    V(!separation(r,c,o,d,s|d)&&!separation(r,c,0,d,s)&&!separation(r|c,c,o,d,s));
    puts("scope\tdirect descriptor origins only\t6 rejected\tbacking uniqueness requires live distinct allocations, no hidden writes");
    return ferror(stdout);
}
