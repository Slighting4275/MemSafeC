/* Additional GD28 review. A set element denotes a possible origin of
   one selected value, not a pointer to a possibly retired container.
   Assume the spelling and ID frame at each successful copy. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"domain line %d\n",__LINE__);exit(1);}}while(0)
static char unit[300000];
static void pattern(const char *s,unsigned want){
    const char *p=unit;unsigned n=0;
    while((p=strstr(p,s))){n++;p+=strlen(s);}
    if(n!=want){fprintf(stderr,"%s %u != %u\n",s,n,want);exit(1);}
}
static void origins(void){
    FILE *f=fopen("build/gd20/front/pp.i","r");CHECK(f);
    size_t n=fread(unit,1,sizeof unit,f);CHECK(n&&n<sizeof unit&&feof(f)&&!ferror(f)&&!fclose(f));
    CHECK(strlen(unit)==n);
    pattern("sc_pp_define_int(",3);
    pattern("sc_pp_define_int(&pp, \"__SAFEC23__\", 1);",1);
    pattern("sc_pp_define_int(&pp, \"__STDC_VERSION__\", 202311);",1);
    pattern(".span = sc_span_make(SC_FILE_NONE, 0, 0),\n        .int_val = val,",1);
    pattern("sc_pp_define(pp,",2);
    pattern("macro.body = line + pos;",1);
    pattern("tok.kind = SC_TOK_INT_LIT;\n            tok.int_val = sc_pp_find_macro(pp, line[i].sym) != nullptr;",1);
    pattern("sc_pp_push(",8);
    pattern("sc_pp_push(&source, (ScPpToken){ .token = raw[i], .spelling = raw[i].span });",1);
    pattern("sc_pp_push(&expanded, (ScPpToken){ .token = line[i], .spelling = line[i].span });",1);
    pattern("sc_pp_push(out, token);",1);pattern("sc_pp_push(raw, current);",1);
    pattern("sc_pp_push(input, body.data[i - 1]);",1);pattern("sc_pp_push(&input, tokens[i - 1]);",1);
    pattern("sc_pp_push(out, item);",1);
    pattern("sc_pp_add_replacement(",4);pattern("sc_pp_add_replacement(pp, out, optional.data[j])",1);
    pattern("sc_pp_add_replacement(pp, out, sub)",1);pattern("sc_pp_add_replacement(pp, out, replacement)",1);
    pattern("ScPpToken replacement = { .token = tok, .spelling = tok.span,",1);
    pattern("replacement.token.span = call;",1);
    pattern("replacement.token.kind = SC_TOK_EOF;",2);
    pattern("if (sub.token.kind == SC_TOK_EOF) continue;",1);
    pattern(".generated_spelling = sc_intern_n(",2);
    pattern(".generated_spelling = sc_intern_n(pp->intern, text, a + b)",1);
    pattern(".generated_spelling = sc_intern_n(pp->intern, spelling, spelled)",1);
    pattern("if (token->generated_spelling != SC_SYM_NONE)",1);
    pattern("if (raw[i].token.kind == SC_TOK_EOF) continue;",1);
    pattern("if (tok->token.kind == SC_TOK_EOF) continue;",1);
    pattern("*out = left.token.kind == SC_TOK_EOF ? right : left;",1);
    pattern("sc_pp_text(",6);
    pattern("sc_pp_text(pp, &expanded.data[i], &len)",1);
    pattern("sc_pp_text(pp, &left, &a)",1);pattern("sc_pp_text(pp, &right, &b)",1);
    pattern("sc_pp_text(pp, &raw[i], &len)",1);pattern("sc_pp_text(pp, tok, &len)",1);
    pattern("sc_pp_expand_line(",4);
    pattern("sc_pp_expand(pp,",2);
    pattern("sc_pp_expand(pp, sc_pp_arg_tokens(raw, *arg), arg->count, &arg->expansion)",1);
    pattern("sc_pp_expand(pp, source.data, source.len, out)",1);
    pattern("sc_pp_text(pp, &fallback",0);
}
enum {File=1,Defined=2,Builtin1=4,Builtin2=8,Paste=16,Quote=32,Marker=64,
      Bogus=128,Scanner=256,Live=File|Defined|Builtin1|Builtin2|Paste|Quote};
enum {Line,Def,Stack,Raw,Cache,Optional,Replacement,Compacted,Published,Include,Size,Emit,Pair,Count};
enum Reason {Pass,Retired,Uninitialized,MarkerRead,BadFallback,MissingGenerated,NoClosure};
static unsigned one(unsigned x,unsigned fault){
    if(x==Scanner)return Retired;
    if(x==Bogus)return Uninitialized;
    if(x==Marker)return MarkerRead;
    if(x==Paste||x==Quote)return fault==4?MissingGenerated:Pass;
    if(x==File||x==Defined)return fault==5?BadFallback:Pass;
    return x==Builtin1||x==Builtin2?Pass:BadFallback;
}
static int run(unsigned fault){
    unsigned v[Count]={},old[Count],changes=0;
    v[Line]=File|Defined;v[Def]=File|Builtin1|Builtin2;
    if(fault==1)v[Def]|=Bogus;
    if(fault==2)v[Line]|=Scanner;
    do{
        memcpy(old,v,sizeof v);
        v[Stack]|=v[Line]|v[Raw]|(v[Compacted]&~Marker);
        v[Raw]|=v[Stack];v[Cache]|=v[Stack];
        v[Replacement]|=v[Def]|v[Raw]|v[Cache]|v[Optional]|Marker|Quote;
        /* Compaction copies nonoperators or combines two consumed
           operands. Selection on either marker is prior to text. */
        v[Compacted]|=v[Replacement];
        for(unsigned a=1;a<=Scanner;a*=2)for(unsigned b=1;b<=Scanner;b*=2){
            if(!(v[Replacement]&b)||!(v[Compacted]&a))continue;
            if(a==Marker)v[Compacted]|=b;
            else if(b==Marker)v[Compacted]|=a;
            else{v[Pair]|=a|b;v[Compacted]|=fault==6?Scanner:Paste;}
        }
        v[Optional]|=v[Compacted];v[Published]|=v[Stack];v[Include]|=File|v[Published];
        v[Size]|=(v[Optional]|v[Raw])&~Marker;
        v[Emit]|=(v[Optional]|v[Raw])&(fault==3?~0u:~Marker);
        if(!memcmp(v,old,sizeof v))break;
        /* Each successful step strictly raises a bit. No depth bound. */
        unsigned more=0;
        for(unsigned j=0;j<Count;j++){
            if((v[j]&old[j])!=old[j])return NoClosure;
            more|=v[j]^old[j];
        }
        if(!more||++changes>9*Count)return NoClosure;
    }while(true);
    for(unsigned j=Include;j<Count;j++){
        for(unsigned x=1;x<=Scanner;x*=2)if(v[j]&x){
            int why=one(x,fault);if(why)return why;
        }
        if(v[j]!=Live)return NoClosure;
    }
    if(!fault){
        for(unsigned j=0;j<Count;j++)printf("origin\t%u\t%u\n",j,v[j]);
        printf("closure\t%u strict increases\t5 text calls\t2 builtin values under file and ID frame\n",changes);
    }
    return Pass;
}
int main(void){
    origins();
    const int reason[]={Pass,Uninitialized,Retired,MarkerRead,MissingGenerated,BadFallback,Retired};
    for(unsigned i=0;i<sizeof reason/sizeof *reason;i++){
        CHECK(run(i)==reason[i]);
        if(i)printf("reject\t%u\t%d\n",i,reason[i]);
    }
    return ferror(stdout)?1:0;
}
