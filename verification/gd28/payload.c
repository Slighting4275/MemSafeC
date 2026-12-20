/* Supplemental replay of the parameter and declaration storage rules.
   The subject and its predecessors are checked by offline-gd27. */
#include "gd27_source.c"
#include "front/ast.h"
static bool sources(void){
    const char *s=read_unit25("build/gd20/front/pp.i");
    const char *p=locate(s,"ScMacro macro = { .name = line[0].sym };",1);
    EXPECT(ScMacro macro={.name=line[0].sym};size_t pos=1;
        if(pos<count&&line[pos].kind==SC_TOK_LPAREN&&!line[pos].has_leading_space){
          macro.function_like=true;
          ScSymId *params=((ScSymId *)sc_arena_calloc_aligned((pp->arena),(count-pos),sizeof(ScSymId),alignof(ScSymId)));
          macro.params=params;++pos;
          if(pos<count&&line[pos].kind!=SC_TOK_RPAREN){
            for(;;){
              if(pos<count&&line[pos].kind==SC_TOK_ELLIPSIS){
                macro.variadic=true;++pos;break;}
              if(pos==count||!sc_pp_identifier(line[pos])||
                line[pos].sym==pp->va_args||line[pos].sym==pp->va_opt){
                return sc_pp_macro_error(pp,directive,"expected a macro parameter name or '...'");}
              for(size_t p=0;p<macro.param_count;++p){
                if(params[p]==line[pos].sym){
                  return sc_pp_macro_error(pp,line[pos].span,"duplicate macro parameter");}}
              params[macro.param_count++]=line[pos++].sym;
              if(pos==count||line[pos].kind!=SC_TOK_COMMA)break;
              ++pos;}}
          if(pos==count||line[pos++].kind!=SC_TOK_RPAREN){
            return sc_pp_macro_error(pp,directive,"expected ')' after macro parameters");}}
        macro.body=line+pos;macro.body_len=count-pos;
        if(macro.body_len!=0&&(line[pos].kind==SC_TOK_HASH2||line[count-1].kind==SC_TOK_HASH2)){
          return sc_pp_macro_error(pp,directive,"'##' requires tokens on both sides");}
        for(;pos<count;++pos){
          if(sc_pp_identifier(line[pos])&&(line[pos].sym==pp->va_args||line[pos].sym==pp->va_opt)&&
               !macro.variadic){
            return sc_pp_macro_error(pp,line[pos].span,"variadic substitution requires a variadic macro");}}
        sc_pp_define(pp,macro);return true;});
    s=read_unit25("build/gd20/front/parse.i");
    p=locate(s,"ScParam *np = realloc(params",1);
    EXPECT(ScParam *np=realloc(params,cap*sizeof(ScParam));
           if(np==nullptr)abort();params=np;}
           params[count++]=(ScParam){.name=pname,.type=pty,.span=pstart,};
           if(!sc_match(p,SC_TOK_COMMA))break;);
    p=locate(s,"ScDecl **nd = realloc(decls",1);
    EXPECT(ScDecl **nd=realloc(decls,cap*sizeof(ScDecl *));
       if(nd==nullptr)abort();decls=nd;}decls[count++]=d;});
    return true;
}
/* Homogeneous integer inequalities over 1,n,pos,k,j. Check
   postcondition composed with an affine update against an explicit
   nonnegative linear combination of preconditions. */
typedef struct {int c[5];} Inequality;
#define ROW(...) ((Inequality){{__VA_ARGS__}})
static bool step(Inequality goal,int pos,int k,Inequality a,Inequality b,int slack){
    if(slack<0)return false;
    goal.c[0]+=goal.c[2]*pos+goal.c[3]*k;
    for(int i=0;i<5;i++){
        if(goal.c[i]!=a.c[i]+b.c[i]+(!i?slack:0))return false;
    }
    return true;
}
static bool definition(unsigned defect){
    /* Caller only enters the body with n>=1. params[n-1] allocated
       for the full suffix, first possible write at pos=2 with k=0.
       At each head k<=pos-2. */
    Inequality remaining=ROW(0,1,-1),item=ROW(-1,1,-1),prior=ROW(-2,0,1,-1);
    Inequality old=ROW(-1,0,0,1,-1),zero=ROW(0);
    if(!step(prior,2,0,ROW(0,0,1,-1),zero,0))return false;
    if(!step(prior,1,defect==1?2:1,prior,zero,0)||
       !step(prior,1,0,prior,zero,1)||
       !step(remaining,1,0,item,zero,0))return false;
    /* k < n-1 and j<k entails j<n-1. */
    Inequality slot=ROW(-2,1,0,-1);
    if(!step(slot,0,0,prior,item,1)||
       !step(ROW(-2,1,0,0,-1),0,0,slot,old,1))return false;
    /* Param payload injection. Split on the chosen old key K and
       equality to the next identifier. Duplicate comparison rejects
       exactly the already occupied equal case. */
    for(unsigned bits=0;bits<4;bits++){
        bool stored=bits&1,equal=bits&2;
        if(stored&&equal&&defect!=2)continue;
        unsigned copies=(unsigned)stored+(unsigned)equal;
        if(copies!=(unsigned)(stored||equal))return false;
    }
    /* j<n-pos implies pos+j<n for arbitrary suffix and file
       position. Body zero publishes null, one past not read. */
    Inequality part=ROW(-1,1,-1,0,-1);
    if(!step(part,defect==3,0,part,zero,0))return false;
    /* k+variadic slots cannot exceed n. For the free chosen
       parameter j, actual j<k or j=k and variadic. */
    for(int v=0;v<2;v++){
        if(!step(ROW(-v,1,0,-1),0,0,prior,remaining,2-v))return false;
        if(!step(ROW(v-1,0,0,1,-1),0,0,old,zero,v))return false;
    }
    return true;
}
typedef struct {const char *site;size_t first,stride;unsigned copies;} Growth;
static const Growth growth[]={
    {"realloc(p->typedefs, nc * sizeof(ScSymId))",32,sizeof(ScSymId),1},
    {"realloc(params, pcap * sizeof(ScAstType *))",4,sizeof(ScAstType*),1},
    {"realloc(items, cap * sizeof(ScInitItem))",8,sizeof(ScInitItem),1},
    {"realloc(items, capacity * sizeof(*items))",4,sizeof(ScGenericAssociation),1},
    {"realloc(args, cap * sizeof(ScExpr *))",4,sizeof(ScExpr*),1},
    {"realloc(stmts, cap * sizeof(ScStmt *))",8,sizeof(ScStmt*),1},
    {"realloc(stmts, scap * sizeof(ScStmt *))",4,sizeof(ScStmt*),1},
    {"realloc(cases, ccap * sizeof(ScSwitchCase))",4,sizeof(ScSwitchCase),1},
    {"realloc(fields, cap * sizeof(ScFieldDecl))",8,sizeof(ScFieldDecl),3},
    {"realloc(vars, cap * sizeof(ScEnumVariant))",8,sizeof(ScEnumVariant),1},
    {"realloc(params, cap * sizeof(ScParam))",4,sizeof(ScParam),1},
    {"realloc(decls, cap * sizeof(ScDecl *))",16,sizeof(ScDecl*),1}
};
static bool products(unsigned exponent){
    if(exponent>=63)return false;
    const char *s=read_unit25("build/gd20/front/parse.i");
    unsigned sites=0;
    /* Hypothesis for each vector: the count about to be appended
       is below the token extent. Power rounding then cannot cross
       2^58. The hypothesis is a separate parser permission. */
    size_t limit=(size_t)1<<exponent;
    for(unsigned i=0;i<sizeof growth/sizeof *growth;i++){
        Growth g=growth[i];locate(s,g.site,g.copies);
        for(size_t c=g.first;;c*=2){
            if(!c||c>SIZE_MAX/g.stride||c>limit)return false;
            if(c==limit)break;
            if(c>SIZE_MAX/2||c+1>2*c||2*c>limit)return false;
        }
        sites+=g.copies;
        if(exponent==58)printf("array\t%zu\t%zu\t%u\t%s\n",g.first,g.stride,g.copies,g.site);
    }
    return sites==14;
}
static bool merge(unsigned mutant){
    /* n ordinary entries, pos local entries at publication, k
       remaining list nodes. Each fresh prepended node increases the
       list size and counter together. On reverse traversal keep
       index=k. Under the list-length hypothesis [k,pos) is filled,
       [pos,pos+n) follows by one disjoint arena copy. */
    Inequality index=ROW(0,0,1,-1),one=ROW(-1,0,0,1),empty=ROW(0);
    if(!step(index,1,1,index,empty,0)||!step(index,-1,mutant?-2:-1,index,empty,0))return false;
    if(!step(ROW(-1,0,1),0,0,index,one,0))return false;
    /* pos+j < pos+n iff j<n. */
    Inequality inside=ROW(-1,1,0,0,-1);
    if(!step(inside,0,0,inside,empty,0))return false;
    /* A Realloc copies every position by value before the old
       generation dies. Arena object identity survives pointer copy.
       No pointers into the old container are embedded in ScParam. */
    if(sizeof(ScParam)>SIZE_MAX/((size_t)1<<58))return false;
    return true;
}
int main(void){
    Lexer26 w;
    FILE *f=fopen("build/tests/gd26_lexer.cert","rb");
    if(!f||fread(&w,1,sizeof w,f)!=sizeof w||fgetc(f)!=EOF||fclose(f))return 1;
    if(!cuts27()||!sources()||!definition(0)||!merge(0)||!products(w.raw.last_power))return 2;
    for(unsigned i=1;i<=3;i++)if(definition(i))return 3;
    if(merge(1)||products(59))return 4;
    puts("payload\tmacro parameter prefix, arity and body range\t14 parser power ladders under rank\t5 refusals");
    return ferror(stdout)?5:0;
}
