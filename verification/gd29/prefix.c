/* GD28 direct expansion and publication. Independent replay after
   frontend guard coverage. No assumption on how many tokens precede
   a matching dictionary key. */
#include "gd28/frontier_source.c"
#include <limits.h>
static bool shape28(void){
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"static ScMacro *sc_pp_find_macro(",1);
    EXPECT(static ScMacro *sc_pp_find_macro(ScPpState *pp,ScSymId name){
      for(size_t i=0;i<pp->macro_count;++i){
        if(pp->macros[i].name==name){return &pp->macros[i];}
      }return nullptr;});
    p=locate(s,"static bool sc_pp_validate_source_token(",1);
    EXPECT(static bool sc_pp_validate_source_token(ScPpState *pp,const ScPpToken *token){
        if(token->token.kind==SC_TOK_PP_NUMBER){
          sc_pp_token_error(pp,token,"invalid numeric literal after preprocessing",
             "Check the literal's digits, separators, and suffix after macro expansion.");
          return false;
        }return true;
      }
      static bool sc_pp_push_source_token(ScPpState *pp,ScTokenVec *out,const ScPpToken *token){
        if(!sc_pp_validate_source_token(pp,token))return false;
        sc_tokvec_push(out,token->token);return true;
      }
      static bool sc_pp_expand_source(ScPpState *pp,const ScToken *raw,size_t count,ScTokenVec *out){
        while(count!=0&&(!sc_pp_identifier(*raw)||sc_pp_find_macro(pp,raw->sym)==nullptr)){
          ScPpToken token={.token=*raw++};
          if(!sc_pp_push_source_token(pp,out,&token))return false;
          --count;
        }
        if(count==0)return true;
        ScPpTokens expanded={};bool ok=sc_pp_expand_line(pp,raw,count,&expanded);
        if(ok){for(size_t i=0;i<expanded.len;++i){
            ok=sc_pp_push_source_token(pp,out,&expanded.data[i]);if(!ok)break;}}
        free(expanded.data);return ok;});
    s=read_unit25("build/gd20/front/lex.i");
    p=locate(s,"void sc_tokvec_push(ScTokenVec *v, ScToken tok) {",1);
    EXPECT(void sc_tokvec_push(ScTokenVec *v,ScToken tok){
      if(v->len>=v->cap){
        size_t new_cap=v->cap==0?128:v->cap>(18446744073709551615UL)/sizeof(ScToken)/2?0:v->cap*2;
        ScToken *nd=new_cap==0?nullptr:realloc(v->data,new_cap*sizeof(ScToken));
        if(nd==nullptr){fputs("safec23: fatal: out of memory in token vector\n",stderr);abort();}
        v->data=nd;v->cap=new_cap;
      }v->data[v->len++]=tok;});
    return sizeof(ScToken)==48&&sizeof(size_t)==8;
}
typedef struct {int v[7];} Term28;
#define T(...) ((Term28){{__VA_ARGS__}})
static bool add28(Term28 r,Term28 a,Term28 b){
    for(int j=0;j<7;j++)if(r.v[j]!=a.v[j]+b.v[j])return false;
    return true;
}
enum Deny {Accept,Bounds,Move,Changed,Guard,Prefix,Publish,Early};
static int relation(unsigned f){
    /* 1, B, n, E, k, u, C. k consumed from original n. */
    Term28 window=T(0,-1,-1,1),more=T(-1,0,1,0,-1),next=T(1,0,0,0,1);
    if(!add28(T(-1,-1,0,1,-1),window,more)||
       !add28(T(0,0,1),more,next)||
       /* Spare C-u-1 >= 0 entails u+1 <= C. On positive
          growth 2C-(u+1)=(C-u)+(C-1) >= 0. */
       !add28(T(0,0,0,0,0,0,1),T(-1,0,0,0,0,-1,1),T(1,0,0,0,0,1))||
       !add28(T(-1,0,0,0,0,-1,2),T(0,0,0,0,0,-1,1),T(-1,0,0,0,0,0,1)))return Bounds;
    /* next position B+k+1 stays inside or one past. For every
       outstanding c=n-k, --c is justified by more. */
    if(!add28(T(0,1,1),T(1+(f==1),1,0,0,1),more))return Bounds;
    /* Arbitrary legal capacity. Solve the realloc guard before
       multiplication. M = floor(SIZE_MAX / stride). */
    const size_t m=SIZE_MAX/sizeof(ScToken),q=m/2;
    if(m<128||2*q>m||m-2*q>1||m==SIZE_MAX||2*(q+1)<=m)return Bounds;
    unsigned paths=0;
    for(unsigned flags=0;flags<256;flags++)for(unsigned c=0;c<4;c++){
        bool known=flags&1,found=flags&2,number=flags&4,success=flags&8;
        bool after=flags&16,old=flags&32,allocation=flags&64,last=flags&128;
        if(number&&known)continue;
        /* Cases for actual production prefix. c=0 spare, 1 empty
           growth, 2 positive legal growth, 3 refused capacity. */
        bool handoff=!after&&known&&found;
        if(after&&!success){
            paths|=1;
            if(f==6)return Publish;
            continue;
        }
        if(handoff){paths|=2;if(f==4)return Guard;continue;}
        if(number){paths|=4;if(f==5)return Prefix;continue;}
        if(c==3||(c!=0&&!allocation)){paths|=8;continue;}
        if(c==1&&old)continue;
        /* Observe one output slot. A prior index stays on the old
           prefix, even across replacement. Index u gets the new
           opaque token X. A later index has no access. */
        enum {Prior=1,Current};
        int slots[2][2]={{Prior,0},{0,0}},base=0;
        bool live[2]={true,false};
        if(c!=0){
            if(c==2)slots[1][0]=slots[0][0];
            live[0]=false;live[1]=true;
            if(f!=2)base=1;
        }
        if(!live[base])return Move;
        slots[base][f==3&&c==2?0:1]=Current;
        if(slots[base][!old]!=(old?Prior:Current))return Changed;
        if(after&&f==7&&!last)return Early;
        paths|=16u<<c;
        if(last)paths|=128;
    }
    return paths==255?Accept:Bounds;
}
int main(void){
    if(!shape28())return 1;
    const int reason[]={Accept,Bounds,Move,Changed,Guard,Prefix,Publish,Early};
    for(unsigned i=0;i<8;i++)if(relation(i)!=reason[i])return 2;
    puts("prefix\tguarded raw window, direct appends and conditional expanded publication\t7 controls");
    puts("requires\tvalid source and dictionary, vector separation, diagnostic frame, child result on handoff");
    return ferror(stdout)?1:0;
}
