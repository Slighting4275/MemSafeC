/* GD28 extra replay. False is injected at a parsed call, never at the
   enclosing guard. Unwind only the executed suffix of the AST. */
#include "gd27_frames.c"
static int parent[Max],fault,origin,okdef;
static char trace[40];
static unsigned nt;
static bool has(int i,const char *s){return i>0&&i<total&&strstr(tree[i].row,s);}
static bool callis(int i,const char *s){
    char name[64];
    return node(i,"CallExpr ")&&i+2<tree[i].end&&
        quoted(strstr(tree[i+2].row," Function "),name)&&!strcmp(name,s);
}
static bool local(int i){
    char id[64],use[64];int k=i;
    while(node(k,"ImplicitCastExpr "))k++;
    if(!node(k,"DeclRefExpr ")||!has(k," 'ok' ")||!has(k," Var "))return false;
    if(!okdef||sscanf(tree[okdef].row,"VarDecl %63s",id)!=1||
       sscanf(strstr(tree[k].row," Var ")," Var %63s",use)!=1)return false;
    return !strcmp(id,use)&&tree[k].end==tree[i].end;
}
static int value(int i){
    if(i==origin)return fault==1?1:0;
    if(local(i))return 0;
    if(node(i,"ImplicitCastExpr ")||node(i,"ParenExpr "))return value(i+1);
    if(node(i,"CXXBoolLiteralExpr "))return has(i," false")?0:1;
    if(node(i,"UnaryOperator ")&&has(i," '!'")){
        int x=value(i+1);return x<0?x:!x;
    }
    if(node(i,"BinaryOperator ")){
        int a=i+1,b=tree[a].end;
        if(b>=tree[i].end||tree[b].end!=tree[i].end)return -1;
        /* Reaching the right operand entails the guard. */
        if(origin>=b&&origin<tree[b].end&&(has(i," '&&'")||has(i," '||'")))return value(b);
        if(has(i," '&&'")){
            if(fault==2&&i<origin&&origin<b)return -1;
            int x=value(a);
            if(x==0)return 0;
            if(x==1)return value(b);
            /* Rechecking input.len > 0 && ok. Either left result
               stops when the local is false. */
            if(node(a,"BinaryOperator ")&&has(a," '>'")&&local(b)){
                for(int k=a;k<b;k++)if(node(k,"CallExpr ")||node(k,"UnaryOperator "))return -1;
                return 0;
            }
        }
    }
    return -1;
}
enum Reason {Done,WrongResult,NoBranch,UnsafeRead,LostFree,Unexpected};
static int tail(int s,int end);
static int branch(int s){
    int a=s+1,b=tree[a].end,c=tree[b].end;
    int x=value(a);
    if(x<0)return UnsafeRead;
    if(x==0&&c==tree[s].end)return NoBranch;
    int j=x?b:c;
    if(node(j,"IfStmt "))return branch(j);
    if(node(j,"ReturnStmt "))return value(j+1)==0?Done:WrongResult;
    if(node(j,"CompoundStmt "))return tail(j+1,tree[j].end);
    return Unexpected;
}
static bool release(int s){
    if(!callis(s,"free")||nt>=sizeof trace-1)return false;
    char tag=0;
    for(int j=s+3;j<tree[s].end;j++){
        if(node(j,"CallExpr "))return false;
        if(node(j,"DeclRefExpr ")){
            if(has(j," 'optional' "))tag='o';
            if(has(j," 'raw' "))tag='r';
            if(has(j," 'args' "))tag='a';
            if(has(j," 'body' "))tag='b';
            if(has(j," 'input' "))tag='i';
            if(has(j," 'source' "))tag='s';
            if(has(j," 'expanded' "))tag='e';
        }
    }
    if(!tag)return false;
    trace[nt++]=tag;
    return true;
}
static int tail(int s,int end){
    for(;s<end;s=tree[s].end){
        if(node(s,"IfStmt ")){
            int a=branch(s);if(a!=NoBranch)return a;
        }else if(node(s,"ReturnStmt "))return value(s+1)==0?Done:WrongResult;
        else if(node(s,"ForStmt ")){
            int n=0;
            for(int j=s+1;j<tree[s].end;j++)if(node(j,"CallExpr ")){
                if(!release(j)||trace[nt-1]!='a')return Unexpected;
                n++;
            }
            if(n!=1)return Unexpected;
            trace[nt-1]='*';
        }else if(node(s,"BinaryOperator ")&&has(s," '='")&&tree[s].end==s+6&&
                  node(s+1,"MemberExpr ")&&has(s+1," .kind ")&&
                  node(s+2,"MemberExpr ")&&has(s+2," .token ")&&
                  node(s+3,"DeclRefExpr ")&&has(s+3," 'replacement' ")&&
                  node(s+4,"ImplicitCastExpr ")&&node(s+5,"DeclRefExpr ")&&
                  has(s+5," 'SC_TOK_EOF' "))continue;
        else if(!release(s))return Unexpected;
    }
    return NoBranch;
}
static int resume(int site,const char *want){
    origin=site;nt=0;okdef=0;int k=site;
    while(parent[k]>0&&!node(parent[k],"IfStmt ")&&!node(parent[k],"VarDecl ")&&
          !(node(parent[k],"BinaryOperator ")&&has(parent[k]," '='")))k=parent[k];
    int p=parent[k],answer;
    if(node(p,"IfStmt ")){
        if(k!=p+1)return Unexpected;
        answer=branch(p);
    }else{
        if(value(k)!=0)return UnsafeRead;
        if(node(p,"VarDecl ")){
            if(!has(p," ok 'bool'")||!node(parent[p],"DeclStmt "))return Unexpected;
            okdef=p;p=parent[p];
        }else{
            if(!node(p,"BinaryOperator ")||tree[p+1].end!=k)return Unexpected;
            for(int j=p-1;j>0;j--)if(node(j,"VarDecl ")&&has(j," ok 'bool'")){okdef=j;break;}
            if(!local(p+1))return UnsafeRead;
        }
        answer=NoBranch;
        while(answer==NoBranch&&p>0){
            int z=parent[p];
            if(node(z,"CompoundStmt "))answer=tail(tree[p].end,tree[z].end);
            else if(node(z,"IfStmt ")){
                if(p==z+1)return Unexpected;
            }else if(node(z,"WhileStmt ")){
                if(value(z+1)!=0)return UnsafeRead;
            }else return Unexpected;
            p=z;
        }
    }
    if(answer!=Done)return answer;
    trace[nt]=0;
    if(fault==3&&nt)trace[--nt]=0;
    return strcmp(want,trace)?LostFree:Done;
}
static bool proof(void){
    for(int j=0;j<total;j++)for(int k=j+1;k<tree[j].end;k=tree[k].end)parent[k]=j;
    unsigned mask=0,seq=0;
    for(int i=0;i<total;i=tree[i].end){
        int fn=-1;char name[64];
        if(sscanf(strstr(tree[i].row," sc_pp_")," %63s",name)!=1)return false;
        fn=lookup(name);
        if((fn<0||fn>=Internal)&&strcmp(name,"sc_pp_expand_source"))continue;
        for(int j=i+1;j<tree[i].end;j++)if(node(j,"CallExpr ")){
            int a=fn==Sub&&callis(j,"sc_pp_expand_arg")?((mask&1)?1:0):
                  fn==Sub&&callis(j,"sc_pp_substitute")?2:
                  fn==Macro&&callis(j,"sc_pp_substitute")?3:
                  fn==Expand&&callis(j,"sc_pp_expand_macro")?4:
                  fn==Line&&callis(j,"sc_pp_expand")?5:
                  !strcmp(name,"sc_pp_expand_source")&&callis(j,"sc_pp_expand_line")?6:-1;
            if(a>=0){
                const char *want[]={"","","o","*arb","i","s","e"};
                const int expected[]={64,73,65,81,95,99,-1};
                if((mask&(1u<<a))||(a!=6&&(int)seq!=expected[a]))return false;
                fault=0;
                int answer=resume(j,want[a]);
                printf("false\t%s\t%d\t%d\t%d\t%s\n",name,expected[a],j,answer,want[a]);
                if(answer!=Done)return false;
                fault=1;
                if(resume(j,want[a])!=(a<=1?NoBranch:UnsafeRead))return false;
                if(a==2||a==3){
                    fault=2;if(resume(j,want[a])!=UnsafeRead)return false;
                }
                if(a>=2){
                    fault=3;if(resume(j,want[a])!=LostFree)return false;
                }
                mask|=1u<<a;
            }
            if(fn>=0&&fn<Internal)seq++;
        }
    }
    return mask==127&&seq==101;
}
int main(void){
    if(!load()||!collect()||!graph()||!solve(0))return 1;
    if(!proof())return 2;
    for(int i=0;i<total;i++)free(tree[i].row);
    puts("false-return\t7 parsed suffixes\t7 wrong branch + 2 unguarded read + 5 lost release refused");
    return ferror(stdout)?3:0;
}
