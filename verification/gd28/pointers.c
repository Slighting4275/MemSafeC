/* Supplemental producer and access audit. Re-read the production
   projection instead of inferring origins from callee names alone. */
#include "gd27_frames.c"
static bool records(void){
    static const char *const record[]={"ScSpan","ScToken","ScPpToken","ScPpHide","ScPpTokens","ScMacroArg","ScMacro"};
    static const unsigned sizes[]={4,12,5,2,3,4,7};
    unsigned numeric=0;
    unsigned used[7]={},edges[7]={};
    int owner=-1;
    FILE *f=fopen("build/gd20/front/pp.ast","r");
    if(!f)return false;
    char row[4096];
    while(fgets(row,sizeof row,f)){
        const char *p=row+strspn(row," |-`");
        if(p-row==2){
            owner=-1;
            char name[80];
            const char *s=strstr(p," struct ");
            if(strncmp(p,"RecordDecl ",11)||!s||!strstr(s," definition")||
               sscanf(s," struct %79s",name)!=1)continue;
            for(int i=0;i<7;i++)if(!strcmp(name,record[i]))owner=i;
        }else if(p-row==6&&owner==1&&!strncmp(p,"FieldDecl ",10)){
            if(numeric>=2||!strstr(p,numeric?" float_val 'double'":" int_val 'uint64_t'"))return false;
            numeric++;
        }else if(p-row==4&&owner>=0&&!strncmp(p,"FieldDecl ",10)){
            char type[64];
            if(!quoted(p,type))return false;
            used[owner]++;
            int dest=-1;
            if(!strcmp(type,"ScSpan"))dest=0;
            else if(!strcmp(type,"ScToken")||!strcmp(type,"const ScToken *"))dest=1;
            else if(!strcmp(type,"ScPpToken *"))dest=2;
            else if(!strcmp(type,"const ScPpHide *")||!strcmp(type,"const struct ScPpHide *"))dest=3;
            else if(!strcmp(type,"ScPpTokens"))dest=4;
            else if(!strcmp(type,"const ScSymId *"))dest=7;
            else if(strchr(p,42)||strstr(p,"'struct "))return false;
            if(dest>=0)edges[owner]|=1u<<dest;
        }
    }
    if(!feof(f)||ferror(f)||fclose(f)||numeric!=2)return false;
    /* Overapproximate even embedded subobject edges. A value copy
       traverses no vector, table or ancestor frame. A hide next-link
       may traverse more arena nodes, checked by allocation order. */
    for(unsigned k=0;k<7;k++)for(unsigned i=0;i<7;i++)
        if(edges[i]&(1u<<k))edges[i]|=edges[k];
    unsigned want[]={0,1,11,8,15,31,131};
    for(unsigned i=0;i<7;i++){
        printf("shape\t%s\t%u\t%u\n",record[i],used[i],edges[i]);
        if(used[i]!=sizes[i]||edges[i]!=want[i])return false;
    }
    return true;
}
static bool audit(void){
    int seq=0;
    for(int i=0;i<total;i=tree[i].end){
        char buf[64];
        if(sscanf(strstr(tree[i].row," sc_pp_")," %63s",buf)!=1)return false;
        int a=lookup(buf);
        if(a<0||a>=Internal)continue;
        for(int j=i+1;j<tree[i].end;j++){
            if(!node(j,"CallExpr "))continue;
            if(seq>=ncall||calls[seq].a!=a)return false;
            int b=calls[seq].b;
            printf("site\t%d\t%s\t%s",seq,buf,signatures[b].name);
            for(int k=tree[j+1].end;k<tree[j].end;k=tree[k].end){
                char type[64];
                if(!quoted(tree[k].row,type))return false;
                if(!strchr(type,'*'))continue;
                printf("\t");
                for(int l=k;l<tree[k].end;l++){
                    char name[64];
                    const char *p=tree[l].row;
                    if(node(l,"DeclRefExpr ")){
                        const char *s=strstr(p," ParmVar ");
                        if(!s)s=strstr(p," Var ");
                        if(!s)s=strstr(p," Function ");
                        if(s&&quoted(s,name))printf("%s.",name);
                    }else if(node(l,"MemberExpr ")){
                        const char *s=strstr(p," ->");
                        if(!s)s=strstr(p," .");
                        if(!s||sscanf(s," %63s",name)!=1)return false;
                        printf("%s.",name);
                    }else if(node(l,"StringLiteral "))printf("literal.");
                    else if(node(l,"ArraySubscriptExpr "))printf("[].");
                    else if(node(l,"UnaryOperator ")&&strstr(p," '&'"))printf("&.");
                }
            }
            puts("");
            seq++;
        }
    }
    return seq==101;
}
/* Each of these names denotes an allocation family indexed by live
   activation. In particular selected is one expansion member, never
   the whole args array. An induction step alpha-renames all child
   locals. The two formal roots of Expand are ordered read / append. */
enum { FileIn=1, FileOut, SourceCopy, Stack, Scratch, Selected, Result,
       Option, Arguments, Dict, Closing, Piece, AllNames };
enum { W=1,R=2,Own=4,Seal=8 };
typedef struct {unsigned flags[AllNames],epoch[AllNames];} Store;
static bool acquire(Store *s,int k){
    if(s->flags[k])return false;
    s->flags[k]=W|R|Own;
    s->epoch[k]=1;
    return true;
}
static bool seal(Store *s,int k){
    if(s->flags[k]!=(W|R|Own))return false;
    s->flags[k]=R|Own|Seal;
    return true;
}
static bool discard(Store *s,int k){
    if(!(s->flags[k]&Own))return false;
    s->flags[k]=s->epoch[k]=0;
    return true;
}
static bool append(Store *s,int k,bool move){
    if((s->flags[k]&(R|W))!=(R|W))return false;
    if(move)s->epoch[k]++;
    return true;
}
static bool call(int i,int a,int b){
    return i>=0&&i<ncall&&calls[i].a==a&&calls[i].b==b;
}
/* Check invocation-specific roots from the actual argument subtrees.
   Exact dereference and index guards are additional source cuts. */
static bool operand(int seq,const char *list){
    int current=0;
    for(int i=0;i<total;i=tree[i].end){
        char src[64];
        if(sscanf(strstr(tree[i].row," sc_pp_")," %63s",src)!=1)return false;
        int a=lookup(src);
        if(a<0||a>=Internal)continue;
        for(int j=i+1;j<tree[i].end;j++){
            if(!node(j,"CallExpr ")||current++!=seq)continue;
            for(int k=tree[j+1].end;k<tree[j].end;k=tree[k].end){
                char type[64];
                if(!quoted(tree[k].row,type))return false;
                if(!strchr(type,'*'))continue;
                bool present=false;
                for(int x=k;x<tree[k].end;x++){
                    char name[64];const char *s=tree[x].row;
                    if(node(x,"MemberExpr ")){
                        const char *t=strstr(s," ->");
                        if(!t)t=strstr(s," .");
                        if(!t||sscanf(t," %63s",name)!=1)return false;
                    }else if(node(x,"DeclRefExpr ")){
                        const char *t=strstr(s," ParmVar ");
                        if(!t)t=strstr(s," Var ");
                        if(!t)t=strstr(s," Function ");
                        if(!t||!quoted(t,name))continue;
                    }else continue;
                    size_t n=strlen(name);
                    if(strncmp(list,name,n)||list[n]!='.')return false;
                    list+=n+1;
                    present=true;
                }
                if(!present||*list!=' ')return false;
                list++;
            }
            return !*list;
        }
    }
    return false;
}
static bool binding(void){
    return call(99,Line,Expand)&&operand(99,"pp. .data.source. out. ")&&
        call(95,Expand,Macro)&&operand(95,"pp. m. input. ")&&
        call(80,Macro,Read)&&operand(80,"pp. macro. input. raw. args. closing_hide. ")&&
        call(81,Macro,Sub)&&operand(81,"pp. macro. ->body.macro. raw. args. body. ")&&
        call(64,Sub,Arg)&&operand(64,"pp. raw. variadic. ")&&
        call(73,Sub,Arg)&&operand(73,"pp. raw. arg. ")&&
        call(65,Sub,Sub)&&operand(65,"pp. macro. body.first. raw. args. optional. ")&&
        call(48,Arg,Expand)&&operand(48,"pp. sc_pp_arg_tokens.raw.arg. ->expansion.arg. ")&&
        operand(53,"raw. ")&&operand(68,"pp. out. ")&&operand(74,"pp. out. ")&&
        operand(76,"pp. out. ")&&operand(86,"input. ")&&operand(91,"input. ")&&
        operand(96,"out. ")&&operand(98,"source. ")&&operand(87,".data..expansion.args.i. ")&&
        operand(88,"args. ")&&operand(89,".data.raw. ")&&operand(90,".data.body. ")&&
        operand(97,".data.input. ")&&operand(100,".data.source. ")&&
        operand(69,".data.optional. ")&&operand(70,".data.optional. ");
}
/* The incoming slice is sealed. No callee receives disposal
   authority over the caller vector. Output substitution accounts for
   zero appends, a nonempty extension without movement and replacement.
   The induction hypothesis is the write projection at smaller rank;
   no conclusion about validity of an emitted symbol is used. */
static bool expand(Store *s,int input,int out,int movement,unsigned mutation){
    if(!(s->flags[input]&Seal)||!(s->flags[out]&W)||input==out)return false;
    Store pre=*s;
    if(movement&&!append(s,out,movement==2))return false;
    if(mutation==1)s->epoch[input]++;
    if(mutation==2)s->flags[Dict]|=W;
    for(int k=1;k<AllNames;k++){
        if(s->flags[k]!=pre.flags[k])return false;
        if(k!=out&&s->epoch[k]!=pre.epoch[k])return false;
    }
    return true;
}
static bool induct(unsigned mutation){
    for(unsigned mask=0;mask<32;mask++)for(int move=0;move<3;move++){
        bool optional=mask&1,success=mask&2,hit=mask&4,deny=mask&8,grow=mask&16;
        if((hit&&(!success||deny))||(deny&&success)||((hit||deny)&&move))continue;
        Store s={};
        if(!acquire(&s,FileIn)||!seal(&s,FileIn)||!acquire(&s,FileOut)||
           !acquire(&s,Dict)||!seal(&s,Dict)||!acquire(&s,SourceCopy)||
           !append(&s,SourceCopy,grow)||!seal(&s,SourceCopy))return false;
        Store outer=s;
        if(!acquire(&s,Stack)||!append(&s,Stack,grow)||!acquire(&s,Arguments)||
           !acquire(&s,Closing)||!acquire(&s,Scratch)||!acquire(&s,Result))return false;
        if(!append(&s,Scratch,grow)||!seal(&s,Scratch)||!acquire(&s,Selected))return false;
        unsigned raw=s.epoch[Scratch];
        if(hit){
            if(!append(&s,Selected,grow)||!seal(&s,Selected))return false;
        }else if(!deny){
            if(!expand(&s,Scratch,mutation==3?Scratch:Selected,move,mutation))return false;
            if(success&&!seal(&s,Selected))return false;
        }
        if(s.epoch[Scratch]!=raw)return false;
        if(success||mutation==4){
            if(!(s.flags[Selected]&Seal))return false;
            unsigned gen=s.epoch[Selected];
            if(optional&&(!acquire(&s,Option)||!append(&s,Option,grow)||!seal(&s,Option)))return false;
            if(!append(&s,mutation==5?Selected:Result,grow))return false;
            if(s.epoch[Selected]!=gen||!seal(&s,Result))return false;
            if(optional&&!discard(&s,Option))return false;
            if(!append(&s,Stack,grow))return false;
        }
        if(!discard(&s,Selected)||!discard(&s,Arguments)||!discard(&s,Closing)||
           !discard(&s,Scratch)||!discard(&s,Result)||!discard(&s,Stack))return false;
        if(mutation==6)s.epoch[Arguments]=1;
        for(int k=1;k<AllNames;k++)if(s.epoch[k]!=outer.epoch[k]||s.flags[k]!=outer.flags[k])return false;
        if(!expand(&s,SourceCopy,FileOut,move,0)||!discard(&s,SourceCopy))return false;
    }
    return true;
}
int main(void){
    if(!records()||!load()||!collect()||!graph()||!solve(0)||!audit())return 1;
    if(!binding()||operand(48,"pp. sc_pp_arg_tokens.raw.arg. ->expansion.raw. "))return 2;
    if(!induct(0))return 3;
    for(unsigned m=1;m<=6;m++)if(induct(m))return 4;
    for(int i=0;i<total;i++)free(tree[i].row);
    puts("supplement\t7 shapes, recursive operands, conditional frame\t7 refusals");
    return ferror(stdout)?4:0;
}
